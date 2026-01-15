#include <Arduino.h>
#include "can_parser.h"
#include "display_manager.h"

// Create objects
CANParser canParser;
DisplayManager display;

// Button pins (for screen switching - adjust to your wiring)
#define BUTTON_NEXT 34
#define BUTTON_PREV 35
#define BUTTON_RESET 36

// Button debouncing
unsigned long lastButtonPress = 0;
const unsigned long DEBOUNCE_DELAY = 200;

void setup() {
    Serial.begin(115200);
    Serial.println("\n\n=== Golf V CAN Display ===");
    
    // Initialize button pins
    // pinMode(BUTTON_NEXT, INPUT_PULLUP);
    // pinMode(BUTTON_PREV, INPUT_PULLUP);
    // pinMode(BUTTON_RESET, INPUT_PULLUP);
    
    // Initialize display
    // Serial.println("Initializing display...");
    // display.begin();
    
    // Initialize CAN
    Serial.println("Initializing CAN...");
    canParser.begin();
    
    Serial.println("Setup complete!");
}

void loop() {
    // Update CAN data
    canParser.update();
    
    // Get latest data
    VehicleData data = canParser.getData();

    Serial.printf("Speed: %.2f km/h, RPM: %.0f, InstCons: %.2f l/100km, Coolant: %.1f C, AvgCons: %.2f l/100km\n",
                  data.speed, data.rpm, data.instant_consumption, data.coolant_temp, data.average_consumption);
    
    // Update display
    // display.update(data);
    
    // Handle buttons
    // unsigned long now = millis();
    // if (now - lastButtonPress > DEBOUNCE_DELAY) {
        
    //     // Next screen button
    //     if (digitalRead(BUTTON_NEXT) == LOW) {
    //         display.nextScreen();
    //         lastButtonPress = now;
    //         Serial.printf("Screen: %d\n", display.getCurrentScreen());
    //     }
        
    //     // Previous screen button
    //     if (digitalRead(BUTTON_PREV) == LOW) {
    //         display.previousScreen();
    //         lastButtonPress = now;
    //         Serial.printf("Screen: %d\n", display.getCurrentScreen());
    //     }
        
    //     // Reset trip button
    //     if (digitalRead(BUTTON_RESET) == LOW) {
    //         canParser.resetTrip();
    //         lastButtonPress = now;
    //     }
    // }
    
    // Small delay to prevent overwhelming the display
    delay(100);
}