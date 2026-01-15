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

public:
    CANParser();
    void begin();
    void update();
    VehicleData getData() { return data; }
    void resetTrip();
};

#endif