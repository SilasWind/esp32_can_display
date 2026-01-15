#include <Arduino.h>
#include "can_parser.h"
#include "display_manager.h"

// Create objects
CANParser canParser;
DisplayManager display;

// Button pins (adjust to your wiring)
#define BUTTON_NEXT 34
#define BUTTON_PREV 35
#define BUTTON_RESET 36
#define BUTTON_BRIGHTNESS_UP 39    // New button for brightness
#define BUTTON_BRIGHTNESS_DOWN 32  // New button for brightness

// Button debouncing
unsigned long lastButtonPress = 0;
const unsigned long DEBOUNCE_DELAY = 200;

// Long press detection for trip reset
unsigned long resetButtonPressTime = 0;
const unsigned long LONG_PRESS_TIME = 2000;  // 2 seconds

void setup() {
    Serial.begin(115200);
    Serial.println("\n\n=== Golf V CAN Display ===");
    
    // Initialize button pins
    pinMode(BUTTON_NEXT, INPUT_PULLUP);
    pinMode(BUTTON_PREV, INPUT_PULLUP);
    pinMode(BUTTON_RESET, INPUT_PULLUP);
    pinMode(BUTTON_BRIGHTNESS_UP, INPUT_PULLUP);
    pinMode(BUTTON_BRIGHTNESS_DOWN, INPUT_PULLUP);
    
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
    
    // Handle buttons
    unsigned long now = millis();
    
    // Next screen button (short press)
    if (digitalRead(BUTTON_NEXT) == LOW && now - lastButtonPress > DEBOUNCE_DELAY) {
        display.nextScreen();
        lastButtonPress = now;
        Serial.printf("Screen: %d\n", display.getCurrentScreen());
    }
    
    // Previous screen button (short press)
    if (digitalRead(BUTTON_PREV) == LOW && now - lastButtonPress > DEBOUNCE_DELAY) {
        display.previousScreen();
        lastButtonPress = now;
        Serial.printf("Screen: %d\n", display.getCurrentScreen());
    }
    
    // Reset trip button (long press - 2 seconds)
    if (digitalRead(BUTTON_RESET) == LOW) {
        if (resetButtonPressTime == 0) {
            resetButtonPressTime = now;
        }
        else if (now - resetButtonPressTime > LONG_PRESS_TIME) {
            canParser.resetTrip();
            resetButtonPressTime = 0;
            Serial.println("Trip reset!");
        }
    }
    else {
        resetButtonPressTime = 0;
    }
    
    // Brightness up button
    if (digitalRead(BUTTON_BRIGHTNESS_UP) == LOW && now - lastButtonPress > DEBOUNCE_DELAY) {
        int currentBrightness = display.getBrightness();
        int newBrightness = currentBrightness + 10;
        if (newBrightness > 100) newBrightness = 100;
        display.setBrightness(newBrightness);
        lastButtonPress = now;
    }
    
    // Brightness down button
    if (digitalRead(BUTTON_BRIGHTNESS_DOWN) == LOW && now - lastButtonPress > DEBOUNCE_DELAY) {
        int currentBrightness = display.getBrightness();
        int newBrightness = currentBrightness - 10;
        if (newBrightness < 10) newBrightness = 10;  // Minimum 10% so screen doesn't go completely dark
        display.setBrightness(newBrightness);
        lastButtonPress = now;
    }
    
    // Small delay to prevent overwhelming the display
    delay(100);
}