#ifndef CAN_PARSER_H
#define CAN_PARSER_H

#include <Arduino.h>
#include "driver/twai.h"

// Structure to hold trip data
struct TripData
{
    float distance;            // Trip distance (km)
    float fuel_used;           // Trip fuel used (liters)
    uint32_t time_driven;      // Time driven (seconds)
    float average_consumption; // Average fuel consumption (l/100km)
    float average_speed;       // Average speed (km/h)
};

// Structure to hold all vehicle data
// Signal names and descriptions from vw_pq.dbc
struct VehicleData
{
    float speed;                   // Geschwindigkeit__Kombi_1_ (km/h)
    float displayed_speed;         // Angezeigte_Geschwindigkeit (km/h)
    float instant_consumption;     // MO5_Verbrauch (l/100km, negative = L/h for idle)
    float coolant_temp;            // MO2_Kuehlm_T (°C)
    uint32_t total_fuel_ul;        // Total fuel in µl (accumulator for trip calculations)
    bool data_valid;               // true if receiving data
    bool door_driver;              // Fahrertuer_geoeffnet (driver door open)
    bool door_passenger;           // Beifahrertuer_geoeffnet (passenger door open)
    bool door_rear_left;           // Tuer_hinten_links_geoeffnet (rear left door open)
    bool door_rear_right;          // Tuer_hinten_rechts_geoeffnet (rear right door open)
    bool door_hood;                // Motorhaube_geoeffnet (hood open)
    bool door_trunk;               // Heckdeckel_geoeffnet (trunk open)
    uint8_t dimming_level;         // Klemme_58d__BSG_Kombi_ (instrument cluster dimming, 0-100%, processed)
    uint8_t raw_dimming_level;     // Klemme_58d__BSG_Kombi_ (raw dimming value, 0-100%)
    float cruise_set_speed;        // MO2_GRA_Soll (cruise control set speed, km/h)
    uint8_t cruise_control_status; // MO2_Sta_GRA (cruise control status, 0=off)
    bool cruise_main_switch_on;    // MO5_GRA_Hauptsch (cruise control main switch)
    float outside_temp;            // Aussentemperatur_gefiltert (°C)
    float fuel_level;              // Tankinhalt (liters)
    uint32_t odometer;             // Kilometerstand (km)

    // Trip data - two independent trips
    TripData trip1; // Auto-resets after 30 min CAN timeout
    TripData trip2; // Manual reset only

    // Warning indicators from Kombi_1 (0x320)
    bool warning_low_fuel;            // Tankwarnung (bit 23)
    bool warning_oil_pressure;        // Dynamische_Oeldruckwarnung (bit 3)
    bool warning_coolant;             // Kuehlmittelmangel (bit 4)
    uint8_t warning_brake;            // Bremsinfo (bits 8-9, 2-bit value)
    bool warning_brake_fluid_high;    // GPIO32 brake fluid warning input
    bool warning_brake_pad_wear_high; // GPIO25 brake pad wear warning input
    bool can_wake_line_high;          // GPIO33 CAN wake line state
    float can_wake_voltage;           // GPIO33 wake line voltage after divider scaling (V)

    // Airbag_1 (0x050) warning and seat-belt signals
    bool warning_airbag_deactivated;  // Airbag_deaktiviert (bit 9)
    bool warning_airbag_fault;        // Fehlerspeichereintrag (bit 19)
    bool seatbelt_driver_fastened;    // Gurtschalter_Fahrer (bit 12)
    bool seatbelt_passenger_fastened; // Gurtschalter_Beifahrer (bit 14)
    bool passenger_seat_occupied;     // Frei_Airbag_1_2 (bit 18)

    // Distance to empty calculation
    float long_term_avg_consumption; // Long-term average consumption (l/100km)
    float distance_to_empty;         // Calculated distance to empty (km)
    bool distance_to_empty_valid;    // True once DTE can be calculated from valid inputs
    int consumption_samples;         // Number of valid samples collected

    // Steering wheel buttons from Lenkradtasten (0x5C1)
    uint8_t steering_button; // Current button state (0 = no button)

    // Ignition state from mZAS_Status (0x2C3)
    bool ignition_on; // ZS1_ZAS_Kl_15 (ignition on/off)

    // Engine RPM from Motor_1 (0x280)
    float rpm; // Motordrehzahl (U/min)

    // Oil temperature from Motor_7 (0x555)
    float oil_temp;                     // MO7_Oeltemperatur (°C)
    bool warning_oil_temp_sensor_fault; // MO7_Fehler_Oel_Temp (bit 4): oil temperature sensor fault

    // Low beam status from Licht_1 (0x531)
    bool low_beam_on; // LIA_Abblendlicht (low beam on/off)

    // Washer fluid warning from Kombi_k1 (0x621)
    bool warning_washer_fluid; // KO1_WaschWasser (washer fluid warning)
    bool warning_handbrake;    // KO1_Handbremse (handbrake engaged)

    // Light fault signals from mAnhaenger_1 (0x595)
    bool warning_trailer_bl;        // AG1_BL_def (bit 0): brake light defective
    bool warning_trailer_nsl;       // AG1_NSL_def (bit 1): rear fog light defective
    bool warning_trailer_rfl;       // AG1_RFL_def (bit 2): reverse light defective
    bool warning_trailer_blinker_r; // AG1_Blinker_r_def (bit 10): right turn signal defective
    bool warning_trailer_licht_r;   // AG1_Licht_r_def (bit 11): right tail light defective
    bool warning_trailer_blinker_l; // AG1_Blinker_l_def (bit 14): left turn signal defective
    bool warning_trailer_licht_l;   // AG1_Licht_l_def (bit 15): left tail light defective

    // Light fault signals from 0x631 (Licht_Fehler)
    bool warning_light_fl_high_beam; // Byte 0, Bit 4: Front left high beam defective
    bool warning_light_fl_low_beam;  // Byte 0, Bit 5: Front left low beam defective
    bool warning_light_fl_indicator; // Byte 0, Bit 7: Front left indicator defective
    bool warning_light_fr_high_beam; // Byte 1, Bit 4: Front right high beam defective
    bool warning_light_fr_low_beam;  // Byte 1, Bit 5: Front right low beam defective
    bool warning_light_fr_indicator; // Byte 1, Bit 7: Front right indicator defective
    bool warning_light_rl_fog;       // Byte 2, Bit 3: Rear left fog light defective
    bool warning_light_rl_brake;     // Byte 2, Bit 5: Rear left brake light defective
    bool warning_light_rl_tail;      // Byte 2, Bit 6: Rear left tail/driving light defective
    bool warning_light_rl_indicator; // Byte 2, Bit 7: Rear left indicator defective
    bool warning_light_rr_reverse;   // Byte 3, Bit 3: Rear right reverse light defective
    bool warning_light_rr_brake;     // Byte 3, Bit 5: Rear right brake light defective
    bool warning_light_rr_tail;      // Byte 3, Bit 6: Rear right tail/driving light defective
    bool warning_light_rr_indicator; // Byte 3, Bit 7: Rear right indicator defective

    // Motor_5 (0x480) display-text warning flags
    bool warning_tde_text;   // MO5_TDE_Text (bit 45): "Tankdeckel prüfen."
    bool warning_motortext1; // MO5_Motortext1 (bit 52): combined with motortext2 → "Motorstörung."
    bool warning_motortext2; // MO5_Motortext2 (bit 53): combined with motortext1 → "Motorstörung."
    bool warning_motortext3; // MO5_Motortext3 (bit 54): "Störung im Kraftstoffsystem."

    // CAN bus activity tracking
    unsigned long last_can_message_time;  // Timestamp of last received message
    unsigned long last_can_activity_time; // Timestamp of last CAN activity (for Trip 1 auto-reset)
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

    // Dual trip tracking
    unsigned long trip1_last_update;
    unsigned long trip2_last_update;
    float trip1_time_fractional;
    float trip2_time_fractional;

    // Odometer persistence
    uint32_t last_saved_odometer;
    unsigned long last_odometer_save_time;

    // TWAI sync monitoring and recovery
    bool network_synced;
    unsigned long last_sync_check_time;
    bool last_can_wake_line_state;
    unsigned long last_battery_update_ms;
    void reinitializeTWAI();

    // CAN message logging
    bool loggingEnabled;
    unsigned long startTime;
    void logCANMessage(const twai_message_t &msg);

    // Power optimization: adjustable message processing rate
    int maxMessagesPerUpdate;

    // Ignition timing for gating startup-only warnings
    unsigned long ignition_on_since;

    // Parsing functions for DBC signals
    void parseRPMMessage(twai_message_t &msg);            // Motor_1 (0x280)
    void parseFuelMessage(twai_message_t &msg);           // Motor_5 (0x480)
    void parseAirbagMessage(twai_message_t &msg);         // Airbag_1 (0x050)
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
    void parseTrailerMessage(twai_message_t &msg);        // mAnhaenger_1 (0x595)
    void parseLichtFehlerMessage(twai_message_t &msg);    // Licht_Fehler (0x631)

    void updateDistanceToEmpty(); // Calculate distance to empty

public:
    CANParser();
    void begin();
    void handleCpuFrequencyChange();
    void update();
    VehicleData getData() { return data; }
    void resetTrip(int tripNum); // Reset trip 1 or 2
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