# PQ35 Instrument Cluster Display

> [!WARNING]  
> I do not recommend replacing your existing display with one running my software. I wrote this as a personal project of mine, and it has not undergone intense testing. This project is intended to be used for inspiration. If you are confident in your abilities and accept the risks of tampering with your instrument cluster, installation instructions can be found below.

This project aims to replace the display in Volkswagen vehicles based on the PQ35 platform.

I developed this project to work with my 2008 Mk5 Golf with a large display, so installing it into other cars of the same platform might require some modification.

All display strings are hardcoded in German. Feel free to fork the code and have AI translate it for you if you need it in another language.

The display offers the following features:

- center-page data views for speed, range, fuel consumption, trip data, and sensor data (temperatures and voltage)
- outside temperature display with <=4°C warning
- two trip computers
- fuel consumption and distance to empty calculation
- door and hatch visualization overlays
- warning and notification handling
- day and night brightness, additionally dimmable via the original dash light dimming
- steering-wheel-button-driven menu navigation
- low power consumption through clock speed reduction (~2µA measured when idle)

## Images

<img width="500" height="350" alt="base screen" src="https://github.com/user-attachments/assets/9567af22-b180-45aa-bc55-984b3ad02024" />
<img width="500" height="350" alt="warning" src="https://github.com/user-attachments/assets/5925ed48-da3c-47ed-b31a-25184cd216b1" />

## Hardware used

- ESP32 Dev Module (I used a WROOM-32 Module)
- 3.5" ILI9488 SPI Display, PCB size 56.34x98 mm, active area 48.96x73.44 mm
- Custom display mount, 3D model can be found [here](https://www.printables.com/model/1769644-pq35-instrument-cluster-35-spi-display-mount)
- Buck converter to power the ESP32 from 12V
- SN65HVD230 CAN Transceiver module
- Voltage dividers for data and CAN wake lines
- Lots of hot glue :)

## Install and Setup

### Hardware

1.  Remove the instrument cluster from your car. This is different from car to car, so you'll need to look up instructions online.
2.  Disassemble the cluster. Again, there will be instructions for your cluster online. You'll need to remove the needles for fuel and coolant temp (or boost), but you can leave the rest in place.
3.  To make space for the display, the white plastic shroud around the fuel and temp gauge will need to be cut down at the top.
4.  Connect the wires according to the [wiring section](#wiring). Run the wires from the screen to the ESP32 using this hole in the board:

<img width="330" height="300" alt="display board with hole marked" src="https://github.com/user-attachments/assets/b00eedf4-1bfe-4f8e-90cf-20d8b10682c3" />


and this hole in the mount.

<img width="400" height="500" alt="screen_holder" src="https://github.com/user-attachments/assets/eab82a7f-c637-4f48-bdc9-7d0896495cb3" />

5.  Mount the screen to the board using the existing mounting holes.
6.  Put it all back together and install the cluster back in the car.

Here is what my rats' nest looks like:

<img width="500" height="350" alt="rats nest" src="https://github.com/user-attachments/assets/71f85645-0e6c-4e2a-a198-87137585f82b" />

### Software

No special configuration is necessary. You can control the screen using the buttons on your steering wheel. Be aware that if your car previously had a large MFD, the original settings menu can still be navigated through, just without you seeing any of it. Because of that, I set up a way to access the settings and notification pages from the sensors page without having to press the "change screen" button. To avoid the issue altogether, install a man-in-the-middle CAN device that filters out the message to switch screens (ID 0x5C1, byte 0: 0A)

## Wiring

[Wiring Diagram](https://app.cirkitdesigner.com/project/2fa4bd47-f96d-4757-b0ab-6b8c03d8d00d)

| Component              | Pin     | Connected To                                         |
| ---------------------- | ------- | ---------------------------------------------------- |
| ESP32                  | VIN     | BUCK Converter out +                                 |
| ESP32                  | GND     | BUCK Converter out -, Shared GND                     |
| ESP32                  | 3v3     | SN65HVD230 CAN Board 3.3V, ILI9488 VCC               |
| ESP32                  | D5      | SN65HVD230 CAN Board CAN RX                          |
| ESP32                  | D4      | Disconnected (Listen only)                           |
| ESP32                  | D32     | Voltage Divider 1 (Brake Fluid Warning, optional)    |
| ESP32                  | D33     | Voltage Divider 2 (CAN Wake)                         |
| ESP32                  | D25     | Voltage Divider 3 (Brake Pad Wear Warning, optional) |
| ESP32                  | D15     | ILI9488 CS                                           |
| ESP32                  | TX2(17) | ILI9488 RST                                          |
| ESP32                  | D2      | ILI9488 D/C                                          |
| ESP32                  | D23     | ILI9488 SDI                                          |
| ESP32                  | D18     | ILI9488 SCK                                          |
| ESP32                  | D27     | ILI9488 LED                                          |
| ESP32                  | D19     | ILI9488 SDO                                          |
| 36 Pin Board Connector | Pin 2   | BUCK Converter IN +                                  |
| 36 Pin Board Connector | Pin 5   | Voltage Divider 1 (Brake Fluid Warning, optional)    |
| 36 Pin Board Connector | Pin 12  | SN65HVD230 CAN Board CANL                            |
| 36 Pin Board Connector | Pin 13  | SN65HVD230 CAN Board CANH                            |
| 36 Pin Board Connector | Pin 15  | Voltage Divider 2 (CAN Wake)                         |
| 36 Pin Board Connector | Pin 19  | Shared GND                                           |
| 36 Pin Board Connector | Pin 22  | Voltage Divider 3 (Brake Pad Wear Warning, optional) |

## Operation and Behavior

### Warnings and Notifications

I have tried to mirror the original behavior of the MFD as closely as possible, so every warning message supported by the CAN signals and GPIO inputs is represented in this display as well. This includes critical warnings like oil pressure and coolant temp, but also info messages for washer fluid, handbrake, and seatbelt warnings. For a full list, see `display_manager_notifications.cpp`.

### Steering wheel controls

This display was made with a multifunction steering wheel in mind. The controls largely mirror the original MFD's controls. Pressing the "OK" button on most screens (where it makes sense) will switch trips or reset the trip, based on the length of the press. Short-pressing "OK" on the sensors page navigates to the settings, long-pressing it navigates to notifications. As stated above, avoid pressing the "switch screen" button at all, unless you have a man-in-the-middle device installed.

### Settings menu

Cycling through the screens lets you access the settings menu. This does not provide the same features that the original one does. For instance, it will not allow you to set a max speed for winter tires, or configure automatic door locking. Since the CAN transceivers operate in listen-only mode, no messages can be sent and so no changes to the car can be made from it.

### CAN

The display taps into the CAN Kombi, which connects the instrument cluster to the gateway module and operates at 500 kb/s. The display module is configured to run in listen-only mode and is thus incapable of sending messages. As per the [wiring section](#wiring), the CAN wake line needs to be connected. This is used to recover the CAN state if sync has been lost. Regardless of CAN wake state, the screen will turn off after 7 seconds of CAN inactivity.

### Fuel consumption calculation

The display module will use CAN data to estimate fuel consumption. Initially it is configured to default to an assumed consumption of 6.7 l/100km. This is used to provide a range estimate before a more accurate calculation is possible. This number will need to be adjusted for your engine.

### Power consumption

After 7 seconds of CAN inactivity, the display will turn off and the ESP32 will throttle its CPU. This causes the whole instrument cluster to use around 2µA. I measured this off the instrument cluster fuse after the car had gone to sleep.

## Known issues

- Sometimes after starting the engine, a warning will appear stating that the oil sensor is faulty. This happens because the sensor briefly reports "not ok" after the engine is started.
- Without checking the CAN wake line, the transceiver can lose sync and stop receiving messages entirely. If you don't wire up the CAN wake line, you'll need to periodically check CAN integrity.
- As stated above, the car's settings menu can still be navigated through without being visible to the user.

## Build

Install PlatformIO, then build from the repository root:

```sh
platformio run
```

Flash the device with:

```sh
platformio run --target upload
```

Open a serial monitor with:

```sh
platformio device monitor
```

## Serial Commands

- `TIME HH:MM` sets the on-screen clock.
- `HELP` prints the supported serial commands.

## Debugging / Bench testing

If `DEBUG_MODE` is defined in `main.cpp`, the display will enter a debug sequence with randomized display values.

## Project Structure

The display code is split by feature, with `DisplayManager` kept as the public facade.

- `src/main.cpp`: firmware entry point, serial commands, steering wheel button handling
- `src/can_parser.*`: CAN parsing and vehicle data model
- `src/display_manager.h`: public display API and display state
- `src/display_manager.cpp`: display lifecycle, mode switching, and frame orchestration
- `src/display_manager_pages.cpp`: shared page rendering, center-page selection, and center-page rendering
- `src/display_manager_visualization.cpp`: PNG-based vehicle and door visualization
- `src/display_manager_notifications.cpp`: warning queue, notification log, and overlays
- `src/display_manager_menu.cpp`: menu interaction, brightness settings, and clock setting
- `src/fonts/`: embedded font assets
- `src/images/`: embedded overlay image assets

## Display Architecture

`DisplayManager::update()` is the top-level render loop. It decides whether the display is:

- `OFF` when CAN activity has timed out
- `LIMITED` when CAN is active but ignition is off
- `FULL` when ignition is on

In full mode, the core unit coordinates warnings, clock rendering, center content, notification overlays, and the door visualization while the feature-specific `.cpp` files own the detailed rendering logic.

## Development Notes

- The build injects the compile time through `set_build_time.py` and uses it to initialize the display clock on boot.
- Brightness settings are persisted in NVS under the `display` namespace.

## AI Use

AI was used to help write the code.
