#ifndef BUTTON_MANAGER_H
#define BUTTON_MANAGER_H

#include <Arduino.h>

// Available GPIO pins for debug/testing buttons
// These are free input-only pins on the ESP32 dev board and avoid the CAN/display wiring.
#define BTN_SWITCH_SCREEN 34 // Short to GND to switch screen
#define BTN_MENU_UP 35       // Short to GND for menu up / brightness up
#define BTN_MENU_DOWN 12     // Short to GND for menu down / brightness down
#define BTN_CONFIRM 14       // Short to GND for confirm

#define DEBOUNCE_MS 50
#define LONG_PRESS_MS 2000
#define TRIGGER_COOLDOWN_MS 200 // Minimum time between button triggers

class ButtonManager
{
private:
    struct Button
    {
        uint8_t pin;
        unsigned long pressTime;
        unsigned long lastTriggerTime;
        bool wasPressed;
        bool longPressHandled;
    };

    Button buttons[4];

public:
    ButtonManager();
    void begin();
    void update();

    // Check button states (single press)
    bool isSwitchScreenPressed();
    bool isMenuUpPressed();
    bool isMenuDownPressed();
    bool isConfirmPressed();
    bool isConfirmLongPressed(); // For future trip reset
};

#endif
