#include <Arduino.h>
#include "can_parser.h"
#include "display_manager.h"
#include <esp_wifi.h>
#include <BleKeyboard.h>
#include <NimBLEDevice.h>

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
BleKeyboard bleKeyboard("VW Media Remote", "ESP32", 100);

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

// Long press detection for MENU UP/DOWN (short = cycle data, long = media skip)
unsigned long menuUpPressTime = 0;
bool menuUpLongPressHandled = false;
unsigned long menuDownPressTime = 0;
bool menuDownLongPressHandled = false;
const unsigned long MEDIA_LONG_PRESS_MS = 800; // 800ms hold → media skip

// BLE connection state caching (reduces polling overhead)
bool bleConnectedCached = false;
unsigned long lastBleCheckTime = 0;
const unsigned long BLE_CHECK_INTERVAL_MS = 2000; // Check BLE connection every 2 seconds (BLE can block during state changes)

void setup()
{
    Serial.begin(115200);

    // Disable WiFi to save power (BLE is used for media control)
    esp_wifi_stop();
    esp_wifi_deinit();
    Serial.println("✓ WiFi disabled for power saving (BLE active for media control)");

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
    display.setDebugMode(false);

    // Set clock to compile-time (= upload time) automatically
    display.setTime(BUILD_HOUR, BUILD_MIN);
    Serial.printf("✓ Time initialized to build time: %02d:%02d\n", BUILD_HOUR, BUILD_MIN);

    // Initialize CAN
    Serial.println("Initializing CAN...");
    canParser.begin();

    // canParser.enableLogging();

    // Initialize BLE HID media remote (phone pairs via Bluetooth settings)
    Serial.println("Initializing BLE media remote...");
    bleKeyboard.begin();
    Serial.println("BLE advertising as 'VW Media Remote'");

    Serial.println("Setup complete!");
    Serial.println("Backlight: 100% (default)");
}

void loop()
{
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
            if (display.isDoorViewVisible())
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

        // Handle MENU UP short press (data cycle) on release — only if long press didn't fire
        if (lastSteeringButton == SW_BTN_MENU_UP &&
            menuUpPressTime > 0 &&
            !menuUpLongPressHandled &&
            !display.isMenuActive())
        {
            display.cycleCenterDataUp();
            Serial.println("Steering: MENU_UP short press → Next data mode");
        }

        // Handle MENU DOWN short press (data cycle) on release — only if long press didn't fire
        if (lastSteeringButton == SW_BTN_MENU_DOWN &&
            menuDownPressTime > 0 &&
            !menuDownLongPressHandled &&
            !display.isMenuActive())
        {
            display.cycleCenterDataDown();
            Serial.println("Steering: MENU_DOWN short press → Previous data mode");
        }

        lastSteeringButton = SW_BTN_NO_BUTTON;
        okButtonPressTime = 0;
        okLongPressHandled = false;
        okShortPressHandled = false;
        menuUpPressTime = 0;
        menuUpLongPressHandled = false;
        menuDownPressTime = 0;
        menuDownLongPressHandled = false;
    }

    // Track OK button press time for long press detection
    if (data.steering_button == SW_BTN_OK && okButtonPressTime == 0)
    {
        okButtonPressTime = currentTime;
    }

    // Track MENU UP/DOWN press time for long press detection (media skip)
    if (data.steering_button == SW_BTN_MENU_UP && menuUpPressTime == 0)
    {
        menuUpPressTime = currentTime;
    }
    if (data.steering_button == SW_BTN_MENU_DOWN && menuDownPressTime == 0)
    {
        menuDownPressTime = currentTime;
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

    // Handle MENU_UP long press (800ms) → next track via BLE
    // Only fires in FULL mode (ignition on), not while in the settings menu
    if (data.steering_button == SW_BTN_MENU_UP &&
        menuUpPressTime > 0 &&
        !menuUpLongPressHandled &&
        !display.isMenuActive() &&
        data.ignition_on &&
        bleConnectedCached &&
        (currentTime - menuUpPressTime) >= MEDIA_LONG_PRESS_MS)
    {
        bleKeyboard.write(KEY_MEDIA_NEXT_TRACK);
        menuUpLongPressHandled = true;
        Serial.println("Steering: MENU_UP long press (800ms) → Next track");
    }

    // Handle MENU_DOWN long press (800ms) → previous track via BLE
    if (data.steering_button == SW_BTN_MENU_DOWN &&
        menuDownPressTime > 0 &&
        !menuDownLongPressHandled &&
        !display.isMenuActive() &&
        data.ignition_on &&
        bleConnectedCached &&
        (currentTime - menuDownPressTime) >= MEDIA_LONG_PRESS_MS)
    {
        bleKeyboard.write(KEY_MEDIA_PREVIOUS_TRACK);
        menuDownLongPressHandled = true;
        Serial.println("Steering: MENU_DOWN long press (800ms) → Previous track");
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
                if (display.isDoorViewVisible())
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
            // Screen off: reduce CPU to minimum and stop BLE advertising
            setCpuFrequencyMhz(CPU_FREQ_LOW);
            canParser.setMaxMessagesPerUpdate(8);
            NimBLEDevice::getAdvertising()->stop();
            Serial.printf("Power save: CPU → %d MHz, CAN → 8 msg/update, BLE advertising stopped (screen OFF)\n", getCpuFrequencyMhz());
        }
        else if (currentMode == DisplayManager::DisplayMode::LIMITED)
        {
            // Limited mode: use low CPU frequency
            setCpuFrequencyMhz(CPU_FREQ_LOW);
            canParser.setMaxMessagesPerUpdate(16);
            // Resume BLE advertising when coming out of OFF so phone can auto-reconnect
            if (lastDisplayMode == DisplayManager::DisplayMode::OFF)
            {
                NimBLEDevice::getAdvertising()->start();
                Serial.println("BLE advertising resumed (phone will reconnect)");
            }
            Serial.printf("Power save: CPU → %d MHz, CAN → 16 msg/update (screen LIMITED)\n", getCpuFrequencyMhz());
        }
        else // FULL mode
        {
            // Full mode: use high CPU frequency
            setCpuFrequencyMhz(CPU_FREQ_HIGH);
            canParser.setMaxMessagesPerUpdate(32);
            // Resume BLE advertising when coming out of OFF so phone can auto-reconnect
            if (lastDisplayMode == DisplayManager::DisplayMode::OFF)
            {
                NimBLEDevice::getAdvertising()->start();
                Serial.println("BLE advertising resumed (phone will reconnect)");
            }
            Serial.printf("Performance: CPU → %d MHz, CAN → 32 msg/update (screen FULL)\n", getCpuFrequencyMhz());
        }
        lastDisplayMode = currentMode;
    }

    // Update BLE connection state at the END of loop (after all critical operations)
    // BLE operations can block, so we do them last to avoid interfering with CAN/display timing
    if (currentTime - lastBleCheckTime >= BLE_CHECK_INTERVAL_MS)
    {
        bleConnectedCached = bleKeyboard.isConnected();
        lastBleCheckTime = currentTime;
        display.setBleConnected(bleConnectedCached);
    }

    // Add delay to reduce power consumption
    // Longer delay when screen is off, shorter when active
    if (currentMode == DisplayManager::DisplayMode::OFF)
    {
        delay(100); // 100ms delay = ~10 Hz update rate (sufficient for CAN monitoring)
    }
}