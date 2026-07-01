# PQ35 Instrument Cluster Display

This project aims to replace the display in Volkswagen vehicles based on the PQ35 platform.

I developed this project to work with my 2008 Mk5 Golf with a large display, so installing it into other cars of the same platform might require some modification.

The display offers the following features:

- center-page data views for speed, fuel, temperature, and trip data
- door and hatch visualization overlays
- warning and notification handling
- persistent day and night brightness settings
- steering-wheel-button-driven menu navigation
- low power consumption

## Hardware used

- ESP32 Dev Module (I used a WROOM-32 Module)
- 3.5" ILI9488 SPI Display
- Buck converter to power the ESP32 from 12V
- SN65HVD230 CAN Transceiver module
- Voltage dividers for data and can wake lines
- Lots of hot glue :)

## Wiring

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
- `src/display_demo.cpp`: demo data generation used by debug mode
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
- Notification entries are stored as fixed 48-byte encoded buffers; behavior-preserving refactors should keep that storage format unless the notification system is redesigned holistically.

## Validation

The main project validation command is:

```sh
platformio run
```

Recommended on-device smoke checks after display changes:

- ignition off limited mode
- CAN timeout screen off
- menu navigation and brightness adjustment
- text warning queue behavior
- notifications screen paging
- door visualization dismiss and reopen behavior
