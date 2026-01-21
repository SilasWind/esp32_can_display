#include <Arduino.h>
#include "can_parser.h"
#include "display_manager.h"
#include "button_manager.h"

// Steering wheel button values from Lenkradtasten (0x5C1)
#define SW_BTN_NO_BUTTON 0
#define SW_BTN_VOLUME_UP 6
#define SW_BTN_VOLUME_DOWN 7
#define SW_BTN_STAR 43
#define SW_BTN_PHONE 26
#define SW_BTN_OK 40
#define SW_BTN_MENU_UP 34
#define SW_BTN_MENU_DOWN 35
#define SW_BTN_CHANGE_SCREEN 10

// Create objects
CANParser canParser;
DisplayManager display;
ButtonManager buttons;

// Button debouncing for CAN steering wheel buttons
uint8_t lastSteeringButton = SW_BTN_NO_BUTTON;
unsigned long lastButtonTime = 0;
const unsigned long BUTTON_DEBOUNCE_MS = 200;

void setup()
{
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

    // Optional: Enable CAN message logging to Serial
    // Uncomment to log all CAN messages in candump format
    // You can redirect serial output to a file on your computer:
    // platformio device monitor > canlog.txt
    canParser.enableLogging();

    Serial.println("Setup complete!");
    Serial.println("Backlight: 100% (default)");
}

void loop()
{
    // Update CAN data
    canParser.update();

    // Get latest data
    VehicleData data = canParser.getData();

    // Update display
    display.update(data);

    // Update button states
    buttons.update();

    // Handle steering wheel button presses (CAN-based, priority over GPIO)
    bool steeringButtonPressed = false;
    unsigned long currentTime = millis();

    if (data.steering_button != SW_BTN_NO_BUTTON &&
        data.steering_button != lastSteeringButton &&
        (currentTime - lastButtonTime) > BUTTON_DEBOUNCE_MS)
    {

        steeringButtonPressed = true;
        lastSteeringButton = data.steering_button;
        lastButtonTime = currentTime;

        // Handle steering wheel button actions
        if (data.steering_button == SW_BTN_CHANGE_SCREEN)
        {
            display.toggleMenu();
            Serial.println("Steering: CHANGE_SCREEN → Toggle menu");
        }
        else if (display.isMenuActive())
        {
            // Menu navigation with steering wheel
            if (data.steering_button == SW_BTN_MENU_UP)
            {
                display.menuUp();
                Serial.println("Steering: MENU_UP");
            }
            else if (data.steering_button == SW_BTN_MENU_DOWN)
            {
                display.menuDown();
                Serial.println("Steering: MENU_DOWN");
            }
            else if (data.steering_button == SW_BTN_OK)
            {
                display.menuConfirm();
                Serial.println("Steering: OK → Confirm");
            }
        }
        else
        {
            // Normal mode - cycle center data with steering wheel
            if (data.steering_button == SW_BTN_MENU_UP)
            {
                display.cycleCenterDataUp();
                Serial.println("Steering: MENU_UP → Next data mode");
            }
            else if (data.steering_button == SW_BTN_MENU_DOWN)
            {
                display.cycleCenterDataDown();
                Serial.println("Steering: MENU_DOWN → Previous data mode");
            }
        }
    }

    // Reset lastSteeringButton when button is released
    if (data.steering_button == SW_BTN_NO_BUTTON)
    {
        lastSteeringButton = SW_BTN_NO_BUTTON;
    }

    // Handle GPIO button presses (fallback when steering wheel not used)
    if (!steeringButtonPressed && buttons.isSwitchScreenPressed())
    {
        // Toggle menu on/off
        display.toggleMenu();
    }

    if (!steeringButtonPressed)
    {
        if (display.isMenuActive())
        {
            // Menu navigation mode with GPIO buttons
            if (buttons.isMenuUpPressed())
            {
                display.menuUp();
            }

            if (buttons.isMenuDownPressed())
            {
                display.menuDown();
            }

            if (buttons.isConfirmPressed())
            {
                display.menuConfirm();
            }
        }
        else
        {
            // Normal mode - cycle center data with GPIO buttons
            if (buttons.isMenuUpPressed())
            {
                display.cycleCenterDataUp();
                Serial.println("GPIO: MENU UP → Next data mode");
            }

            if (buttons.isMenuDownPressed())
            {
                display.cycleCenterDataDown();
                Serial.println("GPIO: MENU DOWN → Previous data mode");
            }

            if (buttons.isConfirmPressed())
            {
                Serial.println("GPIO: CONFIRM pressed (not assigned in normal mode)");
            }
        }
    }

    // Future trip reset with long press
    if (buttons.isConfirmLongPressed())
    {
        canParser.resetTrip();
        Serial.println("CONFIRM long press → Trip reset!");
    }

    // Small delay to prevent overwhelming the display
    delay(100);
}