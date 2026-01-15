#include <Arduino.h>
#include "can_parser.h"
#include "display_manager.h"
#include "button_manager.h"

// Create objects
CANParser canParser;
DisplayManager display;
ButtonManager buttons;

void setup() {
    Serial.begin(115200);
    Serial.println("\n\n=== Golf V CAN Display ===");
    
    // Initialize buttons
    buttons.begin();
    
    // Initialize display (backlight turns on automatically at 100%)
    Serial.println("Initializing display...");
    display.begin();
    
    // Initialize CAN
    Serial.println("Initializing CAN...");
    canParser.begin();
    
    Serial.println("Setup complete!");
    Serial.println("Backlight: 100% (default)");
}

void loop() {
    // Update CAN data
    canParser.update();
    
    // Get latest data
    VehicleData data = canParser.getData();
    
    // Update display
    display.update(data);
    
    // Update button states
    buttons.update();
    
    // Handle button presses
    if (buttons.isSwitchScreenPressed()) {
        // Toggle menu on/off
        display.toggleMenu();
    }
    
    if (display.isMenuActive()) {
        // Menu navigation mode
        if (buttons.isMenuUpPressed()) {
            display.menuUp();
        }
        
        if (buttons.isMenuDownPressed()) {
            display.menuDown();
        }
        
        if (buttons.isConfirmPressed()) {
            display.menuConfirm();
        }
    } else {
        // Normal mode - cycle center data
        if (buttons.isMenuUpPressed()) {
            display.cycleCenterDataUp();
            Serial.println("MENU UP → Next data mode");
        }
        
        if (buttons.isMenuDownPressed()) {
            display.cycleCenterDataDown();
            Serial.println("MENU DOWN → Previous data mode");
        }
        
        if (buttons.isConfirmPressed()) {
            Serial.println("CONFIRM pressed (not assigned in normal mode)");
        }
    }
    
    // Future trip reset with long press
    if (buttons.isConfirmLongPressed()) {
        canParser.resetTrip();
        Serial.println("CONFIRM long press → Trip reset!");
    }
    
    // Small delay to prevent overwhelming the display
    delay(100);
}