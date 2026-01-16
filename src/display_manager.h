#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <TFT_eSPI.h>
#include <FlickerFreePrint.h>
#include "can_parser.h"

// Backlight pin
#define TFT_LED_PIN 27

class DisplayManager
{
private:
    TFT_eSPI tft;
    FlickerFreePrint<TFT_eSPI> centerValuePrint;    // Flicker-free printing for center value
    FlickerFreePrint<TFT_eSPI> timePrint;           // Flicker-free printing for clock
    FlickerFreePrint<TFT_eSPI> cruisePrint;         // Flicker-free printing for cruise speed
    FlickerFreePrint<TFT_eSPI> tripPrint;           // Flicker-free printing for trip distance
    FlickerFreePrint<TFT_eSPI> menuBrightnessPrint; // Flicker-free printing for menu brightness value
    FlickerFreePrint<TFT_eSPI> menuTimePrint;       // Flicker-free printing for menu time value
    int centerDataMode;                             // Which data to show in center
    const int NUM_CENTER_MODES = 5;

    // Menu system
    bool menuActive;
    int menuSelection; // 0=Brightness, 1=Set Time
    const int NUM_MENU_ITEMS = 2;
    bool adjustingValue;    // True when adjusting brightness or time
    int adjustingTimeField; // 0=hours, 1=minutes
    int tempHours;          // Temporary storage when setting time
    int tempMinutes;
    unsigned long timeSetMillis; // Offset for time calculation

    // Menu state tracking (to prevent flickering)
    int lastMenuSelection;
    bool lastAdjustingValue;
    int lastAdjustingTimeField;
    int lastTempHours;
    int lastTempMinutes;
    int lastBrightnessMenu;
    bool menuNeedsRedraw;

    // Backlight control
    int brightness; // 0-255
    const int PWM_CHANNEL = 0;
    const int PWM_FREQ = 5000;
    const int PWM_RESOLUTION = 8; // 8-bit (0-255)

    // Last displayed values (to avoid unnecessary redraws)
    float last_center_value;
    int last_center_mode; // Track mode changes separately
    float last_trip_distance;
    float last_cruise_speed;
    float last_outside_temp;
    float last_fuel_level;
    int last_hours;
    int last_minutes;
    bool last_door_open;           // Track door status
    unsigned long last_dte_update; // Track DTE update timing

    // Warning state tracking
    bool last_warning_low_fuel;
    bool last_warning_oil_pressure;
    bool last_warning_coolant;
    uint8_t last_warning_brake;

    // Golf 7 MFD layout functions
    void drawStaticElements();
    void drawTime();
    void drawDoorWarning(VehicleData &data);
    void drawWarnings(VehicleData &data);
    void drawCenterData(VehicleData &data);
    void drawOutsideTemp(VehicleData &data);
    void drawCruiseControl(VehicleData &data);
    void drawTripOdometer(VehicleData &data);

    // Menu functions
    void drawMenu();
    void clearScreen();

public:
    DisplayManager();
    void begin();
    void update(VehicleData &data);
    void cycleCenterDataUp();   // MENU UP button
    void cycleCenterDataDown(); // MENU DOWN button
    int getCenterDataMode() { return centerDataMode; }

    // Backlight control
    void setBrightness(int level); // 0-100 (percentage)
    int getBrightness() { return (brightness * 100) / 255; }
    void backlightOn();
    void backlightOff();

    // Menu control
    void toggleMenu();  // Enter/exit menu
    void menuUp();      // Navigate up or increase value
    void menuDown();    // Navigate down or decrease value
    void menuConfirm(); // Select item or confirm value
    bool isMenuActive() { return menuActive; }

    // Time control
    void setTime(int hours, int minutes);
};

#endif