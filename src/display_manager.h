#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <TFT_eSPI.h>
#include "can_parser.h"

// Backlight pin
#define TFT_LED_PIN 27

class DisplayManager {
private:
    TFT_eSPI tft;
    int currentScreen;
    const int NUM_SCREENS = 3;
    
    // Backlight control
    int brightness;  // 0-255
    const int PWM_CHANNEL = 0;
    const int PWM_FREQ = 5000;
    const int PWM_RESOLUTION = 8;  // 8-bit (0-255)
    
    // Last displayed values (to avoid unnecessary redraws)
    float last_speed;
    float last_rpm;
    float last_instant_cons;
    float last_avg_cons;
    float last_coolant_temp;
    float last_trip_distance;
    
    void drawStaticElements();
    void drawScreen0(VehicleData &data);  // Main screen
    void drawScreen1(VehicleData &data);  // Trip computer
    void drawScreen2(VehicleData &data);  // Diagnostics
    
public:
    DisplayManager();
    void begin();
    void update(VehicleData &data);
    void nextScreen();
    void previousScreen();
    int getCurrentScreen() { return currentScreen; }
    
    // Backlight control
    void setBrightness(int level);  // 0-100 (percentage)
    int getBrightness() { return (brightness * 100) / 255; }
    void backlightOn();
    void backlightOff();
};

#endif