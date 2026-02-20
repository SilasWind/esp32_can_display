#ifndef CAN_PARSER_H
#define CAN_PARSER_H

#include <Arduino.h>
#include "driver/twai.h"

// Structure to hold all vehicle data
// Signal names and descriptions from vw_pq.dbc
struct VehicleData
{
    float speed;                   // Geschwindigkeit__Kombi_1_ (km/h)
    float displayed_speed;         // Angezeigte_Geschwindigkeit (km/h)
    float instant_consumption;     // MO5_Verbrauch (l/100km, negative = L/h for idle)
    float average_consumption;     // Average fuel consumption (l/100km)
    float coolant_temp;            // MO2_Kuehlm_T (°C)
    float trip_fuel_used;          // Trip fuel used (liters)
    float trip_distance;           // Trip distance (km)
    uint32_t total_fuel_ul;        // Total fuel in µl
    bool data_valid;               // true if receiving data
    bool door_driver;              // Fahrertuer_geoeffnet (driver door open)
    bool door_passenger;           // Beifahrertuer_geoeffnet (passenger door open)
    bool door_rear_left;           // Tuer_hinten_links_geoeffnet (rear left door open)
    bool door_rear_right;          // Tuer_hinten_rechts_geoeffnet (rear right door open)
    bool door_hood;                // Motorhaube_geoeffnet (hood open)
    bool door_trunk;               // Heckdeckel_geoeffnet (trunk open)
    float cruise_set_speed;        // MO2_GRA_Soll (cruise control set speed, km/h)
    uint8_t cruise_control_status; // MO2_Sta_GRA (cruise control status, 0=off)
    float outside_temp;            // Aussentemperatur_gefiltert (°C)
    float fuel_level;              // Tankinhalt (liters)
    uint32_t odometer;             // Kilometerstand (km)
    float average_speed;           // Average speed (km/h)
    uint32_t time_driven;          // Time driven (seconds)

    // Warning indicators from Kombi_1 (0x320)
    bool warning_low_fuel;     // Tankwarnung (bit 23)
    bool warning_oil_pressure; // Dynamische_Oeldruckwarnung (bit 3)
    bool warning_coolant;      // Kuehlmittelmangel (bit 4)
    uint8_t warning_brake;     // Bremsinfo (bits 8-9, 2-bit value)

    // Distance to empty calculation
    float long_term_avg_consumption; // Long-term average consumption (l/100km)
    float distance_to_empty;         // Calculated distance to empty (km)
    int consumption_samples;         // Number of valid samples collected

    // Steering wheel buttons from Lenkradtasten (0x5C1)
    uint8_t steering_button; // Current button state (0 = no button)

    // Ignition state from mZAS_Status (0x2C3)
    bool ignition_on; // ZS1_ZAS_Kl_15 (ignition on/off)

    // Engine RPM from Motor_1 (0x280)
    float rpm; // Motordrehzahl (U/min)

    // Oil temperature from Motor_7 (0x555)
    float oil_temp; // MO7_Oeltemperatur (°C)

    // Low beam status from Licht_1 (0x531)
    bool low_beam_on; // LIA_Abblendlicht (low beam on/off)

    // Washer fluid warning from Kombi_k1 (0x621)
    bool warning_washer_fluid; // KO1_WaschWasser (washer fluid warning)

    // Display reset signals from mDisplay_1 (0x62F)
    bool display_reset;        // DY1_Reset (bit 1)
    bool display_global_reset; // DY1_Global_Reset (bit 2)
    bool mfa_reset;            // DY1_MFA_Reset (bit 6)

    // CAN bus activity tracking
    unsigned long last_can_message_time; // Timestamp of last received message
};

class CANParser
{
private:
    VehicleData data;

    // Fuel consumption tracking (MO5_Verbrauch, MO5_UeberlVerb)
    uint16_t last_fuel_counter;
    bool last_overflow_flag;
    unsigned long last_fuel_time;
    bool first_fuel_message;
    unsigned long last_consumption_calc_time;

    // Trip tracking
    unsigned long last_trip_update;
    float time_driven_fractional; // Accumulator for fractional seconds

    // Odometer persistence
    uint32_t last_saved_odometer;
    unsigned long last_odometer_save_time;

    // TWAI sync monitoring and recovery
    bool network_synced;
    unsigned long last_sync_check_time;
    void reinitializeTWAI();

    // Display reset signal edge detection (for trip reset)
    bool last_display_reset;
    bool last_display_global_reset;
    bool last_mfa_reset;

    // CAN message logging
    bool loggingEnabled;
    unsigned long startTime;
    void logCANMessage(const twai_message_t &msg);

    // Power optimization: adjustable message processing rate
    int maxMessagesPerUpdate;

    // Parsing functions for DBC signals
    void parseRPMMessage(twai_message_t &msg);            // Motor_1 (0x280)
    void parseFuelMessage(twai_message_t &msg);           // Motor_5 (0x480)
    void parseSpeedMessage(twai_message_t &msg);          // Kombi_1 (0x320)
    void parseCoolantTempMessage(twai_message_t &msg);    // Motor_2 (0x288)
    void parseDoorStatusMessage(twai_message_t &msg);     // BSG_Kombi (0x470)
    void parseOutsideTempMessage(twai_message_t &msg);    // Kombi_2 (0x420)
    void parseFuelLevelMessage(twai_message_t &msg);      // Kombi_1 (0x320) - already parsed
    void parseWarningsMessage(twai_message_t &msg);       // Kombi_1 (0x320) - warnings
    void parseOdometerMessage(twai_message_t &msg);       // Kombi_3 (0x520)
    void parseSteeringButtonMessage(twai_message_t &msg); // Lenkradtasten (0x5C1)
    void parseIgnitionMessage(twai_message_t &msg);       // mZAS_Status (0x2C3)
    void parseOilTempMessage(twai_message_t &msg);        // Motor_7 (0x555)
    void parseLowBeamMessage(twai_message_t &msg);        // Licht_1 (0x531)
    void parseWasherFluidMessage(twai_message_t &msg);    // Kombi_k1 (0x621)
    void parseDisplayResetMessage(twai_message_t &msg);   // mDisplay_1 (0x62F)

    void updateDistanceToEmpty(); // Calculate distance to empty

public:
    CANParser();
    void begin();
    void update();
    VehicleData getData() { return data; }
    void resetTrip();
    void enableLogging();
    void disableLogging();
    bool isLogging() { return loggingEnabled; }

    // Power optimization: set max CAN messages processed per update cycle
    // Lower values reduce CPU usage but may miss button presses or fast-changing data
    // Default: 32 messages/update (good for full operation)
    // Power save: 8 messages/update (sufficient for monitoring ignition/CAN activity)
    void setMaxMessagesPerUpdate(int max) { maxMessagesPerUpdate = max; }
};

#endif