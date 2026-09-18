#include "display_manager.h"

#include "fonts/Icons18.h"
#include "fonts/Icons24.h"
#include "fonts/Roboto14.h"
#include "fonts/Roboto16.h"
#include "fonts/FreeSans24.h"

#define ICONS18FONT &Icons18pt7b
#define ICONS24FONT &Icons24pt7b
#define ROBOTO14FONT &__Roboto_Regular14pt8b
#define ROBOTO16FONT &Roboto_Regular16pt8b
#define FREESANS24FONT &NewFreeSans24pt7b

void DisplayManager::drawStaticElements()
{
    tft.drawFastHLine(10, 70, 300, COLOR_DIVIDER);
    tft.drawFastHLine(10, 385, 300, COLOR_DIVIDER);
    tft.drawFastHLine(10, 435, 300, COLOR_DIVIDER);
}

void DisplayManager::drawWarnings(VehicleData &data)
{
    struct WarningDef
    {
        bool active;
        uint8_t icon;
        uint16_t color;
    };
    WarningDef warnings[] = {
        {data.warning_washer_fluid, 0x2E, COLOR_CAUTION},
        {data.warning_low_fuel, 0x21, COLOR_CAUTION},
        {data.warning_coolant, 0x22, COLOR_WARNING},
        {data.coolant_temp > 110.0f, 0x2B, COLOR_WARNING},
        {data.warning_oil_pressure, 0x26, COLOR_WARNING},
    };
    const int numWarnings = sizeof(warnings) / sizeof(warnings[0]);

    uint8_t newMask = 0;
    int activeCount = 0;
    for (int i = 0; i < numWarnings; i++)
    {
        if (warnings[i].active)
        {
            newMask |= (1 << i);
            activeCount++;
        }
    }

    if (newMask == lastWarningMask)
    {
        return;
    }

    const int warnY = 25;
    const int warnBaseline = warnY + 30;
    const int iconSpacing = 50;
    const int rightAnchor = 260;
    const int clockBoundary = 110;

    int leftmostX = (activeCount > 0) ? (rightAnchor - (activeCount - 1) * iconSpacing) : rightAnchor;
    bool newHideClock = (activeCount > 0) && (leftmostX < clockBoundary);
    bool clockVisibilityChanged = (newHideClock != warningsHideClock);
    warningsHideClock = newHideClock;
    lastWarningMask = newMask;

    if (warningsHideClock || (clockVisibilityChanged && !warningsHideClock))
    {
        tft.fillRect(0, 0, 320, 70, COLOR_BG);
        if (!warningsHideClock)
        {
            last_hours = -1;
            last_minutes = -1;
        }
    }
    else
    {
        tft.fillRect(clockBoundary, 0, 320 - clockBoundary, 70, COLOR_BG);
    }

    int x = rightAnchor;
    for (int i = numWarnings - 1; i >= 0; i--)
    {
        if (!warnings[i].active)
        {
            continue;
        }
        tft.setTextColor(warnings[i].color, COLOR_BG);
        tft.setFreeFont(ICONS24FONT);
        tft.setCursor(x, warnBaseline);
        tft.print((char)warnings[i].icon);
        x -= iconSpacing;
    }

    tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
}

void DisplayManager::drawTime()
{
    if (warningsHideClock)
    {
        return;
    }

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

void DisplayManager::drawOutsideTemp(VehicleData &data)
{
    float outsideTemp = data.outside_temp;

    if (outsideTemp != last_outside_temp)
    {
        tft.fillRect(90, 390, 170, 35, COLOR_BG);

        bool showSnowflake = (outsideTemp <= 4.0);

        if (showSnowflake)
        {
            int iconX = 100;
            int iconY = 394;

            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(iconX, iconY + 30);
            tft.printf("\u002A");
        }

        tft.setFreeFont(ROBOTO16FONT);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        tft.setTextDatum(TC_DATUM);

        char tempStr[15];
        if (outsideTemp > 50.0)
        {
            sprintf(tempStr, "--");
        }
        else
        {
            sprintf(tempStr, "%.1f°C", outsideTemp);
        }
        int textX = showSnowflake ? 175 : 160;
        tft.drawString(tempStr, textX, 397);
        tft.setTextDatum(TL_DATUM);

        last_outside_temp = outsideTemp;
    }
}

void DisplayManager::drawCruiseControl(VehicleData &data)
{
    if (centerPageIndex != (int)CenterPage::Speed)
    {
        return;
    }
    const int slotX = 12;
    const int slotY = 336;
    const int slotW = 180;
    const int slotH = 42;

    float cruiseSpeed = data.cruise_set_speed;
    int cruiseStatus = data.cruise_control_status;
    bool cruiseMainSwitchOn = data.cruise_main_switch_on;
    bool cruiseEnabled = (cruiseStatus != 0);
    bool needsRedraw = (fabsf(cruiseSpeed - last_cruise_speed) > 0.1f) ||
                       (cruiseStatus != last_cruise_status) ||
                       (cruiseMainSwitchOn != last_cruise_main_switch_on);

    if (!needsRedraw)
    {
        return;
    }

    const int iconX = 18;
    const int iconBaseline = 367;
    const int textX = cruiseSpeed >= 100 ? 55 : 50;
    const int textBaseline = 366;

    tft.fillRect(slotX, slotY, slotW, slotH, COLOR_BG);

    if (!cruiseMainSwitchOn || cruiseSpeed <= 0.5f)
    {
        last_cruise_speed = cruiseSpeed;
        last_cruise_status = cruiseStatus;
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
    sprintf(cruiseStr, "%3.0f", cruiseSpeed * multiplier);

    cruisePrint.print(cruiseStr);

    last_cruise_speed = cruiseSpeed;
    last_cruise_status = cruiseStatus;
    last_cruise_main_switch_on = cruiseMainSwitchOn;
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
    if (abs(data.trip2.distance - last_trip_distance) > 0.05)
    {
        tft.setFreeFont(ROBOTO16FONT);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);

        char tripStr[20];
        sprintf(tripStr, "%.1f", data.trip2.distance);

        int cursorX = 210;
        if (data.trip2.distance < 10.0)
        {
            cursorX += 54;
        }
        else if (data.trip2.distance < 100.0)
        {
            cursorX += 36;
        }
        else if (data.trip2.distance < 1000.0)
        {
            cursorX += 18;
        }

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
    drawTime();
    drawCarVisualization(data);
    drawOdometer(data);
    drawTripOdometer(data);
}

DisplayManager::CenterPage DisplayManager::getCenterPage() const
{
    static constexpr CenterPage kOrder[NUM_CENTER_PAGES] = {
        CenterPage::Speed,
        CenterPage::DistanceToEmpty,
        CenterPage::Consumption,
        CenterPage::AvgSpeedAndTime,
        CenterPage::Sensors,
    };
    return kOrder[centerPageIndex % NUM_CENTER_PAGES];
}

void DisplayManager::drawCenterData(VehicleData &data)
{
    float value = 0;
    const char *label = "";
    const char *unit = "";
    CenterPage mode = getCenterPage();

    switch (mode)
    {
    case CenterPage::Speed:
        value = data.displayed_speed;
        if (last_center_mode == (int)CenterPage::Speed && last_center_value >= 0)
        {
            float shown = roundf(last_center_value);
            if (fabsf(value - shown) < 1.0f)
            {
                value = shown;
            }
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
    case CenterPage::Sensors:
        break;
    case CenterPage::AvgSpeedAndTime:
        break;
    }

    if (mode == CenterPage::Consumption)
    {
        const TripData &currentTrip = (selectedTripForDisplay == 1) ? data.trip1 : data.trip2;

        bool modeChanged = ((int)mode != last_center_mode);
        bool tripChanged = (selectedTripForDisplay != last_selected_trip);
        bool instantChanged = abs(data.instant_consumption - last_instant_consumption) > 0.1;
        bool avgChanged = abs(currentTrip.average_consumption - last_average_consumption) > 0.1;

        bool isIdleMode = (data.instant_consumption < 0);
        bool lastIsIdleMode = (last_instant_consumption < 0);
        bool idleModeChanged = (isIdleMode != lastIsIdleMode);
        const char *unitText = isIdleMode ? "l/h" : "l/100km";

        if (modeChanged || tripChanged || instantChanged || avgChanged || idleModeChanged)
        {
            if (modeChanged || tripChanged)
            {
                tft.fillRect(0, 75, 320, 310, COLOR_BG);
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(TC_DATUM);
                tft.drawString("Verbrauch", 160, 110);

                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
                tft.setTextDatum(TL_DATUM);
                char tripIndicator[2];
                sprintf(tripIndicator, "%d", selectedTripForDisplay);
                tft.drawString(tripIndicator, 40, 110);

                tft.setTextDatum(TL_DATUM);
            }

            int avgY = 200;
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, avgY + 2);
                tft.printf("\u0029");
            }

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

            int instantY = 320;
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, instantY + 4);
                tft.printf("\u0024");
            }

            if (modeChanged || tripChanged || instantChanged)
            {
                char instantStr[20];
                tft.setFreeFont(FREESANS24FONT);

                float displayValue = data.instant_consumption;
                if (displayValue < 0)
                {
                    displayValue = -displayValue;
                }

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

            if (modeChanged || tripChanged || idleModeChanged)
            {
                tft.fillRect(60, 338, 200, 28, COLOR_BG);
                tft.setFreeFont(ROBOTO14FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(MC_DATUM);
                tft.drawString(unitText, 160, 350);
                tft.setTextDatum(TL_DATUM);
            }

            last_instant_consumption = data.instant_consumption;
            last_average_consumption = currentTrip.average_consumption;
            last_selected_trip = selectedTripForDisplay;
            last_center_mode = (int)mode;
            tft.setTextDatum(TL_DATUM);
        }

        return;
    }

    if (mode == CenterPage::Sensors)
    {
        bool modeChanged = ((int)mode != last_center_mode);
        bool coolantChanged = abs(data.coolant_temp - last_coolant_temp) > 0.5;
        bool oilChanged = abs(data.oil_temp - last_oil_temp) > 0.5;
        bool batteryChanged = abs(data.can_wake_voltage - last_battery_voltage) > 0.1;

        if (modeChanged || coolantChanged || oilChanged || batteryChanged)
        {
            if (modeChanged)
            {
                tft.fillRect(10, 75, 300, 310, COLOR_BG);
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(TC_DATUM);
                tft.drawString("Sensoren", 160, 110);

                tft.setFreeFont(ROBOTO14FONT);
                tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
                tft.drawString("OK: Einstellungen", 160, 327);
                tft.drawString("OK lang: Hinweise", 160, 351);
                tft.setTextDatum(TL_DATUM);
            }

            int coolantY = 190;
            if (modeChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, coolantY + 4);
                tft.printf("\u002B");
            }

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

            int oilY = 260;
            if (modeChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, oilY + 2);
                tft.printf("\u0026");
            }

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

            int batteryY = 330;
            if (modeChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(70, batteryY + 4);
                tft.printf("\u0034");
            }

            if (modeChanged || batteryChanged)
            {
                char batteryStr[20];
                tft.setFreeFont(FREESANS24FONT);

                if (data.can_wake_voltage <= 0.05)
                {
                    sprintf(batteryStr, "-- V");
                }
                else
                {
                    sprintf(batteryStr, "%.1f V", data.can_wake_voltage);
                }

                tft.setCursor(130, batteryY);
                batteryVoltagePrint.print(batteryStr);
            }

            last_coolant_temp = data.coolant_temp;
            last_oil_temp = data.oil_temp;
            last_battery_voltage = data.can_wake_voltage;
            last_center_mode = (int)mode;
            tft.setTextDatum(TL_DATUM);
        }

        return;
    }

    if (mode == CenterPage::AvgSpeedAndTime)
    {
        const TripData &currentTrip = (selectedTripForDisplay == 1) ? data.trip1 : data.trip2;

        bool modeChanged = ((int)mode != last_center_mode);
        bool tripChanged = (selectedTripForDisplay != last_selected_trip);
        bool timeChanged = (currentTrip.time_driven != last_time_driven);

        bool avgSpeedChanged = abs(currentTrip.average_speed - last_average_speed) > 0.5;
        unsigned long currentTime = millis();
        if (!modeChanged && !tripChanged && (currentTime - last_avg_speed_update < 10000))
        {
            avgSpeedChanged = false;
        }
        else if (avgSpeedChanged || modeChanged || tripChanged)
        {
            last_avg_speed_update = currentTime;
        }

        if (modeChanged || tripChanged || avgSpeedChanged || timeChanged)
        {
            if (modeChanged || tripChanged)
            {
                tft.fillRect(10, 75, 300, 310, COLOR_BG);
                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setTextDatum(TC_DATUM);
                tft.drawString("Übersicht", 160, 110);

                tft.setFreeFont(&__Roboto_Regular14pt8b);
                tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
                tft.setTextDatum(TL_DATUM);
                char tripIndicator[2];
                sprintf(tripIndicator, "%d", selectedTripForDisplay);
                tft.drawString(tripIndicator, 40, 110);
                tft.setTextDatum(TL_DATUM);

                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setFreeFont(&FreeSans18pt7b);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setFreeFont(&FreeSans18pt7b);
            }

            int avgSpeedY = 200;
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(60, avgSpeedY + 4);
                tft.printf("\u0029");
            }

            if (modeChanged || tripChanged || avgSpeedChanged)
            {
                char avgSpeedStr[20];
                tft.setFreeFont(FREESANS24FONT);
                sprintf(avgSpeedStr, "%.0f km/h", currentTrip.average_speed);
                tft.setCursor(120, avgSpeedY);
                avgSpeedPrint.print(avgSpeedStr);
            }

            int timeY = 320;
            if (modeChanged || tripChanged)
            {
                tft.setFreeFont(ICONS24FONT);
                tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
                tft.setCursor(60, timeY + 2);
                tft.printf("\u0024");
            }

            if (modeChanged || tripChanged || timeChanged)
            {
                uint32_t hours = currentTrip.time_driven / 3600;
                uint32_t minutes = (currentTrip.time_driven % 3600) / 60;

                char timeStr[20];
                tft.setFreeFont(FREESANS24FONT);
                sprintf(timeStr, "%u:%02u h", hours, minutes);
                tft.setCursor(120, timeY);
                timeDrivenPrint.print(timeStr);
            }

            last_average_speed = currentTrip.average_speed;
            last_time_driven = currentTrip.time_driven;
            last_selected_trip = selectedTripForDisplay;
            last_center_mode = (int)mode;
            tft.setTextDatum(TL_DATUM);
        }

        return;
    }

    bool modeChanged = ((int)mode != last_center_mode);
    bool valueChanged = abs(value - last_center_value) > 0.5;
    bool fuelChanged = (mode == CenterPage::DistanceToEmpty) && (abs(data.fuel_level - last_fuel_level) > 0.5);
    bool dteValidChanged = (mode == CenterPage::DistanceToEmpty) && (data.distance_to_empty_valid != last_dte_valid);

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
        if (modeChanged)
        {
            tft.fillRect(10, 75, 300, 310, COLOR_BG);
        }

        if (modeChanged)
        {
            tft.setFreeFont(&__Roboto_Regular14pt8b);
            tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
            tft.setTextDatum(TC_DATUM);
            tft.drawString(label, 160, 110);
        }

        tft.setFreeFont(NULL);
        tft.setTextFont(8);
        tft.setTextSize(1);
        tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
        tft.setTextDatum(MC_DATUM);

        char tempStr[10];
        char valueStr[10];
        int leftPad = 0;
        int rightPad = 0;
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
            sprintf(tempStr, "%.0f", value);
            int len = strlen(tempStr);
            int totalPad = 5 - len;
            leftPad = totalPad / 2;
            rightPad = totalPad - leftPad;
            sprintf(valueStr, "%*s%s%*s", leftPad, "", tempStr, rightPad, "");
        }
        else
        {
            sprintf(tempStr, "%.1f", value);
            int len = strlen(tempStr);
            int totalPad = 6 - len;
            leftPad = totalPad / 2;
            rightPad = totalPad - leftPad;
            sprintf(valueStr, "%*s%s%*s", leftPad, "", tempStr, rightPad, "");
        }

        int totalW = tft.textWidth(valueStr);
        int digitW = tft.textWidth(tempStr);
        char leftPadStr[10] = {};
        if (leftPad > 0)
        {
            memset(leftPadStr, ' ', leftPad);
        }
        int leftPadW = tft.textWidth(leftPadStr);
        int drawX = 160 + (totalW - 2 * leftPadW - digitW) / 2;

        tft.drawString(valueStr, drawX, 215);

        tft.setTextSize(1);
        tft.setTextDatum(TL_DATUM);

        if (modeChanged)
        {
            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextColor(COLOR_TEXT_PRIMARY, COLOR_BG);
            tft.setTextDatum(TC_DATUM);
            tft.drawString(unit, 160, 300);
        }

        if (mode == CenterPage::DistanceToEmpty && (modeChanged || fuelChanged))
        {
            tft.fillRect(70, 345, 180, 40, COLOR_BG);

            int iconX = 100;
            int iconY = 365;
            tft.setFreeFont(ICONS18FONT);
            tft.setCursor(iconX, iconY + 9);
            tft.printf("\u0021");

            tft.setFreeFont(&FreeSans12pt7b);
            tft.setTextDatum(TL_DATUM);
            char fuelStr[20];
            sprintf(fuelStr, "%.1f l", data.fuel_level);
            tft.drawString(fuelStr, iconX + 41, 350);

            last_fuel_level = data.fuel_level;
        }

        tft.setTextDatum(TL_DATUM);

        last_center_value = value;
        last_center_mode = (int)mode;
        if (mode == CenterPage::DistanceToEmpty)
        {
            last_dte_valid = data.distance_to_empty_valid;
        }
    }
}

void DisplayManager::cycleCenterDataUp()
{
    if (notificationsActive)
    {
        if (notifViewIndex > 0)
        {
            notifViewIndex--;
            lastNotifViewIndex = -1;
        }
        return;
    }
    centerPageIndex = (centerPageIndex + 1) % NUM_CENTER_PAGES;
    last_center_mode = -1;

    Serial.printf("Center page index: %u\n", centerPageIndex);
}

void DisplayManager::cycleCenterDataDown()
{
    if (notificationsActive)
    {
        if (notifViewIndex < notifLogCount - 1)
        {
            notifViewIndex++;
            lastNotifViewIndex = -1;
        }
        return;
    }
    centerPageIndex = (centerPageIndex + NUM_CENTER_PAGES - 1) % NUM_CENTER_PAGES;
    last_center_mode = -1;

    Serial.printf("Center page index: %u\n", centerPageIndex);
}

void DisplayManager::cycleTripDisplay()
{
    selectedTripForDisplay = (selectedTripForDisplay == 1) ? 2 : 1;
    last_center_mode = -1;

    Serial.printf("Cycle trip display → Trip %d\n", selectedTripForDisplay);
}