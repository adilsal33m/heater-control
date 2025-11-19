#include <WiFi.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "WaterHeaterController.h"


// WiFi and MQTT configuration structure
struct NetworkConfig {
    char wifi_ssid[32];
    char wifi_password[64];
    char mqtt_server[64];
    char mqtt_port[6];
    char mqtt_username[32];
    char mqtt_password[64];
    char mqtt_topic_prefix[32];
};

WaterHeaterController heater;
Preferences preferences;
NetworkConfig networkConfig;
WiFiClientSecure espClient;
PubSubClient mqttClient(espClient);

// MQTT topics
String mqttBaseTopic;
String mqttCommandTopic;
String mqttStatusTopic;
String mqttWillTopic;

// MQTT timing
unsigned long lastStatusPublish = 0;
const unsigned long STATUS_PUBLISH_INTERVAL = 5000; // 5 second

// MQTT connection status
bool mqttConnected = false;

// Flags and timers
bool shouldSaveConfig = false;
unsigned long lastConnectAttempt = 0;
const unsigned long CONNECT_TIMEOUT = 30000; // 30 seconds
bool captivePortalActive = false;

// Callback for saving custom parameters
void saveConfigCallback() {
    Serial.println("Configuration changed, should save config");
    shouldSaveConfig = true;
}

// Load configuration from flash
void loadConfig() {
    preferences.begin("waterheater", true);
    
    // Load WiFi credentials
    strncpy(networkConfig.wifi_ssid, preferences.getString("wifi_ssid", "").c_str(), sizeof(networkConfig.wifi_ssid));
    strncpy(networkConfig.wifi_password, preferences.getString("wifi_password", "").c_str(), sizeof(networkConfig.wifi_password));
    
    // Load MQTT credentials
    strncpy(networkConfig.mqtt_server, preferences.getString("mqtt_server", "").c_str(), sizeof(networkConfig.mqtt_server));
    strncpy(networkConfig.mqtt_port, preferences.getString("mqtt_port", "1883").c_str(), sizeof(networkConfig.mqtt_port));
    strncpy(networkConfig.mqtt_username, preferences.getString("mqtt_username", "").c_str(), sizeof(networkConfig.mqtt_username));
    strncpy(networkConfig.mqtt_password, preferences.getString("mqtt_password", "").c_str(), sizeof(networkConfig.mqtt_password));
    strncpy(networkConfig.mqtt_topic_prefix, preferences.getString("mqtt_topic_prefix", "waterheater").c_str(), sizeof(networkConfig.mqtt_topic_prefix));
    
    preferences.end();
    
    Serial.println("Loaded configuration from flash");
}

// Save configuration to flash
void saveConfig() {
    preferences.begin("waterheater", false);
    
    preferences.putString("wifi_ssid", networkConfig.wifi_ssid);
    preferences.putString("wifi_password", networkConfig.wifi_password);
    preferences.putString("mqtt_server", networkConfig.mqtt_server);
    preferences.putString("mqtt_port", networkConfig.mqtt_port);
    preferences.putString("mqtt_username", networkConfig.mqtt_username);
    preferences.putString("mqtt_password", networkConfig.mqtt_password);
    preferences.putString("mqtt_topic_prefix", networkConfig.mqtt_topic_prefix);
    
    preferences.end();
    
    Serial.println("Configuration saved to flash");
    shouldSaveConfig = false;
}

// Check internet connectivity
bool checkInternet() {
    WiFiClient client;
    if (!client.connect("8.8.8.8", 53)) {
        Serial.println("Internet check failed: Cannot connect to 8.8.8.8");
        return false;
    }
    client.stop();
    return true;
}

// Setup captive portal with custom parameters
// Setup captive portal with custom parameters
void setupCaptivePortal() {
    Serial.println("Setting up captive portal...");
    
    WiFiManager wm;
    
    // Set config save callback
    wm.setSaveConfigCallback(saveConfigCallback);
    wm.setClass("invert");
    
    // Add custom parameters for MQTT
    WiFiManagerParameter custom_mqtt_server("server", "MQTT Server", networkConfig.mqtt_server, sizeof(networkConfig.mqtt_server));
    WiFiManagerParameter custom_mqtt_port("port", "MQTT Port", networkConfig.mqtt_port, sizeof(networkConfig.mqtt_port));
    WiFiManagerParameter custom_mqtt_username("username", "MQTT Username", networkConfig.mqtt_username, sizeof(networkConfig.mqtt_username));
    WiFiManagerParameter custom_mqtt_password("password", "MQTT Password", networkConfig.mqtt_password, sizeof(networkConfig.mqtt_password));
    WiFiManagerParameter custom_mqtt_topic("topic", "MQTT Topic Prefix", networkConfig.mqtt_topic_prefix, sizeof(networkConfig.mqtt_topic_prefix));
    
    wm.addParameter(&custom_mqtt_server);
    wm.addParameter(&custom_mqtt_port);
    wm.addParameter(&custom_mqtt_username);
    wm.addParameter(&custom_mqtt_password);
    wm.addParameter(&custom_mqtt_topic);
    
    // Set minimum quality of signal to 8%
    wm.setMinimumSignalQuality(8);
    
    // Set timeout for configuration portal
    wm.setConfigPortalTimeout(180); // 3 minutes
    
    Serial.println("Starting configuration portal...");
    Serial.println("Connect to WiFi: WaterHeaterAP");
    Serial.println("Password: password123");
    Serial.println("Then go to: 192.168.4.1");
    
    captivePortalActive = true;
    
    if (!wm.startConfigPortal("WaterHeaterAP", "password123")) {
        Serial.println("Failed to connect or setup portal, retrying...");
        delay(3000);
        ESP.restart();
    }
    
    // If we get here, we're connected to WiFi
    captivePortalActive = false;
    
    // Read updated parameters
    strncpy(networkConfig.mqtt_server, custom_mqtt_server.getValue(), sizeof(networkConfig.mqtt_server));
    strncpy(networkConfig.mqtt_port, custom_mqtt_port.getValue(), sizeof(networkConfig.mqtt_port));
    strncpy(networkConfig.mqtt_username, custom_mqtt_username.getValue(), sizeof(networkConfig.mqtt_username));
    strncpy(networkConfig.mqtt_password, custom_mqtt_password.getValue(), sizeof(networkConfig.mqtt_password));
    strncpy(networkConfig.mqtt_topic_prefix, custom_mqtt_topic.getValue(), sizeof(networkConfig.mqtt_topic_prefix));
    
    // CRITICAL FIX: Save the WiFi credentials that were entered in the portal
    strncpy(networkConfig.wifi_ssid, WiFi.SSID().c_str(), sizeof(networkConfig.wifi_ssid));
    strncpy(networkConfig.wifi_password, WiFi.psk().c_str(), sizeof(networkConfig.wifi_password));
    
    Serial.println("WiFi Credentials captured:");
    Serial.print("SSID: ");
    Serial.println(networkConfig.wifi_ssid);
    Serial.print("Password: ");
    Serial.println("********"); // Don't print actual password
    
    // Save all configuration to flash
    saveConfig();
    
    Serial.println("Connected to WiFi via captive portal!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
}

// Connect to WiFi using stored credentials
bool connectToWiFi() {
    Serial.print("Connecting to WiFi: ");
    Serial.println(networkConfig.wifi_ssid);
    
    // If no SSID is stored, start captive portal
    if (strlen(networkConfig.wifi_ssid) == 0) {
        Serial.println("No WiFi credentials stored.");
        return false;
    }
    
    WiFi.begin(networkConfig.wifi_ssid, networkConfig.wifi_password);
    
    unsigned long startAttemptTime = millis();
    
    while (WiFi.status() != WL_CONNECTED && millis() - startAttemptTime < CONNECT_TIMEOUT) {
        delay(1000);
        Serial.print(".");
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi connected!");
        Serial.print("IP Address: ");
        Serial.println(WiFi.localIP());
        
        // Check internet connectivity
        if (checkInternet()) {
            Serial.println("Internet connectivity confirmed");
            return true;
        } else {
            Serial.println("Connected to WiFi but no internet access");
            WiFi.disconnect();
            return false;
        }
    } else {
        Serial.println("\nFailed to connect to WiFi");
        return false;
    }
}

// Main WiFi setup function
void setupWiFi() {
    Serial.println("Initializing WiFi...");
    
    // Load stored configuration
    loadConfig();
    
    // Try to connect using stored credentials
    if (connectToWiFi()) {
        Serial.println("Successfully connected using stored credentials");
        return;
    }
    
    // If connection fails, start captive portal
    Serial.println("Failed to connect with stored credentials. Starting captive portal...");
    setupCaptivePortal();
}

void processCommand(String command) {
    if (command == "quit") {
        heater.stop();
    } else if (command == "start") {
        heater.start();
    } else if (command == "stop") {
        heater.stop();
    } else if (command.startsWith("limit ")) {
        float temp = command.substring(6).toFloat();
        heater.setHighTempLimit(temp);
    } else if (command.startsWith("target ")) {
        float temp = command.substring(7).toFloat();
        heater.setTargetTemperature(temp);
    } else if (command.startsWith("timer ")) {
        int firstSpace = command.indexOf(' ');
        int secondSpace = command.indexOf(' ', firstSpace + 1);
        
        if (firstSpace != -1) {
            String minutesStr = command.substring(firstSpace + 1);
            if (secondSpace != -1) {
                minutesStr = command.substring(firstSpace + 1, secondSpace);
                String targetStr = command.substring(secondSpace + 1);
                heater.setTimer(minutesStr.toInt(), targetStr.toFloat());
            } else {
                heater.setTimer(minutesStr.toInt());
            }
        }
    } else if (command.startsWith("hysteresis ")) {
        float band = command.substring(11).toFloat();
        heater.setHysteresis(band);
    } else if (command.startsWith("rate ")) {
        int firstSpace = command.indexOf(' ');
        int secondSpace = command.indexOf(' ', firstSpace + 1);
        
        if (firstSpace != -1 && secondSpace != -1) {
            String gainStr = command.substring(firstSpace + 1, secondSpace);
            String lossStr = command.substring(secondSpace + 1);
            heater.setHeatingRates(gainStr.toFloat(), lossStr.toFloat());
        }
    } else if (command == "dryburn") {
        heater.simulateDryBurn();
    } else if (command == "reset") {
        heater.resetAlarm();
    } else if (command == "status") {
        WaterHeaterController::Status status = heater.getStatus();
        
        String timer_info = status.timer_active ? 
                           " | Timer: " + String(status.timer_remaining) + "s" : 
                           status.timer_waiting_for_target ? " | Waiting for target..." : "";
        String alarm_info = status.dry_burn_alarm ? " | ⚠️ DRY BURN ALARM!" : "";
        String mode = status.timer_active ? "TIMER" : 
                     status.timer_waiting_for_target ? "WAITING FOR TARGET" : "NORMAL";
        String temp_setting = (status.timer_active || status.timer_waiting_for_target) ? 
                            "Target: " + String(status.target_temp, 1) + "°C" : 
                            "High Limit: " + String(status.high_temp_limit, 1) + "°C";
        
        Serial.printf("Current: %.1f°C | %s | Mode: %s | Heating: %s | Running: %s%s%s\n",
                     status.current_temp, temp_setting.c_str(), mode.c_str(),
                     status.heating ? "YES" : "NO", status.running ? "YES" : "NO",
                     timer_info.c_str(), alarm_info.c_str());
        Serial.printf("Hysteresis: ±%.1f°C\n", status.hysteresis_band / 2);
    } else {
        Serial.println("Unknown command");
    }
}

// MQTT callback function for incoming messages
void mqttCallback(char* topic, byte* payload, unsigned int length) {
    String message;
    for (unsigned int i = 0; i < length; i++) {
        message += (char)payload[i];
    }
    
    Serial.print("MQTT Message received on topic: ");
    Serial.print(topic);
    Serial.print(" - Message: ");
    Serial.println(message);
    
    // Process the command from MQTT
    processCommand(message);
}

// Connect to MQTT broker
// Connect to MQTT broker
bool connectMQTT() {
    Serial.print("Connecting to MQTT broker: ");
    Serial.print(networkConfig.mqtt_server);
    Serial.print(":");
    Serial.println(networkConfig.mqtt_port);
    
    // Set insecure connection (skip certificate verification)
    espClient.setInsecure();
    
    mqttClient.setServer(networkConfig.mqtt_server, atoi(networkConfig.mqtt_port));
    mqttClient.setCallback(mqttCallback);
    
    // Generate client ID with MAC address for uniqueness
    String clientId = "WaterHeater-";
    clientId += String(WiFi.macAddress());
    
    // Connect with will message
    bool connected = mqttClient.connect(
        clientId.c_str(),
        networkConfig.mqtt_username,
        networkConfig.mqtt_password,
        mqttWillTopic.c_str(),
        0, // QoS
        true, // retain
        "offline" // will message
    );
    
    if (connected) {
        Serial.println("MQTT connected!");
        
        // Subscribe to command topic
        mqttClient.subscribe(mqttCommandTopic.c_str());
        Serial.print("Subscribed to: ");
        Serial.println(mqttCommandTopic);
        
        // Publish online status
        mqttClient.publish(mqttWillTopic.c_str(), "online", true);
        
        mqttConnected = true;
        return true;
    } else {
        Serial.print("MQTT connection failed, rc=");
        Serial.println(mqttClient.state());
        mqttConnected = false;
        return false;
    }
}

// Publish status to MQTT
void publishStatus() {
    if (!mqttConnected) return;
    
    WaterHeaterController::Status status = heater.getStatus();
    
    // Create JSON status
    String statusJson = "{";
    statusJson += "\"current_temp\":" + String(status.current_temp, 1) + ",";
    statusJson += "\"high_temp_limit\":" + String(status.high_temp_limit, 1) + ",";
    statusJson += "\"target_temp\":" + String(status.target_temp, 1) + ",";
    statusJson += "\"heating\":" + String(status.heating ? "true" : "false") + ",";
    statusJson += "\"running\":" + String(status.running ? "true" : "false") + ",";
    statusJson += "\"timer_active\":" + String(status.timer_active ? "true" : "false") + ",";
    statusJson += "\"timer_waiting_for_target\":" + String(status.timer_waiting_for_target ? "true" : "false") + ",";
    statusJson += "\"timer_remaining\":" + String(status.timer_remaining) + ",";
    statusJson += "\"dry_burn_alarm\":" + String(status.dry_burn_alarm ? "true" : "false") + ",";
    statusJson += "\"hysteresis_band\":" + String(status.hysteresis_band, 1);
    statusJson += "}";
    
    mqttClient.publish(mqttStatusTopic.c_str(), statusJson.c_str());
    
    // Also publish individual values for easier parsing
    mqttClient.publish((mqttBaseTopic + "/temperature").c_str(), String(status.current_temp, 1).c_str());
    mqttClient.publish((mqttBaseTopic + "/heating").c_str(), status.heating ? "ON" : "OFF");
    mqttClient.publish((mqttBaseTopic + "/running").c_str(), status.running ? "ON" : "OFF");
    mqttClient.publish((mqttBaseTopic + "/alarm").c_str(), status.dry_burn_alarm ? "ALARM" : "NORMAL");
}


void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("=== Water Heater Controller ===");
    
    // Setup WiFi with captive portal
    setupWiFi();
    
    // Setup MQTT topics
    mqttBaseTopic = String(networkConfig.mqtt_topic_prefix);
    mqttCommandTopic = mqttBaseTopic + "/command";
    mqttStatusTopic = mqttBaseTopic + "/status";
    mqttWillTopic = mqttBaseTopic + "/availability";
    
    Serial.println("MQTT Topics:");
    Serial.println("  Base: " + mqttBaseTopic);
    Serial.println("  Command: " + mqttCommandTopic);
    Serial.println("  Status: " + mqttStatusTopic);
    Serial.println("  Will: " + mqttWillTopic);
    
    // Connect to MQTT
    if (connectMQTT()) {
        Serial.println("MQTT setup complete");
    } else {
        Serial.println("MQTT setup failed, will retry in loop");
    }
    
    Serial.println("System ready!");
    Serial.println("Commands available via Serial and MQTT:");
    Serial.println("  start, stop, limit, target, timer, hysteresis, rate, dryburn, reset, status");
    Serial.println();
}

void loop() {
    // Maintain MQTT connection and process messages
    if (mqttConnected) {
        mqttClient.loop();
    } else if (WiFi.status() == WL_CONNECTED) {
        // Try to reconnect MQTT every 5 seconds
        static unsigned long lastMQTTAttempt = 0;
        if (millis() - lastMQTTAttempt > 5000) {
            connectMQTT();
            lastMQTTAttempt = millis();
        }
    }
    
    // Your existing heater update
    heater.update();
    
    // Publish status every second
    if (millis() - lastStatusPublish >= STATUS_PUBLISH_INTERVAL) {
        publishStatus();
        lastStatusPublish = millis();
    }
    
    // Process serial commands
    if (Serial.available()) {
        String command = Serial.readStringUntil('\n');
        command.trim();
        command.toLowerCase();
        
        processCommand(command);
    }
    
    delay(10); // Small delay for stability
}