#ifndef WATER_HEATER_CONTROLLER_H
#define WATER_HEATER_CONTROLLER_H

#include <Arduino.h>

class WaterHeaterController {
private:
    // Temperature settings
    float high_temp_limit;
    float target_temp;
    float current_temp;
    float ambient_temp;
    
    // Heating rates
    float heat_loss_rate;
    float heat_gain_rate;
    
    // Timer settings
    unsigned long timer_duration;
    unsigned long timer_start_time;
    bool timer_active;
    bool timer_waiting_for_target;
    unsigned long scheduled_timer_duration;
    
    // Hysteresis settings
    float hysteresis_band;
    
    // Dry burning safety
    bool dry_burning_detected;
    float dry_burn_temp_threshold;
    float dry_burn_rapid_rise_threshold;
    float last_temp;
    unsigned long last_temp_time;
    
    // Control states
    bool heating;
    bool running;
    
    // Control loop timing
    unsigned long last_control_time;
    unsigned long last_display_time;
    
    // Private methods
    void controlLoop();
    void triggerDryBurnAlarm();
    void displayStatus();
    
public:
    WaterHeaterController();
    
    void start();
    void stop();
    void update();  // Call this in loop()
    
    // Configuration methods
    void setHighTempLimit(float temp);
    void setTargetTemperature(float temp);
    void setTimer(unsigned long minutes, float target_temp = -1);
    void setHysteresis(float band);
    void setHeatingRates(float gain_rate = -1, float loss_rate = -1);
    void resetAlarm();
    
    // Simulation and testing
    void simulateDryBurn();
    
    // Status methods
    struct Status {
        float current_temp;
        float high_temp_limit;
        float target_temp;
        bool heating;
        bool running;
        bool timer_active;
        bool timer_waiting_for_target;
        unsigned long timer_remaining;
        bool dry_burn_alarm;
        float hysteresis_band;
    };
    
    Status getStatus();
    unsigned long getRemainingTime();
};

#endif