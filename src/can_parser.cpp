#include "can_parser.h"
#include <Preferences.h>
#include <Arduino.h>

// CAN pins
#define CAN_TX_PIN GPIO_NUM_4 // Not used in listen-only mode (dummy pin)
#define CAN_RX_PIN GPIO_NUM_5
#define BRAKE_FLUID_WARNING_PIN GPIO_NUM_32
#define CAN_WAKE_PIN GPIO_NUM_33
#define BRAKE_PAD_WEAR_PIN GPIO_NUM_25
#define CAN_WAKE_DIVIDER_SCALE (13.0f / 3.0f)
#define CAN_WAKE_CALIBRATION_SCALE 1.05879f
#define CAN_WAKE_CALIBRATION_OFFSET 1.84024f
#define ADC_REFERENCE_VOLTAGE 3.3f
#define CAN_WAKE_HIGH_THRESHOLD_VOLTAGE 8.0f

// Network sync timeout (milliseconds)
// If no CAN messages received for this duration, network is considered out of sync
#define NETWORK_SYNC_TIMEOUT 5000
#define CAN_WAKE_NO_MESSAGE_TIMEOUT 1000

// Delay before surfacing an oil sensor fault after the fault bit first appears
#define OIL_SENSOR_FAULT_DELAY_MS 10000

// Message IDs (hex)
#define AIRBAG_1_ID 0x050     // 80 decimal, Airbag_1: airbag and seatbelt status
#define MOTOR_1_ID 0x280      // 640 decimal, Motor_1: Engine RPM
#define MOTOR_5_ID 0x480      // 1152 decimal, Motor_5: Fuel consumption, overflow, etc.
#define KOMBI_1_ID 0x320      // 800 decimal, Kombi_1: Speed, fuel level
#define MOTOR_2_ID 0x288      // 648 decimal, Motor_2: Coolant temp, cruise control
#define BSG_KOMBI_ID 0x470    // 1136 decimal, BSG_Kombi: Door status
#define KOMBI_2_ID 0x420      // 1056 decimal, Kombi_2: Outside temperature
#define KOMBI_3_ID 0x520      // 1312 decimal, Kombi_3: Odometer
#define STEERING_BTN_ID 0x5C1 // 1473 decimal, Lenkradtasten: Steering wheel buttons
#define MZAS_STATUS_ID 0x2C3  // 707 decimal, mZAS_Status: Ignition state
#define MOTOR_7_ID 0x555      // 1365 decimal, Motor_7: Oil temperature
#define LICHT_1_ID 0x531      // 1329 decimal, Licht_1: Light status
#define KOMBI_K1_ID 0x621     // 1569 decimal, Kombi_k1: Washer fluid warning
#define MANHAENGER_1_ID 0x595 // 1429 decimal, mAnhaenger_1: Trailer detection
#define MDISPLAY_1_ID 0x62F   // 1583 decimal, mDisplay_1: Display and MFA reset signals
#define LICHT_FEHLER_ID 0x631 // 1585 decimal, Licht_Fehler: Vehicle light fault status

CANParser::CANParser()
{
    data = {0};
    data.data_valid = false;
    data.door_driver = false;
    data.door_passenger = false;
    data.door_rear_left = false;
    data.door_rear_right = false;
    data.door_hood = false;
    data.door_trunk = false;
    data.dimming_level = 100;
    data.raw_dimming_level = 0;
    data.cruise_set_speed = 0;
    data.cruise_control_status = 0;
    data.cruise_main_switch_on = false;
    data.outside_temp = 0;
    data.fuel_level = 0;
    data.displayed_speed = 0;

    // Initialize logging
    loggingEnabled = false;
    startTime = 0;

    // Load saved odometer from NVS (default to 0 if not saved)
    Preferences prefs;
    prefs.begin("vehicle", true); // Read-only
    data.odometer = prefs.getUInt("odometer", 0);
    prefs.end();

    Serial.printf("Loaded odometer from NVS: %u km\n", data.odometer);

    // Initialize trip data
    data.trip1 = {0};
    data.trip2 = {0};
    data.rpm = 0;
    data.steering_button = 0;
    data.ignition_on = false;
    data.oil_temp = 0;
    data.warning_oil_temp_sensor_fault = false;
    data.warning_airbag_deactivated = false;
    data.warning_airbag_fault = false;
    data.warning_brake_fluid_high = false;
    data.warning_brake_pad_wear_high = false;
    data.can_wake_line_high = false;
    data.can_wake_voltage = 0.0f;
    data.seatbelt_driver_fastened = true;
    data.seatbelt_passenger_fastened = true;
    data.passenger_seat_occupied = false;
    data.low_beam_on = false;
    data.warning_washer_fluid = false;
    data.warning_handbrake = false;
    data.warning_tde_text = false;
    data.warning_motortext1 = false;
    data.warning_motortext2 = false;
    data.warning_motortext3 = false;
    data.warning_light_fl_high_beam = false;
    data.warning_light_fl_low_beam = false;
    data.warning_light_fl_indicator = false;
    data.warning_light_fr_high_beam = false;
    data.warning_light_fr_low_beam = false;
    data.warning_light_fr_indicator = false;
    data.warning_light_rl_fog = false;
    data.warning_light_rl_brake = false;
    data.warning_light_rl_tail = false;
    data.warning_light_rl_indicator = false;
    data.warning_light_rr_reverse = false;
    data.warning_light_rr_brake = false;
    data.warning_light_rr_tail = false;
    data.warning_light_rr_indicator = false;
    data.last_can_message_time = 0;

    // Odometer persistence
    last_saved_odometer = data.odometer;
    last_odometer_save_time = 0;

    // TWAI sync monitoring
    network_synced = false;
    last_sync_check_time = 0;
    last_can_wake_reinit_time = 0;

    // Distance to empty tracking
    data.long_term_avg_consumption = 6.7; // Start with assumed average
    data.distance_to_empty = 0;
    data.distance_to_empty_valid = false;
    data.consumption_samples = 0;
    last_fuel_counter = 0;
    last_overflow_flag = false;
    last_fuel_time = 0;
    first_fuel_message = true;
    last_consumption_calc_time = 0;
    last_trip_update = 0;
    time_driven_fractional = 0.0;

    // Initialize dual trip tracking
    trip1_last_update = 0;
    trip2_last_update = 0;
    trip1_time_fractional = 0.0;
    trip2_time_fractional = 0.0;
    data.last_can_activity_time = 0;

    // Power optimization: default to normal message processing rate
    maxMessagesPerUpdate = 32; // Process up to 32 messages per update cycle
    oil_sensor_fault_since = 0;
}

void CANParser::begin()
{
    pinMode(BRAKE_FLUID_WARNING_PIN, INPUT);
    pinMode(CAN_WAKE_PIN, INPUT);
    pinMode(BRAKE_PAD_WEAR_PIN, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(CAN_WAKE_PIN, ADC_11db);

    // Configure CAN timing for 500kbps
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(
        CAN_TX_PIN,
        CAN_RX_PIN,
        TWAI_MODE_LISTEN_ONLY);

    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    // Install TWAI driver
    if (twai_driver_install(&g_config, &t_config, &f_config) == ESP_OK)
    {
        Serial.println("✓ CAN driver installed");
    }
    else
    {
        Serial.println("✗ Failed to install CAN driver");
        return;
    }

    // Start TWAI driver
    if (twai_start() == ESP_OK)
    {
        Serial.println("✓ CAN started");
    }
    else
    {
        Serial.println("✗ Failed to start CAN");
    }

    // Record start time for logging timestamps
    startTime = micros();

    // Mark network as synced initially
    network_synced = true;
    last_sync_check_time = millis();
}

void CANParser::reinitializeTWAI()
{
    Serial.println("Reinitializing TWAI driver...");

    // twai_stop() requires TWAI_STATE_RUNNING; calling it from TWAI_STATE_BUS_OFF
    // returns ESP_ERR_INVALID_STATE.  twai_driver_uninstall() accepts both STOPPED
    // and BUS_OFF, so we can skip the stop step when the peripheral is already
    // bus-off and go straight to uninstall.
    twai_status_info_t cur_status;
    bool in_bus_off = (twai_get_status_info(&cur_status) == ESP_OK &&
                       cur_status.state == TWAI_STATE_BUS_OFF);

    if (!in_bus_off)
    {
        if (twai_stop() == ESP_OK)
        {
            Serial.println("✓ CAN stopped");
        }
        else
        {
            Serial.println("⚠ Failed to stop CAN");
        }
    }

    // Uninstall TWAI driver (allowed from STOPPED or BUS_OFF states).
    // If this fails the driver is still installed; attempting to install on top of
    // it would also fail, leaving the peripheral in the same broken state.  Abort
    // early so the next update() cycle retries the whole sequence.
    if (twai_driver_uninstall() != ESP_OK)
    {
        Serial.println("✗ Failed to uninstall CAN driver - aborting reinit");
        return;
    }
    Serial.println("✓ CAN driver uninstalled");

    // Reset fuel-counter tracking so the first Motor_5 frame after reconnect does
    // not produce a spurious consumption spike from a stale counter value.
    first_fuel_message = true;

    // Small delay to allow hardware to reset
    delay(100);

    // Reconfigure and reinstall TWAI driver
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(
        CAN_TX_PIN,
        CAN_RX_PIN,
        TWAI_MODE_LISTEN_ONLY);

    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    // Install TWAI driver
    if (twai_driver_install(&g_config, &t_config, &f_config) == ESP_OK)
    {
        Serial.println("✓ CAN driver reinstalled");
    }
    else
    {
        Serial.println("✗ Failed to reinstall CAN driver");
        return;
    }

    // Start TWAI driver
    if (twai_start() == ESP_OK)
    {
        Serial.println("✓ CAN restarted");
    }
    else
    {
        Serial.println("✗ Failed to restart CAN");
    }
}

void CANParser::handleCpuFrequencyChange()
{
    data.last_can_message_time = millis();
    reinitializeTWAI();
}

void CANParser::update()
{
    data.warning_brake_fluid_high = (digitalRead(BRAKE_FLUID_WARNING_PIN) == HIGH);
    data.warning_brake_pad_wear_high = (digitalRead(BRAKE_PAD_WEAR_PIN) == HIGH);

    unsigned long now = millis();

    int wake_line_raw = analogRead(CAN_WAKE_PIN);
    float wake_line_voltage = ((float)wake_line_raw / 4095.0f) * ADC_REFERENCE_VOLTAGE;
    float calculated_voltage = wake_line_voltage * CAN_WAKE_DIVIDER_SCALE;
    float corrected_voltage = (calculated_voltage * CAN_WAKE_CALIBRATION_SCALE) + CAN_WAKE_CALIBRATION_OFFSET;
    const float battery_hysteresis = 0.05f;
    const unsigned long battery_update_interval_ms = 1000;

    if (last_battery_update_ms == 0 ||
        (now - last_battery_update_ms) >= battery_update_interval_ms)
    {
        if (last_battery_update_ms == 0 ||
            abs(corrected_voltage - data.can_wake_voltage) >= battery_hysteresis ||
            data.can_wake_voltage <= 0.05f)
        {
            data.can_wake_voltage = corrected_voltage;
        }
        last_battery_update_ms = now;
    }

    // Use the ADC-derived line voltage instead of digitalRead() so wake detection
    // matches the divided battery feed on this analog-only path.
    data.can_wake_line_high = (calculated_voltage >= CAN_WAKE_HIGH_THRESHOLD_VOLTAGE);

    // Check for network sync loss caused by a TWAI fault.
    twai_status_info_t twai_status;
    if (twai_get_status_info(&twai_status) == ESP_OK &&
        twai_status.state == TWAI_STATE_BUS_OFF)
    {
        Serial.println("⚠ TWAI bus-off detected - reinitializing immediately");
        network_synced = false;
        data.data_valid = false; // Show "waiting" state on display instead of stale values
        reinitializeTWAI();
        last_sync_check_time = now;
        return;
    }

    unsigned long time_since_last_message = data.last_can_message_time > 0
                                                ? now - data.last_can_message_time
                                                : now - last_sync_check_time;
    bool can_messages_stale = time_since_last_message > CAN_WAKE_NO_MESSAGE_TIMEOUT;
    bool wake_reinit_retry_due = last_can_wake_reinit_time == 0 ||
                                 (now - last_can_wake_reinit_time) > NETWORK_SYNC_TIMEOUT;

    if (data.can_wake_line_high && can_messages_stale && wake_reinit_retry_due)
    {
        Serial.println("⚠ CAN wake line high with no recent CAN messages - reinitializing TWAI");
        network_synced = false;
        data.data_valid = false; // Show "waiting" state on display instead of stale values
        reinitializeTWAI();
        last_can_wake_reinit_time = now;
        last_sync_check_time = now;
        return; // Skip this update cycle to allow reinitialization
    }

    twai_message_t message;

    // Limit messages processed per update to avoid blocking the display
    // Use configurable limit to allow power optimization (default: 32)
    int messages_processed = 0;

    // Read available messages (with limit)
    while (messages_processed < maxMessagesPerUpdate &&
           twai_receive(&message, 0) == ESP_OK)
    {
        messages_processed++;
        data.data_valid = true;
        data.last_can_message_time = millis(); // Track CAN bus activity
        last_can_wake_reinit_time = 0;

        // Mark network as synced when receiving messages
        if (!network_synced)
        {
            Serial.println("✓ CAN network sync restored");
            network_synced = true;
        }

        // Log message if logging is enabled
        if (loggingEnabled)
        {
            logCANMessage(message);
        }

        switch (message.identifier)
        {
        case AIRBAG_1_ID: // Airbag_1 (0x050): Airbag and seatbelt status
            parseAirbagMessage(message);
            break;
        case MOTOR_1_ID: // Motor_1 (0x280): Engine RPM
            parseRPMMessage(message);
            break;
        case MOTOR_5_ID: // Motor_5 (0x480): Fuel consumption, overflow
            parseFuelMessage(message);
            break;
        case KOMBI_1_ID: // Kombi_1 (0x320): Speed, fuel level, warnings
            parseSpeedMessage(message);
            parseFuelLevelMessage(message);
            parseWarningsMessage(message);
            break;
        case MOTOR_2_ID: // Motor_2 (0x288): Coolant temp, cruise control
            parseCoolantTempMessage(message);
            break;
        case BSG_KOMBI_ID: // BSG_Kombi (0x470): Door status
            parseDoorStatusMessage(message);
            break;
        case KOMBI_2_ID: // Kombi_2 (0x420): Outside temperature
            parseOutsideTempMessage(message);
            break;
        case KOMBI_3_ID: // Kombi_3 (0x520): Odometer
            parseOdometerMessage(message);
            break;
        case STEERING_BTN_ID: // Lenkradtasten (0x5C1): Steering wheel buttons
            parseSteeringButtonMessage(message);
            break;
        case MZAS_STATUS_ID: // mZAS_Status (0x2C3): Ignition state
            parseIgnitionMessage(message);
            break;
        case MOTOR_7_ID: // Motor_7 (0x555): Oil temperature
            parseOilTempMessage(message);
            break;
        case LICHT_1_ID: // Licht_1 (0x531): Low beam status
            parseLowBeamMessage(message);
            break;
        case KOMBI_K1_ID: // Kombi_k1 (0x621): Washer fluid warning
            parseWasherFluidMessage(message);
            break;
        case MANHAENGER_1_ID: // mAnhaenger_1 (0x595): Trailer detection
            parseTrailerMessage(message);
            break;
        case LICHT_FEHLER_ID: // Licht_Fehler (0x631): Vehicle light fault status
            parseLichtFehlerMessage(message);
            break;
        }
    }

    // Skip trip calculations when engine is not running to save power
    // Only update trip metrics when engine is actually running (RPM > 0)
    // Still process CAN messages above to track engine state changes
    if (data.ignition_on && data.rpm > 0)
    {
        // Update CAN activity timestamp
        data.last_can_activity_time = millis();

        now = millis();

        // Initialize trip update timers on first call
        if (trip1_last_update == 0)
        {
            trip1_last_update = now;
        }
        if (trip2_last_update == 0)
        {
            trip2_last_update = now;
        }

        // ==== Update Trip 1 ====
        float elapsed_sec_trip1 = (now - trip1_last_update) / 1000.0;

        // Update time driven (total elapsed time, including stopped time)
        trip1_time_fractional += elapsed_sec_trip1;
        data.trip1.time_driven = (uint32_t)trip1_time_fractional;

        // Update trip distance (only when moving)
        if (data.speed > 0)
        {
            float distance_km = (data.speed / 3600.0) * elapsed_sec_trip1;
            data.trip1.distance += distance_km;
        }
        trip1_last_update = now;

        // Calculate average consumption for Trip 1
        if (data.trip1.distance >= 0.01)
        {
            data.trip1.average_consumption = (data.trip1.fuel_used / data.trip1.distance) * 100.0;
        }

        // Calculate average speed for Trip 1 (trip distance / time driven)
        if (data.trip1.time_driven > 0)
        {
            data.trip1.average_speed = (data.trip1.distance / data.trip1.time_driven) * 3600.0; // km/h
        }

        // ==== Update Trip 2 ====
        float elapsed_sec_trip2 = (now - trip2_last_update) / 1000.0;

        // Update time driven (total elapsed time, including stopped time)
        trip2_time_fractional += elapsed_sec_trip2;
        data.trip2.time_driven = (uint32_t)trip2_time_fractional;

        // Update trip distance (only when moving)
        if (data.speed > 0)
        {
            float distance_km = (data.speed / 3600.0) * elapsed_sec_trip2;
            data.trip2.distance += distance_km;
        }
        trip2_last_update = now;

        // Calculate average consumption for Trip 2
        if (data.trip2.distance >= 0.01)
        {
            data.trip2.average_consumption = (data.trip2.fuel_used / data.trip2.distance) * 100.0;
        }

        // Calculate average speed for Trip 2 (trip distance / time driven)
        if (data.trip2.time_driven > 0)
        {
            data.trip2.average_speed = (data.trip2.distance / data.trip2.time_driven) * 3600.0; // km/h
        }

        // Update calculated fields
        updateDistanceToEmpty();
    }
    else
    {
        // Engine not running: reset trip update timers to prevent time jump when engine starts
        trip1_last_update = millis();
        trip2_last_update = millis();

        // Check for Trip 1 auto-reset (30 minutes of CAN inactivity)
        if (data.last_can_activity_time > 0)
        {
            unsigned long timeSinceActivity = millis() - data.last_can_activity_time;
            if (timeSinceActivity >= 1800000) // 30 minutes = 1,800,000 ms
            {
                // Reset Trip 1
                data.trip1.distance = 0;
                data.trip1.fuel_used = 0;
                data.trip1.average_consumption = 0;
                data.trip1.average_speed = 0;
                data.trip1.time_driven = 0;
                trip1_time_fractional = 0.0;
                trip1_last_update = millis();

                // Reset activity timer to prevent repeated resets
                data.last_can_activity_time = millis();

                Serial.println("Trip 1 auto-reset (30 min timeout)");
            }
        }
    }
}

void CANParser::parseRPMMessage(twai_message_t &msg)
{
    // Motor_1 (0x280) signals from vw_pq.dbc:
    // Motordrehzahl: Engine RPM, bits 16-31 (16-bit, little-endian), scale 0.25
    uint16_t raw_rpm = msg.data[2] | (msg.data[3] << 8);
    data.rpm = raw_rpm * 0.25; // RPM (U/min)
}

void CANParser::parseAirbagMessage(twai_message_t &msg)
{
    // Airbag_1 (0x050) signals from vw_pq.dbc:
    // Airbag_deaktiviert: bit 9 (byte 1, bit 1)
    // Gurtschalter_Fahrer: bit 12 (byte 1, bit 4)
    // Gurtschalter_Beifahrer: bit 14 (byte 1, bit 6)
    // Frei_Airbag_1_2: bit 18 (byte 2, bit 2)
    // Fehlerspeichereintrag: bit 19 (byte 2, bit 3)
    data.warning_airbag_deactivated = (msg.data[1] >> 1) & 0x01;
    data.seatbelt_driver_fastened = (msg.data[1] >> 4) & 0x01;
    data.seatbelt_passenger_fastened = (msg.data[1] >> 6) & 0x01;
    data.passenger_seat_occupied = (msg.data[2] >> 2) & 0x01;
    data.warning_airbag_fault = (msg.data[2] >> 3) & 0x01;
}

void CANParser::parseFuelMessage(twai_message_t &msg)
{
    // Motor_5 (0x480) signals from vw_pq.dbc:
    // MO5_Verbrauch: Fuel consumption counter (15-bit, µl), bits 16-30
    // MO5_UeberlVerb: Consumption counter overflow, bit 31
    // MO5_GRA_Hauptsch: Cruise control main switch, bit 50
    uint16_t fuel_counter = msg.data[2] | ((msg.data[3] & 0x7F) << 8);
    bool overflow_flag = (msg.data[3] >> 7) & 0x01;
    data.cruise_main_switch_on = (msg.data[6] >> 2) & 0x01;

    unsigned long now = micros();

    if (!first_fuel_message && last_fuel_time > 0)
    {
        uint32_t fuel_diff_ul = 0;

        // Handle overflow (MO5_UeberlVerb)
        if (overflow_flag && !last_overflow_flag)
        {
            fuel_diff_ul = (32768 - last_fuel_counter) + fuel_counter;
            Serial.println("⚠ Fuel counter overflow (MO5_UeberlVerb)");
        }
        else if (fuel_counter >= last_fuel_counter)
        {
            fuel_diff_ul = fuel_counter - last_fuel_counter;
        }
        else
        {
            Serial.println("⚠ Counter decreased unexpectedly (MO5_Verbrauch)");
            fuel_diff_ul = 0;
        }

        // Add to total (µl)
        data.total_fuel_ul += fuel_diff_ul;

        // Add to both trip accumulators (convert µl to liters)
        float fuel_liters = fuel_diff_ul / 1000000.0;
        data.trip1.fuel_used += fuel_liters;
        data.trip2.fuel_used += fuel_liters;

        // Calculate instantaneous consumption (l/100km or negative L/h for idle)
        // Throttle to 2 times per second (every 500ms) for smoother display
        unsigned long now_ms = millis();
        if (now_ms - last_consumption_calc_time >= 500)
        {
            float time_diff_sec = (now - last_fuel_time) / 1000000.0;

            if (time_diff_sec > 0)
            {
                if (data.speed >= 1.0)
                {
                    float l_per_sec = (fuel_diff_ul / 1000000.0) / time_diff_sec;
                    float l_per_hour = l_per_sec * 3600.0;
                    data.instant_consumption = (l_per_hour / data.speed) * 100.0;

                    // Sanity check
                    if (data.instant_consumption > 99.9 || data.instant_consumption < 0)
                    {
                        data.instant_consumption = 0.0;
                    }
                }
                else if (data.speed < 1.0 && fuel_diff_ul > 0)
                {
                    // Idling - L/h (negative to indicate idle)
                    float l_per_sec = (fuel_diff_ul / 1000000.0) / time_diff_sec;
                    data.instant_consumption = -(l_per_sec * 3600.0);
                }
            }
            last_consumption_calc_time = now_ms;
        }
    }
    else
    {
        first_fuel_message = false;
    }

    last_fuel_counter = fuel_counter;
    last_overflow_flag = overflow_flag;
    last_fuel_time = now;

    // Parse display-text warning flags from Motor_5 (0x480)
    data.warning_tde_text = (msg.data[5] >> 5) & 0x01;   // MO5_TDE_Text: bit 45
    data.warning_motortext1 = (msg.data[6] >> 4) & 0x01; // MO5_Motortext1: bit 52
    data.warning_motortext2 = (msg.data[6] >> 5) & 0x01; // MO5_Motortext2: bit 53
    data.warning_motortext3 = (msg.data[6] >> 6) & 0x01; // MO5_Motortext3: bit 54
}

void CANParser::parseSpeedMessage(twai_message_t &msg)
{
    // Kombi_1 (0x320) signals from vw_pq.dbc:
    // Geschwindigkeit__Kombi_1_: bits 25-39 (15-bit), scale 0.01
    uint16_t raw_speed = ((msg.data[4] << 7) | (msg.data[3] >> 1)) & 0x7FFF;
    data.speed = (float)raw_speed * 0.01f; // Explicit float conversion and constant

    // Angezeigte_Geschwindigkeit: bits 46-55 (10-bit), scale 0.32
    uint16_t raw_displayed_speed = ((msg.data[5] >> 6) & 0x03) | (msg.data[6] << 2);
    data.displayed_speed = raw_displayed_speed * 0.32f;
}

void CANParser::parseCoolantTempMessage(twai_message_t &msg)
{
    // Motor_2 (0x288) signals from vw_pq.dbc:
    // MO2_Kuehlm_T: Engine coolant temperature, byte 1, scale 0.75, offset -48
    uint8_t raw_temp = msg.data[1];
    data.coolant_temp = (raw_temp * 0.75) - 48; // °C

    // MO2_GRA_Soll: Cruise control set speed, bits 32-39 (byte 4), scale 1.28
    uint8_t raw_cruise = msg.data[4];
    data.cruise_set_speed = raw_cruise * 1.28; // km/h

    // MO2_Sta_GRA: Cruise control status, bits 22-23 (byte 2, bits 6-7), 2 bits
    data.cruise_control_status = (msg.data[2] >> 6) & 0x03;
}

void CANParser::parseSteeringButtonMessage(twai_message_t &msg)
{
    // Lenkradtasten (0x5C1) from vw_pq.dbc:
    // Button value is in the first byte (msg.data[0])
    // 0: NO_BUTTON, 6: VOLUME_UP, 7: VOLUME_DOWN, 43: STAR
    // 26: PHONE, 40: OK, 34: MENU_UP, 35: MENU_DOWN, 10: CHANGE_SCREEN
    data.steering_button = msg.data[0];
}

void CANParser::parseDoorStatusMessage(twai_message_t &msg)
{
    // BSG_Kombi (0x470) signals from vw_pq.dbc:
    // All door signals are single bits in byte 1
    data.door_driver = (msg.data[1] >> 0) & 0x01;     // bit 8: Fahrertuer_geoeffnet
    data.door_passenger = (msg.data[1] >> 1) & 0x01;  // bit 9: Beifahrertuer_geoeffnet
    data.door_rear_left = (msg.data[1] >> 2) & 0x01;  // bit 10: Tuer_hinten_links_geoeffnet
    data.door_rear_right = (msg.data[1] >> 3) & 0x01; // bit 11: Tuer_hinten_rechts_geoeffnet
    data.door_hood = (msg.data[1] >> 4) & 0x01;       // bit 12: Motorhaube_geoeffnet
    data.door_trunk = (msg.data[1] >> 5) & 0x01;      // bit 13: Heckdeckel_geoeffnet

    // Klemme_58d__BSG_Kombi_: Instrument cluster dimming, bits 16-22 (7 bits in byte 2)
    uint8_t raw_dimming = msg.data[2] & 0x7F; // Lower 7 bits
    data.raw_dimming_level = raw_dimming;     // Store raw value for night mode detection
    // Treat 0% (lights off) or values over 90% as 100%
    data.dimming_level = (raw_dimming == 0 || raw_dimming > 90) ? 100 : raw_dimming;
}

void CANParser::parseOutsideTempMessage(twai_message_t &msg)
{
    // Kombi_2 (0x420) signals from vw_pq.dbc:
    // Aussentemperatur_gefiltert: Filtered outside temperature, byte 1, scale 0.5, offset -50
    uint8_t raw_temp = msg.data[1];
    data.outside_temp = (raw_temp * 0.5) - 50; // °C
}

void CANParser::parseFuelLevelMessage(twai_message_t &msg)
{
    // Kombi_1 (0x320) signals from vw_pq.dbc:
    // Tankinhalt: Fuel level, bits 16-22 (7 bits in byte 2), scale 1
    uint8_t raw_fuel = msg.data[2] & 0x7F; // Lower 7 bits
    data.fuel_level = raw_fuel;            // liters
}

void CANParser::parseWarningsMessage(twai_message_t &msg)
{
    // Kombi_1 (0x320) warning signals from vw_pq.dbc:
    // Tankwarnung: bit 23 (byte 2, bit 7)
    data.warning_low_fuel = (msg.data[2] >> 7) & 0x01;

    // Dynamische_Oeldruckwarnung: bit 3 (byte 0, bit 3)
    data.warning_oil_pressure = (msg.data[0] >> 3) & 0x01;

    // Kuehlmittelmangel: bit 4 (byte 0, bit 4)
    data.warning_coolant = (msg.data[0] >> 4) & 0x01;

    // Bremsinfo: bits 8-9 (byte 1, bits 0-1), 2-bit value
    data.warning_brake = msg.data[1] & 0x03;
}

void CANParser::parseOdometerMessage(twai_message_t &msg)
{
    // Kombi_3 (0x520) signals from vw_pq.dbc:
    // Kilometerstand: 40|20@1+ (Intel/little-endian), scale 1
    uint32_t raw_odo = (uint32_t)msg.data[5] |
                       ((uint32_t)msg.data[6] << 8) |
                       (((uint32_t)msg.data[7] & 0x0F) << 16);

    raw_odo &= 0xFFFFF;      // Mask to 20 bits
    data.odometer = raw_odo; // km

    // Save odometer to NVS periodically (every 10 km or every 60 seconds)
    // This prevents excessive flash writes while ensuring data is preserved
    unsigned long now = millis();
    bool distance_threshold = (data.odometer >= last_saved_odometer + 10);
    bool time_threshold = (last_odometer_save_time == 0 || (now - last_odometer_save_time) > 60000);

    if (distance_threshold || time_threshold)
    {
        Preferences prefs;
        prefs.begin("vehicle", false); // Read-write
        prefs.putUInt("odometer", data.odometer);
        prefs.end();

        last_saved_odometer = data.odometer;
        last_odometer_save_time = now;
        Serial.printf("Odometer saved to NVS: %u km\n", data.odometer);
    }
}

void CANParser::parseIgnitionMessage(twai_message_t &msg)
{
    // mZAS_Status (0x2C3) signals from vw_pq.dbc:
    // ZS1_ZAS_Kl_15: bit 1 (byte 0, bit 1) - Ignition state
    bool ignition_on = (msg.data[0] >> 1) & 0x01;

    data.ignition_on = ignition_on;
}

void CANParser::parseOilTempMessage(twai_message_t &msg)
{
    // Motor_7 (0x555) signals from vw_pq.dbc:
    // MO7_Oeltemperatur: 56|8@1+ (1,-60) [-58|194] "Unit_DegreCelsi"
    // Bit 56, 8 bits (byte 7), scale 1, offset -60
    // MO7_Fehler_Oel_Temp: bit 4 (byte 0, bit 4), 1 = oil temperature sensor fault
    uint8_t raw_temp = msg.data[7];
    data.oil_temp = raw_temp - 60; // °C

    bool raw_sensor_fault = (msg.data[0] >> 4) & 0x01;
    unsigned long now = millis();

    if (!data.ignition_on)
    {
        oil_sensor_fault_since = 0;
        data.warning_oil_temp_sensor_fault = false;
        return;
    }

    if (raw_sensor_fault)
    {
        if (oil_sensor_fault_since == 0)
        {
            oil_sensor_fault_since = now;
        }

        data.warning_oil_temp_sensor_fault = (now - oil_sensor_fault_since) > OIL_SENSOR_FAULT_DELAY_MS;
    }
    else
    {
        oil_sensor_fault_since = 0;
        data.warning_oil_temp_sensor_fault = false;
    }
}

void CANParser::parseLowBeamMessage(twai_message_t &msg)
{
    // Licht_1 (0x531) signals from vw_pq.dbc:
    // LIA_Abblendlicht: 1|1@1+ (1,0) [0|1]
    // Bit 1 (byte 0, bit 1)
    // VAL_: 1 "Kl56b_ein" (on), 0 "aus" (off)
    data.low_beam_on = (msg.data[0] >> 1) & 0x01;
}

void CANParser::parseWasherFluidMessage(twai_message_t &msg)
{
    // Kombi_k1 (0x621) signals from vw_pq.dbc:
    // KO1_WaschWasser: 2|1@1+ (1,0) [0|1]
    // Bit 2 (byte 0, bit 2)
    data.warning_washer_fluid = (msg.data[0] >> 2) & 0x01;

    // KO1_Handbremse: 5|1@1+ (1,0) [0|1]
    // Bit 5 (byte 0, bit 5)
    data.warning_handbrake = (msg.data[0] >> 5) & 0x01;
}

void CANParser::parseTrailerMessage(twai_message_t &msg)
{
    // mAnhaenger_1 (0x595) signals from DBC:
    // AG1_BL_def    : 0|1@1+ - brake light defective
    // AG1_NSL_def   : 1|1@1+ - rear fog light defective
    // AG1_RFL_def   : 2|1@1+ - reverse light defective
    // AG1_Blinker_r_def : 10|1@1+ - right turn signal defective
    // AG1_Licht_r_def   : 11|1@1+ - right tail light defective
    // AG1_Blinker_l_def : 14|1@1+ - left turn signal defective
    // AG1_Licht_l_def   : 15|1@1+ - left tail light defective
    data.warning_trailer_bl = (msg.data[0] >> 0) & 0x01;
    data.warning_trailer_nsl = (msg.data[0] >> 1) & 0x01;
    data.warning_trailer_rfl = (msg.data[0] >> 2) & 0x01;
    data.warning_trailer_blinker_r = (msg.data[1] >> 2) & 0x01;
    data.warning_trailer_licht_r = (msg.data[1] >> 3) & 0x01;
    data.warning_trailer_blinker_l = (msg.data[1] >> 6) & 0x01;
    data.warning_trailer_licht_l = (msg.data[1] >> 7) & 0x01;
}

void CANParser::parseLichtFehlerMessage(twai_message_t &msg)
{
    // Licht_Fehler (0x631): Vehicle light fault status
    // All bits: 1 = fault present, 0 = OK
    // Byte 0: Front Left Headlight
    data.warning_light_fl_high_beam = (msg.data[0] >> 3) & 0x01; // Bit 3: High Beam
    data.warning_light_fl_low_beam = (msg.data[0] >> 2) & 0x01;  // Bit 2: Low Beam
    data.warning_light_fl_indicator = (msg.data[0] >> 0) & 0x01; // Bit 0: Indicator
    // Byte 1: Front Right Headlight
    data.warning_light_fr_high_beam = (msg.data[1] >> 3) & 0x01; // Bit 3: High Beam
    data.warning_light_fr_low_beam = (msg.data[1] >> 2) & 0x01;  // Bit 2: Low Beam
    data.warning_light_fr_indicator = (msg.data[1] >> 0) & 0x01; // Bit 0: Indicator
    // Byte 2: Rear Left Taillight
    data.warning_light_rl_fog = (msg.data[2] >> 4) & 0x01;       // Bit 4: Rear Fog Light
    data.warning_light_rl_brake = (msg.data[2] >> 2) & 0x01;     // Bit 2: Brake Light
    data.warning_light_rl_tail = (msg.data[2] >> 1) & 0x01;      // Bit 1: Tail/Driving Light
    data.warning_light_rl_indicator = (msg.data[2] >> 0) & 0x01; // Bit 0: Indicator
    // Byte 3: Rear Right Taillight
    data.warning_light_rr_reverse = (msg.data[3] >> 3) & 0x01;   // Bit 3: Reverse Light
    data.warning_light_rr_brake = (msg.data[3] >> 2) & 0x01;     // Bit 2: Brake Light
    data.warning_light_rr_tail = (msg.data[3] >> 1) & 0x01;      // Bit 1: Tail/Driving Light
    data.warning_light_rr_indicator = (msg.data[3] >> 0) & 0x01; // Bit 0: Indicator
}

void CANParser::updateDistanceToEmpty()
{
    // Update long-term average consumption with exponential moving average
    // Use Trip 2's average consumption (manual reset trip) for DTE calculation
    // Only use average_consumption when it's valid (> 0 and reasonable)
    if (data.trip2.average_consumption > 0.1 && data.trip2.average_consumption < 30.0)
    {
        // Gradually shift from assumed 6.7 l/100km to actual consumption
        // Use slower smoothing for more stable DTE reading
        const float alpha = 0.01; // Very slow update (1% new, 99% old)
        data.long_term_avg_consumption = (alpha * data.trip2.average_consumption) +
                                         ((1.0 - alpha) * data.long_term_avg_consumption);

        if (data.consumption_samples < 1000)
        {
            data.consumption_samples++;
        }
    }

    // Calculate distance to empty
    // DTE = (current fuel / consumption per 100km) * 100
    if (data.fuel_level > 0 && data.long_term_avg_consumption > 0)
    {
        data.distance_to_empty = (data.fuel_level / data.long_term_avg_consumption) * 100.0;
        data.distance_to_empty_valid = true;
    }
    else
    {
        data.distance_to_empty = 0;
        data.distance_to_empty_valid = false;
    }
}

void CANParser::resetTrip(int tripNum)
{
    if (tripNum == 1)
    {
        // Reset Trip 1
        data.trip1.distance = 0;
        data.trip1.fuel_used = 0;
        data.trip1.average_consumption = 0;
        data.trip1.average_speed = 0;
        data.trip1.time_driven = 0;
        trip1_time_fractional = 0.0;
        trip1_last_update = millis();
        Serial.println("Trip 1 reset");
    }
    else if (tripNum == 2)
    {
        // Reset Trip 2
        data.trip2.distance = 0;
        data.trip2.fuel_used = 0;
        data.trip2.average_consumption = 0;
        data.trip2.average_speed = 0;
        data.trip2.time_driven = 0;
        trip2_time_fractional = 0.0;
        trip2_last_update = millis();
        Serial.println("Trip 2 reset");
    }
    else
    {
        Serial.printf("Invalid trip number: %d (must be 1 or 2)\n", tripNum);
    }
}

void CANParser::enableLogging()
{
    if (loggingEnabled)
    {
        return;
    }

    loggingEnabled = true;
    startTime = micros(); // Reset start time when logging begins
}

void CANParser::disableLogging()
{
    loggingEnabled = false;
}

void CANParser::logCANMessage(const twai_message_t &msg)
{
    // Calculate timestamp in seconds.microseconds format
    unsigned long currentTime = micros();
    unsigned long elapsed = currentTime - startTime;
    unsigned long seconds = elapsed / 1000000;
    unsigned long microseconds = elapsed % 1000000;

    // Format: (0000003639.017900) can0 550#000000
    Serial.printf("(%010lu.%06lu) can0 %03lX#", seconds, microseconds, msg.identifier);

    // Append data bytes
    for (int i = 0; i < msg.data_length_code; i++)
    {
        Serial.printf("%02X", msg.data[i]);
    }

    Serial.println();
}