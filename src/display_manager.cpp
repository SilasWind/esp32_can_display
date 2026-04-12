#include "display_manager.h"
#include "fonts/Icons64.h"
#include "fonts/Icons24.h"
#include "fonts/Icons18.h"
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

#define ICONS64FONT &Icons64pt7b
#define ICONS24FONT &Icons24pt7b
#define ICONS18FONT &Icons18pt7b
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
    last_odometer = 0xFFFFFFFFUL;
    last_cruise_slot_showing_odometer = false;
    last_outside_temp = -999;
    last_fuel_level = -999;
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
    last_warning_low_fuel = false;
    last_warning_oil_pressure = false;
    last_warning_coolant = false;
    last_warning_washer_fluid = false;
    last_low_beam_on = false;
    last_warning_brake = 0;

    // Door visualization state tracking
    last_door_driver = false;
    last_door_passenger = false;
    last_door_rear_left = false;
    last_door_rear_right = false;
    last_door_hood = false;
    last_door_trunk = false;
    last_car_visualization_shown = false;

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

    tft.setFreeFont(ICONS64FONT);
    tft.setCursor(100, 290);
    tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
    tft.printf("\u0023"); // VW logo

    delay(1000); // Show logo for 1 second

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

    // Cruise control: active 10 s on, 10 s off
    bool cruiseActive = (((uint32_t)(t / 10.0f)) % 2 == 0);
    data.cruise_set_speed = cruiseActive ? 110.0f : 0.0f;
    data.cruise_control_status = cruiseActive ? 1 : 0;

    // Warnings: each on for 3 s out of every 10 s, staggered
    data.warning_oil_pressure = (fmodf(t, 10.0f) < 3.0f);
    data.warning_coolant = (fmodf(t + 2.5f, 10.0f) < 3.0f);
    data.warning_washer_fluid = (fmodf(t + 5.0f, 10.0f) < 3.0f);
    data.warning_low_fuel = (fmodf(t + 7.5f, 10.0f) < 3.0f);
    data.warning_brake = 0;
    data.rpm = 800.0f + 5200.0f * (0.5f + 0.5f * sinf(t * (2.0f * (float)M_PI / 12.0f)));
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
            drawTime();
            // Only show car visualization if any door is open
            drawWarnings(data);
            bool anyDoorOpen = data.door_driver || data.door_passenger || data.door_rear_left ||
                               data.door_rear_right || data.door_hood || data.door_trunk;

            if (anyDoorOpen)
            {
                // Only clear center area when transitioning from center data to car visualization
                if (!last_car_visualization_shown)
                {
                    tft.fillRect(0, 71, 320, 313, COLOR_BG);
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
                    // Reset door tracking so next door open is detected as a change
                    last_door_driver = false;
                    last_door_passenger = false;
                    last_door_rear_left = false;
                    last_door_rear_right = false;
                    last_door_hood = false;
                    last_door_trunk = false;
                }
                drawCenterData(data);
            }
            drawOutsideTemp(data);
            drawCruiseControl(data);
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
    // Display warnings at the very top of the screen
    // Icons are 32x32, positioned to not overlap door warning at (268, 12)
    int warningY = 12;  // Top position (moved down 10px)
    int warningX = 110; // Starting X position (moved to middle)
    int spacing = 40;   // Space between 32x32 icons (32 + 8px gap)

    // Oil pressure warning (Dynamische_Oeldruckwarnung)
    if (data.warning_oil_pressure != last_warning_oil_pressure)
    {
        tft.fillRect(warningX, warningY, 34, 40, COLOR_BG);
        if (data.warning_oil_pressure)
        {
            tft.setTextColor(COLOR_WARNING, COLOR_BG);
            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(warningX, warningY + 30); // Adjust Y for baseline
            tft.printf("\u0026");                   // Oil pressure icon
        }
        last_warning_oil_pressure = data.warning_oil_pressure;
    }

    // Coolant warning (Kuehlmittelmangel)
    if (data.warning_coolant != last_warning_coolant)
    {
        tft.fillRect(warningX + spacing, warningY, 34, 40, COLOR_BG);
        if (data.warning_coolant)
        {
            tft.setTextColor(COLOR_WARNING, COLOR_BG);
            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(warningX + spacing, warningY + 30); // Adjust Y for baseline
            tft.printf("\u0022");                             // Coolant icon
        }
        last_warning_coolant = data.warning_coolant;
    }

    // Low washer fluid warning (WaschWasser)
    if (data.warning_washer_fluid != last_warning_washer_fluid)
    {
        tft.fillRect(warningX + spacing * 2, warningY, 34, 40, COLOR_BG);
        if (data.warning_washer_fluid)
        {
            tft.setTextColor(COLOR_CAUTION, COLOR_BG);
            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(warningX + spacing * 2, warningY + 30); // Adjust Y for baseline
            tft.printf("\u002E");                                 // Washer fluid warning
        }
        last_warning_washer_fluid = data.warning_washer_fluid;
    }

    // Low fuel warning (Tankwarnung)
    if (data.warning_low_fuel != last_warning_low_fuel)
    {
        tft.fillRect(warningX + spacing * 3, warningY - 10, 36, 40, COLOR_BG);
        if (data.warning_low_fuel)
        {
            tft.setTextColor(COLOR_CAUTION, COLOR_BG);
            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(warningX + spacing * 3, warningY + 26); // Adjust Y for baseline
            tft.printf("\u0021");                                 // Gas pump icon
        }
        last_warning_low_fuel = data.warning_low_fuel;
    }

    // Low beam info (Abblendlicht)
    if (data.low_beam_on != last_low_beam_on)
    {
        tft.fillRect(warningX + spacing * 4, warningY, 34, 38, COLOR_BG);
        if (data.low_beam_on)
        {
            tft.setTextColor(COLOR_INFO, COLOR_BG);
            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(warningX + spacing * 4, warningY + 30); // Adjust Y for baseline
            tft.printf("\u002D");                                 // Low beam icon
            tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        }
        last_low_beam_on = data.low_beam_on;
    }
    tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
}

void DisplayManager::drawTime()
{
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
        const char *unitText = isIdleMode ? "l/h" : "l/100km";

        if (modeChanged || tripChanged || instantChanged || avgChanged)
        {
            if (modeChanged || tripChanged)
            {
                tft.fillRect(10, 75, 300, 310, COLOR_BG); // Clear entire center area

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
            if (modeChanged || tripChanged || instantChanged)
            {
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
                tft.setCursor(70, avgSpeedY + 4);
                tft.printf("\u0029"); // Average icon
            }

            // Draw average speed value (always update if mode changed or value changed)
            if (modeChanged || tripChanged || avgSpeedChanged)
            {
                char avgSpeedStr[20];
                tft.setFreeFont(FREESANS24FONT);
                sprintf(avgSpeedStr, "%.0f km/h", currentTrip.average_speed);
                tft.setCursor(130, avgSpeedY);
                avgSpeedPrint.print(avgSpeedStr);
            }

            // Draw time driven section (bottom half)
            int timeY = 320;

            // Always draw icon when mode changed
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, timeY + 2);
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
                tft.setCursor(130, timeY);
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

    // For DTE (mode 3), only update every 30 seconds
    if (mode == CenterPage::DistanceToEmpty)
    {
        unsigned long currentTime = millis();
        if (last_dte_update == 0 || (currentTime - last_dte_update < 30000 && !modeChanged))
        {
            valueChanged = false; // Suppress updates unless 30 seconds have passed
        }
        else if (valueChanged || modeChanged)
        {
            last_dte_update = currentTime; // Reset timer when updating
        }
    }

    if (modeChanged || valueChanged || fuelChanged)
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
        if (mode == CenterPage::Speed || mode == CenterPage::DistanceToEmpty)
        {
            // Speed, DTE - no decimals
            sprintf(tempStr, "%.0f", value);
            // Center in 5-character field
            int len = strlen(tempStr);
            int totalPad = 5 - len;
            int leftPad = totalPad / 2;
            int rightPad = totalPad - leftPad; // Give extra char to right when odd
            sprintf(valueStr, "%*s%s%*s", leftPad, "", tempStr, rightPad, "");
        }
        else
        {
            // Consumption/temp - 1 decimal
            sprintf(tempStr, "%.1f", value);
            // Center in 6-character field
            int len = strlen(tempStr);
            int totalPad = 6 - len;
            int leftPad = totalPad / 2;
            int rightPad = totalPad - leftPad; // Give extra char to right when odd
            sprintf(valueStr, "%*s%s%*s", leftPad, "", tempStr, rightPad, "");
        }

        // Draw centered value - monospace font with fixed width ensures clean overwriting
        tft.drawString(valueStr, 160, 215); // Centered at x=160, y=215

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
    // Bottom left: Cruise control speed
    float cruise_speed = data.cruise_set_speed;

    // When cruise is disabled (0 km/h or status is off), show odometer instead.
    bool cruiseActive = (cruise_speed > 0.5f) && (data.cruise_control_status != 0);
    bool showOdometer = !cruiseActive;

    bool needsRedraw = false;
    if (showOdometer)
    {
        needsRedraw = (!last_cruise_slot_showing_odometer) || (data.odometer != last_odometer);
    }
    else
    {
        needsRedraw = (last_cruise_slot_showing_odometer) || (cruise_speed != last_cruise_speed);
    }

    if (needsRedraw)
    {
        const int slotX = 10;
        const int slotY = 442;
        const int slotW = 220;
        const int slotH = 40;

        int iconX = 20;
        int iconY = 448; // Y position for 32x32 icon

        // Only hard-clear the slot when switching between modes (prevents “black rectangle” artifacts)
        if (showOdometer != last_cruise_slot_showing_odometer)
        {
            tft.fillRect(slotX, slotY, slotW, slotH, COLOR_BG);
        }

        if (cruiseActive)
        {
            // Draw cruise icon + set speed
            tft.setFreeFont(ICONS18FONT);
            tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
            tft.setCursor(iconX, iconY + 25); // Adjust Y for baseline
            tft.printf("\u0020");             // Cruise control icon

            tft.setFreeFont(ROBOTO16FONT);
            tft.setCursor(iconX + 35, 467);
            cruisePrint.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);

            char cruiseStr[16];
            // Calculate multiplier from displayed_speed / actual_speed ratio
            float multiplier = 1.075; // Default fallback
            if (data.speed > 5.0f)    // Only calculate if actual speed is meaningful
            {
                multiplier = data.displayed_speed / data.speed;
            }
            sprintf(cruiseStr, "%3.0f km/h", cruise_speed * multiplier); // Fixed width
            cruisePrint.print(cruiseStr);
        }
        else
        {
            // Cruise off: show odometer (no icon), aligned similar to the clock
            tft.setFreeFont(ROBOTO16FONT);
            tft.setCursor(10, 467);

            char odoStr[20];
            if (data.odometer == 0)
            {
                // No odometer data received yet - show placeholder in grey
                cruisePrint.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
                sprintf(odoStr, "     -- km");
            }
            else
            {
                cruisePrint.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                sprintf(odoStr, "%7lu km", (unsigned long)data.odometer);
            }
            cruisePrint.print(odoStr);
        }

        last_cruise_speed = cruise_speed;
        last_odometer = data.odometer;
        last_cruise_slot_showing_odometer = showOdometer;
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

    if (data.odometer != last_odometer)
    {
        tft.setFreeFont(ROBOTO16FONT);
        tft.setCursor(10, 467);
        char odoStr[20];
        if (data.odometer == 0)
        {
            // No odometer data received yet - show placeholder in grey
            cruisePrint.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
            sprintf(odoStr, "     -- km");
        }
        else
        {
            cruisePrint.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
            sprintf(odoStr, "%7lu km", (unsigned long)data.odometer);
        }
        cruisePrint.print(odoStr);

        last_odometer = data.odometer;
    }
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
        const int carW = 116;
        const int carH = 234;
        if (last_door_driver || last_door_passenger || last_door_rear_left || last_door_rear_right || last_door_hood || last_door_trunk)
        {
            // If any door was previously open, clear with background color to remove old door images
            tft.fillRect(carX, carY, carW, carH, COLOR_BG);
        }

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
    centerPageIndex = (centerPageIndex + 1) % NUM_CENTER_PAGES;
    last_center_mode = -1; // Force mode change detection

    Serial.printf("Center page index: %u\n", centerPageIndex);
}

void DisplayManager::cycleCenterDataDown()
{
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
            last_odometer = 0xFFFFFFFFUL;
            last_cruise_slot_showing_odometer = false;
            last_outside_temp = -999;
            last_fuel_level = -999;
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
    menuActive = !menuActive;

    if (menuActive)
    {
        // Enter menu
        menuSelection = 0;
        adjustingValue = false;
        adjustingTimeField = 0;

        // Snapshot current time into temp fields
        unsigned long seconds = (millis() + timeSetMillis) / 1000;
        tempHours = (seconds / 3600) % 24;
        tempMinutes = (seconds / 60) % 60;

        // Force full menu draw
        lastMenuSelection = -1;
        lastAdjustingValue = !adjustingValue;
        lastAdjustingTimeField = -1;
        lastTempHours = -1;
        lastTempMinutes = -1;
        lastBrightnessMenu = -1;
        menuNeedsRedraw = true;

        clearScreen();
    }
    else
    {
        // Exit menu: restore main UI
        adjustingValue = false;
        menuNeedsRedraw = true;

        clearScreen();
        drawStaticElements();

        // Force redraw of dynamic fields on next update
        last_center_value = -999;
        last_center_mode = -1;
        last_trip_distance = -999;
        last_trip_cursor_x = -1;
        last_cruise_speed = -999;
        last_odometer = 0xFFFFFFFFUL;
        last_cruise_slot_showing_odometer = false;
        last_outside_temp = -999;
        last_fuel_level = -999;
        last_hours = -1;
        last_minutes = -1;
        last_door_open = false;
        last_warning_low_fuel = !last_warning_low_fuel;
        last_warning_oil_pressure = !last_warning_oil_pressure;
        last_warning_coolant = !last_warning_coolant;
        last_warning_brake = 255;
        last_coolant_temp = -999;
        last_oil_temp = -999;
        last_instant_consumption = -999;
        last_average_consumption = -999;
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