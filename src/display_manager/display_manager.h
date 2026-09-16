#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <TFT_eSPI.h>
#include <FlickerFreePrint.h>
#include "can_parser.h"

// Backlight pin
#define TFT_LED_PIN 27

class DisplayManager
{
public:
    // Center pages
    enum class CenterPage : uint8_t
    {
        Speed,
        Consumption,
        DistanceToEmpty,
        Sensors,
        AvgSpeedAndTime
    };

    // Display modes based on ignition and CAN bus state
    enum class DisplayMode : uint8_t
    {
        OFF,     // CAN asleep and ignition off - screen off
        LIMITED, // CAN awake but ignition off - show only time, door status, odometer
        FULL     // Ignition on - full functionality
    };

private:
    // ===== Theme =====
    // Color values in RGB565
    static constexpr uint16_t COLOR_BG = 0x1927; // #1b2536
    static constexpr uint16_t COLOR_TEXT_PRIMARY = TFT_WHITE;
    static constexpr uint16_t COLOR_TEXT_MUTED = TFT_DARKGREY;
    static constexpr uint16_t COLOR_DIVIDER = TFT_LIGHTGREY;
    static constexpr uint16_t COLOR_WARNING = TFT_RED;
    static constexpr uint16_t COLOR_CAUTION = TFT_YELLOW;
    static constexpr uint16_t COLOR_INFO = TFT_GREEN;
    static constexpr uint16_t COLOR_HIGHLIGHT_BG = TFT_DARKGREY;
    static constexpr uint16_t COLOR_DISABLED = TFT_DARKGREY;

    TFT_eSPI tft;
    FlickerFreePrint<TFT_eSPI> centerValuePrint;        // Flicker-free printing for center value
    FlickerFreePrint<TFT_eSPI> timePrint;               // Flicker-free printing for clock
    FlickerFreePrint<TFT_eSPI> cruisePrint;             // Flicker-free printing for cruise speed
    FlickerFreePrint<TFT_eSPI> odometerPrint;           // Flicker-free printing for odometer
    FlickerFreePrint<TFT_eSPI> tripPrint;               // Flicker-free printing for trip distance
    FlickerFreePrint<TFT_eSPI> menuBrightnessPrint;     // Flicker-free printing for menu brightness value
    FlickerFreePrint<TFT_eSPI> menuTimePrint;           // Flicker-free printing for menu time value
    FlickerFreePrint<TFT_eSPI> avgSpeedPrint;           // Flicker-free printing for average speed
    FlickerFreePrint<TFT_eSPI> timeDrivenPrint;         // Flicker-free printing for time driven
    FlickerFreePrint<TFT_eSPI> batteryVoltagePrint;     // Flicker-free printing for battery voltage
    FlickerFreePrint<TFT_eSPI> instantConsumptionPrint; // Flicker-free printing for instant consumption
    FlickerFreePrint<TFT_eSPI> avgConsumptionPrint;     // Flicker-free printing for average consumption

    static constexpr uint8_t NUM_CENTER_PAGES = 5;
    uint8_t centerPageIndex; // Index into CenterPage order table

    CenterPage getCenterPage() const;

    // Menu system
    bool menuActive;
    int menuSelection; // 0=Day Brightness, 1=Night Brightness, 2=Set Time, 3=Return to data
    const int NUM_MENU_ITEMS = 4;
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

    // Trip selection
    uint8_t selectedTripForDisplay; // 1 or 2 (which trip to show in center display)
    uint8_t last_selected_trip;     // Track trip selection changes

    // Backlight control
    int brightness;        // Current brightness 0-255
    int dayBrightness;     // Day brightness 0-255 (when headlights off)
    int nightBrightness;   // Night brightness 0-255 (when headlights on)
    bool lastLowBeamState; // Track headlight state for brightness switching
    const int PWM_CHANNEL = 0;
    const int PWM_FREQ = 5000;
    const int PWM_RESOLUTION = 8; // 8-bit (0-255)

    // Last displayed values (to avoid unnecessary redraws)
    float last_center_value;
    int last_center_mode; // Track mode changes separately
    float last_trip_distance;
    int last_trip_cursor_x; // Track cursor position for trip odometer
    float last_cruise_speed;
    int last_cruise_status;
    bool last_cruise_main_switch_on;
    uint32_t last_odometer;
    float last_outside_temp;
    float last_fuel_level;
    bool last_dte_valid;
    int last_hours;
    int last_minutes;
    bool last_door_open;                 // Track door status
    unsigned long last_dte_update;       // Track DTE update timing
    unsigned long last_avg_speed_update; // Track average speed update timing
    float last_average_speed;            // Track average speed
    uint32_t last_time_driven;           // Track time driven
    float last_coolant_temp;             // Track coolant temperature
    float last_oil_temp;                 // Track oil temperature
    float last_battery_voltage;          // Track battery voltage
    float last_instant_consumption;      // Track instant consumption
    float last_average_consumption;      // Track average consumption

    // Door visualization state tracking
    bool last_door_driver;
    bool last_door_passenger;
    bool last_door_rear_left;
    bool last_door_rear_right;
    bool last_door_hood;
    bool last_door_trunk;
    bool last_car_visualization_shown;
    bool doorVisualizationDismissed; // user pressed OK to hide door graphic
    uint8_t doorsOpenAtDismiss;      // bitmask of doors that were open when dismissed

    // Warning state tracking
    uint8_t lastWarningMask; // Bitmask of last-drawn warning states (5 bits used)
    bool warningsHideClock;  // True when active warnings overflow into the clock area
    bool last_low_beam_on;
    uint8_t last_warning_brake;
    bool last_data_valid; // Track CAN data validity transitions for loading screen

    // Text warning overlay system (Motor_5 display-text messages)
    static constexpr uint8_t TEXT_WARNING_QUEUE_SIZE = 8;
    static constexpr unsigned long TEXT_WARNING_DISPLAY_MS = 5000; // ms per message
    char textWarningQueue[TEXT_WARNING_QUEUE_SIZE][48];            // circular message queue
    uint8_t twqHead;                                               // index of current (front) message
    uint8_t twqTail;                                               // index of next write slot
    uint8_t twqCount;                                              // messages in queue
    unsigned long twqShowTime;                                     // millis() when current message started
    bool last_text_warning_shown;                                  // was overlay drawn last frame
    int lastDrawnTwqHead;                                          // twqHead value when overlay was last drawn

    // Active notifications shown on the notifications screen
    static constexpr uint8_t NOTIF_LOG_SIZE = 16;
    char notifLog[NOTIF_LOG_SIZE][48]; // active notifications, oldest to newest
    uint8_t notifLogCount;             // number of active entries (max NOTIF_LOG_SIZE)

    // Notifications screen state
    bool notificationsActive;
    uint8_t notifViewIndex; // 0 = newest message, notifLogCount-1 = oldest
    int lastNotifViewIndex; // change-detection: avoid full redraw every frame

    // Edge-detection state for text warnings
    bool prev_tde_text;
    bool prev_motortext_combined; // warning_motortext1 || warning_motortext2
    bool prev_motortext3;
    // Icon warning edge-detection (top-bar icons)
    bool prev_warning_oil_pressure;
    bool prev_warning_oil_temp_sensor_fault;
    bool prev_warning_coolant;
    bool prev_warning_low_fuel;
    bool prev_warning_washer_fluid;
    bool prev_warning_brake_fluid_high;
    bool prev_warning_brake_pad_wear_high;
    bool prev_coolant_overheat;
    bool prev_airbag_deactivated;
    bool prev_airbag_fault;
    bool prev_driver_seatbelt_warning;
    bool prev_passenger_seatbelt_warning;
    bool prev_brake_fault_warning;
    bool prev_handbrake_moving_warning;
    // Trailer light fault edge-detection
    bool prev_trailer_bl;
    bool prev_trailer_nsl;
    bool prev_trailer_rfl;
    bool prev_trailer_blinker_r;
    bool prev_trailer_licht_r;
    bool prev_trailer_blinker_l;
    bool prev_trailer_licht_l;
    // Vehicle light fault edge-detection (0x631)
    bool prev_light_fl_high_beam;
    bool prev_light_fl_low_beam;
    bool prev_light_fl_indicator;
    bool prev_light_fr_high_beam;
    bool prev_light_fr_low_beam;
    bool prev_light_fr_indicator;
    bool prev_light_rl_fog;
    bool prev_light_rl_brake;
    bool prev_light_rl_tail;
    bool prev_light_rl_indicator;
    bool prev_light_rr_reverse;
    bool prev_light_rr_brake;
    bool prev_light_rr_tail;
    bool prev_light_rr_indicator;

    void checkTextWarnings(VehicleData &data);
    void drawTextWarningOverlay(const char *message);
    void drawNotificationsScreen();

    // Display mode state
    DisplayMode currentDisplayMode;
    bool debugMode;                                       // When true, prevents display from entering OFF or LIMITED mode
    static constexpr unsigned long CAN_TIMEOUT_MS = 7000; // 7 seconds without CAN = asleep

    // MFD layout functions
    void drawStaticElements();
    void drawTime();
    void drawWarnings(VehicleData &data);
    void drawCenterData(VehicleData &data);
    void drawOutsideTemp(VehicleData &data);
    void drawCruiseControl(VehicleData &data);
    void drawOdometer(VehicleData &data);
    void drawTripOdometer(VehicleData &data);
    void drawLimitedDisplay(VehicleData &data);   // Limited mode: time, door status, odometer
    void drawCarVisualization(VehicleData &data); // Car with door overlays

    // Menu functions
    void drawMenu();
    void clearScreen();
    void clearCenterContentArea();
    void resetDisplayRedrawState();
    void resetWarningRedrawState();
    void resetCenterContentRedrawState();
    void resetDoorVisualizationTracking();
    void forceDoorVisualizationRedraw(const VehicleData &data);

    // Display mode management
    DisplayMode determineDisplayMode(VehicleData &data);
    void updateDisplayMode(VehicleData &data);

public:
    DisplayManager();
    void begin();
    void update(VehicleData &data);
    void fillDemoData(VehicleData &data); // Fill data with demo values for testing without CAN bus
    void cycleCenterDataUp();             // MENU UP button
    void cycleCenterDataDown();           // MENU DOWN button
    CenterPage getCenterDataMode() { return getCenterPage(); }

    // Trip selection
    void cycleTripDisplay(); // Toggle between Trip 1 and Trip 2
    uint8_t getSelectedTrip() const { return selectedTripForDisplay; }

    // Backlight control
    void setDayBrightness(int level);   // 0-100 (percentage)
    void setNightBrightness(int level); // 0-100 (percentage)
    int getDayBrightness() { return (dayBrightness * 100) / 255; }
    int getNightBrightness() { return (nightBrightness * 100) / 255; }
    int getBrightness() { return (brightness * 100) / 255; }
    void backlightOn();
    void backlightOff();

    // Menu control
    void toggleMenu();  // Enter/exit menu
    void openMenu();    // Open the settings menu, bypassing notifications
    void menuUp();      // Navigate up or increase value
    void menuDown();    // Navigate down or decrease value
    void menuConfirm(); // Select item or confirm value
    bool isMenuActive() { return menuActive; }

    // Time control
    void setTime(int hours, int minutes);

    // Debug control
    void setDebugMode(bool enabled); // When true, keeps display in FULL mode regardless of ignition/CAN state
    bool isDebugMode() { return debugMode; }

    // Text warning overlay
    void dismissTextWarning(); // Skip current text warning (OK button)
    bool isTextWarningActive() const { return twqCount > 0; }

    // Notifications screen
    bool openNotifications();
    void closeNotifications();
    bool isNotificationsActive() const { return notificationsActive; }

    // Door visualization dismiss
    void dismissDoorVisualization(); // Hide door graphic until a new door opens
    bool isDoorVisualizationActive() const { return last_car_visualization_shown; }

    // Display mode query (for power management)
    DisplayMode getDisplayMode() const { return currentDisplayMode; }
};

#endif