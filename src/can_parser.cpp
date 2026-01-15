#include "can_parser.h"

// CAN pins
#define CAN_TX_PIN GPIO_NUM_4
#define CAN_RX_PIN GPIO_NUM_5

// Message IDs (hex)
#define MOTOR_5_ID 0x480      // 1152 decimal, Motor_5: Fuel consumption, overflow, etc.
#define KOMBI_1_ID 0x320      // 800 decimal, Kombi_1: Speed
#define MOTOR_1_ID 0x280      // 640 decimal, Motor_1: RPM
#define MOTOR_2_ID 0x288      // 648 decimal, Motor_2: Coolant temp

CANParser::CANParser() {
    data = {0};
    data.data_valid = false;
    last_fuel_counter = 0;
    last_overflow_flag = false;
    last_fuel_time = 0;
    first_fuel_message = true;
    last_trip_update = 0;
}

void CANParser::begin() {
    // Configure CAN timing for 500kbps
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(
        CAN_TX_PIN, 
        CAN_RX_PIN, 
        TWAI_MODE_NORMAL
    );
    
    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    
    // Install TWAI driver
    if (twai_driver_install(&g_config, &t_config, &f_config) == ESP_OK) {
        Serial.println("✓ CAN driver installed");
    } else {
        Serial.println("✗ Failed to install CAN driver");
        return;
    }
    
    // Start TWAI driver
    if (twai_start() == ESP_OK) {
        Serial.println("✓ CAN started");
    } else {
        Serial.println("✗ Failed to start CAN");
    }
}

void CANParser::update() {
    twai_message_t message;
    
    // Read all available messages
    while (twai_receive(&message, pdMS_TO_TICKS(0)) == ESP_OK) {
        data.data_valid = true;
        
        switch(message.identifier) {
            case MOTOR_5_ID:  // Motor_5 (0x480): Fuel consumption, overflow
                parseFuelMessage(message);
                break;
            case KOMBI_1_ID:  // Kombi_1 (0x320): Speed
                parseSpeedMessage(message);
                break;
            case MOTOR_1_ID:  // Motor_1 (0x280): RPM
                parseRPMMessage(message);
                break;
            case MOTOR_2_ID:  // Motor_2 (0x288): Coolant temp
                parseCoolantTempMessage(message);
                break;
        }
    }
    
    // Update trip distance
    unsigned long now = millis();
    if (last_trip_update > 0 && data.speed > 0) {
        float elapsed_sec = (now - last_trip_update) / 1000.0;
        float distance_km = (data.speed / 3600.0) * elapsed_sec;
        data.trip_distance += distance_km;
    }
    last_trip_update = now;
    
    // Calculate average consumption
    if (data.trip_distance >= 0.01) {
        float fuel_liters = data.total_fuel_ul / 1000000.0;
        data.average_consumption = (fuel_liters / data.trip_distance) * 100.0;
    }
}

void CANParser::parseFuelMessage(twai_message_t &msg) {
    // Motor_5 (0x480) signals from vw_pq.dbc:
    // MO5_Verbrauch: Fuel consumption counter (15-bit, µl), bits 16-30
    // MO5_UeberlVerb: Consumption counter overflow, bit 31
    uint16_t fuel_counter = ((msg.data[3] << 7) | (msg.data[2] >> 1)) & 0x7FFF;
    bool overflow_flag = (msg.data[3] >> 7) & 0x01;

    unsigned long now = micros();

    if (!first_fuel_message && last_fuel_time > 0) {
        uint32_t fuel_diff_ul = 0;

        // Handle overflow (MO5_UeberlVerb)
        if (overflow_flag && !last_overflow_flag) {
            fuel_diff_ul = (32768 - last_fuel_counter) + fuel_counter;
            Serial.println("⚠ Fuel counter overflow (MO5_UeberlVerb)");
        }
        else if (fuel_counter >= last_fuel_counter) {
            fuel_diff_ul = fuel_counter - last_fuel_counter;
        }
        else {
            Serial.println("⚠ Counter decreased unexpectedly (MO5_Verbrauch)");
            fuel_diff_ul = 0;
        }

        // Add to total (µl)
        data.total_fuel_ul += fuel_diff_ul;

        // Calculate instantaneous consumption (l/100km or negative L/h for idle)
        float time_diff_sec = (now - last_fuel_time) / 1000000.0;

        if (time_diff_sec > 0) {
            if (data.speed >= 1.0) {
                float l_per_sec = (fuel_diff_ul / 1000000.0) / time_diff_sec;
                float l_per_hour = l_per_sec * 3600.0;
                data.instant_consumption = (l_per_hour / data.speed) * 100.0;

                // Sanity check
                if (data.instant_consumption > 99.9 || data.instant_consumption < 0) {
                    data.instant_consumption = 0.0;
                }
            }
            else if (data.speed < 1.0 && fuel_diff_ul > 0) {
                // Idling - L/h (negative to indicate idle)
                float l_per_sec = (fuel_diff_ul / 1000000.0) / time_diff_sec;
                data.instant_consumption = -(l_per_sec * 3600.0);
            }
        }
    }
    else {
        first_fuel_message = false;
    }

    last_fuel_counter = fuel_counter;
    last_overflow_flag = overflow_flag;
    last_fuel_time = now;
}

void CANParser::parseSpeedMessage(twai_message_t &msg) {
    // Kombi_1 (0x320) signals from vw_pq.dbc:
    // Geschwindigkeit__Kombi_1_: bits 25-39 (15-bit), scale 0.01
    uint16_t raw_speed = ((msg.data[4] << 7) | (msg.data[3] >> 1)) & 0x7FFF;
    data.speed = raw_speed * 0.01; // km/h
}

void CANParser::parseRPMMessage(twai_message_t &msg) {
    // Motor_1 (0x280) signals from vw_pq.dbc:
    // Motordrehzahl: Engine Speed, bits 16-31 (16-bit), scale 0.25
    uint16_t raw_rpm = (msg.data[3] << 8) | msg.data[2];
    data.rpm = raw_rpm * 0.25; // RPM
}

void CANParser::parseCoolantTempMessage(twai_message_t &msg) {
    // Motor_2 (0x288) signals from vw_pq.dbc:
    // MO2_Kuehlm_T: Engine coolant temperature or substitute value, byte 1, scale 0.75, offset -48
    uint8_t raw_temp = msg.data[1];
    data.coolant_temp = (raw_temp * 0.75) - 48; // °C
}

void CANParser::resetTrip() {
    data.trip_distance = 0;
    data.trip_fuel_used = 0;
    data.average_consumption = 0;
    data.total_fuel_ul = 0;
    last_trip_update = millis();
    Serial.println("Trip reset");
}