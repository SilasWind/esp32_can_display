#ifndef CAN_PARSER_H
#define CAN_PARSER_H

#include <Arduino.h>
#include "driver/twai.h"

// Structure to hold all vehicle data
// Signal names and descriptions from vw_pq.dbc
struct VehicleData
{
    float speed;               // Geschwindigkeit__Kombi_1_ (km/h)
    float rpm;                 // Motordrehzahl (RPM)
    float instant_consumption; // MO5_Verbrauch (l/100km, negative = L/h for idle)
    float average_consumption; // Average fuel consumption (l/100km)
    float coolant_temp;        // MO2_Kuehlm_T (°C)
    float trip_fuel_used;      // Trip fuel used (liters)
    float trip_distance;       // Trip distance (km)
    uint32_t total_fuel_ul;    // Total fuel in µl
    bool data_valid;           // true if receiving data
    
    // New fields
    bool door_driver;          // Fahrertuer_geoeffnet (driver door open)
    bool door_passenger;       // Beifahrertuer_geoeffnet (passenger door open)
    bool door_rear_left;       // Tuer_hinten_links_geoeffnet (rear left door open)
    bool door_rear_right;      // Tuer_hinten_rechts_geoeffnet (rear right door open)
    bool door_hood;            // Motorhaube_geoeffnet (hood open)
    bool door_trunk;           // Heckdeckel_geoeffnet (trunk open)
    float cruise_set_speed;    // MO2_GRA_Soll (cruise control set speed, km/h)
    float outside_temp;        // Aussentemperatur_gefiltert (°C)
    float fuel_level;          // Tankinhalt (liters)
    uint32_t odometer;         // Kilometerstand (km)
    
    // Distance to empty calculation
    float long_term_avg_consumption;  // Long-term average consumption (l/100km)
    float distance_to_empty;          // Calculated distance to empty (km)
    int consumption_samples;          // Number of valid samples collected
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

    // Trip tracking
    unsigned long last_trip_update;

    // Parsing functions for DBC signals
    void parseFuelMessage(twai_message_t &msg);        // Motor_5 (0x480)
    void parseSpeedMessage(twai_message_t &msg);       // Kombi_1 (0x320)
    void parseRPMMessage(twai_message_t &msg);         // Motor_1 (0x280)
    void parseCoolantTempMessage(twai_message_t &msg); // Motor_2 (0x288)
    void parseDoorStatusMessage(twai_message_t &msg);  // BSG_Kombi (0x470)
    void parseOutsideTempMessage(twai_message_t &msg); // Kombi_2 (0x420)
    void parseFuelLevelMessage(twai_message_t &msg);   // Kombi_1 (0x320) - already parsed
    void parseOdometerMessage(twai_message_t &msg);    // Kombi_3 (0x520)
    
    void updateDistanceToEmpty();                      // Calculate distance to empty

public:
    CANParser();
    void begin();
    void update();
    VehicleData getData() { return data; }
    void resetTrip();
};

#endif