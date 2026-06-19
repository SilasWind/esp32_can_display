# DisplayManager Refactor Plan

This plan focuses on splitting `DisplayManager` by feature while preserving behavior and the existing public API.

## Goals

- Reduce `src/display_manager.cpp` from a single 2400+ line file to smaller feature-owned files.
- Keep `DisplayManager` as the public façade so `main.cpp` does not need broad changes.
- Avoid behavior changes during the first pass.
- Make later cleanup work easier: notification table cleanup, demo-data extraction, and testability improvements.

## Non-Goals For The First Pass

- Do not redesign the UI.
- Do not change button behavior.
- Do not change the `DisplayManager` public API unless a compile issue forces it.
- Do not rewrite the notification format or PNG rendering callback yet.

## Target File Layout

Keep the existing public header:

- `src/display_manager.h`

Split the implementation into these translation units:

- `src/display_manager_core.cpp`
  - constructor
  - `begin()`
  - `update()`
  - `clearScreen()`
  - `determineDisplayMode()`
  - `updateDisplayMode()`
  - `backlightOn()`
  - `backlightOff()`
  - `setDebugMode()`

- `src/display_manager_pages.cpp`
  - `drawStaticElements()`
  - `drawWarnings()`
  - `drawTime()`
  - `drawOutsideTemp()`
  - `drawCruiseControl()`
  - `drawOdometer()`
  - `drawTripOdometer()`
  - `drawLimitedDisplay()`

- `src/display_manager_center.cpp`
  - `getCenterPage()`
  - `drawCenterData()`
  - `cycleCenterDataUp()`
  - `cycleCenterDataDown()`
  - `cycleTripDisplay()`

- `src/display_manager_notifications.cpp`
  - `checkTextWarnings()`
  - `drawTextWarningOverlay()`
  - `drawNotificationsScreen()`
  - `dismissTextWarning()`
  - `dismissDoorVisualization()`
  - notification-local helper functions in an anonymous namespace

- `src/display_manager_visualization.cpp`
  - PNG callback state
  - PNG draw callback
  - image asset includes
  - `drawCarVisualization()`

- `src/display_manager_menu.cpp`
  - `toggleMenu()`
  - `menuUp()`
  - `menuDown()`
  - `menuConfirm()`
  - `drawMenu()`
  - `setTime()`
  - `setDayBrightness()`
  - `setNightBrightness()`

- `src/display_demo.cpp`
  - `fillDemoData()`

## Why This Split

This split follows state ownership and change frequency:

- `core` owns frame orchestration, power mode transitions, and lifecycle.
- `pages` owns mostly independent render primitives.
- `center` owns the center-page selection logic and trip-page coupling.
- `notifications` owns the queue/log state machine and overlay rendering.
- `visualization` isolates PNG globals and image assets from the rest of the display code.
- `menu` owns persistence-backed settings and menu interaction.
- `demo` keeps fake input generation out of the main display flow.

This keeps related state and behavior together without introducing new public classes in the first pass.

## Header Changes

Keep `DisplayManager` in `src/display_manager.h`, but reorganize the header into sections that match the new `.cpp` files:

1. Public API
2. Core state
3. Page rendering state
4. Center-page state
5. Notification state
6. Door-visualization state
7. Menu/settings state

Recommended cleanup while touching the header:

- Convert local configuration `#define`s like `TFT_LED_PIN` into `static constexpr` values inside the class or in an anonymous namespace in the owning `.cpp`.
- Add short section comments that match the file ownership above.
- Keep method declarations grouped in the same order as the target `.cpp` files.

## Refactor Order

Implement the split in this order to keep risk low and compilation straightforward.

### Phase 1: Mechanical File Split

- Create the new `.cpp` files.
- Move method definitions without changing logic.
- Keep `display_manager.h` function declarations intact.
- Verify the project still builds after each extraction.

Recommended extraction sequence:

1. `visualization`
2. `pages`
3. `center`
4. `menu`
5. `notifications`
6. `demo`
7. leave `core` last as the remainder

Rationale:

- `visualization` has the cleanest boundary because it already owns the PNG callback and image includes.
- `pages` is mostly render-only logic with few control-flow side effects.
- `center` is self-contained but large.
- `menu` is stateful but isolated.
- `notifications` is the riskiest extraction because of its queue and edge-detection state.
- `core` naturally becomes what is left after the specialized code moves out.

### Phase 2: Private Helper Cleanup

After the split builds cleanly, reduce duplication without changing external behavior.

- Add a private helper to reset redraw-tracking fields that are currently reset in multiple places.
- Add a private helper for clearing the center content area.
- Add a private helper for resetting door-visualization redraw state.
- Move repeated notification-log maintenance code into a small set of local helper functions.

Do not combine this with the file split itself unless the diff stays very small.

### Phase 3: Small Structural Improvements

Once the file split is stable, make these follow-up changes:

- Change `DisplayManager::update(VehicleData &data)` to consume `const VehicleData&`.
- Move demo-data generation behind a separate producer so display code no longer mutates input data.
- Replace encoded 48-byte message buffers with a small internal struct such as:

```cpp
struct NotificationMessage {
    char icon;
    bool warning;
    char text[45];
};
```

- Replace the long `if` chain in `checkTextWarnings()` with a data-driven rule table.

## Dependencies And Cross-File Rules

To avoid circular ownership after the split:

- Only `display_manager_visualization.cpp` should include the image headers from `src/images`.
- Only files that need font symbols should include those font headers.
- Keep PNG callback globals file-local in `display_manager_visualization.cpp`.
- Prefer anonymous-namespace helpers inside each `.cpp` instead of new internal headers unless two `.cpp` files truly share logic.
- Keep all persistent storage access for display settings in `display_manager_menu.cpp`.

## Validation Plan

Run these checks during implementation:

1. `platformio run` after each extraction phase.
2. Boot-time smoke test on device after the full split.
3. Manual checks:
   - ignition off -> limited display
   - CAN timeout -> screen off
   - menu navigation
   - trip switching and trip reset
   - warning overlay queue
   - notifications screen paging
   - door visualization with dismiss/reopen behavior
   - day/night brightness switching

## Suggested Commit Structure

If you want a clean public history, use small mechanical commits:

1. `refactor: split display car visualization into separate unit`
2. `refactor: extract display page rendering methods`
3. `refactor: extract center page rendering and navigation`
4. `refactor: extract display menu implementation`
5. `refactor: extract notification and overlay logic`
6. `refactor: extract demo data generator`
7. `refactor: clean up display manager internal helpers`

## Optional Second-Pass Repo Cleanup

After the split is done, the next worthwhile cleanup items are:

- add a root `README.md`
- add a `LICENSE`
- decide whether `include/`, `lib/`, and `test/` will be used or removed
- consider moving fonts and image assets under a clearer asset folder layout
