#include <Arduino.h>
#include "can_parser.h"
#include <esp_wifi.h>
#include <esp_bt.h>

// Debug mode - enables GPIO button fallback (for testing without car)
// #define DEBUG_MODE

#ifdef DEBUG_MODE
#include "button_manager.h"
#endif

#ifndef SAVVYCAN_MODE
#include "display_manager.h"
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

#ifndef SAVVYCAN_MODE
DisplayManager display;
#endif

#ifdef DEBUG_MODE
ButtonManager buttons;
#endif

#ifndef SAVVYCAN_MODE
// Button debouncing for CAN steering wheel buttons
uint8_t lastSteeringButton = SW_BTN_NO_BUTTON;
unsigned long lastButtonTime = 0;
const unsigned long BUTTON_DEBOUNCE_MS = 50;

// Long press detection for OK button (trip reset)
unsigned long okButtonPressTime = 0;
bool okLongPressHandled = false;
bool okShortPressHandled = false;
const unsigned long OK_LONG_PRESS_MS = 2000; // 2 seconds
#endif

void setup()
{
#ifdef SAVVYCAN_MODE
    Serial.begin(1000000);
#else
    Serial.begin(115200);
#endif

    // Disable WiFi and Bluetooth to save power
    esp_wifi_stop();
    esp_wifi_deinit();
    esp_bt_controller_disable();
#ifndef SAVVYCAN_MODE
    Serial.println("✓ WiFi and Bluetooth disabled for power saving");
#endif

    // Start at high CPU frequency for initialization
    setCpuFrequencyMhz(CPU_FREQ_HIGH);
#ifndef SAVVYCAN_MODE
    Serial.printf("CPU frequency: %d MHz\n", getCpuFrequencyMhz());
#endif

#ifdef DEBUG_MODE
    // Initialize GPIO buttons (debug/testing only)
    buttons.begin();
#endif

    // Initialize display (backlight turns on automatically at 100%)
#ifndef SAVVYCAN_MODE
    Serial.println("Initializing display...");
    display.begin();
#ifdef DEBUG_MODE
    display.setDebugMode(true);
#endif

    // Set clock to compile-time (= upload time) automatically
    display.setTime(BUILD_HOUR, BUILD_MIN + 1);
    Serial.printf("✓ Time initialized to build time: %02d:%02d\n", BUILD_HOUR, BUILD_MIN);
#endif

    // Initialize CAN
#ifndef SAVVYCAN_MODE
    Serial.println("Initializing CAN...");
#endif
    canParser.begin();

    // canParser.enableLogging();

#ifndef SAVVYCAN_MODE
    Serial.println("Setup complete!");
    Serial.println("Backlight: 100% (default)");
#endif
}

void loop()
{
#ifdef SAVVYCAN_MODE
    // GVRET protocol handler: dispatch commands from SavvyCAN.
    // SavvyCAN marks the connection CONNECTED after receiving a valid GET_CANBUS_PARAMS
    // response (0xF1 0x06), and keeps it alive by sending GET_NUM_BUSES (0xF1 0x09)
    // every 250 ms as a comm-validation heartbeat.

    // Maximum wait for the second byte of a two-byte command.
    // SavvyCAN sends the entire probe burst atomically, so the byte is always
    // already in the hardware FIFO; 5 ms is enough to cover any UART latency.
    static const unsigned long GVRET_CMD_TIMEOUT_MS = 5;

    while (Serial.available() > 0)
    {
        uint8_t b = (uint8_t)Serial.read();
        if (b == 0xE7)
        {
            // Reset command: clear streaming state, no response required.
        }
        else if (b == 0xF1)
        {
            // Two-byte command: the second byte is always already buffered
            // (SavvyCAN sends the whole probe burst at once).
            unsigned long t0 = millis();
            while (!Serial.available() && (millis() - t0) < GVRET_CMD_TIMEOUT_MS) {}
            if (!Serial.available()) break;
            uint8_t cmd = (uint8_t)Serial.read();
            switch (cmd)
            {
            case 0x01: // TIME_SYNC
            {
                uint32_t ts = millis();
                uint8_t r[6] = {0xF1, 0x01,
                                (uint8_t)(ts),        (uint8_t)(ts >> 8),
                                (uint8_t)(ts >> 16),  (uint8_t)(ts >> 24)};
                Serial.write(r, 6);
                break;
            }
            case 0x06: // GET_CANBUS_PARAMS – SavvyCAN transitions to CONNECTED on receipt
            {
                const uint32_t baud = 500000;
                // Byte layout per GVRET spec: bits[3:0]=enabled, bits[7:4]=listenOnly
                // 0x11 = enabled=1 (bit 0) | listenOnly=1 (bit 4)
                uint8_t r[12] = {
                    0xF1, 0x06,
                    0x11,                          // bus0: bits[3:0]=enabled, bits[7:4]=listenOnly
                    (uint8_t)(baud),       (uint8_t)(baud >> 8),
                    (uint8_t)(baud >> 16), (uint8_t)(baud >> 24),
                    0x00,                          // bus1: disabled
                    0x00, 0x00, 0x00, 0x00         // bus1 baud = 0
                };
                Serial.write(r, 12);
                break;
            }
            case 0x07: // GET_DEVICE_INFO
            {
                uint8_t r[8] = {0xF1, 0x07,
                                0x01, 0x00,  // build number = 1 (LSB first)
                                0x00,        // eeprom version
                                0x00,        // file type
                                0x00,        // auto-log flag
                                0x00};       // single-wire mode
                Serial.write(r, 8);
                break;
            }
            case 0x09: // GET_NUM_BUSES / comm-validation heartbeat (every 250 ms)
            {
                uint8_t r[3] = {0xF1, 0x09, 0x01};
                Serial.write(r, 3);
                break;
            }
            case 0x0C: // SET_SYSTEM_TYPE – no response needed, no extra payload
                break;
            case 0x0D: // GET_EXT_BUSES – respond with all-zero extended bus info
            {
                uint8_t r[17] = {0xF1, 0x0D,
                                 0, 0, 0, 0, 0,   // SWCAN: disabled, baud=0
                                 0, 0, 0, 0, 0,   // LIN1:  disabled, baud=0
                                 0, 0, 0, 0, 0};  // LIN2:  disabled, baud=0
                Serial.write(r, 17);
                break;
            }
            default:
                break;
            }
        }
    }

    // Update CAN data (GVRET frames are sent from within canParser.update())
    canParser.update();

#else
    // Handle serial commands (e.g., "TIME HH:MM" to set clock)
    if (Serial.available() > 0)
    {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();

        if (cmd.startsWith("TIME "))
        {
            // Parse "TIME HH:MM" command
            String timeStr = cmd.substring(5);
            int colonPos = timeStr.indexOf(':');
            if (colonPos > 0)
            {
                int hours = timeStr.substring(0, colonPos).toInt();
                int minutes = timeStr.substring(colonPos + 1).toInt();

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
        else if (cmd.equals("HELP"))
        {
            Serial.println("Available serial commands:");
            Serial.println("  TIME HH:MM - Set clock time (e.g., TIME 14:30)");
            Serial.println("  HELP       - Show this help message");
        }
        else if (cmd.length() > 0)
        {
            Serial.printf("✗ Unknown command: %s (type HELP for available commands)\n", cmd.c_str());
        }
    }

    // Update CAN data FIRST (critical timing - must happen before any blocking operations)
    canParser.update();

    // Get latest data
    VehicleData data = canParser.getData();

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
            // Normal mode: cycle data on press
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
        // Handle OK button short press (trip cycling) when released
        if (lastSteeringButton == SW_BTN_OK &&
            okButtonPressTime > 0 &&
            !okLongPressHandled &&
            !okShortPressHandled &&
            (currentTime - okButtonPressTime) < OK_LONG_PRESS_MS &&
            !display.isMenuActive())
        {
            if (display.isTextWarningActive())
            {
                display.dismissTextWarning();
                Serial.println("Steering: OK → Dismiss text warning");
            }
            else if (display.isDoorVisualizationActive())
            {
                display.dismissDoorVisualization();
                Serial.println("Steering: OK → Dismiss door visualization");
            }
            else
            {
                display.cycleTripDisplay();
                Serial.println("Steering: OK short press → Cycle trip");
            }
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
                Serial.println("GPIO: CONFIRM pressed (not assigned in normal mode)");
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

#endif // SAVVYCAN_MODE
}