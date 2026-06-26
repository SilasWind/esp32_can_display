#include "display_manager.h"

#include "fonts/Icons32.h"
#include "fonts/Roboto14.h"

#define ICONS32FONT &Icons32pt7b
#define ROBOTO14FONT &__Roboto_Regular14pt8b

namespace
{
    void clampNotificationViewIndex(uint8_t notifLogCount, uint8_t &notifViewIndex)
    {
        if (notifLogCount == 0)
        {
            notifViewIndex = 0;
        }
        else if (notifViewIndex >= notifLogCount)
        {
            notifViewIndex = notifLogCount - 1;
        }
    }

    void removeNotificationAt(char notifLog[][48], uint8_t &notifLogCount, uint8_t &notifViewIndex,
                              int &lastNotifViewIndex, int index)
    {
        if ((uint8_t)index < notifLogCount - 1)
        {
            memmove(notifLog[index], notifLog[index + 1],
                    (notifLogCount - index - 1) * sizeof(notifLog[0]));
        }

        notifLogCount--;
        clampNotificationViewIndex(notifLogCount, notifViewIndex);
        lastNotifViewIndex = -1;
    }

    void appendNotification(char notifLog[][48], uint8_t capacity, uint8_t &notifLogCount,
                            int &lastNotifViewIndex, const char *entry)
    {
        if (notifLogCount == capacity)
        {
            memmove(notifLog, notifLog + 1, (capacity - 1) * sizeof(notifLog[0]));
            notifLogCount--;
        }

        memcpy(notifLog[notifLogCount], entry, 48);
        notifLogCount++;
        lastNotifViewIndex = -1;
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

            appendNotification(notifLog, NOTIF_LOG_SIZE, notifLogCount, lastNotifViewIndex, buf);
            return;
        }

        if (foundIndex < 0)
            return;

        removeNotificationAt(notifLog, notifLogCount, notifViewIndex, lastNotifViewIndex, foundIndex);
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

            removeNotificationAt(notifLog, notifLogCount, notifViewIndex, lastNotifViewIndex, foundIndex);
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

        appendNotification(notifLog, NOTIF_LOG_SIZE, notifLogCount, lastNotifViewIndex, buf);
    };

    auto enqueue = [&](char icon, bool warnColor, const char *msg)
    {
        char buf[48];
        buildNotification(buf, icon, warnColor, msg);

        if (twqCount < TEXT_WARNING_QUEUE_SIZE)
        {
            memcpy(textWarningQueue[twqTail], buf, 48);
            twqTail = (twqTail + 1) % TEXT_WARNING_QUEUE_SIZE;
            twqCount++;
            if (twqCount == 1)
            {
                twqShowTime = millis();
            }
        }
    };

    bool motortextCombined = data.warning_motortext1 || data.warning_motortext2;
    bool driverSeatbeltWarning = !data.seatbelt_driver_fastened && data.speed > 20.0f;
    bool passengerSeatbeltWarning = data.passenger_seat_occupied &&
                                    !data.seatbelt_passenger_fastened &&
                                    data.speed > 20.0f;
    bool brakeFaultWarning = (data.warning_brake == 1 || data.warning_brake == 3);
    bool handbrakeMovingWarning = data.warning_handbrake && data.speed > 5.0f;
    bool coolantOverheat = (data.coolant_temp > 110.0f);
    bool brakeFluidWarning = data.warning_brake_fluid_high;
    bool brakePadWearWarning = data.warning_brake_pad_wear_high;

    if (data.warning_oil_pressure && !prev_warning_oil_pressure)
        enqueue(0x26, true, "STOP!\nÖldruck zu niedrig!");
    if (data.warning_oil_temp_sensor_fault && !prev_warning_oil_temp_sensor_fault)
        enqueue(0x26, false, "Ölsensor defekt.");
    if (data.warning_coolant && !prev_warning_coolant)
        enqueue(0x22, true, "STOP!\nKühlmittelstand prüfen!");
    if (coolantOverheat && !prev_coolant_overheat)
        enqueue(0x2B, true, "STOP!\nMotor überhitzt!");
    if (data.warning_low_fuel && !prev_warning_low_fuel)
    {
        char fuelMsg[48];
        snprintf(fuelMsg, sizeof(fuelMsg), "Bitte tanken.\nReichweite: %.0f km.", data.distance_to_empty);
        enqueue(0x21, false, fuelMsg);
    }
    if (data.warning_washer_fluid && !prev_warning_washer_fluid)
        enqueue(0x2E, false, "Waschwasser\nnachfüllen.");
    if (brakeFluidWarning && !prev_warning_brake_fluid_high)
        enqueue(0x28, true, "Bremsflüssigkeit\nprüfen!");
    if (brakePadWearWarning && !prev_warning_brake_pad_wear_high)
        enqueue(0x2F, true, "Bremsbelag\nprüfen!");
    if (data.warning_airbag_deactivated && !prev_airbag_deactivated)
        enqueue(0x32, false, "Airbag deaktiviert!");
    if (data.warning_airbag_fault && !prev_airbag_fault)
        enqueue(0x32, false, "Airbag Fehler!");
    if (driverSeatbeltWarning && !prev_driver_seatbelt_warning)
        enqueue(0x33, false, "Bitte Gurt anlegen!");
    if (passengerSeatbeltWarning && !prev_passenger_seatbelt_warning)
        enqueue(0x33, false, "Beifahrer\nbitte Gurt anlegen!");
    if (brakeFaultWarning && !prev_brake_fault_warning)
        enqueue(0x28, true, "STOP!\nBremsstörung!");
    if (handbrakeMovingWarning && !prev_handbrake_moving_warning)
        enqueue(0x28, false, "Handbremse\nangezogen!");
    if (data.warning_tde_text && !prev_tde_text)
        enqueue(0x21, false, "Tankdeckel prüfen.");
    if (motortextCombined && !prev_motortext_combined)
        enqueue(0x2C, false, "Motorstörung.");
    if (data.warning_motortext3 && !prev_motortext3)
        enqueue(0x2C, false, "Störung im\nKraftstoffsystem.");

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
    syncActiveNotification(0x26, false, "Ölsensor defekt.", data.warning_oil_temp_sensor_fault);
    syncActiveNotification(0x22, true, "STOP!\nKühlmittelstand prüfen!", data.warning_coolant);
    syncActiveNotification(0x2B, true, "STOP!\nMotor überhitzt!", coolantOverheat);
    syncLowFuelNotification(data.distance_to_empty, data.warning_low_fuel);
    syncActiveNotification(0x2E, false, "Waschwasser\nnachfüllen.", data.warning_washer_fluid);
    syncActiveNotification(0x28, true, "Bremsflüssigkeit\nprüfen!", brakeFluidWarning);
    syncActiveNotification(0x2F, true, "Bremsbelag\nprüfen!", brakePadWearWarning);
    syncActiveNotification(0x21, false, "Tankdeckel prüfen.", data.warning_tde_text);
    syncActiveNotification(0x2C, false, "Motorstörung.", motortextCombined);
    syncActiveNotification(0x2C, false, "Störung im\nKraftstoffsystem.", data.warning_motortext3);
    syncActiveNotification(0x32, false, "Airbag deaktiviert!", data.warning_airbag_deactivated);
    syncActiveNotification(0x32, false, "Airbag Fehler!", data.warning_airbag_fault);
    syncActiveNotification(0x33, false, "Bitte Gurt anlegen!", driverSeatbeltWarning);
    syncActiveNotification(0x33, false, "Beifahrer bitte\nGurt anlegen!", passengerSeatbeltWarning);
    syncActiveNotification(0x28, true, "STOP!\nBremsstörung", brakeFaultWarning);
    syncActiveNotification(0x28, false, "Handbremse\nangezogen!", handbrakeMovingWarning);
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
    prev_motortext_combined = motortextCombined;
    prev_motortext3 = data.warning_motortext3;
    prev_warning_oil_pressure = data.warning_oil_pressure;
    prev_warning_oil_temp_sensor_fault = data.warning_oil_temp_sensor_fault;
    prev_warning_coolant = data.warning_coolant;
    prev_warning_low_fuel = data.warning_low_fuel;
    prev_warning_washer_fluid = data.warning_washer_fluid;
    prev_warning_brake_fluid_high = brakeFluidWarning;
    prev_warning_brake_pad_wear_high = brakePadWearWarning;
    prev_coolant_overheat = coolantOverheat;
    prev_airbag_deactivated = data.warning_airbag_deactivated;
    prev_airbag_fault = data.warning_airbag_fault;
    prev_driver_seatbelt_warning = driverSeatbeltWarning;
    prev_passenger_seatbelt_warning = passengerSeatbeltWarning;
    prev_brake_fault_warning = brakeFaultWarning;
    prev_handbrake_moving_warning = handbrakeMovingWarning;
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

    if (iconChar != 0)
    {
        tft.setFreeFont(ICONS32FONT);
        tft.setTextColor(msgColor, COLOR_BG);
        tft.setTextDatum(MC_DATUM);
        char iconStr[2] = {iconChar, '\0'};
        tft.drawString(iconStr, 160, 168);
    }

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

    if (twqCount > 1)
    {
        tft.setFreeFont(ROBOTO14FONT);
        tft.setTextColor(COLOR_TEXT_MUTED, COLOR_BG);
        tft.setTextDatum(TC_DATUM);
        char counterStr[8];
        snprintf(counterStr, sizeof(counterStr), "1/%u", (unsigned)twqCount);
        tft.drawString(counterStr, 160, 322);
    }

    tft.setTextDatum(TL_DATUM);
}

void DisplayManager::drawNotificationsScreen()
{
    if (lastNotifViewIndex == (int)notifViewIndex)
        return;

    lastNotifViewIndex = (int)notifViewIndex;
    tft.fillScreen(COLOR_BG);

    const uint16_t headerColor = tft.color565(30, 60, 120);
    tft.fillRect(0, 0, 320, 52, headerColor);
    tft.setFreeFont(ROBOTO14FONT);
    tft.setTextColor(TFT_WHITE, headerColor);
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

    uint8_t physIndex = (uint8_t)(notifLogCount - 1 - notifViewIndex);
    const char *message = notifLog[physIndex];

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

    if (iconChar != 0)
    {
        tft.setFreeFont(ICONS32FONT);
        tft.setTextColor(msgColor, COLOR_BG);
        tft.setTextDatum(MC_DATUM);
        char iconStr[2] = {iconChar, '\0'};
        tft.drawString(iconStr, 160, 155);
    }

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
        doorsOpenAtDismiss = (last_door_driver ? 0x01 : 0) |
                             (last_door_passenger ? 0x02 : 0) |
                             (last_door_rear_left ? 0x04 : 0) |
                             (last_door_rear_right ? 0x08 : 0) |
                             (last_door_hood ? 0x10 : 0) |
                             (last_door_trunk ? 0x20 : 0);
        doorVisualizationDismissed = true;

        clearCenterContentArea();
        resetCenterContentRedrawState();
        resetDoorVisualizationTracking();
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