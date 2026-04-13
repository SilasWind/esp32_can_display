# SavvyCAN Live Streaming (GVRET Mode)

This project supports real-time CAN sniffing with [SavvyCAN](https://github.com/collin80/SavvyCAN) using the **GVRET binary protocol** over USB Serial.

When `SAVVYCAN_MODE` is enabled, the ESP32 acts as a transparent CAN ↔ GVRET bridge:

- The display is **intentionally disabled** to free all CPU/memory resources for serial throughput.
- Serial runs at **1 000 000 baud (1 Mbps)** to handle high-traffic CAN buses without dropping frames.
- The TWAI (CAN) driver continues to run in listen-only mode at 500 kbps, as in the standard build.

## Enabling SAVVYCAN_MODE

Open `src/can_parser.h` and uncomment the `#define SAVVYCAN_MODE` line near the top of the file:

```cpp
// Uncomment the line below to enable SavvyCAN live streaming mode:
#define SAVVYCAN_MODE   // ← remove the leading // to enable
```

Then build and flash normally with PlatformIO:

```bash
# Build and flash
pio run --target upload

# Open serial monitor at 1 Mbps to verify output
pio device monitor --baud 1000000
```

## Connecting SavvyCAN

1. Flash the firmware with `SAVVYCAN_MODE` enabled (see above).
2. Open **SavvyCAN**.
3. Go to **Connection → Open Connection Window**.
4. Click **Add New Device Connection**.
5. Choose **GVRET (Serial)** as the connection type.
6. Select the COM port / `/dev/ttyUSBx` of the ESP32.
7. Set the baud rate to **1000000** (1 Mbps).
8. Click **Connect**.

SavvyCAN will send the `0xE7` handshake byte automatically. The ESP32 responds with the GVRET device-info string, and live CAN frames start flowing immediately.

## Troubleshooting

### "Permission error on serial port" in SavvyCAN (Windows)

On Windows, this error almost always means either the USB-to-serial driver is missing or another application already has the port open.

**1. Install the correct driver**

Most ESP32 dev boards use one of these USB-to-serial chips:

| Chip | Common boards | Driver |
|------|---------------|--------|
| CP210x | ESP32 DevKitC, many others | [Silicon Labs CP210x](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers) |
| CH340/CH341 | Some cheap clones | [WCH CH340](https://www.wch-ic.com/search?q=CH340&t=downloads) |

After installing the driver, unplug and replug the ESP32. The device should appear as a **COM** port in Device Manager (`devmgmt.msc`) under **Ports (COM & LPT)**.

**2. Close any other application using the port**

Only one application can hold a serial port open at a time. Before clicking Connect in SavvyCAN, make sure nothing else has the port open:

- Close the **PlatformIO serial monitor** (or any `pio device monitor` terminal).
- Close the **Arduino IDE serial monitor**.
- Close any other terminal or serial tool (PuTTY, Tera Term, etc.).

**3. Verify the correct COM port**

Open Device Manager (`Win + X → Device Manager → Ports (COM & LPT)`) and note the COM number (e.g. `COM5`). Use that exact port number in SavvyCAN's connection dialog.

---

### "Permission error on serial port" in SavvyCAN (Linux)

SavvyCAN cannot open the serial port because your user account lacks permission to access it. Add your user to the `dialout` group:

```bash
sudo usermod -a -G dialout $USER
```

**Log out and log back in** (or reboot) for the group change to take effect, then try connecting again.

You can verify access beforehand with:

```bash
ls -l /dev/ttyUSB0   # or /dev/ttyACM0 — whichever your ESP32 appears as
```

The device should be owned by `root:dialout`. After adding yourself to `dialout` you will have read/write access.

## Notes

- **Display disabled**: All TFT rendering is skipped in SAVVYCAN_MODE. The backlight may still turn on briefly during boot but no frames are drawn.
- **CAN parsing still runs**: Vehicle data is still decoded internally (speed, RPM, etc.), but it is not displayed.
- **Returning to normal mode**: Comment the `#define SAVVYCAN_MODE` line back out and reflash.
- **Candump logging**: The existing `canParser.enableLogging()` candump text logger is independent of SAVVYCAN_MODE and can be used alongside it if needed, though mixing binary GVRET frames and text output on the same serial port will confuse SavvyCAN.
