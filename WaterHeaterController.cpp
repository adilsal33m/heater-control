#include "WaterHeaterController.h"

WaterHeaterController::WaterHeaterController() {
    // Initialize default values
    high_temp_limit = 75.0;
    target_temp = 60.0;
    current_temp = 20.0;
    ambient_temp = 20.0;
    
    heat_loss_rate = 0.5;
    heat_gain_rate = 2.0;
    
    timer_duration = 0;
    timer_start_time = 0;
    timer_active = false;
    timer_waiting_for_target = false;
    scheduled_timer_duration = 0;
    
    hysteresis_band = 2.0;
    
    dry_burning_detected = false;
    dry_burn_temp_threshold = 85.0;
    dry_burn_rapid_rise_threshold = 5.0;
    last_temp = 20.0;
    last_temp_time = millis();
    
    heating = false;
    running = false;
    
    last_control_time = millis();
    last_display_time = millis();
}

void WaterHeaterController::start() {
    if (dry_burning_detected) {
        Serial.println("ALARM: Cannot start - dry burning detected! Reset alarm first.");
        return;
    }
    
    if (running) {
        Serial.println("Heater is already running!");
        return;
    }
    
    running = true;
    heating = true;  // Start heating immediately when system starts
    last_control_time = millis();
    last_display_time = millis();
    
    if (timer_active || timer_waiting_for_target) {
        Serial.println("Water heater started with timer!");
    } else {
        Serial.printf("Water heater started! Heating to target: %.1f°C\n", target_temp);
    }
}

void WaterHeaterController::stop() {
    if (!running) {
        Serial.println("Heater is already stopped!");
        return;
    }
    
    running = false;
    heating = false;
    timer_active = false;
    timer_waiting_for_target = false;
    Serial.println("Water heater stopped!");
}

void WaterHeaterController::update() {
    if (dry_burning_detected) {
        return;
    }
    
    unsigned long current_time = millis();
    
    // Update temperature every second
    if (current_time - last_control_time >= 1000) {
        controlLoop();
        last_control_time = current_time;
    }
    
    // Display status every 2 seconds
    if (current_time - last_display_time >= 2000) {
        displayStatus();
        last_display_time = current_time;
    }
}

void WaterHeaterController::controlLoop() {
    // Update temperature tracking for dry burn detection
    unsigned long current_time = millis();
    unsigned long time_diff = current_time - last_temp_time;
    
    if (time_diff >= 1000) {
        float temp_rise_rate = (current_temp - last_temp) / (time_diff / 1000.0);
        last_temp = current_temp;
        last_temp_time = current_time;
        
        // Dry burning detection - IMMEDIATE SHUTDOWN
        if (current_temp >= dry_burn_temp_threshold || 
            temp_rise_rate >= dry_burn_rapid_rise_threshold) {
            triggerDryBurnAlarm();
            return;
        }
    }
    
    // Apply temperature limits everywhere
    if (current_temp < ambient_temp) {
        current_temp = ambient_temp;
    }
    if (current_temp > high_temp_limit) {
        current_temp = high_temp_limit;
        if (heating) {
            heating = false;
            Serial.printf("SAFETY: High temperature limit reached: %.1f°C\n", current_temp);
        }
    }
    
    // SCENARIO 1: With Timer
    if (timer_active || timer_waiting_for_target) {
        // Check if we're waiting to reach target temperature to start timer
        if (timer_waiting_for_target && !timer_active) {
            if (current_temp >= target_temp) {
                timer_active = true;
                timer_waiting_for_target = false;
                timer_start_time = millis();
                Serial.printf("🎯 Target temperature %.1f°C reached! Timer started for %lu minutes.\n", 
                             target_temp, scheduled_timer_duration / 60000);
            }
        }
        
        // Check if timer has expired - COMPLETE SHUTDOWN
        if (timer_active && millis() - timer_start_time >= timer_duration) {
            timer_active = false;
            timer_waiting_for_target = false;
            heating = false;
            running = false;
            Serial.println("⏰ Timer completed! Heater system shut down.");
            return;
        }
        
        // Temperature control for timer mode
        if (heating && running) {
            current_temp += heat_gain_rate;
            // Apply high temperature limit
            if (current_temp > high_temp_limit) {
                current_temp = high_temp_limit;
            }
            // Stop heating when we reach upper hysteresis limit
            if (current_temp >= target_temp + hysteresis_band / 2) {
                heating = false;
                Serial.printf("Reached upper limit: %.1f°C, stopping heating\n", current_temp);
            }
        } else {
            // Cool down naturally when not heating
            if (current_temp > ambient_temp) {
                current_temp -= heat_loss_rate;
                // Apply ambient temperature limit
                if (current_temp < ambient_temp) {
                    current_temp = ambient_temp;
                }
            }
            
            // Start heating when we drop to lower hysteresis limit (only if running)
            if (running && current_temp <= target_temp - hysteresis_band / 2) {
                heating = true;
                Serial.printf("Reached lower limit: %.1f°C, starting heating\n", current_temp);
            }
        }
    }
    // SCENARIO 2: Without Timer - Maintain target temperature indefinitely
    else {
        // Always maintain target temperature with hysteresis (only if running)
        if (heating && running) {
            current_temp += heat_gain_rate;
            // Apply high temperature limit
            if (current_temp > high_temp_limit) {
                current_temp = high_temp_limit;
            }
            // Stop heating when we reach upper hysteresis limit
            if (current_temp >= target_temp + hysteresis_band / 2) {
                heating = false;
                Serial.printf("Reached upper limit: %.1f°C, stopping heating\n", current_temp);
            }
        } else {
            // Cool down naturally when not heating
            if (current_temp > ambient_temp) {
                current_temp -= heat_loss_rate;
                // Apply ambient temperature limit
                if (current_temp < ambient_temp) {
                    current_temp = ambient_temp;
                }
            }
            
            // Start heating when we drop to lower hysteresis limit (only if running)
            if (running && current_temp <= target_temp - hysteresis_band / 2) {
                heating = true;
                Serial.printf("Reached lower limit: %.1f°C, starting heating\n", current_temp);
            }
        }
    }
}

void WaterHeaterController::displayStatus() {
    String status = heating ? "HEATING" : "IDLE";
    if (dry_burning_detected) {
        status = "DRY BURN ALARM!";
    }
    
    String mode = timer_active ? "TIMER" : (timer_waiting_for_target ? "WAITING FOR TARGET" : "NORMAL");
    String temp_setting = "Target: " + String(target_temp, 1) + "°C";
    String timer_info = timer_active ? " | Timer: " + String(getRemainingTime()) + "s" : 
                       (timer_waiting_for_target ? " | Waiting for target..." : "");
    String alarm_info = dry_burning_detected ? " | ⚠️ DRY BURN ALARM!" : "";
    
    Serial.printf("Temp: %.1f°C | %s | Mode: %s | Status: %s%s%s\n", 
                 current_temp, temp_setting.c_str(), mode.c_str(), status.c_str(), 
                 timer_info.c_str(), alarm_info.c_str());
}

void WaterHeaterController::triggerDryBurnAlarm() {
    dry_burning_detected = true;
    heating = false;
    timer_active = false;
    timer_waiting_for_target = false;
    running = false;
    
    Serial.println("\n==================================================");
    Serial.println("⚡ DRY BURNING ALARM! ⚡");
    Serial.println("EMERGENCY SHUTDOWN INITIATED");
    Serial.printf("Temperature: %.1f°C\n", current_temp);
    Serial.println("Possible causes: Empty vessel or insufficient water");
    Serial.println("Reset alarm using 'reset' command after addressing the issue");
    Serial.println("Then manually restart the heater with 'start' command");
    Serial.println("==================================================");
}

void WaterHeaterController::simulateDryBurn() {
    if (running && heating) {
        Serial.println("Simulating dry burning condition...");
        // Rapid temperature rise to trigger dry burn detection
        heat_gain_rate = 10.0;
        current_temp = 80.0;
    } else {
        Serial.println("Heater must be running and heating to simulate dry burn");
    }
}

void WaterHeaterController::resetAlarm() {
    if (dry_burning_detected) {
        running = false;
        heating = false;
        timer_active = false;
        timer_waiting_for_target = false;
        
        // Reset to safe state
        dry_burning_detected = false;
        heat_gain_rate = 2.0;
        // Ensure temperature doesn't go below ambient
        current_temp = (ambient_temp > current_temp - 30.0f) ? ambient_temp : current_temp - 30.0f;
        
        Serial.println("Dry burn alarm reset. System is now in safe state.");
        Serial.println("⚠️  Manual restart required using 'start' command.");
        Serial.println("Please verify water level before restarting!");
    } else {
        Serial.println("No active dry burn alarm to reset.");
    }
}

unsigned long WaterHeaterController::getRemainingTime() {
    if (!timer_active) {
        return 0;
    }
    unsigned long elapsed = millis() - timer_start_time;
    unsigned long remaining = (elapsed >= timer_duration) ? 0 : (timer_duration - elapsed) / 1000;
    return remaining;
}

void WaterHeaterController::setHighTempLimit(float temp) {
    if (dry_burning_detected) {
        Serial.println("ALARM: Cannot change settings - dry burning detected! Reset alarm first.");
        return;
    }
    
    // Apply min/max limits
    if (temp >= ambient_temp + 10 && temp <= 90) {
        float old_temp = high_temp_limit;
        high_temp_limit = temp;
        Serial.printf("High temperature limit changed: %.1f°C → %.1f°C\n", old_temp, temp);
        
        // Safety check - apply limit immediately
        if (current_temp > high_temp_limit) {
            current_temp = high_temp_limit;
        }
        if (current_temp >= temp && heating) {
            heating = false;
            Serial.println("Stopping heating - current temperature exceeds new safety limit");
        }
        
        // Adjust target temp if needed to respect new limit
        if (target_temp >= high_temp_limit) {
            target_temp = high_temp_limit - 1;
            Serial.printf("Adjusted target temperature to %.1f°C to respect new high limit\n", target_temp);
        }
    } else {
        Serial.printf("Error: Temperature %.1f°C is outside safe range (%.1f-90°C)\n", temp, ambient_temp + 10);
    }
}

void WaterHeaterController::setTargetTemperature(float temp) {
    if (dry_burning_detected) {
        Serial.println("ALARM: Cannot change settings - dry burning detected! Reset alarm first.");
        return;
    }
    
    // Apply min/max limits
    if (temp >= ambient_temp && temp < high_temp_limit) {
        float old_temp = target_temp;
        target_temp = temp;
        Serial.printf("Target temperature changed: %.1f°C → %.1f°C\n", old_temp, temp);
        
        // Adjust heating based on new target
        if (running) {
            if (current_temp < temp - hysteresis_band / 2 && !heating) {
                heating = true;
                Serial.println("Starting heating to reach new target temperature");
            } else if (current_temp >= temp + hysteresis_band / 2 && heating) {
                heating = false;
                Serial.println("Stopping heating - above new target temperature");
            }
        }
        
        if (timer_waiting_for_target) {
            if (current_temp >= temp) {
                timer_active = true;
                timer_waiting_for_target = false;
                timer_start_time = millis();
                Serial.printf("🎯 Already at target %.1f°C! Timer started.\n", temp);
            }
        }
    } else {
        Serial.printf("Error: Target temperature %.1f°C must be between %.1f°C and %.1f°C\n", 
                     temp, ambient_temp, high_temp_limit - 1);
    }
}

void WaterHeaterController::setTimer(unsigned long minutes, float timer_target_temp) {
    if (dry_burning_detected) {
        Serial.println("ALARM: Cannot set timer - dry burning detected! Reset alarm first.");
        return;
    }
    
    if (!running) {
        Serial.println("Heater is not running. Start the heater first.");
        return;
    }
    
    if (minutes == 0) {
        timer_duration = 0;
        timer_active = false;
        timer_waiting_for_target = false;
        Serial.println("Timer cancelled");
        return;
    }

    // Use provided target temp or existing one - FIXED: Always consider provided temperature
    float new_target_temp = (timer_target_temp != -1) ? timer_target_temp : target_temp;
    
    // Apply min/max limits to the target temperature
    if (new_target_temp < ambient_temp || new_target_temp >= high_temp_limit) {
        Serial.printf("Error: Target temperature %.1f°C must be between %.1f°C and %.1f°C\n", 
                     new_target_temp, ambient_temp, high_temp_limit - 1);
        return;
    }
    
    // Set the target temperature
    target_temp = new_target_temp;
    
    scheduled_timer_duration = minutes * 60 * 1000;
    timer_duration = minutes * 60 * 1000;
    
    // Check if we're already at or above target temperature
    if (current_temp >= target_temp) {
        timer_active = true;
        timer_waiting_for_target = false;
        timer_start_time = millis();
        Serial.printf("🎯 Timer started immediately for %lu minutes at %.1f°C!\n", 
                     minutes, target_temp);
        Serial.printf("Current temperature: %.1f°C\n", current_temp);
    } else {
        timer_active = false;
        timer_waiting_for_target = true;
        timer_start_time = 0;
        heating = true;  // Ensure heating is on to reach target
        Serial.printf("⏳ Heating to reach %.1f°C...\n", target_temp);
        Serial.printf("Timer will start automatically when target is reached and run for %lu minutes.\n", minutes);
    }
}

void WaterHeaterController::setHysteresis(float band) {
    if (band >= 0.5 && band <= 5.0) {
        hysteresis_band = band;
        Serial.printf("Hysteresis band set to ±%.1f°C around target temperature\n", band / 2);
    } else {
        Serial.println("Hysteresis band must be between 0.5 and 5.0");
    }
}

void WaterHeaterController::setHeatingRates(float gain_rate, float loss_rate) {
    if (dry_burning_detected) {
        Serial.println("ALARM: Cannot change settings - dry burning detected! Reset alarm first.");
        return;
    }
    
    if (gain_rate != -1 && gain_rate > 0) {
        heat_gain_rate = gain_rate;
        Serial.printf("Heating rate changed to: %.1f°C/sec\n", gain_rate);
    }
    
    if (loss_rate != -1 && loss_rate > 0) {
        heat_loss_rate = loss_rate;
        Serial.printf("Cooling rate changed to: %.1f°C/sec\n", loss_rate);
    }
}

void WaterHeaterController::setAmbientTemperature(float temp) {
    if (temp >= 10 && temp <= 40) {
        ambient_temp = temp;
        Serial.printf("Ambient temperature set to: %.1f°C\n", temp);
        
        // Apply ambient temperature limit immediately
        if (current_temp < ambient_temp) {
            current_temp = ambient_temp;
        }
        
        // Adjust target temp if needed
        if (target_temp < ambient_temp) {
            target_temp = ambient_temp;
            Serial.printf("Adjusted target temperature to %.1f°C to respect ambient temperature\n", target_temp);
        }
    } else {
        Serial.println("Ambient temperature must be between 10°C and 40°C");
    }
}

WaterHeaterController::Status WaterHeaterController::getStatus() {
    Status status;
    status.current_temp = current_temp;
    status.high_temp_limit = high_temp_limit;
    status.target_temp = target_temp;
    status.ambient_temp = ambient_temp;
    status.heating = heating;
    status.running = running;
    status.timer_active = timer_active;
    status.timer_waiting_for_target = timer_waiting_for_target;
    status.timer_remaining = getRemainingTime();
    status.dry_burn_alarm = dry_burning_detected;
    status.hysteresis_band = hysteresis_band;
    return status;
}