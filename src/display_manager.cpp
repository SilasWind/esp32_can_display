#include "display_manager.h"
#include <PNGdec.h>
#include "icons/cruise_control.h"
#include "icons/snowflake.h"
#include "icons/door_warning.h"
#include "icons/gas_pump.h"
#include "icons/low_fuel.h"
#include "icons/low_oil_pressure.h"
#include "icons/low_coolant.h"
#include "icons/brake_warning.h"

// PNG decoder instance and static variables for callback
PNG png;
int16_t png_xpos = 0;
int16_t png_ypos = 0;
uint16_t cruise_icon_color = TFT_WHITE;
TFT_eSPI *tft_ptr = nullptr; // Pointer to TFT instance for PNG callback

// PNG callback function to draw pixels to the display
int pngDraw(PNGDRAW *pDraw)
{
    if (!tft_ptr)
        return 0;

    uint16_t lineBuffer[28]; // 32x32 image max width
    uint8_t maskBuffer[4];   // Mask buffer (1 + 32/8)

    // Get the line as RGB565
    png.getLineAsRGB565(pDraw, lineBuffer, PNG_RGB565_BIG_ENDIAN, 0xFFFFFF);

    // Get the alpha mask for transparency
    bool hasAlpha = png.getAlphaMask(pDraw, maskBuffer, 255);

    // Apply color tint to visible pixels
    if (cruise_icon_color != TFT_WHITE)
    {
        for (int i = 0; i < pDraw->iWidth; i++)
        {
            if (lineBuffer[i] > 0x0000)
            {
                lineBuffer[i] = cruise_icon_color;
            }
        }
    }

    // Render the line
    if (hasAlpha)
    {
        tft_ptr->pushMaskedImage(png_xpos, png_ypos + pDraw->y, pDraw->iWidth, 1, lineBuffer, maskBuffer);
    }
    else
    {
        tft_ptr->pushImage(png_xpos, png_ypos + pDraw->y, pDraw->iWidth, 1, lineBuffer);
    }

    return 1;
}

DisplayManager::DisplayManager() : tft(TFT_eSPI()),
                                   centerValuePrint(&tft, TFT_WHITE, TFT_BLACK),
                                   timePrint(&tft, TFT_WHITE, TFT_BLACK),
                                   cruisePrint(&tft, TFT_WHITE, TFT_BLACK),
                                   tripPrint(&tft, TFT_WHITE, TFT_BLACK),
                                   menuBrightnessPrint(&tft, TFT_WHITE, TFT_BLACK),
                                   menuTimePrint(&tft, TFT_WHITE, TFT_BLACK)
{
    centerDataMode = 0; // Start with Speed
    brightness = 255;   // Default to 100%
    last_center_value = -999;
    last_center_mode = -1; // Force initial draw
    last_trip_distance = -999;
    last_cruise_speed = -999;
    last_outside_temp = -999;
    last_fuel_level = -999;
    last_hours = -1;
    last_minutes = -1;
    last_door_open = false;
    last_dte_update = 0;

    // Warning state tracking
    last_warning_low_fuel = false;
    last_warning_oil_pressure = false;
    last_warning_coolant = false;
    last_warning_brake = 0;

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
}

void DisplayManager::begin()
{
    // Initialize backlight PWM
    ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(TFT_LED_PIN, PWM_CHANNEL);
    ledcWrite(PWM_CHANNEL, brightness); // Turn on at 100%

    Serial.println("✓ Backlight initialized");

    // Initialize display
    tft.init();
    tft.setRotation(0); // Portrait mode
    tft.fillScreen(TFT_BLACK);

    drawStaticElements();

    Serial.println("✓ Display initialized");
}

void DisplayManager::setBrightness(int level)
{
    // level is 0-100 (percentage)
    if (level < 0)
        level = 0;
    if (level > 100)
        level = 100;

    brightness = (level * 255) / 100;
    ledcWrite(PWM_CHANNEL, brightness);

    Serial.printf("Brightness set to %d%% (%d/255)\n", level, brightness);
}

void DisplayManager::backlightOn()
{
    setBrightness(100);
}

void DisplayManager::backlightOff()
{
    ledcWrite(PWM_CHANNEL, 0);
    Serial.println("Backlight off");
}

void DisplayManager::update(VehicleData &data)
{
    if (menuActive)
    {
        drawMenu();
    }
    else
    {
        // Golf 7 MFD style - single screen with cycling center data
        drawTime();
        drawDoorWarning(data);
        drawWarnings(data);
        drawCenterData(data);
        drawOutsideTemp(data);
        drawCruiseControl(data);
        drawTripOdometer(data);
    }
}

void DisplayManager::drawStaticElements()
{
    // Golf 7 MFD style - minimal static elements
    // Display is 320x480 in portrait mode

    // Draw horizontal divider lines with padding
    tft.drawFastHLine(10, 70, 300, TFT_DARKGREY);  // Below time
    tft.drawFastHLine(10, 385, 300, TFT_DARKGREY); // Above bottom info
    tft.drawFastHLine(10, 435, 300, TFT_DARKGREY); // Between outside temp and bottom row
}

void DisplayManager::drawWarnings(VehicleData &data)
{
    // Display warnings at the very top of the screen
    // Icons are 32x32, positioned to not overlap door warning at (268, 12)
    int warningY = 15; // Top position (moved down 10px)
    int warningX = 90; // Starting X position (moved to middle)
    int spacing = 40;  // Space between 32x32 icons (32 + 8px gap)

    // Low fuel warning (Tankwarnung)
    if (data.warning_low_fuel != last_warning_low_fuel)
    {
        tft.fillRect(warningX, warningY, 34, 34, TFT_BLACK);
        if (data.warning_low_fuel)
        {
            cruise_icon_color = TFT_WHITE; // Yellow for fuel warning
            png_xpos = warningX;
            png_ypos = warningY;
            tft.startWrite();
            int16_t rc = png.openFLASH((uint8_t *)low_fuel, sizeof(low_fuel), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
            tft.endWrite();
        }
        last_warning_low_fuel = data.warning_low_fuel;
    }

    // Oil pressure warning (Dynamische_Oeldruckwarnung)
    if (data.warning_oil_pressure != last_warning_oil_pressure)
    {
        tft.fillRect(warningX + spacing, warningY, 34, 34, TFT_BLACK);
        if (data.warning_oil_pressure)
        {
            cruise_icon_color = TFT_WHITE; // Red for oil pressure
            png_xpos = warningX + spacing;
            png_ypos = warningY;
            tft.startWrite();
            int16_t rc = png.openFLASH((uint8_t *)low_oil_pressure, sizeof(low_oil_pressure), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
            tft.endWrite();
        }
        last_warning_oil_pressure = data.warning_oil_pressure;
    }

    // Coolant warning (Kuehlmittelmangel)
    if (data.warning_coolant != last_warning_coolant)
    {
        tft.fillRect(warningX + spacing * 2, warningY, 34, 34, TFT_BLACK);
        if (data.warning_coolant)
        {
            cruise_icon_color = TFT_WHITE; // Red for coolant
            png_xpos = warningX + spacing * 2;
            png_ypos = warningY;
            tft.startWrite();
            int16_t rc = png.openFLASH((uint8_t *)low_coolant, sizeof(low_coolant), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
            tft.endWrite();
        }
        last_warning_coolant = data.warning_coolant;
    }

    // Brake warning (Bremsinfo, 2-bit value)
    // Display if non-zero
    // if (data.warning_brake != last_warning_brake)
    // {
    //     tft.fillRect(warningX + spacing * 3, warningY, 34, 34, TFT_BLACK);
    //     if (data.warning_brake > 0)
    //     {
    //         cruise_icon_color = TFT_RED; // Red for brake warning
    //         png_xpos = warningX + spacing * 3;
    //         png_ypos = warningY;
    //         tft.startWrite();
    //         int16_t rc = png.openFLASH((uint8_t *)brake_warning, sizeof(brake_warning), pngDraw);
    //         if (rc == PNG_SUCCESS)
    //         {
    //             png.decode(NULL, 0);
    //         }
    //         tft.endWrite();
    //     }
    //     last_warning_brake = data.warning_brake;
    // }
}

// Golf 7 MFD style layout functions

void DisplayManager::drawTime()
{
    // Top left: Current time (HH:MM)
    // Using millis() / 1000 for now - could get from CAN or RTC later
    unsigned long seconds = (millis() + timeSetMillis) / 1000;
    int hours = (seconds / 3600) % 24;
    int minutes = (seconds / 60) % 60;

    if (hours != last_hours || minutes != last_minutes)
    {
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setCursor(20, 45);

        timePrint.setTextColor(TFT_WHITE, TFT_BLACK);
        char timeStr[6];
        sprintf(timeStr, "%02d:%02d", hours, minutes);
        timePrint.print(timeStr);

        last_hours = hours;
        last_minutes = minutes;
    }
}

void DisplayManager::drawDoorWarning(VehicleData &data)
{
    // Top right: Door warning icon if any door is open
    bool any_door_open = data.door_driver || data.door_passenger ||
                         data.door_rear_left || data.door_rear_right ||
                         data.door_hood || data.door_trunk;

    if (any_door_open != last_door_open)
    {
        int iconX = 268; // Position at top right (320 - 32 - 20)
        int iconY = 12;  // Align with time

        // Clear the icon area
        tft.fillRect(iconX - 1, iconY - 1, 34, 34, TFT_BLACK);

        if (any_door_open)
        {
            // Render door warning icon
            cruise_icon_color = TFT_WHITE; // Warning is white
            png_xpos = iconX;
            png_ypos = iconY;

            tft.startWrite();
            int16_t rc = png.openFLASH((uint8_t *)door_warning, sizeof(door_warning), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
            tft.endWrite();
        }

        last_door_open = any_door_open;
    }
}

void DisplayManager::drawCenterData(VehicleData &data)
{
    // Center: Large data readout (cycles with MENU UP/DOWN)
    float value = 0;
    const char *label = "";
    const char *unit = "";
    uint16_t color = TFT_WHITE; // Always white

    switch (centerDataMode)
    {
    case 0: // Speed
        value = data.speed;
        label = "Geschwindigkeit";
        unit = "km/h";
        break;
    case 1: // Instant consumption
        value = data.instant_consumption;
        label = "Momentan";
        unit = data.instant_consumption < 0 ? "l/h" : "l/100km";
        if (value < 0)
            value = -value; // Show positive value
        break;
    case 2: // Average consumption
        value = data.average_consumption;
        label = "Durchschnitt";
        unit = "l/100km";
        break;
    case 3: // Distance to empty
        value = data.distance_to_empty;
        label = "Reichweite";
        unit = "km";
        break;
    case 4: // Coolant temp
        value = data.coolant_temp;
        label = "Kuhlmittel";
        unit = "°C";
        break;
    }

    // Check if value changed significantly or mode changed
    bool modeChanged = (centerDataMode != last_center_mode);
    bool valueChanged = abs(value - last_center_value) > 0.5; // Higher threshold to reduce flickering
    bool fuelChanged = (centerDataMode == 3) && (abs(data.fuel_level - last_fuel_level) > 0.5);

    // For DTE (mode 3), only update every 30 seconds
    if (centerDataMode == 3)
    {
        unsigned long currentTime = millis();
        if (currentTime - last_dte_update < 30000 && !modeChanged)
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
            tft.fillRect(10, 75, 300, 305, TFT_BLACK); // Clear entire center area with padding
        }

        // Draw label (small, top) - only if mode changed
        if (modeChanged)
        {
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TC_DATUM);      // Top-center alignment
            tft.drawString(label, 160, 110); // Centered at x=160 (half of 320)
        }

        // Draw value (large, center) - using monospace font to avoid artifacts
        // Switch to built-in font 8 (monospace) with large text size
        tft.setFreeFont(NULL);                  // Use built-in font
        tft.setTextFont(8);                     // Font 8 - large and monospace
        tft.setTextSize(1);                     // 1x size for emphasis
        tft.setTextColor(TFT_WHITE, TFT_BLACK); // White text on black background
        tft.setTextDatum(MC_DATUM);             // Middle-center alignment

        // Prepare value string with center padding to keep text centered and avoid artifacts
        char tempStr[10];
        char valueStr[10];
        if (centerDataMode == 0 || centerDataMode == 3)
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
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TC_DATUM);     // Top-center alignment
            tft.drawString(unit, 160, 300); // Centered
        }

        // For distance to empty, also show fuel level with icon
        if (centerDataMode == 3 && (modeChanged || fuelChanged))
        {
            tft.fillRect(70, 345, 180, 40, TFT_BLACK); // Clear fuel level area with more space

            // Draw gas pump icon
            int iconX = 90;
            int iconY = 350;
            cruise_icon_color = TFT_WHITE; // Match fuel level text color
            png_xpos = iconX;
            png_ypos = iconY;

            tft.startWrite();
            int16_t rc = png.openFLASH((uint8_t *)gas_pump, sizeof(gas_pump), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
            tft.endWrite();

            // Draw fuel level text next to icon
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
            tft.setTextDatum(TL_DATUM);
            char fuelStr[20];
            sprintf(fuelStr, "%.1f l", data.fuel_level);
            tft.drawString(fuelStr, iconX + 40, 355);

            last_fuel_level = data.fuel_level;
        }

        // Reset text datum to default (top-left)
        tft.setTextDatum(TL_DATUM);

        last_center_value = value;
        last_center_mode = centerDataMode;
    }
}

void DisplayManager::drawOutsideTemp(VehicleData &data)
{
    // Below center: Outside temperature
    float outside_temp = data.outside_temp;

    if (outside_temp != last_outside_temp)
    {
        // Clear entire area including icon space
        tft.fillRect(90, 390, 140, 35, TFT_BLACK);

        // Check if we need to show snowflake icon (temp < 4°C)
        bool showSnowflake = (outside_temp < 4.0);

        if (showSnowflake)
        {
            // Render snowflake icon to the left of temperature
            int iconX = 100;
            int iconY = 394;

            cruise_icon_color = TFT_WHITE; // Snowflake is always white
            png_xpos = iconX;
            png_ypos = iconY;

            tft.startWrite();
            int16_t rc = png.openFLASH((uint8_t *)snowflake, sizeof(snowflake), pngDraw);
            if (rc == PNG_SUCCESS)
            {
                png.decode(NULL, 0);
            }
            tft.endWrite();
        }

        // Draw temperature text
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextDatum(TC_DATUM); // Top-center alignment

        char tempStr[15];
        sprintf(tempStr, "%.1f°C", outside_temp);
        // Adjust position based on whether snowflake is shown
        int textX = showSnowflake ? 175 : 160;
        tft.drawString(tempStr, textX, 400);
        tft.setTextDatum(TL_DATUM); // Reset to top-left

        last_outside_temp = outside_temp;
    }
}

void DisplayManager::drawCruiseControl(VehicleData &data)
{
    // Bottom left: Cruise control speed
    float cruise_speed = data.cruise_set_speed;

    if (cruise_speed != last_cruise_speed)
    {
        int iconX = 20;
        int iconY = 448; // Y position for 32x32 icon
        uint16_t color = cruise_speed > 0 ? TFT_WHITE : TFT_DARKGREY;

        // Clear the icon area with some padding to remove artifacts
        tft.fillRect(iconX - 1, iconY - 1, 34, 34, TFT_BLACK);

        // Set icon color and position for PNG rendering
        cruise_icon_color = color;
        png_xpos = iconX;
        png_ypos = iconY;

        // Render PNG icon
        tft.startWrite();
        int16_t rc = png.openFLASH((uint8_t *)cruise_control, sizeof(cruise_control), pngDraw);
        if (rc == PNG_SUCCESS)
        {
            png.decode(NULL, 0);
        }
        tft.endWrite();

        // Draw speed value using FlickerFreePrint
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setCursor(iconX + 40, 470);
        cruisePrint.setTextColor(color, TFT_BLACK);

        char cruiseStr[5];
        if (cruise_speed > 0)
        {
            sprintf(cruiseStr, "%3.0f", cruise_speed); // Fixed width for clean overwrite
        }
        else
        {
            sprintf(cruiseStr, "---");
        }
        cruisePrint.print(cruiseStr);

        last_cruise_speed = cruise_speed;
    }
}

void DisplayManager::drawTripOdometer(VehicleData &data)
{
    // Bottom right: Trip odometer
    if (abs(data.trip_distance - last_trip_distance) > 0.05)
    {
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);

        // Right-align by formatting with fixed width and positioning cursor to end at x=310
        // For FreeSans12pt7b, "9999.9 km" is approximately 100 pixels wide
        // Position cursor at 310 - 100 = 210 to right-align near screen edge (320 pixels wide)
        tft.setCursor(210, 470);

        tripPrint.setTextColor(TFT_WHITE, TFT_BLACK);
        char tripStr[20];
        sprintf(tripStr, "%6.1f km", data.trip_distance); // Fixed width: "9999.9 km"
        tripPrint.print(tripStr);

        last_trip_distance = data.trip_distance;
    }
}

void DisplayManager::cycleCenterDataUp()
{
    centerDataMode = (centerDataMode + 1) % NUM_CENTER_MODES;
    last_center_mode = -1; // Force mode change detection

    Serial.printf("Center data mode: %d\n", centerDataMode);
}

void DisplayManager::cycleCenterDataDown()
{
    centerDataMode = (centerDataMode - 1 + NUM_CENTER_MODES) % NUM_CENTER_MODES;
    last_center_mode = -1; // Force mode change detection

    Serial.printf("Center data mode: %d\n", centerDataMode);
}

// Menu control functions

void DisplayManager::toggleMenu()
{
    menuActive = !menuActive;

    if (menuActive)
    {
        menuSelection = 0;
        adjustingValue = false;
        clearScreen();
        menuNeedsRedraw = true;
        lastMenuSelection = -1;
        Serial.println("Menu opened");
    }
    else
    {
        adjustingValue = false;
        clearScreen();
        drawStaticElements();
        last_center_mode = -1;     // Force redraw
        last_hours = -1;           // Force redraw
        last_cruise_speed = -999;  // Force redraw
        last_trip_distance = -999; // Force redraw
        last_outside_temp = -999;  // Force redraw
        Serial.println("Menu closed");
    }
}

void DisplayManager::menuUp()
{
    if (!menuActive)
        return;

    if (adjustingValue)
    {
        // Adjusting a value
        if (menuSelection == 0)
        {
            // Brightness: increase by 10%
            int newBrightness = getBrightness() + 10;
            if (newBrightness > 100)
                newBrightness = 100;
            setBrightness(newBrightness);
            menuNeedsRedraw = true;
        }
        else if (menuSelection == 1)
        {
            // Time setting
            if (adjustingTimeField == 0)
            {
                // Hours
                tempHours = (tempHours + 1) % 24;
                menuNeedsRedraw = true;
            }
            else
            {
                // Minutes
                tempMinutes = (tempMinutes + 1) % 60;
                menuNeedsRedraw = true;
            }
        }
    }
    else
    {
        // Navigate menu
        menuSelection = (menuSelection - 1 + NUM_MENU_ITEMS) % NUM_MENU_ITEMS;
        menuNeedsRedraw = true;
        Serial.printf("Menu selection: %d\n", menuSelection);
    }
}

void DisplayManager::menuDown()
{
    if (!menuActive)
        return;

    if (adjustingValue)
    {
        // Adjusting a value
        if (menuSelection == 0)
        {
            // Brightness: decrease by 10%
            int newBrightness = getBrightness() - 10;
            if (newBrightness < 10)
                newBrightness = 10;
            setBrightness(newBrightness);
            menuNeedsRedraw = true;
        }
        else if (menuSelection == 1)
        {
            // Time setting
            if (adjustingTimeField == 0)
            {
                // Hours
                tempHours = (tempHours - 1 + 24) % 24;
                menuNeedsRedraw = true;
            }
            else
            {
                // Minutes
                tempMinutes = (tempMinutes - 1 + 60) % 60;
                menuNeedsRedraw = true;
            }
        }
    }
    else
    {
        // Navigate menu
        menuSelection = (menuSelection + 1) % NUM_MENU_ITEMS;
        menuNeedsRedraw = true;
        Serial.printf("Menu selection: %d\n", menuSelection);
    }
}

void DisplayManager::menuConfirm()
{
    if (!menuActive)
        return;

    if (adjustingValue)
    {
        // Finish adjusting
        if (menuSelection == 1)
        {
            // Time setting - switch between hours and minutes, or confirm
            if (adjustingTimeField == 0)
            {
                adjustingTimeField = 1; // Move to minutes
                menuNeedsRedraw = true;
                Serial.println("Now adjusting minutes");
            }
            else
            {
                // Confirm and set time
                setTime(tempHours, tempMinutes);
                adjustingValue = false;
                adjustingTimeField = 0;
                menuNeedsRedraw = true;
                Serial.printf("Time set to %02d:%02d\n", tempHours, tempMinutes);
            }
        }
        else
        {
            // Brightness - just exit adjustment mode
            adjustingValue = false;
            menuNeedsRedraw = true;
            Serial.println("Brightness confirmed");
        }
    }
    else
    {
        // Start adjusting selected item
        adjustingValue = true;
        menuNeedsRedraw = true;

        if (menuSelection == 1)
        {
            // Initialize time setting with current time
            unsigned long seconds = (millis() + timeSetMillis) / 1000;
            tempHours = (seconds / 3600) % 24;
            tempMinutes = (seconds / 60) % 60;
            adjustingTimeField = 0; // Start with hours
            Serial.println("Started adjusting time (hours)");
        }
        else
        {
            Serial.println("Started adjusting brightness");
        }
    }
}

void DisplayManager::clearScreen()
{
    tft.fillScreen(TFT_BLACK);
}

void DisplayManager::drawMenu()
{
    // Check if we need to redraw
    int currentBrightness = getBrightness();
    bool selectionChanged = (menuSelection != lastMenuSelection);
    bool adjustingChanged = (adjustingValue != lastAdjustingValue);
    bool timeFieldChanged = (adjustingTimeField != lastAdjustingTimeField);
    bool hoursChanged = (tempHours != lastTempHours);
    bool minutesChanged = (tempMinutes != lastTempMinutes);
    bool brightnessChanged = (currentBrightness != lastBrightnessMenu);

    bool anyChange = selectionChanged || adjustingChanged || timeFieldChanged ||
                     hoursChanged || minutesChanged || brightnessChanged || menuNeedsRedraw;

    if (!anyChange)
    {
        return; // Nothing changed, don't redraw
    }

    // Only clear and redraw title/divider on first draw
    if (menuNeedsRedraw)
    {
        tft.fillScreen(TFT_BLACK);

        // Menu title
        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextDatum(TC_DATUM);
        tft.drawString("Einstellungen", 160, 30);

        // Divider
        tft.drawFastHLine(10, 60, 300, TFT_DARKGREY);

        // Draw both items completely on first draw
        selectionChanged = true;
        brightnessChanged = true;
    }

    int yPos = 105; // Starting Y position (moved up slightly)

    // ===== Item 0: Brightness =====
    bool item0NeedsUpdate = selectionChanged || brightnessChanged || menuNeedsRedraw ||
                            (adjustingChanged && menuSelection == 0);

    if (item0NeedsUpdate)
    {
        // Clear only if selection changed or first draw
        if (selectionChanged || menuNeedsRedraw)
        {
            tft.fillRect(15, yPos - 20, 290, 50, TFT_BLACK);

            // Draw selection box if this item is selected
            if (menuSelection == 0 && !adjustingValue)
            {
                tft.drawRect(15, yPos - 20, 290, 50, TFT_WHITE);
                tft.drawRect(16, yPos - 19, 288, 48, TFT_WHITE);
            }

            // Draw label (only when redrawing item)
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TL_DATUM);
            tft.drawString("Helligkeit", 30, yPos);
        }

        // Update brightness value using FlickerFreePrint
        if (brightnessChanged || (adjustingChanged && menuSelection == 0) || menuNeedsRedraw || selectionChanged)
        {
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(220, yPos);

            char brightStr[20];
            sprintf(brightStr, "%4d%%", currentBrightness); // Fixed width for clean overwrite

            if (adjustingValue && menuSelection == 0)
            {
                menuBrightnessPrint.setTextColor(TFT_GREEN, TFT_BLACK);
            }
            else
            {
                menuBrightnessPrint.setTextColor(TFT_WHITE, TFT_BLACK);
            }
            menuBrightnessPrint.print(brightStr);
        }
    }

    yPos += 70;

    // ===== Item 1: Time =====
    bool item1NeedsUpdate = selectionChanged || hoursChanged || minutesChanged || menuNeedsRedraw ||
                            (adjustingChanged && menuSelection == 1) ||
                            (timeFieldChanged && menuSelection == 1);

    if (item1NeedsUpdate)
    {
        // Clear only if selection changed or first draw
        if (selectionChanged || menuNeedsRedraw)
        {
            tft.fillRect(15, yPos - 20, 290, 50, TFT_BLACK);

            // Draw selection box if this item is selected
            if (menuSelection == 1 && !adjustingValue)
            {
                tft.drawRect(15, yPos - 20, 290, 50, TFT_WHITE);
                tft.drawRect(16, yPos - 19, 288, 48, TFT_WHITE);
            }

            // Draw label (only when redrawing item)
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            tft.setTextDatum(TL_DATUM);
            tft.drawString("Uhrzeit", 30, yPos);
        }

        // Update time value using FlickerFreePrint
        if (hoursChanged || minutesChanged || (adjustingChanged && menuSelection == 1) ||
            (timeFieldChanged && menuSelection == 1) || menuNeedsRedraw || selectionChanged)
        {

            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(220, yPos);

            char timeStr[20];
            if (adjustingValue && menuSelection == 1)
            {
                sprintf(timeStr, "%02d:%02d", tempHours, tempMinutes);
                menuTimePrint.setTextColor(TFT_GREEN, TFT_BLACK);
                menuTimePrint.print(timeStr);

                // Underline the field being adjusted - clear area first
                tft.fillRect(220, yPos + 15, 65, 3, TFT_BLACK); // Clear underline area
                int underlineX = (adjustingTimeField == 0) ? 220 : 248;
                tft.drawFastHLine(underlineX, yPos + 17, 24, TFT_GREEN);
            }
            else
            {
                unsigned long seconds = (millis() + timeSetMillis) / 1000;
                int hours = (seconds / 3600) % 24;
                int minutes = (seconds / 60) % 60;
                sprintf(timeStr, "%02d:%02d", hours, minutes);
                menuTimePrint.setTextColor(TFT_WHITE, TFT_BLACK);
                menuTimePrint.print(timeStr);

                // Clear underline area when not adjusting
                if (adjustingChanged || menuNeedsRedraw)
                {
                    tft.fillRect(220, yPos + 15, 65, 3, TFT_BLACK);
                }
            }
        }
    }

    // Reset text formatting
    tft.setTextDatum(TL_DATUM);

    // Update state tracking
    lastMenuSelection = menuSelection;
    lastAdjustingValue = adjustingValue;
    lastAdjustingTimeField = adjustingTimeField;
    lastTempHours = tempHours;
    lastTempMinutes = tempMinutes;
    lastBrightnessMenu = currentBrightness;
    menuNeedsRedraw = false;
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