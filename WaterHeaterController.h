#ifndef WATER_HEATER_CONTROLLER_H
#define WATER_HEATER_CONTROLLER_H

#include <Arduino.h>

class WaterHeaterController {
public:
    struct Status {
        float current_temp;
        float high_temp_limit;
        float target_temp;
        float ambient_temp;
        bool heating;
        bool running;
        bool timer_active;
        bool timer_waiting_for_target;
        unsigned long timer_remaining;
        bool dry_burn_alarm;
        float hysteresis_band;
    };

    WaterHeaterController();
    
    void start();
    void stop();
    void update();
    
    void setTargetTemperature(float temp);
    void setHighTempLimit(float temp);
    void setAmbientTemperature(float temp);
    void setTimer(unsigned long minutes);
    void setHysteresis(float band);
    void setHeatingRates(float gain_rate = -1, float loss_rate = -1);
    
    void simulateDryBurn();
    void resetAlarm();
    
    Status getStatus();
    unsigned long getRemainingTime();

private:
    void controlLoop();
    void displayStatus();
    void triggerDryBurnAlarm();

    // Temperature settings
    float high_temp_limit;
    float target_temp;
    float current_temp;
    float ambient_temp;
    
    // Heating parameters
    float heat_loss_rate;
    float heat_gain_rate;
    float original_heat_gain_rate; // Store original rate for dry burn simulation
    
    // Timer settings
    unsigned long timer_duration;
    unsigned long timer_start_time;
    bool timer_active;
    bool timer_waiting_for_target;
    unsigned long scheduled_timer_duration;
    
    // Control parameters
    float hysteresis_band;
    
    // Safety features
    bool dry_burning_detected;
    float dry_burn_temp_threshold;
    float dry_burn_rapid_rise_threshold;
    float last_temp;
    unsigned long last_temp_time;
    
    // System state
    bool heating;
    bool running;
    
    // Timing
    unsigned long last_control_time;
    unsigned long last_display_time;
};

#endif