# SavvyCAN Live Streaming (GVRET Mode)

This project supports real-time CAN sniffing with [SavvyCAN](https://github.com/collin80/SavvyCAN) using the **GVRET binary protocol** over USB Serial.

When built with `SAVVYCAN_MODE`, the ESP32 acts as a transparent CAN ↔ GVRET bridge:

- The display is **intentionally disabled** to free all CPU/memory resources for serial throughput.
- Serial runs at **1 000 000 baud (1 Mbps)** to handle high-traffic CAN buses without dropping frames.
- The TWAI (CAN) driver continues to run in listen-only mode at 500 kbps, as in the standard build.

## Building and Flashing

Use the dedicated `savvycan` PlatformIO environment:

```bash
# Build only
pio run -e savvycan

# Build and flash
pio run -e savvycan --target upload

# Flash and open serial monitor (1 Mbps)
pio run -e savvycan --target upload && pio device monitor -e savvycan
```

The environment is defined in `platformio.ini` and automatically sets `-D SAVVYCAN_MODE`.

## Connecting SavvyCAN

1. Flash the firmware using the `savvycan` environment (see above).
2. Open **SavvyCAN**.
3. Go to **Connection → Open Connection Window**.
4. Click **Add New Device Connection**.
5. Choose **GVRET (Serial)** as the connection type.
6. Select the COM port / `/dev/ttyUSBx` of the ESP32.
7. Set the baud rate to **1000000** (1 Mbps).
8. Click **Connect**.

SavvyCAN will send the `0xE7` handshake byte automatically. The ESP32 responds with the GVRET device-info string, and live CAN frames start flowing immediately.

## Notes

- **Display disabled**: All LVGL/TFT rendering is skipped in SAVVYCAN_MODE. The backlight may still turn on briefly during boot but no frames are drawn.
- **CAN parsing still runs**: Vehicle data is still decoded internally (speed, RPM, etc.), but it is not displayed.
- **Returning to normal mode**: Flash the standard `esp32dev` environment with `pio run -e esp32dev --target upload`.
- **Candump logging**: The existing `canParser.enableLogging()` candump text logger is independent of SAVVYCAN_MODE and can be used alongside it if needed, though mixing binary GVRET frames and text output on the same serial port will confuse SavvyCAN.
