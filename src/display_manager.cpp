#include "display_manager.h"
#include "fonts/Icons24.h"
#include "fonts/Icons18.h"
#include "fonts/Icons32.h"
#include "fonts/Roboto14.h"
#include "fonts/Roboto16.h"
#include "fonts/FreeSans24.h"
#include <Preferences.h>
#include <PNGdec.h>

// Car door images
#include "images/base.h"
#include "images/door_fl.h"
#include "images/door_fr.h"
#include "images/door_rl.h"
#include "images/door_rr.h"
#include "images/hood.h"
#include "images/trunk.h"

// PNG decoder instance and static variables for callback
TFT_eSPI *tft_ptr = nullptr; // Pointer to TFT instance for PNG callback
PNG png;                     // PNG decoder instance
int16_t png_xpos = 0;
int16_t png_ypos = 0;

#define ICONS18FONT &Icons18pt7b
#define ICONS24FONT &Icons24pt7b
#define ICONS32FONT &Icons32pt7b
#define ROBOTO14FONT &__Roboto_Regular14pt8b
#define ROBOTO16FONT &Roboto_Regular16pt8b
#define FREESANS24FONT &NewFreeSans24pt7b
#define MAX_IMAGE_WIDTH 120

// PNG draw callback with transparency support
int pngDraw(PNGDRAW *pDraw)
{
    uint16_t lineBuffer[MAX_IMAGE_WIDTH];
    uint8_t maskBuffer[1 + MAX_IMAGE_WIDTH / 8];

    png.getLineAsRGB565(pDraw, lineBuffer, PNG_RGB565_BIG_ENDIAN, 0xffffffff);

    if (png.getAlphaMask(pDraw, maskBuffer, 255))
    {
        // pushMaskedImage handles transparency
        tft_ptr->pushMaskedImage(png_xpos, png_ypos + pDraw->y, pDraw->iWidth, 1, lineBuffer, maskBuffer);
    }
    return 1;
}

DisplayManager::DisplayManager() : tft(TFT_eSPI()),
                                   centerValuePrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   timePrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   cruisePrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   odometerPrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   tripPrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   menuBrightnessPrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   menuTimePrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   avgSpeedPrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   timeDrivenPrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   instantConsumptionPrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG),
                                   avgConsumptionPrint(&tft, COLOR_TEXT_PRIMARY, COLOR_BG)
{
    centerPageIndex = 0; // Start with first page in order

    // Load saved brightness from NVS (default to 100% day, 50% night if not saved)
    Preferences prefs;
    prefs.begin("display", true); // Read-only
    dayBrightness = prefs.getUInt("dayBright", 255);
    nightBrightness = prefs.getUInt("nightBright", 128); // ~50%
    prefs.end();

    brightness = dayBrightness; // Start with day brightness
    lastLowBeamState = false;
    debugMode = false;

    Serial.printf("Loaded brightness from NVS: Day=%d/255 (%d%%), Night=%d/255 (%d%%)\n",
                  dayBrightness, (dayBrightness * 100) / 255,
                  nightBrightness, (nightBrightness * 100) / 255);
    last_center_value = -999;
    last_center_mode = -1; // Force initial draw
    last_trip_distance = -999;
    last_trip_cursor_x = -1; // Force initial draw
    last_cruise_speed = -999;
    last_cruise_status = -1;
    last_cruise_main_switch_on = false;
    last_odometer = 0xFFFFFFFFUL;
    last_outside_temp = -999;
    last_fuel_level = -999;
    last_dte_valid = false;
    last_hours = -1;
    last_minutes = -1;
    last_door_open = false;
    last_dte_update = 0;
    last_avg_speed_update = 0;
    last_average_speed = -999;
    last_time_driven = 0;
    last_coolant_temp = -999;
    last_oil_temp = -999;
    last_instant_consumption = -999;
    last_average_consumption = -999;

    // Warning state tracking
    lastWarningMask = 0xFF; // Force initial draw on first update
    warningsHideClock = false;
    last_low_beam_on = false;
    last_warning_brake = 0;
    last_data_valid = false;

    // Text warning overlay system
    twqHead = 0;
    twqTail = 0;
    twqCount = 0;
    twqShowTime = 0;
    last_text_warning_shown = false;
    lastDrawnTwqHead = -1;

    // Notification log
    notifLogCount = 0;

    // Notifications screen
    notificationsActive = false;
    notifViewIndex = 0;
    lastNotifViewIndex = -1;
    prev_tde_text = false;
    prev_motortext_combined = false;
    prev_motortext3 = false;
    prev_warning_oil_pressure = false;
    prev_warning_coolant = false;
    prev_warning_low_fuel = false;
    prev_warning_washer_fluid = false;
    prev_coolant_overheat = false;
    prev_airbag_deactivated = false;
    prev_airbag_fault = false;
    prev_driver_seatbelt_warning = false;
    prev_passenger_seatbelt_warning = false;
    prev_brake_fault_warning = false;
    prev_handbrake_moving_warning = false;
    prev_trailer_bl = false;
    prev_trailer_nsl = false;
    prev_trailer_rfl = false;
    prev_trailer_blinker_r = false;
    prev_trailer_licht_r = false;
    prev_trailer_blinker_l = false;
    prev_trailer_licht_l = false;
    prev_light_fl_high_beam = false;
    prev_light_fl_low_beam = false;
    prev_light_fl_indicator = false;
    prev_light_fr_high_beam = false;
    prev_light_fr_low_beam = false;
    prev_light_fr_indicator = false;
    prev_light_rl_fog = false;
    prev_light_rl_brake = false;
    prev_light_rl_tail = false;
    prev_light_rl_indicator = false;
    prev_light_rr_reverse = false;
    prev_light_rr_brake = false;
    prev_light_rr_tail = false;
    prev_light_rr_indicator = false;

    // Door visualization state tracking
    last_door_driver = false;
    last_door_passenger = false;
    last_door_rear_left = false;
    last_door_rear_right = false;
    last_door_hood = false;
    last_door_trunk = false;
    last_car_visualization_shown = false;
    doorVisualizationDismissed = false;
    doorsOpenAtDismiss = 0;

    // Display mode
    currentDisplayMode = DisplayMode::FULL;

    // Set TFT pointer for PNG callback
    tft_ptr = &tft;

    // Menu system
    menuActive = false;
    menuSelection = 0;
    adjustingValue = false;
    adjustingTimeField = 0;
    tempHours = 0;
    tempMinutes = 0;
    timeSetMillis = 0;

    // Menu state tracking
    lastMenuSelection = -1;
    lastAdjustingValue = false;
    lastAdjustingTimeField = -1;
    lastTempHours = -1;
    lastTempMinutes = -1;
    lastBrightnessMenu = -1;
    menuNeedsRedraw = true;

    // Trip selection - default to Trip 1
    selectedTripForDisplay = 1;
    last_selected_trip = 1;
}

void DisplayManager::begin()
{
    // Initialize backlight PWM
    ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(TFT_LED_PIN, PWM_CHANNEL);
    ledcWrite(PWM_CHANNEL, brightness);

    Serial.println("✓ Backlight initialized");

    // Initialize display
    tft.init();
    tft.setRotation(0); // Portrait mode
    tft.fillScreen(COLOR_BG);

    drawStaticElements();

    Serial.println("✓ Display initialized");
}

void DisplayManager::fillDemoData(VehicleData &data)
{
    float t = millis() / 1000.0f; // seconds since boot

    data.ignition_on = true;
    data.data_valid = true;
    data.last_can_message_time = millis();
    data.last_can_activity_time = millis();
    data.low_beam_on = false;
    data.raw_dimming_level = 0;
    data.dimming_level = 100;
    data.cruise_main_switch_on = true;

    // Doors: staggered 2-second open windows within an 8 s cycle
    if (millis() < 5000UL)
    {
        data.door_driver = (fmodf(t, 8.0f) < 2.0f);
        data.door_passenger = (fmodf(t + 2.0f, 8.0f) < 2.0f);
        data.door_rear_left = (fmodf(t + 4.0f, 8.0f) < 2.0f);
        data.door_rear_right = (fmodf(t + 6.0f, 8.0f) < 2.0f);
        data.door_hood = (fmodf(t + 1.0f, 16.0f) < 2.0f);
        data.door_trunk = (fmodf(t + 9.0f, 16.0f) < 2.0f);
    }
    else
    {
        data.door_driver = false;
        data.door_passenger = false;
        data.door_rear_left = false;
        data.door_rear_right = false;
        data.door_hood = false;
        data.door_trunk = false;
    }

    // Speed: 0..200 km/h, 20 s period
    data.speed = 100.0f + 100.0f * sinf(t * (2.0f * (float)M_PI / 20.0f));
    data.displayed_speed = roundf(data.speed);

    // Outside temp: -10..40 °C, 30 s period (crosses 4 ° to show/hide snowflake)
    data.outside_temp = 15.0f + 25.0f * sinf(t * (2.0f * (float)M_PI / 30.0f));

    // Coolant / oil temps
    data.coolant_temp = 70.0f + 50.0f * sinf(t * (2.0f * (float)M_PI / 40.0f));
    data.oil_temp = 90.0f + 70.0f * sinf(t * (2.0f * (float)M_PI / 50.0f));

    // Fuel & range
    data.fuel_level = 35.0f + 25.0f * sinf(t * (2.0f * (float)M_PI / 60.0f));
    data.distance_to_empty = 425.0f + 375.0f * sinf(t * (2.0f * (float)M_PI / 60.0f));
    data.distance_to_empty_valid = true;

    // Instant consumption: -5..25 l/100km  (negative = l/h at idle)
    data.instant_consumption = 10.0f + 15.0f * sinf(t * (2.0f * (float)M_PI / 15.0f));

    // Trip 1
    data.trip1.average_consumption = 8.0f + 4.0f * sinf(t * (2.0f * (float)M_PI / 25.0f));
    data.trip1.average_speed = 75.0f + 45.0f * sinf(t * (2.0f * (float)M_PI / 20.0f));
    data.trip1.time_driven = (uint32_t)fmodf(t * 10.0f, 86400.0f);
    data.trip1.distance = fmodf(t * 2.0f, 999.9f);
    data.trip1.fuel_used = data.trip1.distance * data.trip1.average_consumption / 100.0f;

    // Trip 2
    data.trip2.average_consumption = 7.0f + 3.0f * sinf(t * (2.0f * (float)M_PI / 35.0f));
    data.trip2.average_speed = 65.0f + 35.0f * sinf(t * (2.0f * (float)M_PI / 25.0f));
    data.trip2.time_driven = (uint32_t)fmodf(t * 6.0f, 86400.0f);
    data.trip2.distance = fmodf(t * 1.3f, 999.9f);
    data.trip2.fuel_used = data.trip2.distance * data.trip2.average_consumption / 100.0f;

    // Odometer
    data.odometer = 150000UL + (uint32_t)(t / 3.6f);

    // Cruise control: active 5 s on, 5 s off, with a new random set speed each second
    bool cruiseActive = (((uint32_t)(t / 5.0f)) % 2 == 0);
    static uint32_t lastCruiseSpeedSecond = UINT32_MAX;
    static float demoCruiseSpeed = 110.0f;
    uint32_t currentSecond = (uint32_t)t;
    if (cruiseActive && currentSecond != lastCruiseSpeedSecond)
    {
        demoCruiseSpeed = 30.0f + (float)(rand() % 111); // 30..140 km/h
        lastCruiseSpeedSecond = currentSecond;
    }
    else if (!cruiseActive)
    {
        lastCruiseSpeedSecond = UINT32_MAX;
    }
    data.cruise_set_speed = cruiseActive ? demoCruiseSpeed : 0.0f;
    data.cruise_control_status = cruiseActive ? 1 : 0;

    // Warnings: a random combination of active warnings is chosen every 4 seconds.
    // Each icon warning has a 50% chance of being active in a given slot, so anywhere
    // from 0 to 5 warnings can be active simultaneously.
    static uint8_t demoWarningMask = 0;
    static unsigned long nextWarningChange = 0;
    unsigned long nowMs = millis();
    if (nowMs >= nextWarningChange)
    {
        // Pick a new random bitmask; retry until it differs from the current one
        // to guarantee a visible change every cycle.
        uint8_t newMask;
        do
        {
            newMask = (uint8_t)(rand() & 0x1F); // 5 bits, one per warning
        } while (newMask == demoWarningMask);
        demoWarningMask = newMask;
        nextWarningChange = nowMs + 4000;
    }
    // data.warning_oil_pressure = (demoWarningMask >> 0) & 1;
    // data.warning_coolant = (demoWarningMask >> 1) & 1;
    // data.warning_washer_fluid = (demoWarningMask >> 2) & 1;
    // data.warning_low_fuel = (demoWarningMask >> 3) & 1;
    // data.warning_brake = 0;
    data.rpm = 800.0f + 5200.0f * (0.5f + 0.5f * sinf(t * (2.0f * (float)M_PI / 12.0f)));

    // Text warnings: fire one random warning every 30 seconds
    static unsigned long nextWarningTime = 30000;
    static int activeWarning = 0;
    static unsigned long warningEndTime = 0;

    data.warning_tde_text = false;
    data.warning_motortext1 = false;
    data.warning_motortext2 = false;
    data.warning_motortext3 = false;
    data.warning_airbag_deactivated = false;
    data.warning_airbag_fault = false;
    data.seatbelt_driver_fastened = true;
    data.seatbelt_passenger_fastened = true;
    data.passenger_seat_occupied = false;
    data.warning_handbrake = false;
    data.warning_trailer_bl = false;
    data.warning_trailer_nsl = false;
    data.warning_trailer_rfl = false;
    data.warning_trailer_blinker_r = false;
    data.warning_trailer_licht_r = false;
    data.warning_trailer_blinker_l = false;
    data.warning_trailer_licht_l = false;

    unsigned long now = millis();
    if (now >= nextWarningTime && activeWarning == 0)
    {
        // activeWarning = (rand() % 12) + 1; // pick 1–12
        warningEndTime = now + 500; // hold flag true for 500 ms to guarantee rising edge
        nextWarningTime = now + 30000;
    }
    if (activeWarning != 0 && now < warningEndTime)
    {
        switch (activeWarning)
        {
        case 1:
            data.warning_tde_text = true;
            break;
        case 2:
            data.warning_motortext1 = true;
            break;
        case 3:
            data.warning_motortext2 = true;
            break;
        case 4:
            data.warning_motortext3 = true;
            break;
        case 5:
            data.warning_trailer_bl = true;
            break;
        case 6:
            data.warning_trailer_nsl = true;
            break;
        case 7:
            data.warning_trailer_rfl = true;
            break;
        case 8:
            data.warning_trailer_blinker_r = true;
            break;
        case 9:
            data.warning_trailer_licht_r = true;
            break;
        case 10:
            data.warning_trailer_blinker_l = true;
            break;
        case 11:
            data.warning_trailer_licht_l = true;
            break;
        case 12:
            data.coolant_temp = 120.0f;
            break;
        }
    }
    else if (activeWarning != 0 && now >= warningEndTime)
    {
        activeWarning = 0;
    }
}

void DisplayManager::setDayBrightness(int level)
{
    // level is 5-100 (percentage), minimum 5% to keep display visible
    if (level < 5)
        level = 5;
    if (level > 100)
        level = 100;

    dayBrightness = (level * 255) / 100;

    // Save to NVS
    Preferences prefs;
    prefs.begin("display", false); // Read-write
    prefs.putUInt("dayBright", dayBrightness);
    prefs.end();

    Serial.printf("Day brightness set to %d%% (%d/255) and saved to NVS\n", level, dayBrightness);
}

void DisplayManager::setNightBrightness(int level)
{
    // level is 5-100 (percentage), minimum 5% to keep display visible
    if (level < 5)
        level = 5;
    if (level > 100)
        level = 100;

    nightBrightness = (level * 255) / 100;

    // Save to NVS
    Preferences prefs;
    prefs.begin("display", false); // Read-write
    prefs.putUInt("nightBright", nightBrightness);
    prefs.end();

    Serial.printf("Night brightness set to %d%% (%d/255) and saved to NVS\n", level, nightBrightness);
}

void DisplayManager::backlightOn()
{
    // Restore appropriate brightness based on headlight state
    brightness = lastLowBeamState ? nightBrightness : dayBrightness;
    ledcWrite(PWM_CHANNEL, brightness);
}

void DisplayManager::backlightOff()
{
    // Turn off backlight
    brightness = 0;
    ledcWrite(PWM_CHANNEL, 0);
}

void DisplayManager::update(VehicleData &data)
{
    // In debug mode, override vehicle data with animated demo values
    if (debugMode)
    {
        fillDemoData(data);
    }

    // Update display mode based on ignition and CAN bus state
    updateDisplayMode(data);

    // Calculate brightness with instrument cluster dimming factor
    // Night mode is active if low beam is on OR raw dimming value is not 0
    bool isNightMode = data.low_beam_on || (data.raw_dimming_level != 0);
    int baseBrightness = isNightMode ? nightBrightness : dayBrightness;
    float dimmingFactor = data.dimming_level / 100.0f;
    int calculatedBrightness = (int)(baseBrightness * dimmingFactor);

    // Apply brightness change (either from mode toggle or dimming change)
    if ((isNightMode != lastLowBeamState || calculatedBrightness != brightness) &&
        brightness != 0) // Don't change if screen is off
    {
        bool modeChanged = (isNightMode != lastLowBeamState);
        lastLowBeamState = isNightMode;
        brightness = calculatedBrightness;
        ledcWrite(PWM_CHANNEL, brightness);

        if (modeChanged)
        {
            Serial.printf("Brightness switched to %s mode: %d%% base, %d%% dimming = %d%% final (%d/255)\n",
                          isNightMode ? "night" : "day",
                          (baseBrightness * 100) / 255,
                          data.dimming_level,
                          (brightness * 100) / 255, brightness);
        }
    }

    if (menuActive)
    {
        drawMenu();
    }
    else if (notificationsActive)
    {
        // Notifications screen: run edge detection so rising edges are still logged,
        // but skip the auto-dismiss overlay and normal center drawing entirely.
        if (currentDisplayMode == DisplayMode::FULL)
            checkTextWarnings(data);
        drawNotificationsScreen();
    }
    else
    {
        // Handle different display modes
        switch (currentDisplayMode)
        {
        case DisplayMode::OFF:
            // Screen off: turn off backlight
            if (brightness != 0)
            {
                backlightOff();
            }
            break;

        case DisplayMode::LIMITED:
            // Limited mode: show time, door status, and odometer only
            if (brightness == 0)
            {
                backlightOn();
            }
            drawLimitedDisplay(data);
            break;

        case DisplayMode::FULL:
            // Full functionality when ignition is on
            if (brightness == 0)
            {
                backlightOn();
            }

            drawWarnings(data);
            drawTime();

            // Check for text warning overlay (highest priority in center area)
            checkTextWarnings(data);
            if (twqCount > 0)
            {
                // Overlay is active: only draw when the message changes
                if (!last_text_warning_shown || lastDrawnTwqHead != (int)twqHead)
                {
                    tft.fillRect(0, 71, 320, 313, COLOR_BG);
                    lastDrawnTwqHead = (int)twqHead;
                    last_text_warning_shown = true;
                    last_cruise_speed = -999;
                    last_cruise_status = -1;
                    drawTextWarningOverlay(textWarningQueue[twqHead]);
                }
            }
            else
            {
                // Text warning just ended — clear and force redraw of what was behind it
                if (last_text_warning_shown)
                {
                    tft.fillRect(0, 71, 320, 313, COLOR_BG);
                    last_text_warning_shown = false;
                    lastDrawnTwqHead = -1;
                    last_cruise_speed = -999;
                    last_cruise_status = -1;
                    last_car_visualization_shown = false;
                    last_center_mode = -1;
                    last_door_driver = false;
                    last_door_passenger = false;
                    last_door_rear_left = false;
                    last_door_rear_right = false;
                    last_door_hood = false;
                    last_door_trunk = false;
                }

                // Normal center display: door visualization or center data
                bool anyDoorOpen = data.door_driver || data.door_passenger || data.door_rear_left ||
                                   data.door_rear_right || data.door_hood || data.door_trunk;

                // Build current doors bitmask and clear dismiss if a new door has opened
                uint8_t currentDoorsMask = (data.door_driver ? 0x01 : 0) |
                                           (data.door_passenger ? 0x02 : 0) |
                                           (data.door_rear_left ? 0x04 : 0) |
                                           (data.door_rear_right ? 0x08 : 0) |
                                           (data.door_hood ? 0x10 : 0) |
                                           (data.door_trunk ? 0x20 : 0);
                if (doorVisualizationDismissed && (currentDoorsMask & ~doorsOpenAtDismiss))
                {
                    // A door that was closed at dismiss time has since opened
                    doorVisualizationDismissed = false;
                }

                if (anyDoorOpen && !doorVisualizationDismissed)
                {
                    // Only clear center area when transitioning from center data to car visualization
                    if (!last_car_visualization_shown)
                    {
                        tft.fillRect(0, 71, 320, 313, COLOR_BG);
                        last_cruise_speed = -999;
                        last_cruise_status = -1;
                        last_car_visualization_shown = true;
                    }
                    drawCarVisualization(data);
                }
                else
                {
                    // Clear car visualization area if it was shown last frame
                    if (last_car_visualization_shown)
                    {
                        tft.fillRect(0, 71, 320, 313, COLOR_BG);
                        last_car_visualization_shown = false;
                        // Force redraw of center data
                        last_center_mode = -1;
                        last_cruise_speed = -999;
                        last_cruise_status = -1;
                        // Reset door tracking so next door open is detected as a change
                        last_door_driver = false;
                        last_door_passenger = false;
                        last_door_rear_left = false;
                        last_door_rear_right = false;
                        last_door_hood = false;
                        last_door_trunk = false;
                    }
                    drawCenterData(data);
                    drawCruiseControl(data);
                }
            }
            drawOutsideTemp(data);
            drawOdometer(data);
            drawTripOdometer(data);
            break;
        }
    }
}

void DisplayManager::drawStaticElements()
{
    // Display is 320x480 in portrait mode

    // Draw horizontal divider lines with padding
    tft.drawFastHLine(10, 70, 300, COLOR_DIVIDER);  // Below time
    tft.drawFastHLine(10, 385, 300, COLOR_DIVIDER); // Above bottom info
    tft.drawFastHLine(10, 435, 300, COLOR_DIVIDER); // Between outside temp and bottom row
}

void DisplayManager::drawWarnings(VehicleData &data)
{
    // Warning definitions ordered by priority: index 0 = lowest (leftmost), index 4 = highest (rightmost)
    struct WarningDef
    {
        bool active;
        uint8_t icon; // Character code for the Icons24 font
        uint16_t color;
    };
    WarningDef warnings[] = {
        {data.warning_washer_fluid, 0x2E, COLOR_CAUTION},  // Washer fluid
        {data.warning_low_fuel, 0x21, COLOR_CAUTION},      // Low fuel
        {data.warning_coolant, 0x22, COLOR_WARNING},       // Coolant
        {data.coolant_temp > 110.0f, 0x2B, COLOR_WARNING}, // Coolant overheat
        {data.warning_oil_pressure, 0x26, COLOR_WARNING},  // Oil pressure (most critical)
    };
    const int NUM_WARNINGS = sizeof(warnings) / sizeof(warnings[0]);

    // Build bitmask and count active warnings
    uint8_t newMask = 0;
    int activeCount = 0;
    for (int i = 0; i < NUM_WARNINGS; i++)
    {
        if (warnings[i].active)
        {
            newMask |= (1 << i);
            activeCount++;
        }
    }

    if (newMask == lastWarningMask)
        return; // Nothing changed

    // Layout constants (icons drawn cursor-left-to-right, rightmost = most critical)
    const int WARN_Y = 25;
    const int WARN_BASELINE = WARN_Y + 30;
    const int ICON_SPACING = 50;
    const int RIGHT_ANCHOR = 260;   // cursor x for the rightmost (most critical) icon
    const int CLOCK_BOUNDARY = 110; // icons left of this x require hiding the clock

    // Determine if the clock must be hidden to make room
    int leftmostX = (activeCount > 0) ? (RIGHT_ANCHOR - (activeCount - 1) * ICON_SPACING) : RIGHT_ANCHOR;
    bool newHideClock = (activeCount > 0) && (leftmostX < CLOCK_BOUNDARY);
    bool clockVisibilityChanged = (newHideClock != warningsHideClock);
    warningsHideClock = newHideClock;
    lastWarningMask = newMask;

    // Clear the relevant portion of the top bar
    if (warningsHideClock || (clockVisibilityChanged && !warningsHideClock))
    {
        // Clock was or is becoming hidden: clear the entire top strip
        tft.fillRect(0, 0, 320, 70, COLOR_BG);
        if (!warningsHideClock)
        {
            // Clock is becoming visible again – force a redraw next frame
            last_hours = -1;
            last_minutes = -1;
        }
    }
    else
    {
        // Clock stays visible: clear only the icon zone to the right of it
        tft.fillRect(CLOCK_BOUNDARY, 0, 320 - CLOCK_BOUNDARY, 70, COLOR_BG);
    }

    // Draw active icons right-to-left (most critical icon placed at RIGHT_ANCHOR)
    int x = RIGHT_ANCHOR;
    for (int i = NUM_WARNINGS - 1; i >= 0; i--)
    {
        if (!warnings[i].active)
            continue;
        tft.setTextColor(warnings[i].color, COLOR_BG);
        tft.setFreeFont(ICONS24FONT);
        tft.setCursor(x, WARN_BASELINE);
        tft.print((char)warnings[i].icon);
        x -= ICON_SPACING;
    }

    tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
}

void DisplayManager::drawTime()
{
    if (warningsHideClock)
        return; // Clock hidden to make room for overflow warnings

    // Top left: Current time (HH:MM)
    // Using millis() / 1000 for now - could get from CAN or RTC later
    unsigned long seconds = (millis() + timeSetMillis) / 1000;
    int hours = (seconds / 3600) % 24;
    int minutes = (seconds / 60) % 60;

    if (hours != last_hours || minutes != last_minutes)
    {
        tft.setFreeFont(&FreeSans18pt7b);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        tft.setCursor(20, 45);

        timePrint.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        char timeStr[6];
        sprintf(timeStr, "%02d:%02d", hours, minutes);
        timePrint.print(timeStr);

        last_hours = hours;
        last_minutes = minutes;
    }
}

DisplayManager::CenterPage DisplayManager::getCenterPage() const
{
    // Reorder center pages here (the enum values stay stable)
    static constexpr CenterPage kOrder[NUM_CENTER_PAGES] = {
        CenterPage::Speed,
        CenterPage::Consumption,
        CenterPage::DistanceToEmpty,
        CenterPage::Temperatures,
        CenterPage::AvgSpeedAndTime,
    };
    return kOrder[centerPageIndex % NUM_CENTER_PAGES];
}

void DisplayManager::drawCenterData(VehicleData &data)
{
    // Center: Large data readout (cycles with MENU UP/DOWN)
    float value = 0;
    const char *label = "";
    const char *unit = "";
    CenterPage mode = getCenterPage();

    switch (mode)
    {
    case CenterPage::Speed:
        value = data.displayed_speed;
        // Hysteresis: hold the currently shown integer unless new speed moves >=1 km/h away
        if (last_center_mode == (int)CenterPage::Speed && last_center_value >= 0)
        {
            float shown = roundf(last_center_value);
            if (fabsf(value - shown) < 1.0f)
                value = shown;
        }
        label = "Geschwindigkeit";
        unit = "km/h";
        break;
    case CenterPage::Consumption:
        break;
    case CenterPage::DistanceToEmpty:
        value = data.distance_to_empty;
        label = "Reichweite";
        unit = "km";
        break;
    case CenterPage::Temperatures:
        break;
    case CenterPage::AvgSpeedAndTime:
        break;
    }

    // Special handling for Consumption
    if (mode == CenterPage::Consumption)
    {
        // Get current trip data based on selection
        const TripData &currentTrip = (selectedTripForDisplay == 1) ? data.trip1 : data.trip2;

        bool modeChanged = ((int)mode != last_center_mode);
        bool tripChanged = (selectedTripForDisplay != last_selected_trip);
        bool instantChanged = abs(data.instant_consumption - last_instant_consumption) > 0.1;
        bool avgChanged = abs(currentTrip.average_consumption - last_average_consumption) > 0.1;

        // Determine which unit to display
        bool isIdleMode = (data.instant_consumption < 0);
        bool lastIsIdleMode = (last_instant_consumption < 0);
        bool idleModeChanged = (isIdleMode != lastIsIdleMode);
        const char *unitText = isIdleMode ? "l/h" : "l/100km";

        if (modeChanged || tripChanged || instantChanged || avgChanged || idleModeChanged)
        {
            if (modeChanged || tripChanged)
            {
                tft.fillRect(0, 75, 320, 310, COLOR_BG); // Clear entire center area

                // Draw title with trip indicator
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(TC_DATUM);            // Top-center alignment
                tft.drawString("Verbrauch", 160, 110); // Centered at x=160 (half of 320)

                // Draw small trip number indicator (top-left)
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
                tft.setTextDatum(TL_DATUM);
                char tripIndicator[2];
                sprintf(tripIndicator, "%d", selectedTripForDisplay);
                tft.drawString(tripIndicator, 40, 110);

                tft.setTextDatum(TL_DATUM); // Reset to top-left
            }

            // Draw average consumption section (top half)
            int avgY = 200;

            // Always draw icon when mode changed
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, avgY + 2);
                tft.printf("\u0029"); // Average icon
            }

            // Draw average consumption value
            if (modeChanged || tripChanged || avgChanged)
            {
                char avgStr[20];
                tft.setFreeFont(FREESANS24FONT);

                if (currentTrip.average_consumption < 0.1)
                {
                    sprintf(avgStr, "--");
                }
                else
                {
                    sprintf(avgStr, "%.1f", currentTrip.average_consumption);
                }

                tft.setCursor(130, avgY);
                avgConsumptionPrint.print(avgStr);
            }

            // Draw instant consumption section (bottom half)
            int instantY = 320;

            // Always draw icon when mode changed
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, instantY + 4);
                tft.printf("\u0024"); // Clock icon
            }

            // Draw instant consumption value
            if (modeChanged || tripChanged || instantChanged)
            {
                char instantStr[20];
                tft.setFreeFont(FREESANS24FONT);

                float displayValue = data.instant_consumption;
                if (displayValue < 0)
                    displayValue = -displayValue; // Show positive value

                if (displayValue < 0.1)
                {
                    sprintf(instantStr, "--");
                }
                else
                {
                    sprintf(instantStr, "%.1f", displayValue);
                }

                tft.setCursor(130, instantY);
                instantConsumptionPrint.print(instantStr);
            }

            // Draw unit label at the bottom in small font
            if (modeChanged || tripChanged || idleModeChanged)
            {
                tft.fillRect(60, 338, 200, 28, COLOR_BG);
                tft.setFreeFont(ROBOTO14FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(MC_DATUM); // Middle center alignment
                tft.drawString(unitText, 160, 350);
                tft.setTextDatum(TL_DATUM); // Reset to top left
            }

            // Update last values after drawing
            last_instant_consumption = data.instant_consumption;
            last_average_consumption = currentTrip.average_consumption;
            last_selected_trip = selectedTripForDisplay;
            last_center_mode = (int)mode;

            // Reset text datum to default
            tft.setTextDatum(TL_DATUM);
        }

        return; // Skip the standard drawing logic below
    }

    // Special handling for Temperatures
    if (mode == CenterPage::Temperatures)
    {
        bool modeChanged = ((int)mode != last_center_mode);
        bool coolantChanged = abs(data.coolant_temp - last_coolant_temp) > 0.5;
        bool oilChanged = abs(data.oil_temp - last_oil_temp) > 0.5;

        if (modeChanged || coolantChanged || oilChanged)
        {
            if (modeChanged)
            {
                tft.fillRect(10, 75, 300, 310, COLOR_BG); // Clear entire center area

                // Draw title
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(TC_DATUM);               // Top-center alignment
                tft.drawString("Temperaturen", 160, 110); // Centered at x=160 (half of 320)
                tft.setTextDatum(TL_DATUM);               // Reset to top-left
            }

            // Draw coolant temperature section (top half)
            int coolantY = 200;

            // Always draw icon when mode changed
            if (modeChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, coolantY + 4);
                tft.printf("\u002B"); // Coolant icon
            }

            // Draw coolant temperature value
            if (modeChanged || coolantChanged)
            {
                char coolantStr[20];
                tft.setFreeFont(FREESANS24FONT);

                if (data.coolant_temp < -20.0)
                {
                    sprintf(coolantStr, "-- °C");
                }
                else
                {
                    sprintf(coolantStr, "%.0f °C", data.coolant_temp);
                }

                tft.setCursor(130, coolantY);
                avgSpeedPrint.print(coolantStr);
            }

            // Draw oil temperature section (bottom half)
            int oilY = 320;

            // Always draw icon when mode changed
            if (modeChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, oilY + 2);
                tft.printf("\u0026"); // Oil pressure/oil icon
            }

            // Draw oil temperature value
            if (modeChanged || oilChanged)
            {
                char oilStr[20];
                tft.setFreeFont(FREESANS24FONT);

                if (data.oil_temp < -20.0)
                {
                    sprintf(oilStr, "-- °C");
                }
                else
                {
                    sprintf(oilStr, "%.0f °C", data.oil_temp);
                }

                tft.setCursor(130, oilY);
                timeDrivenPrint.print(oilStr);
            }

            // Update last values after drawing
            last_coolant_temp = data.coolant_temp;
            last_oil_temp = data.oil_temp;
            last_center_mode = (int)mode;

            // Reset text datum to default
            tft.setTextDatum(TL_DATUM);
        }

        return; // Skip the standard drawing logic below
    }

    // Special handling for AvgSpeedAndTime
    if (mode == CenterPage::AvgSpeedAndTime)
    {
        // Get current trip data based on selection
        const TripData &currentTrip = (selectedTripForDisplay == 1) ? data.trip1 : data.trip2;

        bool modeChanged = ((int)mode != last_center_mode);
        bool tripChanged = (selectedTripForDisplay != last_selected_trip);
        bool timeChanged = (currentTrip.time_driven != last_time_driven);

        // For average speed, only update every 10 seconds
        bool avgSpeedChanged = abs(currentTrip.average_speed - last_average_speed) > 0.5;
        unsigned long currentTime = millis();
        if (!modeChanged && !tripChanged && (currentTime - last_avg_speed_update < 10000))
        {
            avgSpeedChanged = false; // Suppress updates unless 10 seconds have passed
        }
        else if (avgSpeedChanged || modeChanged || tripChanged)
        {
            last_avg_speed_update = currentTime; // Reset timer when updating
        }

        if (modeChanged || tripChanged || avgSpeedChanged || timeChanged)
        {
            if (modeChanged || tripChanged)
            {
                tft.fillRect(10, 75, 300, 310, COLOR_BG); // Clear entire center area

                // Draw title with trip indicator
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(TC_DATUM);            // Top-center alignment
                tft.drawString("Übersicht", 160, 110); // Centered at x=160 (half of 320)

                // Draw small trip number indicator (top-left)
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
                tft.setTextDatum(TL_DATUM);
                char tripIndicator[2];
                sprintf(tripIndicator, "%d", selectedTripForDisplay);
                tft.drawString(tripIndicator, 40, 110);

                tft.setTextDatum(TL_DATUM); // Reset to top-left

                // Setup FlickerFreePrint for average speed
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setFreeFont(&FreeSans18pt7b);

                // Setup FlickerFreePrint for time driven
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setFreeFont(&FreeSans18pt7b);
            }

            // Draw average speed section (top half)
            int avgSpeedY = 200;

            // Always draw icon when mode changed
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(60, avgSpeedY + 4);
                tft.printf("\u0029"); // Average icon
            }

            // Draw average speed value (always update if mode changed or value changed)
            if (modeChanged || tripChanged || avgSpeedChanged)
            {
                char avgSpeedStr[20];
                tft.setFreeFont(FREESANS24FONT);
                sprintf(avgSpeedStr, "%.0f km/h", currentTrip.average_speed);
                tft.setCursor(120, avgSpeedY);
                avgSpeedPrint.print(avgSpeedStr);
            }

            // Draw time driven section (bottom half)
            int timeY = 320;

            // Always draw icon when mode changed
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(60, timeY + 2);
                tft.printf("\u0024"); // Time icon
            }

            // Draw time value (always update if mode changed or value changed)
            if (modeChanged || tripChanged || timeChanged)
            {
                // Convert seconds to hours and minutes
                uint32_t hours = currentTrip.time_driven / 3600;
                uint32_t minutes = (currentTrip.time_driven % 3600) / 60;

                char timeStr[20];
                tft.setFreeFont(FREESANS24FONT);
                sprintf(timeStr, "%u:%02u h", hours, minutes);
                tft.setCursor(120, timeY);
                timeDrivenPrint.print(timeStr);
            }

            // Update last values after drawing
            last_average_speed = currentTrip.average_speed;
            last_time_driven = currentTrip.time_driven;
            last_selected_trip = selectedTripForDisplay;
            last_center_mode = (int)mode;

            // Reset text datum to default
            tft.setTextDatum(TL_DATUM);
        }

        return; // Skip the standard drawing logic below
    }

    // Check if value changed significantly or mode changed
    bool modeChanged = ((int)mode != last_center_mode);
    bool valueChanged = abs(value - last_center_value) > 0.5; // Higher threshold to reduce flickering
    bool fuelChanged = (mode == CenterPage::DistanceToEmpty) && (abs(data.fuel_level - last_fuel_level) > 0.5);
    bool dteValidChanged = (mode == CenterPage::DistanceToEmpty) && (data.distance_to_empty_valid != last_dte_valid);

    // For DTE (mode 3), allow a refresh every 10 seconds and always when switching to the page.
    if (mode == CenterPage::DistanceToEmpty)
    {
        unsigned long currentTime = millis();
        bool refreshDue = modeChanged || last_dte_update == 0 || (currentTime - last_dte_update >= 10000);
        if (!refreshDue)
        {
            valueChanged = false;
        }
        else if (valueChanged || modeChanged || dteValidChanged)
        {
            last_dte_update = currentTime;
        }
    }

    if (modeChanged || valueChanged || fuelChanged || dteValidChanged)
    {
        // Only clear if mode changed (different label/unit)
        if (modeChanged)
        {
            tft.fillRect(10, 75, 300, 310, COLOR_BG); // Clear entire center area with padding
        }

        // Draw label (small, top) - only if mode changed
        if (modeChanged)
        {
            tft.setFreeFont(&__Roboto_Regular14pt8b);
            tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
            tft.setTextDatum(TC_DATUM);      // Top-center alignment
            tft.drawString(label, 160, 110); // Centered at x=160 (half of 320)
        }

        // Draw value (large, center) - using monospace font to avoid artifacts
        // Switch to built-in font 8 (monospace) with large text size
        tft.setFreeFont(NULL); // Use built-in font
        tft.setTextFont(8);    // Font 8 - large and monospace
        tft.setTextSize(1);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        tft.setTextDatum(MC_DATUM); // Middle-center alignment

        // Prepare value string with center padding to keep text centered and avoid artifacts
        char tempStr[10];
        char valueStr[10];
        int leftPad = 0, rightPad = 0;
        if (mode == CenterPage::DistanceToEmpty && !data.distance_to_empty_valid)
        {
            strcpy(tempStr, "-");
            int len = strlen(tempStr);
            int totalPad = 5 - len;
            leftPad = totalPad / 2;
            rightPad = totalPad - leftPad;
            sprintf(valueStr, "%*s%s%*s", leftPad, "", tempStr, rightPad, "");
        }
        else if (mode == CenterPage::Speed || mode == CenterPage::DistanceToEmpty)
        {
            // Speed, DTE - no decimals
            sprintf(tempStr, "%.0f", value);
            // Center in 5-character field
            int len = strlen(tempStr);
            int totalPad = 5 - len;
            leftPad = totalPad / 2;
            rightPad = totalPad - leftPad; // Give extra char to right when odd
            sprintf(valueStr, "%*s%s%*s", leftPad, "", tempStr, rightPad, "");
        }
        else
        {
            // Consumption/temp - 1 decimal
            sprintf(tempStr, "%.1f", value);
            // Center in 6-character field
            int len = strlen(tempStr);
            int totalPad = 6 - len;
            leftPad = totalPad / 2;
            rightPad = totalPad - leftPad; // Give extra char to right when odd
            sprintf(valueStr, "%*s%s%*s", leftPad, "", tempStr, rightPad, "");
        }

        // When padding is uneven (odd totalPad), shift draw position so the digit content
        // remains pixel-centered. Compute using actual measured widths so space vs digit
        // width differences are handled correctly.
        // With MC_DATUM at drawX: digit center = drawX - totalW/2 + leftPadW + digitW/2 = 160
        // => drawX = 160 + (totalW - 2*leftPadW - digitW) / 2
        int totalW = tft.textWidth(valueStr);
        int digitW = tft.textWidth(tempStr);
        char leftPadStr[10] = {};
        if (leftPad > 0)
        {
            memset(leftPadStr, ' ', leftPad);
        }
        int leftPadW = tft.textWidth(leftPadStr);
        int drawX = 160 + (totalW - 2 * leftPadW - digitW) / 2;

        // Draw centered value - monospace font with fixed width ensures clean overwriting
        tft.drawString(valueStr, drawX, 215); // Centered at x=160, y=215

        tft.setTextSize(1);         // Reset to normal size
        tft.setTextDatum(TL_DATUM); // Reset datum

        // Draw unit (small, below value) - only if mode changed
        if (modeChanged)
        {
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
            tft.setTextDatum(TC_DATUM);     // Top-center alignment
            tft.drawString(unit, 160, 300); // Centered
        }

        // For distance to empty, also show fuel level with icon
        if (mode == CenterPage::DistanceToEmpty && (modeChanged || fuelChanged))
        {
            tft.fillRect(70, 345, 180, 40, COLOR_BG); // Clear fuel level area with more space

            // Draw gas pump icon
            int iconX = 100;
            int iconY = 365;
            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(iconX, iconY + 9); // Adjust Y for baseline
            tft.printf("\u0021");            // Gas pump icon

            // Draw fuel level text next to icon
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextDatum(TL_DATUM);
            char fuelStr[20];
            sprintf(fuelStr, "%.1f l", data.fuel_level);
            tft.drawString(fuelStr, iconX + 41, 350);

            last_fuel_level = data.fuel_level;
        }

        // Reset text datum to default (top-left)
        tft.setTextDatum(TL_DATUM);

        last_center_value = value;
        last_center_mode = (int)mode;
        if (mode == CenterPage::DistanceToEmpty)
        {
            last_dte_valid = data.distance_to_empty_valid;
        }
    }
}

void DisplayManager::checkTextWarnings(VehicleData &data)
{
    auto buildNotification = [&](char *buf, char icon, bool warnColor, const char *msg)
    {
        buf[0] = '\x01';
        buf[1] = icon;
        buf[2] = warnColor ? '\x01' : '\x00';
        strncpy(buf + 3, msg, 44);
        buf[47] = '\0';
    };

    auto syncActiveNotification = [&](char icon, bool warnColor, const char *msg, bool active)
    {
        char buf[48];
        buildNotification(buf, icon, warnColor, msg);

        int foundIndex = -1;
        for (uint8_t i = 0; i < notifLogCount; i++)
        {
            if (memcmp(notifLog[i], buf, sizeof(buf)) == 0)
            {
                foundIndex = i;
                break;
            }
        }

        if (active)
        {
            if (foundIndex >= 0)
                return;

            if (notifLogCount == NOTIF_LOG_SIZE)
            {
                memmove(notifLog, notifLog + 1, (NOTIF_LOG_SIZE - 1) * sizeof(notifLog[0]));
                notifLogCount--;
            }

            memcpy(notifLog[notifLogCount], buf, sizeof(buf));
            notifLogCount++;
            lastNotifViewIndex = -1;
            return;
        }

        if (foundIndex < 0)
            return;

        if ((uint8_t)foundIndex < notifLogCount - 1)
        {
            memmove(notifLog[foundIndex], notifLog[foundIndex + 1],
                    (notifLogCount - foundIndex - 1) * sizeof(notifLog[0]));
        }
        notifLogCount--;

        if (notifLogCount == 0)
        {
            notifViewIndex = 0;
        }
        else if (notifViewIndex >= notifLogCount)
        {
            notifViewIndex = notifLogCount - 1;
        }

        lastNotifViewIndex = -1;
    };

    auto syncLowFuelNotification = [&](float distanceToEmpty, bool active)
    {
        const char *lowFuelPrefix = "Bitte tanken.\nReichweite:";
        int foundIndex = -1;
        for (uint8_t i = 0; i < notifLogCount; i++)
        {
            if (notifLog[i][0] == '\x01' && notifLog[i][1] == 0x21 && notifLog[i][2] == '\x00' &&
                strncmp(notifLog[i] + 3, lowFuelPrefix, strlen(lowFuelPrefix)) == 0)
            {
                foundIndex = i;
                break;
            }
        }

        if (!active)
        {
            if (foundIndex < 0)
                return;

            if ((uint8_t)foundIndex < notifLogCount - 1)
            {
                memmove(notifLog[foundIndex], notifLog[foundIndex + 1],
                        (notifLogCount - foundIndex - 1) * sizeof(notifLog[0]));
            }
            notifLogCount--;
            if (notifLogCount == 0)
            {
                notifViewIndex = 0;
            }
            else if (notifViewIndex >= notifLogCount)
            {
                notifViewIndex = notifLogCount - 1;
            }
            lastNotifViewIndex = -1;
            return;
        }

        char fuelMsg[48];
        snprintf(fuelMsg, sizeof(fuelMsg), "Bitte tanken.\nReichweite: %.0f km.", distanceToEmpty);

        char buf[48];
        buildNotification(buf, 0x21, false, fuelMsg);

        if (foundIndex >= 0)
        {
            if (memcmp(notifLog[foundIndex], buf, sizeof(buf)) != 0)
            {
                memcpy(notifLog[foundIndex], buf, sizeof(buf));
                lastNotifViewIndex = -1;
            }
            return;
        }

        if (notifLogCount == NOTIF_LOG_SIZE)
        {
            memmove(notifLog, notifLog + 1, (NOTIF_LOG_SIZE - 1) * sizeof(notifLog[0]));
            notifLogCount--;
        }

        memcpy(notifLog[notifLogCount], buf, sizeof(buf));
        notifLogCount++;
        lastNotifViewIndex = -1;
    };

    // Enqueue a message for the auto-dismiss overlay if there is room.
    auto enqueue = [&](char icon, bool warnColor, const char *msg)
    {
        char buf[48];
        buildNotification(buf, icon, warnColor, msg);

        // Auto-dismiss overlay queue
        if (twqCount < TEXT_WARNING_QUEUE_SIZE)
        {
            memcpy(textWarningQueue[twqTail], buf, 48);
            twqTail = (twqTail + 1) % TEXT_WARNING_QUEUE_SIZE;
            twqCount++;
            if (twqCount == 1)
            {
                twqShowTime = millis(); // start timer for the first entry
            }
        }
    };

    // Detect rising edges and enqueue the matching message
    bool motortext_combined = data.warning_motortext1 || data.warning_motortext2;
    bool driver_seatbelt_warning = !data.seatbelt_driver_fastened && data.speed > 20.0f;
    bool passenger_seatbelt_warning = data.passenger_seat_occupied &&
                                      !data.seatbelt_passenger_fastened &&
                                      data.speed > 20.0f;
    bool brake_fault_warning = (data.warning_brake == 1 || data.warning_brake == 3);
    bool handbrake_moving_warning = data.warning_handbrake && data.speed > 5.0f;

    // Icon warnings (top bar)
    bool coolant_overheat = (data.coolant_temp > 110.0f);
    if (data.warning_oil_pressure && !prev_warning_oil_pressure)
        enqueue(0x26, true, "STOP!\nÖldruck zu niedrig!");
    if (data.warning_coolant && !prev_warning_coolant)
        enqueue(0x22, true, "STOP!\nKühlmittelstand prüfen!");
    if (coolant_overheat && !prev_coolant_overheat)
        enqueue(0x2B, true, "STOP!\nMotor überhitzt!");
    if (data.warning_low_fuel && !prev_warning_low_fuel)
    {
        char fuelMsg[48];
        snprintf(fuelMsg, sizeof(fuelMsg), "Bitte tanken.\nReichweite: %.0f km.", data.distance_to_empty);
        enqueue(0x21, false, fuelMsg);
    }
    if (data.warning_washer_fluid && !prev_warning_washer_fluid)
        enqueue(0x2E, false, "Waschwasser\nnachfüllen.");
    if (data.warning_airbag_deactivated && !prev_airbag_deactivated)
        enqueue(0x32, false, "Airbag deaktiviert!");
    if (data.warning_airbag_fault && !prev_airbag_fault)
        enqueue(0x32, false, "Airbag Fehler!");
    if (driver_seatbelt_warning && !prev_driver_seatbelt_warning)
        enqueue(0x33, false, "Bitte Gurt anlegen!");
    if (passenger_seatbelt_warning && !prev_passenger_seatbelt_warning)
        enqueue(0x33, false, "Beifahrer\nbitte Gurt anlegen!");
    if (brake_fault_warning && !prev_brake_fault_warning)
        enqueue(0x28, true, "STOP!\nBremsstörung");
    if (handbrake_moving_warning && !prev_handbrake_moving_warning)
        enqueue(0x28, false, "Handbremse\nangezogen!");
    if (data.warning_tde_text && !prev_tde_text)
        enqueue(0x21, false, "Tankdeckel prüfen.");
    if (motortext_combined && !prev_motortext_combined)
        enqueue(0x2C, false, "Motorstörung.");
    if (data.warning_motortext3 && !prev_motortext3)
        enqueue(0x2C, false, "Störung im\nKraftstoffsystem.");

    // Trailer light fault warnings (mAnhaenger_1, 0x595)
    if (data.warning_trailer_bl && !prev_trailer_bl)
        enqueue(0x31, false, "Anhänger: Bremslicht\ndefekt.");
    if (data.warning_trailer_nsl && !prev_trailer_nsl)
        enqueue(0x31, false, "Anhänger: Nebelschluss-\nleuchte defekt.");
    if (data.warning_trailer_rfl && !prev_trailer_rfl)
        enqueue(0x31, false, "Anhänger: Rückfahrlicht\ndefekt.");
    if (data.warning_trailer_blinker_r && !prev_trailer_blinker_r)
        enqueue(0x31, false, "Anhänger: Blinker\nrechts defekt.");
    if (data.warning_trailer_licht_r && !prev_trailer_licht_r)
        enqueue(0x31, false, "Anhänger: Licht\nrechts defekt.");
    if (data.warning_trailer_blinker_l && !prev_trailer_blinker_l)
        enqueue(0x31, false, "Anhänger: Blinker\nlinks defekt.");
    if (data.warning_trailer_licht_l && !prev_trailer_licht_l)
        enqueue(0x31, false, "Anhänger: Licht\nlinks defekt.");

    // Vehicle light fault warnings (Licht_Fehler, 0x631)
    if (data.warning_light_fl_high_beam && !prev_light_fl_high_beam)
        enqueue(0x31, false, "Fernlicht links\ndefekt.");
    if (data.warning_light_fl_low_beam && !prev_light_fl_low_beam)
        enqueue(0x31, false, "Abblendlicht\nlinks defekt.");
    if (data.warning_light_fl_indicator && !prev_light_fl_indicator)
        enqueue(0x31, false, "Blinker vorne links\ndefekt.");
    if (data.warning_light_fr_high_beam && !prev_light_fr_high_beam)
        enqueue(0x31, false, "Fernlicht rechts\ndefekt.");
    if (data.warning_light_fr_low_beam && !prev_light_fr_low_beam)
        enqueue(0x31, false, "Abblendlicht \nrechts defekt.");
    if (data.warning_light_fr_indicator && !prev_light_fr_indicator)
        enqueue(0x31, false, "Blinker vorne rechts\ndefekt.");
    if (data.warning_light_rl_fog && !prev_light_rl_fog)
        enqueue(0x31, false, "Nebelschlusslicht\nlinks defekt.");
    if (data.warning_light_rl_brake && !prev_light_rl_brake)
        enqueue(0x31, false, "Bremslicht\nlinks defekt.");
    if (data.warning_light_rl_tail && !prev_light_rl_tail)
        enqueue(0x31, false, "Rücklicht\nlinks defekt.");
    if (data.warning_light_rl_indicator && !prev_light_rl_indicator)
        enqueue(0x31, false, "Blinker hinten links\ndefekt.");
    if (data.warning_light_rr_reverse && !prev_light_rr_reverse)
        enqueue(0x31, false, "Rückfahrlicht\nrechts defekt.");
    if (data.warning_light_rr_brake && !prev_light_rr_brake)
        enqueue(0x31, false, "Bremslicht\nrechts defekt.");
    if (data.warning_light_rr_tail && !prev_light_rr_tail)
        enqueue(0x31, false, "Rücklicht\nrechts defekt.");
    if (data.warning_light_rr_indicator && !prev_light_rr_indicator)
        enqueue(0x31, false, "Blinker hinten rechts\ndefekt.");

    syncActiveNotification(0x26, true, "STOP!\nÖldruck zu niedrig!", data.warning_oil_pressure);
    syncActiveNotification(0x22, true, "STOP!\nKühlmittelstand prüfen!", data.warning_coolant);
    syncActiveNotification(0x2B, true, "STOP!\nMotor überhitzt!", coolant_overheat);
    syncLowFuelNotification(data.distance_to_empty, data.warning_low_fuel);
    syncActiveNotification(0x2E, false, "Waschwasser\nnachfüllen.", data.warning_washer_fluid);
    syncActiveNotification(0x21, false, "Tankdeckel prüfen.", data.warning_tde_text);
    syncActiveNotification(0x2C, false, "Motorstörung.", motortext_combined);
    syncActiveNotification(0x2C, false, "Störung im\nKraftstoffsystem.", data.warning_motortext3);
    syncActiveNotification(0x32, false, "Airbag deaktiviert!", data.warning_airbag_deactivated);
    syncActiveNotification(0x32, false, "Airbag Fehler!", data.warning_airbag_fault);
    syncActiveNotification(0x33, false, "Bitte Gurt anlegen!", driver_seatbelt_warning);
    syncActiveNotification(0x33, false, "Beifahrer bitte\nGurt anlegen!", passenger_seatbelt_warning);
    syncActiveNotification(0x28, true, "STOP!\nBremsstörung", brake_fault_warning);
    syncActiveNotification(0x28, false, "Handbremse\nangezogen!", handbrake_moving_warning);
    syncActiveNotification(0x31, false, "Anhänger: Bremslicht\ndefekt.", data.warning_trailer_bl);
    syncActiveNotification(0x31, false, "Anhänger: Nebelschluss-\nleuchte defekt.", data.warning_trailer_nsl);
    syncActiveNotification(0x31, false, "Anhänger: Rückfahrlicht\ndefekt.", data.warning_trailer_rfl);
    syncActiveNotification(0x31, false, "Anhänger: Blinker\nrechts defekt.", data.warning_trailer_blinker_r);
    syncActiveNotification(0x31, false, "Anhänger: Licht\nrechts defekt.", data.warning_trailer_licht_r);
    syncActiveNotification(0x31, false, "Anhänger: Blinker\nlinks defekt.", data.warning_trailer_blinker_l);
    syncActiveNotification(0x31, false, "Anhänger: Licht\nlinks defekt.", data.warning_trailer_licht_l);
    syncActiveNotification(0x31, false, "Fernlicht links\ndefekt.", data.warning_light_fl_high_beam);
    syncActiveNotification(0x31, false, "Abblendlicht\nlinks defekt.", data.warning_light_fl_low_beam);
    syncActiveNotification(0x31, false, "Blinker vorne links\ndefekt.", data.warning_light_fl_indicator);
    syncActiveNotification(0x31, false, "Fernlicht rechts\ndefekt.", data.warning_light_fr_high_beam);
    syncActiveNotification(0x31, false, "Abblendlicht \nrechts defekt.", data.warning_light_fr_low_beam);
    syncActiveNotification(0x31, false, "Blinker vorne rechts\ndefekt.", data.warning_light_fr_indicator);
    syncActiveNotification(0x31, false, "Nebelschlusslicht\nlinks defekt.", data.warning_light_rl_fog);
    syncActiveNotification(0x31, false, "Bremslicht\nlinks defekt.", data.warning_light_rl_brake);
    syncActiveNotification(0x31, false, "Rücklicht\nlinks defekt.", data.warning_light_rl_tail);
    syncActiveNotification(0x31, false, "Blinker hinten links\ndefekt.", data.warning_light_rl_indicator);
    syncActiveNotification(0x31, false, "Rückfahrlicht\nrechts defekt.", data.warning_light_rr_reverse);
    syncActiveNotification(0x31, false, "Bremslicht\nrechts defekt.", data.warning_light_rr_brake);
    syncActiveNotification(0x31, false, "Rücklicht\nrechts defekt.", data.warning_light_rr_tail);
    syncActiveNotification(0x31, false, "Blinker hinten rechts\ndefekt.", data.warning_light_rr_indicator);

    prev_tde_text = data.warning_tde_text;
    prev_motortext_combined = motortext_combined;
    prev_motortext3 = data.warning_motortext3;
    prev_warning_oil_pressure = data.warning_oil_pressure;
    prev_warning_coolant = data.warning_coolant;
    prev_warning_low_fuel = data.warning_low_fuel;
    prev_warning_washer_fluid = data.warning_washer_fluid;
    prev_coolant_overheat = coolant_overheat;
    prev_airbag_deactivated = data.warning_airbag_deactivated;
    prev_airbag_fault = data.warning_airbag_fault;
    prev_driver_seatbelt_warning = driver_seatbelt_warning;
    prev_passenger_seatbelt_warning = passenger_seatbelt_warning;
    prev_brake_fault_warning = brake_fault_warning;
    prev_handbrake_moving_warning = handbrake_moving_warning;
    prev_trailer_bl = data.warning_trailer_bl;
    prev_trailer_nsl = data.warning_trailer_nsl;
    prev_trailer_rfl = data.warning_trailer_rfl;
    prev_trailer_blinker_r = data.warning_trailer_blinker_r;
    prev_trailer_licht_r = data.warning_trailer_licht_r;
    prev_trailer_blinker_l = data.warning_trailer_blinker_l;
    prev_trailer_licht_l = data.warning_trailer_licht_l;
    prev_light_fl_high_beam = data.warning_light_fl_high_beam;
    prev_light_fl_low_beam = data.warning_light_fl_low_beam;
    prev_light_fl_indicator = data.warning_light_fl_indicator;
    prev_light_fr_high_beam = data.warning_light_fr_high_beam;
    prev_light_fr_low_beam = data.warning_light_fr_low_beam;
    prev_light_fr_indicator = data.warning_light_fr_indicator;
    prev_light_rl_fog = data.warning_light_rl_fog;
    prev_light_rl_brake = data.warning_light_rl_brake;
    prev_light_rl_tail = data.warning_light_rl_tail;
    prev_light_rl_indicator = data.warning_light_rl_indicator;
    prev_light_rr_reverse = data.warning_light_rr_reverse;
    prev_light_rr_brake = data.warning_light_rr_brake;
    prev_light_rr_tail = data.warning_light_rr_tail;
    prev_light_rr_indicator = data.warning_light_rr_indicator;

    // Auto-advance after TEXT_WARNING_DISPLAY_MS
    if (twqCount > 0 && (millis() - twqShowTime) >= TEXT_WARNING_DISPLAY_MS)
    {
        twqHead = (twqHead + 1) % TEXT_WARNING_QUEUE_SIZE;
        twqCount--;
        if (twqCount > 0)
        {
            twqShowTime = millis();
        }
    }
}

void DisplayManager::drawTextWarningOverlay(const char *message)
{

    // Parse icon prefix: \x01 + icon_char + color_flag + text
    char iconChar = 0;
    bool warnColor = false;
    const char *displayMsg = message;
    if (message[0] == '\x01' && message[1] != '\0')
    {
        iconChar = message[1];
        warnColor = (message[2] == '\x01');
        displayMsg = message + 3;
    }

    const uint16_t msgColor = warnColor ? COLOR_WARNING : COLOR_TEXT_PRIMARY;

    // Draw icon centered above message text
    if (iconChar != 0)
    {
        tft.setFreeFont(ICONS32FONT);
        tft.setTextColor(msgColor, COLOR_BG);
        tft.setTextDatum(MC_DATUM);
        char iconStr[2] = {iconChar, '\0'};
        tft.drawString(iconStr, 160, 168);
    }

    // Message text — split on '\n' if present
    tft.setFreeFont(&__Roboto_Regular14pt8b);
    tft.setTextColor(msgColor, COLOR_BG);
    tft.setTextDatum(MC_DATUM);

    const char *nlPos = strchr(displayMsg, '\n');
    if (nlPos != nullptr)
    {
        char line1[48], line2[48];
        size_t len1 = (size_t)(nlPos - displayMsg);
        strncpy(line1, displayMsg, len1);
        line1[len1] = '\0';
        strncpy(line2, nlPos + 1, 47);
        line2[47] = '\0';
        tft.drawString(line1, 160, 232);
        tft.drawString(line2, 160, 270);
    }
    else
    {
        tft.drawString(displayMsg, 160, 251);
    }

    // Page counter when multiple messages are queued
    if (twqCount > 1)
    {
        tft.setFreeFont(ROBOTO14FONT);
        tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
        tft.setTextDatum(TC_DATUM);
        char counterStr[8];
        snprintf(counterStr, sizeof(counterStr), "1/%u", (unsigned)twqCount);
        tft.drawString(counterStr, 160, 322);
    }

    tft.setTextDatum(TL_DATUM); // reset datum
}

void DisplayManager::drawNotificationsScreen()
{
    if (lastNotifViewIndex == (int)notifViewIndex)
        return; // nothing changed; avoid flicker by skipping the redraw

    lastNotifViewIndex = (int)notifViewIndex;

    // Full-screen clear
    tft.fillScreen(COLOR_BG);

    // Header bar
    const uint16_t HDR_COLOR = tft.color565(30, 60, 120);
    tft.fillRect(0, 0, 320, 52, HDR_COLOR);
    tft.setFreeFont(ROBOTO14FONT);
    tft.setTextColor(TFT_WHITE, HDR_COLOR);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("Hinweise", 160, 26);

    if (notifLogCount == 0)
    {
        tft.setFreeFont(&__Roboto_Regular14pt8b);
        tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("Keine Hinweise.", 160, 240);
        tft.setTextDatum(TL_DATUM);
        return;
    }

    // Resolve linear index: 0 = newest, notifLogCount - 1 = oldest
    uint8_t physIndex = (uint8_t)(notifLogCount - 1 - notifViewIndex);
    const char *message = notifLog[physIndex];

    // Parse icon prefix: \x01 + icon_char + color_flag + text
    char iconChar = 0;
    bool warnColor = false;
    const char *displayMsg = message;
    if (message[0] == '\x01' && message[1] != '\0')
    {
        iconChar = message[1];
        warnColor = (message[2] == '\x01');
        displayMsg = message + 3;
    }

    const uint16_t msgColor = warnColor ? COLOR_WARNING : COLOR_TEXT_PRIMARY;

    // Draw icon centered above message text
    if (iconChar != 0)
    {
        tft.setFreeFont(ICONS32FONT);
        tft.setTextColor(msgColor, COLOR_BG);
        tft.setTextDatum(MC_DATUM);
        char iconStr[2] = {iconChar, '\0'};
        tft.drawString(iconStr, 160, 155);
    }

    // Message text — honour embedded '\n' line break
    tft.setFreeFont(&__Roboto_Regular14pt8b);
    tft.setTextColor(msgColor, COLOR_BG);
    tft.setTextDatum(MC_DATUM);

    const char *nlPos = strchr(displayMsg, '\n');
    if (nlPos != nullptr)
    {
        char line1[48], line2[48];
        size_t len1 = (size_t)(nlPos - displayMsg);
        strncpy(line1, displayMsg, len1);
        line1[len1] = '\0';
        strncpy(line2, nlPos + 1, 47);
        line2[47] = '\0';
        tft.drawString(line1, 160, 230);
        tft.drawString(line2, 160, 268);
    }
    else
    {
        tft.drawString(displayMsg, 160, 249);
    }

    // Page counter  e.g. "2 / 5"
    tft.setFreeFont(ROBOTO14FONT);
    tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
    tft.setTextDatum(MC_DATUM);
    char pageStr[16];
    snprintf(pageStr, sizeof(pageStr), "%u / %u", (unsigned)(notifViewIndex + 1), (unsigned)notifLogCount);
    tft.drawString(pageStr, 160, 390);

    tft.setTextDatum(TL_DATUM);
}

void DisplayManager::dismissDoorVisualization()
{
    if (last_car_visualization_shown)
    {
        // Record which doors are open right now so we can detect NEW door opens later
        doorsOpenAtDismiss = (last_door_driver ? 0x01 : 0) |
                             (last_door_passenger ? 0x02 : 0) |
                             (last_door_rear_left ? 0x04 : 0) |
                             (last_door_rear_right ? 0x08 : 0) |
                             (last_door_hood ? 0x10 : 0) |
                             (last_door_trunk ? 0x20 : 0);
        doorVisualizationDismissed = true;

        // Clear the center area and force normal center data to redraw
        tft.fillRect(0, 71, 320, 313, COLOR_BG);
        last_car_visualization_shown = false;
        last_center_mode = -1;
        last_cruise_speed = -999;
        last_cruise_status = -1;
    }
}

void DisplayManager::dismissTextWarning()
{
    if (twqCount > 0)
    {
        twqHead = (twqHead + 1) % TEXT_WARNING_QUEUE_SIZE;
        twqCount--;
        if (twqCount > 0)
        {
            twqShowTime = millis();
        }
    }
}

void DisplayManager::drawOutsideTemp(VehicleData &data)
{
    // Below center: Outside temperature
    float outside_temp = data.outside_temp;

    if (outside_temp != last_outside_temp)
    {
        // Clear entire area including icon space
        tft.fillRect(90, 390, 170, 35, COLOR_BG);

        // Check if we need to show snowflake icon (temp <= 4°C)
        bool showSnowflake = (outside_temp <= 4.0);

        if (showSnowflake)
        {
            // Render snowflake icon to the left of temperature
            int iconX = 100;
            int iconY = 394;

            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(iconX, iconY + 30); // Adjust Y for baseline
            tft.printf("\u002A");             // Snowflake icon
        }

        // Draw temperature text
        tft.setFreeFont(ROBOTO16FONT);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        tft.setTextDatum(TC_DATUM); // Top-center alignment

        char tempStr[15];
        // Display "--" if temperature is above 50°C (likely invalid reading)
        if (outside_temp > 50.0)
        {
            sprintf(tempStr, "--");
        }
        else
        {
            sprintf(tempStr, "%.1f°C", outside_temp);
        }
        // Adjust position based on whether snowflake is shown
        int textX = showSnowflake ? 175 : 160;
        tft.drawString(tempStr, textX, 397);
        tft.setTextDatum(TL_DATUM); // Reset to top-left

        last_outside_temp = outside_temp;
    }
}

void DisplayManager::drawCruiseControl(VehicleData &data)
{
    // Bottom-left of the center area: cruise control speed
    const int slotX = 12;
    const int slotY = 336;
    const int slotW = 180;
    const int slotH = 42;

    float cruise_speed = data.cruise_set_speed;
    int cruise_status = data.cruise_control_status;
    bool cruiseMainSwitchOn = data.cruise_main_switch_on;
    bool cruiseEnabled = (cruise_status != 0);
    bool needsRedraw = (fabsf(cruise_speed - last_cruise_speed) > 0.1f) ||
                       (cruise_status != last_cruise_status) ||
                       (cruiseMainSwitchOn != last_cruise_main_switch_on);

    if (needsRedraw)
    {
        const int iconX = 18;
        const int iconBaseline = 367;
        const int textX = cruise_speed >= 100 ? 55 : 50;
        const int textBaseline = 366;

        tft.fillRect(slotX, slotY, slotW, slotH, COLOR_BG);

        if (!cruiseMainSwitchOn || cruise_speed <= 0.5f)
        {
            last_cruise_speed = cruise_speed;
            last_cruise_status = cruise_status;
            last_cruise_main_switch_on = cruiseMainSwitchOn;
            return;
        }

        uint16_t fg = cruiseEnabled ? COLOR_TEXT_PRIMARY : COLOR_DISABLED;

        tft.setFreeFont(ICONS18FONT);
        tft.setTextColor(cruiseEnabled ? COLOR_INFO : COLOR_DISABLED, COLOR_BG);
        tft.setCursor(iconX, iconBaseline);
        tft.printf("\u0020");

        tft.setFreeFont(ROBOTO16FONT);
        tft.setCursor(textX, textBaseline);
        cruisePrint.setTextColor(fg, COLOR_BG);

        char cruiseStr[16];
        float multiplier = 1.075f;
        if (data.speed > 5.0f)
        {
            multiplier = data.displayed_speed / data.speed;
        }
        sprintf(cruiseStr, "%3.0f", cruise_speed * multiplier);

        cruisePrint.print(cruiseStr);

        last_cruise_speed = cruise_speed;
        last_cruise_status = cruise_status;
        last_cruise_main_switch_on = cruiseMainSwitchOn;
    }
}

void DisplayManager::drawOdometer(VehicleData &data)
{
    if (data.odometer != last_odometer)
    {
        tft.setFreeFont(ROBOTO16FONT);
        tft.setCursor(10, 467);

        char odoStr[20];
        if (data.odometer == 0)
        {
            odometerPrint.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
            sprintf(odoStr, "     -- km");
        }
        else
        {
            odometerPrint.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
            sprintf(odoStr, "%7lu km", (unsigned long)data.odometer);
        }
        odometerPrint.print(odoStr);

        last_odometer = data.odometer;
    }
}

void DisplayManager::drawTripOdometer(VehicleData &data)
{
    // Bottom right: Trip odometer (always shows Trip 2)
    if (abs(data.trip2.distance - last_trip_distance) > 0.05)
    {
        tft.setFreeFont(ROBOTO16FONT);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);

        char tripStr[20];
        sprintf(tripStr, "%.1f", data.trip2.distance);

        // Calculate cursor position based on trip distance length
        // Base position for 4-digit values (1000.0-9999.9 km)
        int cursorX = 210;

        // Adjust position based on magnitude (shift right for smaller numbers)
        if (data.trip2.distance < 10.0)
        {
            cursorX += 54; // 1 digit: "9.9 km"
        }
        else if (data.trip2.distance < 100.0)
        {
            cursorX += 36; // 2 digits: "99.9 km"
        }
        else if (data.trip2.distance < 1000.0)
        {
            cursorX += 18; // 3 digits: "999.9 km"
        }
        // else: 4+ digits stay at base position 210

        // Only clear when cursor position changes (digit boundary crossed)
        // This allows FlickerFreePrint to work normally within the same digit range
        if (cursorX != last_trip_cursor_x)
        {
            tft.fillRect(215, 442, 95, 40, COLOR_BG);
            last_trip_cursor_x = cursorX;
        }

        tft.setCursor(cursorX, 467);
        tripPrint.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        tripPrint.print(tripStr);

        last_trip_distance = data.trip2.distance;
    }
}

void DisplayManager::drawLimitedDisplay(VehicleData &data)
{
    // Limited display mode: show only time, door status, and odometer
    // This is shown when CAN is awake but ignition is off (e.g., door opened)

    // Draw time at top
    drawTime();

    // Draw car visualization with door overlays
    drawCarVisualization(data);

    drawOdometer(data);
    drawTripOdometer(data);
}

void DisplayManager::drawCarVisualization(VehicleData &data)
{
    // Draw car with door overlays at center of screen
    // Base car is 116x234px, positioned at center
    // Position: (320-116)/2 = 102, (480-234)/2 = 123
    const int carX = 102;
    const int carY = 123;

    // Check if any door state changed
    bool needsRedraw = (data.door_driver != last_door_driver ||
                        data.door_passenger != last_door_passenger ||
                        data.door_rear_left != last_door_rear_left ||
                        data.door_rear_right != last_door_rear_right ||
                        data.door_hood != last_door_hood ||
                        data.door_trunk != last_door_trunk);

    if (needsRedraw)
    {
        // Set PNG position for callback
        png_xpos = carX;
        png_ypos = carY;

        tft.startWrite();

        // Draw base car
        int16_t rc = png.openFLASH((uint8_t *)base, sizeof(base), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }

        // Overlay door images if doors are open
        if (data.door_driver)
        {
            rc = png.openFLASH((uint8_t *)door_fl, sizeof(door_fl), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
        }

        if (data.door_passenger)
        {
            rc = png.openFLASH((uint8_t *)door_fr, sizeof(door_fr), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
        }

        if (data.door_rear_left)
        {
            rc = png.openFLASH((uint8_t *)door_rl, sizeof(door_rl), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
        }

        if (data.door_rear_right)
        {
            rc = png.openFLASH((uint8_t *)door_rr, sizeof(door_rr), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
        }

        if (data.door_hood)
        {
            rc = png.openFLASH((uint8_t *)hood, sizeof(hood), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
        }

        if (data.door_trunk)
        {
            rc = png.openFLASH((uint8_t *)trunk, sizeof(trunk), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
        }

        tft.endWrite();

        // Update last values
        last_door_driver = data.door_driver;
        last_door_passenger = data.door_passenger;
        last_door_rear_left = data.door_rear_left;
        last_door_rear_right = data.door_rear_right;
        last_door_hood = data.door_hood;
        last_door_trunk = data.door_trunk;
    }
}

void DisplayManager::cycleCenterDataUp()
{
    if (notificationsActive)
    {
        // Scroll toward newer message
        if (notifViewIndex > 0)
        {
            notifViewIndex--;
            lastNotifViewIndex = -1; // force redraw
        }
        return;
    }
    centerPageIndex = (centerPageIndex + 1) % NUM_CENTER_PAGES;
    last_center_mode = -1; // Force mode change detection

    Serial.printf("Center page index: %u\n", centerPageIndex);
}

void DisplayManager::cycleCenterDataDown()
{
    if (notificationsActive)
    {
        // Scroll toward older message
        if (notifViewIndex < notifLogCount - 1)
        {
            notifViewIndex++;
            lastNotifViewIndex = -1; // force redraw
        }
        return;
    }
    centerPageIndex = (centerPageIndex + NUM_CENTER_PAGES - 1) % NUM_CENTER_PAGES;
    last_center_mode = -1; // Force mode change detection

    Serial.printf("Center page index: %u\n", centerPageIndex);
}

void DisplayManager::cycleTripDisplay()
{
    // Toggle between Trip 1 and Trip 2
    selectedTripForDisplay = (selectedTripForDisplay == 1) ? 2 : 1;
    last_center_mode = -1; // Force redraw of center display

    Serial.printf("Cycle trip display → Trip %d\n", selectedTripForDisplay);
}

DisplayManager::DisplayMode DisplayManager::determineDisplayMode(VehicleData &data)
{
    // Debug mode: always use FULL mode
    if (debugMode)
    {
        return DisplayMode::FULL;
    }

    // Check if CAN bus is active (received a message recently)
    unsigned long timeSinceLastMessage = millis() - data.last_can_message_time;
    bool canActive = timeSinceLastMessage < CAN_TIMEOUT_MS;

    // Determine display mode based on CAN activity and ignition state
    if (!canActive)
    {
        // CAN bus asleep - screen off
        return DisplayMode::OFF;
    }
    else if (!data.ignition_on)
    {
        // CAN awake but ignition off - limited display
        return DisplayMode::LIMITED;
    }
    else
    {
        // Ignition on - full display
        return DisplayMode::FULL;
    }
}

void DisplayManager::updateDisplayMode(VehicleData &data)
{
    DisplayMode newMode = determineDisplayMode(data);

    // If mode changed, clear screen and update
    if (newMode != currentDisplayMode)
    {
        Serial.printf("Display mode changed: %d -> %d\n", (int)currentDisplayMode, (int)newMode);
        currentDisplayMode = newMode;

        // Clear screen on mode change
        if (currentDisplayMode != DisplayMode::OFF)
        {
            clearScreen();
            drawStaticElements();

            // Reset all last values to force redraw
            last_center_value = -999;
            last_center_mode = -1;
            last_trip_distance = -999;
            last_trip_cursor_x = -1;
            last_cruise_speed = -999;
            last_cruise_status = -1;
            last_odometer = 0xFFFFFFFFUL;
            last_outside_temp = -999;
            last_fuel_level = -999;
            last_dte_valid = false;
            last_hours = -1;
            last_minutes = -1;
            last_door_open = false;
            last_average_speed = -999;
            last_time_driven = 0;
            last_coolant_temp = -999;
            last_oil_temp = -999;
            last_instant_consumption = -999;
            last_average_consumption = -999;

            // Reset door tracking to force car visualization redraw
            last_door_driver = !data.door_driver;
            last_door_passenger = !data.door_passenger;
            last_door_rear_left = !data.door_rear_left;
            last_door_rear_right = !data.door_rear_right;
            last_door_hood = !data.door_hood;
            last_door_trunk = !data.door_trunk;
            last_car_visualization_shown = false;
        }
    }
}

void DisplayManager::clearScreen()
{
    tft.fillScreen(COLOR_BG);
}

void DisplayManager::toggleMenu()
{
    if (notificationsActive)
    {
        // Notifications → Menu
        notificationsActive = false;
        menuActive = true;
        menuSelection = 0;
        adjustingValue = false;
        adjustingTimeField = 0;
        unsigned long seconds = (millis() + timeSetMillis) / 1000;
        tempHours = (seconds / 3600) % 24;
        tempMinutes = (seconds / 60) % 60;
        lastMenuSelection = -1;
        lastAdjustingValue = !adjustingValue;
        lastAdjustingTimeField = -1;
        lastTempHours = -1;
        lastTempMinutes = -1;
        lastBrightnessMenu = -1;
        menuNeedsRedraw = true;
        clearScreen();
    }
    else if (menuActive)
    {
        // Menu → Normal
        menuActive = false;
        adjustingValue = false;
        menuNeedsRedraw = true;
        clearScreen();
        drawStaticElements();
        last_center_value = -999;
        last_center_mode = -1;
        last_trip_distance = -999;
        last_trip_cursor_x = -1;
        last_cruise_speed = -999;
        last_cruise_status = -1;
        last_odometer = 0xFFFFFFFFUL;
        last_outside_temp = -999;
        last_fuel_level = -999;
        last_dte_valid = false;
        last_hours = -1;
        last_minutes = -1;
        last_door_open = false;
        lastWarningMask = 0xFF; // Force warning icon redraw
        last_warning_brake = 255;
        last_coolant_temp = -999;
        last_oil_temp = -999;
        last_instant_consumption = -999;
        last_average_consumption = -999;
    }
    else
    {
        // Normal → Notifications (if any messages exist) or straight to Menu
        if (notifLogCount > 0)
        {
            notificationsActive = true;
            notifViewIndex = 0; // start at the newest message
            lastNotifViewIndex = -1;
            clearScreen();
        }
        else
        {
            menuActive = true;
            menuSelection = 0;
            adjustingValue = false;
            adjustingTimeField = 0;
            unsigned long seconds = (millis() + timeSetMillis) / 1000;
            tempHours = (seconds / 3600) % 24;
            tempMinutes = (seconds / 60) % 60;
            lastMenuSelection = -1;
            lastAdjustingValue = !adjustingValue;
            lastAdjustingTimeField = -1;
            lastTempHours = -1;
            lastTempMinutes = -1;
            lastBrightnessMenu = -1;
            menuNeedsRedraw = true;
            clearScreen();
        }
    }
}

void DisplayManager::menuUp()
{
    if (!menuActive)
        return;

    if (!adjustingValue)
    {
        menuSelection = (menuSelection - 1 + NUM_MENU_ITEMS) % NUM_MENU_ITEMS;
        return;
    }

    // Adjusting current selection
    if (menuSelection == 0)
    {
        // Day brightness: step in 5%
        int pct = getDayBrightness();
        pct += 5;
        if (pct > 100)
            pct = 100;
        setDayBrightness(pct);
        // Update current brightness if not in night mode
        if (!lastLowBeamState)
        {
            brightness = dayBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 1)
    {
        // Night brightness: step in 5%
        int pct = getNightBrightness();
        pct += 5;
        if (pct > 100)
            pct = 100;
        setNightBrightness(pct);
        // Update current brightness if in night mode
        if (lastLowBeamState)
        {
            brightness = nightBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 2)
    {
        // Time
        if (adjustingTimeField == 0)
        {
            tempHours = (tempHours + 1) % 24;
        }
        else
        {
            tempMinutes = (tempMinutes + 1) % 60;
        }
    }
}

void DisplayManager::menuDown()
{
    if (!menuActive)
        return;

    if (!adjustingValue)
    {
        menuSelection = (menuSelection + 1) % NUM_MENU_ITEMS;
        return;
    }

    // Adjusting current selection
    if (menuSelection == 0)
    {
        // Day brightness: step in 5%
        int pct = getDayBrightness();
        pct -= 5;
        if (pct < 5)
            pct = 5;
        setDayBrightness(pct);
        // Update current brightness if not in night mode
        if (!lastLowBeamState)
        {
            brightness = dayBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 1)
    {
        // Night brightness: step in 5%
        int pct = getNightBrightness();
        pct -= 5;
        if (pct < 5)
            pct = 5;
        setNightBrightness(pct);
        // Update current brightness if in night mode
        if (lastLowBeamState)
        {
            brightness = nightBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 2)
    {
        // Time
        if (adjustingTimeField == 0)
        {
            tempHours = (tempHours - 1 + 24) % 24;
        }
        else
        {
            tempMinutes = (tempMinutes - 1 + 60) % 60;
        }
    }
}

void DisplayManager::menuConfirm()
{
    if (!menuActive)
        return;

    if (!adjustingValue)
    {
        // Enter adjustment mode for selected item
        adjustingValue = true;

        if (menuSelection == 2)
        {
            // Start editing hours first
            adjustingTimeField = 0;
            unsigned long seconds = (millis() + timeSetMillis) / 1000;
            tempHours = (seconds / 3600) % 24;
            tempMinutes = (seconds / 60) % 60;
        }
        return;
    }

    // Already adjusting: confirm behavior depends on item
    if (menuSelection == 0 || menuSelection == 1)
    {
        // Brightness is applied live; confirm exits adjustment
        adjustingValue = false;
    }
    else if (menuSelection == 2)
    {
        if (adjustingTimeField == 0)
        {
            adjustingTimeField = 1; // move to minutes
        }
        else
        {
            // Save time and exit adjustment
            setTime(tempHours, tempMinutes);
            adjustingValue = false;
            adjustingTimeField = 0;
        }
    }
}

void DisplayManager::drawMenu()
{
    // VW (2010-2015) inspired: dark background, grey highlight bar, thin separators.

    const int screenW = 320;
    const int headerH = 60;
    const int listX = 10;
    const int listW = 300;
    const int rowH = 72;
    const int row0Y = 110;
    const int rowGap = 10;
    const int footerY = 420;

    auto rowYFor = [&](int idx) -> int
    {
        return row0Y + idx * (rowH + rowGap);
    };

    auto drawHeader = [&]()
    {
        tft.fillRect(0, 0, screenW, headerH, COLOR_BG);
        tft.drawFastHLine(10, headerH, 300, COLOR_DIVIDER);

        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        tft.setCursor(20, 38);
        tft.print("Einstellungen");
    };

    auto drawRow = [&](int idx, bool selected)
    {
        int y = rowYFor(idx);
        uint16_t bg = selected ? COLOR_HIGHLIGHT_BG : COLOR_BG;
        uint16_t fg = COLOR_TEXT_PRIMARY;

        // Row background + separator
        tft.fillRect(listX, y, listW, rowH, bg);
        tft.drawFastHLine(listX, y + rowH, listW, COLOR_DIVIDER);

        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(fg, bg);
        tft.setTextDatum(TL_DATUM);

        if (idx == 0)
        {
            tft.setCursor(listX + 12, y + 28);
            tft.print("Tag-Helligkeit");

            // Value (right)
            int pct = getDayBrightness();
            char buf[8];
            sprintf(buf, "%3d%%", pct);

            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(listX + 210, y + 28);

            uint16_t valFg = (adjustingValue && menuSelection == 0) ? COLOR_CAUTION : fg;
            menuBrightnessPrint.setTextColor(valFg, bg);
            menuBrightnessPrint.print(buf);
        }
        else if (idx == 1)
        {
            tft.setCursor(listX + 12, y + 28);
            tft.print("Nacht-Helligkeit");

            // Value (right)
            int pct = getNightBrightness();
            char buf[8];
            sprintf(buf, "%3d%%", pct);

            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(listX + 210, y + 28);

            uint16_t valFg = (adjustingValue && menuSelection == 1) ? COLOR_CAUTION : fg;
            menuBrightnessPrint.setTextColor(valFg, bg);
            menuBrightnessPrint.print(buf);
        }
        else if (idx == 2)
        {
            tft.setCursor(listX + 12, y + 28);
            tft.print("Uhrzeit");

            // Value (right)
            int h = adjustingValue && menuSelection == 2 ? tempHours : ((int)(((millis() + timeSetMillis) / 1000) / 3600) % 24);
            int m = adjustingValue && menuSelection == 2 ? tempMinutes : ((int)(((millis() + timeSetMillis) / 1000) / 60) % 60);
            char buf[8];
            sprintf(buf, "%02d:%02d", h, m);

            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(listX + 215, y + 28);
            uint16_t valFg = (adjustingValue && menuSelection == 2) ? COLOR_CAUTION : fg;
            menuTimePrint.setTextColor(valFg, bg);
            menuTimePrint.print(buf);

            // Field highlight underline when adjusting
            if (adjustingValue && menuSelection == 2)
            {
                const int fieldW = 28;
                const int hoursFieldX = listX + 212;
                const int minsFieldX = listX + 212 + 34;
                const int underlineY = y + 54;

                // Clear underline strip (in case field changes)
                tft.fillRect(hoursFieldX, underlineY - 2, fieldW, 4, bg);
                tft.fillRect(minsFieldX, underlineY - 2, fieldW, 4, bg);

                uint16_t activeColor = COLOR_CAUTION;
                // Only draw underline for the active field
                if (adjustingTimeField == 0)
                {
                    tft.drawFastHLine(hoursFieldX, underlineY, fieldW, activeColor);
                }
                else
                {
                    tft.drawFastHLine(minsFieldX, underlineY, fieldW, activeColor);
                }
            }
        }
    };

    // Full redraw when entering menu
    if (menuNeedsRedraw)
    {
        clearScreen();
        drawHeader();

        // List panel background
        tft.drawFastHLine(10, 95, 300, COLOR_DIVIDER);

        for (int i = 0; i < NUM_MENU_ITEMS; i++)
        {
            drawRow(i, i == menuSelection);
        }

        lastMenuSelection = menuSelection;
        lastAdjustingValue = adjustingValue;
        lastAdjustingTimeField = adjustingTimeField;
        lastTempHours = tempHours;
        lastTempMinutes = tempMinutes;
        lastBrightnessMenu = getBrightness();
        menuNeedsRedraw = false;
        return;
    }

    // Selection changes: redraw only affected rows
    if (menuSelection != lastMenuSelection)
    {
        if (lastMenuSelection >= 0 && lastMenuSelection < NUM_MENU_ITEMS)
            drawRow(lastMenuSelection, false);
        drawRow(menuSelection, true);
        lastMenuSelection = menuSelection;
    }

    if (adjustingValue != lastAdjustingValue)
    {
        // Ensure current row is redrawn because value color changes
        drawRow(menuSelection, true);
        lastAdjustingValue = adjustingValue;
        lastAdjustingTimeField = adjustingTimeField;
        lastTempHours = tempHours;
        lastTempMinutes = tempMinutes;
        lastBrightnessMenu = getDayBrightness(); // Track day brightness
        return;
    }

    // Day brightness value update (only when visible)
    if (menuSelection == 0)
    {
        int pct = getDayBrightness();
        if (pct != lastBrightnessMenu)
        {
            // Only redraw the value region inside the row
            int y = rowYFor(0);
            bool selected = (menuSelection == 0);
            uint16_t bg = selected ? COLOR_HIGHLIGHT_BG : COLOR_BG;
            uint16_t fg = COLOR_TEXT_PRIMARY;
            uint16_t valFg = adjustingValue ? COLOR_CAUTION : fg;

            tft.fillRect(listX + 200, y + 12, 95, 48, bg);
            char buf[8];
            sprintf(buf, "%3d%%", pct);
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(listX + 210, y + 28);
            menuBrightnessPrint.setTextColor(valFg, bg);
            menuBrightnessPrint.print(buf);

            lastBrightnessMenu = pct;
        }
    }

    // Night brightness value update (only when visible)
    if (menuSelection == 1)
    {
        int pct = getNightBrightness();
        if (pct != lastBrightnessMenu)
        {
            // Only redraw the value region inside the row
            int y = rowYFor(1);
            bool selected = (menuSelection == 1);
            uint16_t bg = selected ? COLOR_HIGHLIGHT_BG : COLOR_BG;
            uint16_t fg = COLOR_TEXT_PRIMARY;
            uint16_t valFg = adjustingValue ? COLOR_CAUTION : fg;

            tft.fillRect(listX + 200, y + 12, 95, 48, bg);
            char buf[8];
            sprintf(buf, "%3d%%", pct);
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(listX + 210, y + 28);
            menuBrightnessPrint.setTextColor(valFg, bg);
            menuBrightnessPrint.print(buf);

            lastBrightnessMenu = pct;
        }
    }

    // Time editing updates
    if (menuSelection == 2)
    {
        bool timeChanged = (tempHours != lastTempHours) || (tempMinutes != lastTempMinutes);
        bool fieldChanged = (adjustingTimeField != lastAdjustingTimeField);
        if ((adjustingValue && (timeChanged || fieldChanged)) || (!adjustingValue && fieldChanged))
        {
            // Only redraw the value region and highlight boxes
            int y = rowYFor(2);
            bool selected = (menuSelection == 2);
            uint16_t bg = selected ? COLOR_HIGHLIGHT_BG : COLOR_BG;
            uint16_t fg = COLOR_TEXT_PRIMARY;
            uint16_t valFg = adjustingValue ? COLOR_CAUTION : fg;

            // Keep redraw strictly inside the row (listX..listX+listW)
            tft.fillRect(listX + 205, y + 8, 95, 54, bg);

            int h = adjustingValue ? tempHours : ((int)(((millis() + timeSetMillis) / 1000) / 3600) % 24);
            int m = adjustingValue ? tempMinutes : ((int)(((millis() + timeSetMillis) / 1000) / 60) % 60);
            char buf[8];
            sprintf(buf, "%02d:%02d", h, m);
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(listX + 215, y + 28);
            menuTimePrint.setTextColor(valFg, bg);
            menuTimePrint.print(buf);

            if (adjustingValue)
            {
                const int fieldW = 28;
                const int hoursFieldX = listX + 212;
                const int minsFieldX = listX + 212 + 34;
                const int underlineY = y + 54;

                // Clear underline strip then redraw
                tft.fillRect(hoursFieldX, underlineY - 2, fieldW, 4, bg);
                tft.fillRect(minsFieldX, underlineY - 2, fieldW, 4, bg);

                uint16_t activeColor = COLOR_CAUTION;
                // Only draw underline for the active field
                if (adjustingTimeField == 0)
                {
                    tft.drawFastHLine(hoursFieldX, underlineY, fieldW, activeColor);
                }
                else
                {
                    tft.drawFastHLine(minsFieldX, underlineY, fieldW, activeColor);
                }
            }

            lastTempHours = tempHours;
            lastTempMinutes = tempMinutes;
            lastAdjustingTimeField = adjustingTimeField;
        }
    }
}

void DisplayManager::setTime(int hours, int minutes)
{
    // Calculate the offset needed
    unsigned long currentSeconds = millis() / 1000;
    unsigned long desiredSeconds = (hours * 3600) + (minutes * 60);

    // Set the offset so that millis() + timeSetMillis gives us the desired time
    timeSetMillis = (desiredSeconds * 1000) - millis();

    // Force time redraw
    last_hours = -1;
    last_minutes = -1;
}

void DisplayManager::setDebugMode(bool enabled)
{
    debugMode = enabled;
    Serial.printf("Debug mode %s - display will %s\n",
                  enabled ? "enabled" : "disabled",
                  enabled ? "stay in FULL mode" : "respond to ignition/CAN state");
}