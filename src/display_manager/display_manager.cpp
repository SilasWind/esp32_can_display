#include "display_manager.h"

#include <Preferences.h>

// Core unit: lifecycle, display mode transitions, and frame orchestration.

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

void DisplayManager::setDebugMode(bool enabled)
{
    debugMode = enabled;
    Serial.printf("Debug mode %s - display will %s\n",
                  enabled ? "enabled" : "disabled",
                  enabled ? "stay in FULL mode" : "respond to ignition/CAN state");
}

void DisplayManager::fillDemoData(VehicleData &data)
{
    float t = millis() / 1000.0f;

    data.ignition_on = true;
    data.data_valid = true;
    data.last_can_message_time = millis();
    data.last_can_activity_time = millis();
    data.low_beam_on = false;
    data.raw_dimming_level = 0;
    data.dimming_level = 100;
    data.cruise_main_switch_on = true;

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

    data.speed = 100.0f + 100.0f * sinf(t * (2.0f * (float)M_PI / 20.0f));
    data.displayed_speed = roundf(data.speed);
    data.outside_temp = 15.0f + 25.0f * sinf(t * (2.0f * (float)M_PI / 30.0f));
    data.coolant_temp = 70.0f + 50.0f * sinf(t * (2.0f * (float)M_PI / 40.0f));
    data.oil_temp = 90.0f + 70.0f * sinf(t * (2.0f * (float)M_PI / 50.0f));
    data.fuel_level = 35.0f + 25.0f * sinf(t * (2.0f * (float)M_PI / 60.0f));
    data.distance_to_empty = 425.0f + 375.0f * sinf(t * (2.0f * (float)M_PI / 60.0f));
    data.distance_to_empty_valid = true;
    data.instant_consumption = 10.0f + 15.0f * sinf(t * (2.0f * (float)M_PI / 15.0f));

    data.trip1.average_consumption = 8.0f + 4.0f * sinf(t * (2.0f * (float)M_PI / 25.0f));
    data.trip1.average_speed = 75.0f + 45.0f * sinf(t * (2.0f * (float)M_PI / 20.0f));
    data.trip1.time_driven = (uint32_t)fmodf(t * 10.0f, 86400.0f);
    data.trip1.distance = fmodf(t * 2.0f, 999.9f);
    data.trip1.fuel_used = data.trip1.distance * data.trip1.average_consumption / 100.0f;

    data.trip2.average_consumption = 7.0f + 3.0f * sinf(t * (2.0f * (float)M_PI / 35.0f));
    data.trip2.average_speed = 65.0f + 35.0f * sinf(t * (2.0f * (float)M_PI / 25.0f));
    data.trip2.time_driven = (uint32_t)fmodf(t * 6.0f, 86400.0f);
    data.trip2.distance = fmodf(t * 1.3f, 999.9f);
    data.trip2.fuel_used = data.trip2.distance * data.trip2.average_consumption / 100.0f;

    data.odometer = 150000UL + (uint32_t)(t / 3.6f);

    bool cruiseActive = (((uint32_t)(t / 5.0f)) % 2 == 0);
    static uint32_t lastCruiseSpeedSecond = UINT32_MAX;
    static float demoCruiseSpeed = 110.0f;
    uint32_t currentSecond = (uint32_t)t;
    if (cruiseActive && currentSecond != lastCruiseSpeedSecond)
    {
        demoCruiseSpeed = 30.0f + (float)(rand() % 111);
        lastCruiseSpeedSecond = currentSecond;
    }
    else if (!cruiseActive)
    {
        lastCruiseSpeedSecond = UINT32_MAX;
    }
    data.cruise_set_speed = cruiseActive ? demoCruiseSpeed : 0.0f;
    data.cruise_control_status = cruiseActive ? 1 : 0;

    static uint8_t demoWarningMask = 0;
    static unsigned long nextWarningChange = 0;
    unsigned long nowMs = millis();
    if (nowMs >= nextWarningChange)
    {
        uint8_t newMask;
        do
        {
            newMask = (uint8_t)(rand() & 0x1F);
        } while (newMask == demoWarningMask);
        demoWarningMask = newMask;
        nextWarningChange = nowMs + 4000;
    }
    data.rpm = 800.0f + 5200.0f * (0.5f + 0.5f * sinf(t * (2.0f * (float)M_PI / 12.0f)));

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
        warningEndTime = now + 500;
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