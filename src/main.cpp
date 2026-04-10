#include <Arduino.h>
#include "can_parser.h"
#include "display_manager.h"
#include <esp_wifi.h>
#include <esp_bt.h>

// Debug mode - enables GPIO button fallback (for testing without car)
// #define DEBUG_MODE

#ifdef DEBUG_MODE
#include "button_manager.h"
#endif

// Power management
#define CPU_FREQ_HIGH 240 // MHz - Full performance mode
#define CPU_FREQ_LOW 80   // MHz - Power saving mode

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

#ifdef DEBUG_MODE
ButtonManager buttons;
#endif

// Button debouncing for CAN steering wheel buttons
uint8_t lastSteeringButton = SW_BTN_NO_BUTTON;
unsigned long lastButtonTime = 0;
const unsigned long BUTTON_DEBOUNCE_MS = 50;

// Long press detection for OK button (trip reset)
unsigned long okButtonPressTime = 0;
bool okLongPressHandled = false;
bool okShortPressHandled = false;
const unsigned long OK_LONG_PRESS_MS = 2000; // 2 seconds

void setup()
{
    Serial.begin(115200);

    // Disable WiFi and Bluetooth to save power
    esp_wifi_stop();
    esp_wifi_deinit();
    esp_bt_controller_disable();
    Serial.println("✓ WiFi and Bluetooth disabled for power saving");

    // Start at high CPU frequency for initialization
    setCpuFrequencyMhz(CPU_FREQ_HIGH);
    Serial.printf("CPU frequency: %d MHz\n", getCpuFrequencyMhz());

#ifdef DEBUG_MODE
    // Initialize GPIO buttons (debug/testing only)
    buttons.begin();
#endif

    // Initialize display (backlight turns on automatically at 100%)
    Serial.println("Initializing display...");
    display.begin();
#ifdef DEBUG_MODE
    display.setDebugMode(true);
#endif

    // Initialize CAN
    Serial.println("Initializing CAN...");
    canParser.begin();

    // canParser.enableLogging();

    Serial.println("Setup complete!");
    Serial.println("Backlight: 100% (default)");
}

void loop()
{
    // Handle serial commands (e.g., "TIME HH:MM" to set clock)
    // Uses a static C-style buffer to avoid heap fragmentation from Arduino String
    if (Serial.available() > 0)
    {
        static char cmdBuf[64];
        int len = Serial.readBytesUntil('\n', cmdBuf, sizeof(cmdBuf) - 1);
        cmdBuf[len] = '\0';

        // Trim trailing whitespace
        while (len > 0 && (cmdBuf[len - 1] == ' ' || cmdBuf[len - 1] == '\r' || cmdBuf[len - 1] == '\t'))
            cmdBuf[--len] = '\0';

        // Trim leading whitespace
        char *cmd = cmdBuf;
        while (*cmd == ' ' || *cmd == '\t')
            cmd++;

        if (strncmp(cmd, "TIME ", 5) == 0)
        {
            // Parse "TIME HH:MM" command
            char *timeStr = cmd + 5;
            char *colon = strchr(timeStr, ':');
            if (colon != NULL && colon != timeStr)
            {
                int hours = atoi(timeStr);
                int minutes = atoi(colon + 1);

                if (hours >= 0 && hours < 24 && minutes >= 0 && minutes < 60)
                {
                    display.setTime(hours, minutes);
                    Serial.printf("✓ Time set to %02d:%02d\n", hours, minutes);
                }
                else
                {
                    Serial.println("✗ Invalid time format. Use: TIME HH:MM (e.g., TIME 14:30)");
                }
            }
            else
            {
                Serial.println("✗ Invalid format. Use: TIME HH:MM");
            }
        }
        else if (strcmp(cmd, "HELP") == 0)
        {
            Serial.println("Available serial commands:");
            Serial.println("  TIME HH:MM - Set clock time (e.g., TIME 14:30)");
            Serial.println("  HELP       - Show this help message");
        }
        else if (cmd[0] != '\0')
        {
            Serial.printf("✗ Unknown command: %s (type HELP for available commands)\n", cmd);
        }
    }

    // Update CAN data FIRST (critical timing - must happen before any blocking operations)
    canParser.update();

    // Get latest data (const reference avoids copying the large VehicleData struct)
    const VehicleData &data = canParser.getData();

    // Update display (uses CAN data to determine mode)
    display.update(data);

#ifdef DEBUG_MODE
    // Update GPIO button states (debug/testing only)
    buttons.update();
#endif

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
            // Normal mode: short press = cycle data (fired on release), long press = media skip
            // Press time is tracked below; action is deferred to button release
        }
    }

    // Reset lastSteeringButton when button is released
    if (data.steering_button == SW_BTN_NO_BUTTON)
    {
        // Handle OK button short press (trip cycling) when released
        if (lastSteeringButton == SW_BTN_OK &&
            okButtonPressTime > 0 &&
            !okLongPressHandled &&
            !okShortPressHandled &&
            (currentTime - okButtonPressTime) < OK_LONG_PRESS_MS &&
            !display.isMenuActive())
        {
            if (display.isNotificationActive())
            {
                display.acknowledgeNotification();
                Serial.println("Steering: OK short press → Acknowledge notification");
            }
            else if (display.isDoorViewVisible())
            {
                display.acknowledgeDoors();
                Serial.println("Steering: OK short press → Acknowledge doors");
            }
            else
            {
                display.cycleTripDisplay();
                Serial.println("Steering: OK short press → Cycle trip");
            }
        }

        // Handle MENU UP press (data cycle) on release
        if (lastSteeringButton == SW_BTN_MENU_UP &&
            !display.isMenuActive())
        {
            display.cycleCenterDataUp();
            Serial.println("Steering: MENU_UP → Next data mode");
        }

        // Handle MENU DOWN press (data cycle) on release
        if (lastSteeringButton == SW_BTN_MENU_DOWN &&
            !display.isMenuActive())
        {
            display.cycleCenterDataDown();
            Serial.println("Steering: MENU_DOWN → Previous data mode");
        }

        lastSteeringButton = SW_BTN_NO_BUTTON;
        okButtonPressTime = 0;
        okLongPressHandled = false;
        okShortPressHandled = false;
    }

    // Track OK button press time for long press detection
    if (data.steering_button == SW_BTN_OK && okButtonPressTime == 0)
    {
        okButtonPressTime = currentTime;
    }

    // Handle OK long press (2 seconds) for trip reset
    if (data.steering_button == SW_BTN_OK &&
        okButtonPressTime > 0 &&
        !okLongPressHandled &&
        (currentTime - okButtonPressTime) >= OK_LONG_PRESS_MS)
    {
        canParser.resetTrip(display.getSelectedTrip());
        okLongPressHandled = true;
        okShortPressHandled = true; // Prevent short press from triggering on release
        Serial.printf("Steering: OK long press (2s) → Trip %d reset!\n", display.getSelectedTrip());
    }

#ifdef DEBUG_MODE
    // Handle GPIO button presses (fallback for testing without car)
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
                if (display.isNotificationActive())
                {
                    display.acknowledgeNotification();
                }
                else if (display.isDoorViewVisible())
                {
                    display.acknowledgeDoors();
                    Serial.println("GPIO: CONFIRM → Acknowledge doors");
                }
                else
                {
                    Serial.println("GPIO: CONFIRM pressed (not assigned in normal mode)");
                }
            }
        }
    }

    // Future trip reset with long press
    if (buttons.isConfirmLongPressed())
    {
        canParser.resetTrip(2);
        Serial.println("CONFIRM long press → Trip reset!");
    }
#endif

    // Power management: adjust CPU frequency and loop delay based on display mode
    static DisplayManager::DisplayMode lastDisplayMode = DisplayManager::DisplayMode::FULL;
    DisplayManager::DisplayMode currentMode = display.getDisplayMode();

    // Change CPU frequency when display mode changes
    if (currentMode != lastDisplayMode)
    {
        if (currentMode == DisplayManager::DisplayMode::OFF)
        {
            // Screen off: reduce CPU to minimum
            setCpuFrequencyMhz(CPU_FREQ_LOW);
            canParser.setMaxMessagesPerUpdate(8);
            Serial.printf("Power save: CPU → %d MHz, CAN → 8 msg/update (screen OFF)\n", getCpuFrequencyMhz());
        }
        else if (currentMode == DisplayManager::DisplayMode::LIMITED)
        {
            // Limited mode: use low CPU frequency
            setCpuFrequencyMhz(CPU_FREQ_LOW);
            canParser.setMaxMessagesPerUpdate(16);
            Serial.printf("Power save: CPU → %d MHz, CAN → 16 msg/update (screen LIMITED)\n", getCpuFrequencyMhz());
        }
        else // FULL mode
        {
            // Full mode: use high CPU frequency
            setCpuFrequencyMhz(CPU_FREQ_HIGH);
            canParser.setMaxMessagesPerUpdate(32);
            Serial.printf("Performance: CPU → %d MHz, CAN → 32 msg/update (screen FULL)\n", getCpuFrequencyMhz());
        }
        lastDisplayMode = currentMode;
    }

    // Add delay to reduce power consumption
    // Longer delay when screen is off, shorter when active
    if (currentMode == DisplayManager::DisplayMode::OFF)
    {
        delay(100); // 100ms delay = ~10 Hz update rate (sufficient for CAN monitoring)
    }
    else if (currentMode == DisplayManager::DisplayMode::LIMITED)
    {
        delay(20); // 20ms delay = ~50 Hz update rate
    }
    else
    {
        delay(10); // 10ms delay = ~100 Hz update rate
    }
}