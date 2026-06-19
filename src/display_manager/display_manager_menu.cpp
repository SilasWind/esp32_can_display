#include "display_manager.h"

#include <Preferences.h>

void DisplayManager::setDayBrightness(int level)
{
    if (level < 5)
        level = 5;
    if (level > 100)
        level = 100;

    dayBrightness = (level * 255) / 100;

    Preferences prefs;
    prefs.begin("display", false);
    prefs.putUInt("dayBright", dayBrightness);
    prefs.end();

    Serial.printf("Day brightness set to %d%% (%d/255) and saved to NVS\n", level, dayBrightness);
}

void DisplayManager::setNightBrightness(int level)
{
    if (level < 5)
        level = 5;
    if (level > 100)
        level = 100;

    nightBrightness = (level * 255) / 100;

    Preferences prefs;
    prefs.begin("display", false);
    prefs.putUInt("nightBright", nightBrightness);
    prefs.end();

    Serial.printf("Night brightness set to %d%% (%d/255) and saved to NVS\n", level, nightBrightness);
}

void DisplayManager::toggleMenu()
{
    if (notificationsActive)
    {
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
        lastWarningMask = 0xFF;
        last_warning_brake = 255;
        last_coolant_temp = -999;
        last_oil_temp = -999;
        last_instant_consumption = -999;
        last_average_consumption = -999;
    }
    else
    {
        if (notifLogCount > 0)
        {
            notificationsActive = true;
            notifViewIndex = 0;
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

    if (menuSelection == 0)
    {
        int pct = getDayBrightness();
        pct += 5;
        if (pct > 100)
            pct = 100;
        setDayBrightness(pct);
        if (!lastLowBeamState)
        {
            brightness = dayBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 1)
    {
        int pct = getNightBrightness();
        pct += 5;
        if (pct > 100)
            pct = 100;
        setNightBrightness(pct);
        if (lastLowBeamState)
        {
            brightness = nightBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 2)
    {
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

    if (menuSelection == 0)
    {
        int pct = getDayBrightness();
        pct -= 5;
        if (pct < 5)
            pct = 5;
        setDayBrightness(pct);
        if (!lastLowBeamState)
        {
            brightness = dayBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 1)
    {
        int pct = getNightBrightness();
        pct -= 5;
        if (pct < 5)
            pct = 5;
        setNightBrightness(pct);
        if (lastLowBeamState)
        {
            brightness = nightBrightness;
            ledcWrite(PWM_CHANNEL, brightness);
        }
    }
    else if (menuSelection == 2)
    {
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
        adjustingValue = true;

        if (menuSelection == 2)
        {
            adjustingTimeField = 0;
            unsigned long seconds = (millis() + timeSetMillis) / 1000;
            tempHours = (seconds / 3600) % 24;
            tempMinutes = (seconds / 60) % 60;
        }
        return;
    }

    if (menuSelection == 0 || menuSelection == 1)
    {
        adjustingValue = false;
    }
    else if (menuSelection == 2)
    {
        if (adjustingTimeField == 0)
        {
            adjustingTimeField = 1;
        }
        else
        {
            setTime(tempHours, tempMinutes);
            adjustingValue = false;
            adjustingTimeField = 0;
        }
    }
}

void DisplayManager::drawMenu()
{
    const int screenW = 320;
    const int headerH = 60;
    const int listX = 10;
    const int listW = 300;
    const int rowH = 72;
    const int row0Y = 110;
    const int rowGap = 10;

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

        tft.fillRect(listX, y, listW, rowH, bg);
        tft.drawFastHLine(listX, y + rowH, listW, COLOR_DIVIDER);

        tft.setFreeFont(&FreeSans12pt7b);
        tft.setTextColor(fg, bg);
        tft.setTextDatum(TL_DATUM);

        if (idx == 0)
        {
            tft.setCursor(listX + 12, y + 28);
            tft.print("Tag-Helligkeit");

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

            int h = adjustingValue && menuSelection == 2 ? tempHours : ((int)(((millis() + timeSetMillis) / 1000) / 3600) % 24);
            int m = adjustingValue && menuSelection == 2 ? tempMinutes : ((int)(((millis() + timeSetMillis) / 1000) / 60) % 60);
            char buf[8];
            sprintf(buf, "%02d:%02d", h, m);

            tft.setFreeFont(&FreeSans12pt7b);
            tft.setCursor(listX + 215, y + 28);
            uint16_t valFg = (adjustingValue && menuSelection == 2) ? COLOR_CAUTION : fg;
            menuTimePrint.setTextColor(valFg, bg);
            menuTimePrint.print(buf);

            if (adjustingValue && menuSelection == 2)
            {
                const int fieldW = 28;
                const int hoursFieldX = listX + 212;
                const int minsFieldX = listX + 212 + 34;
                const int underlineY = y + 54;

                tft.fillRect(hoursFieldX, underlineY - 2, fieldW, 4, bg);
                tft.fillRect(minsFieldX, underlineY - 2, fieldW, 4, bg);

                uint16_t activeColor = COLOR_CAUTION;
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

    if (menuNeedsRedraw)
    {
        clearScreen();
        drawHeader();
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

    if (menuSelection != lastMenuSelection)
    {
        if (lastMenuSelection >= 0 && lastMenuSelection < NUM_MENU_ITEMS)
            drawRow(lastMenuSelection, false);
        drawRow(menuSelection, true);
        lastMenuSelection = menuSelection;
    }

    if (adjustingValue != lastAdjustingValue)
    {
        drawRow(menuSelection, true);
        lastAdjustingValue = adjustingValue;
        lastAdjustingTimeField = adjustingTimeField;
        lastTempHours = tempHours;
        lastTempMinutes = tempMinutes;
        lastBrightnessMenu = getDayBrightness();
        return;
    }

    if (menuSelection == 0)
    {
        int pct = getDayBrightness();
        if (pct != lastBrightnessMenu)
        {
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

    if (menuSelection == 1)
    {
        int pct = getNightBrightness();
        if (pct != lastBrightnessMenu)
        {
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

    if (menuSelection == 2)
    {
        bool timeChanged = (tempHours != lastTempHours) || (tempMinutes != lastTempMinutes);
        bool fieldChanged = (adjustingTimeField != lastAdjustingTimeField);
        if ((adjustingValue && (timeChanged || fieldChanged)) || (!adjustingValue && fieldChanged))
        {
            int y = rowYFor(2);
            bool selected = (menuSelection == 2);
            uint16_t bg = selected ? COLOR_HIGHLIGHT_BG : COLOR_BG;
            uint16_t fg = COLOR_TEXT_PRIMARY;
            uint16_t valFg = adjustingValue ? COLOR_CAUTION : fg;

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

                tft.fillRect(hoursFieldX, underlineY - 2, fieldW, 4, bg);
                tft.fillRect(minsFieldX, underlineY - 2, fieldW, 4, bg);

                uint16_t activeColor = COLOR_CAUTION;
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
    unsigned long desiredSeconds = (hours * 3600) + (minutes * 60);
    timeSetMillis = (desiredSeconds * 1000) - millis();
    last_hours = -1;
    last_minutes = -1;
}