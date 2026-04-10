#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include "lgfx_setup.h"
#include <lvgl.h>
#include <Preferences.h>
#include <esp_timer.h>
#include "can_parser.h"

// Backlight pin
#define TFT_LED_PIN 27

// Forward-declare LVGL icon fonts defined in src/fonts/lvgl/
LV_FONT_DECLARE(icons_24);
LV_FONT_DECLARE(icons_32);
LV_FONT_DECLARE(google_sans_20);
LV_FONT_DECLARE(google_sans_110);

class DisplayManager
{
public:
    enum class CenterPage : uint8_t
    {
        Speed,
        Consumption,
        DistanceToEmpty,
        Temperatures,
        AvgSpeedAndTime
    };

    enum class DisplayMode : uint8_t
    {
        OFF,
        LIMITED,
        FULL
    };

    DisplayManager();
    void begin();
    void update(const VehicleData &data);

    void cycleCenterDataUp();
    void cycleCenterDataDown();
    CenterPage getCenterDataMode() { return _getCenterPage(); }

    void cycleTripDisplay();
    uint8_t getSelectedTrip() const { return _selectedTrip; }

    void setDayBrightness(int level);
    void setNightBrightness(int level);
    int getDayBrightness() { return (_dayBrightness * 100) / 255; }
    int getNightBrightness() { return (_nightBrightness * 100) / 255; }
    int getBrightness() { return (_brightness * 100) / 255; }

    void backlightOn();
    void backlightOff();

    void setTime(int hours, int minutes);

    void toggleMenu();
    void menuUp();
    void menuDown();
    void menuConfirm();
    bool isMenuActive() const { return _menuActive; }

    DisplayMode getDisplayMode() const { return _currentMode; }
    void setDebugMode(bool enabled) { _debugMode = enabled; }
    bool isDebugMode() const { return _debugMode; }

    void acknowledgeDoors();
    bool isDoorViewVisible() const { return _doorViewVisible; }

    void acknowledgeNotification();
    bool isNotificationActive() const { return _notifActive; }

private:
    // ===== Colour theme (RGB24 for lv_color_hex) =====
    static constexpr uint32_t COLOR_BG = 0x273345;
    static constexpr uint32_t COLOR_TEXT_PRIMARY = 0xFFFFFF;
    static constexpr uint32_t COLOR_TEXT_MUTED = 0x808080;
    static constexpr uint32_t COLOR_DIVIDER = 0xC0C0C0;
    static constexpr uint32_t COLOR_WARNING = 0xFF0000;
    static constexpr uint32_t COLOR_CAUTION = 0xFFFF00;
    static constexpr uint32_t COLOR_INFO = 0x00FF00;
    static constexpr uint32_t COLOR_HIGHLIGHT_BG = 0x404040;

    // ===== Hardware =====
    LGFX _tft;

    // ===== LVGL =====
    static constexpr int BUF_LINES = 64;
    lv_disp_draw_buf_t _drawBuf;
    lv_color_t *_buf1 = nullptr;
    lv_color_t *_buf2 = nullptr;
    lv_disp_drv_t _dispDrv;
    lv_disp_t *_disp = nullptr;
    esp_timer_handle_t _lvglTickTimer = nullptr;

    // Screens
    lv_obj_t *_scrFull = nullptr;
    lv_obj_t *_scrLimited = nullptr;
    lv_obj_t *_scrMenu = nullptr;

    // ---- Full-screen widgets ----
    lv_obj_t *_lblTime = nullptr;

    // Warning row (y=0..70)
    lv_obj_t *_lblWarnOil = nullptr;
    lv_obj_t *_lblWarnCoolant = nullptr;
    lv_obj_t *_lblWarnWasher = nullptr;
    lv_obj_t *_lblWarnFuel = nullptr;

    // Center area (y=70..385)
    lv_obj_t *_lblPageTitle = nullptr;
    lv_obj_t *_lblTripIndicator = nullptr;
    lv_obj_t *_lblCenterValue = nullptr;
    lv_obj_t *_lblCenterUnit = nullptr;
    lv_obj_t *_lblCenterFuel = nullptr;
    lv_obj_t *_lblCenterFuelIcon = nullptr;
    // Dual-row pages
    lv_obj_t *_lblIcon1 = nullptr;
    lv_obj_t *_lblIcon2 = nullptr;
    lv_obj_t *_lblVal1 = nullptr;
    lv_obj_t *_lblVal2 = nullptr;
    lv_obj_t *_lblUnitRow = nullptr;
    // Center area animation containers
    lv_obj_t *_centerClip = nullptr; // fixed clip region (y=71..385)
    lv_obj_t *_centerCont = nullptr; // animated inner container
    int8_t _centerPageDir = 0;       // 1=next(from below), -1=prev(from above)
    // Footer (y=385..435)
    lv_obj_t *_lblOutsideTemp = nullptr;
    lv_obj_t *_lblSnowIcon = nullptr;

    // Bottom row (y=435..480)
    lv_obj_t *_lblCruiseIcon = nullptr;
    lv_obj_t *_lblCruiseOdo = nullptr;
    lv_obj_t *_lblTripOdo = nullptr;

    // ---- Limited-screen widgets ----
    lv_obj_t *_lblLimTime = nullptr;
    lv_obj_t *_lblLimOdo = nullptr;
    lv_obj_t *_lblLimTrip = nullptr;

    // ---- Door view (shown when any door/hood/trunk is open) ----
    // Index: 0=FL, 1=FR, 2=RL, 3=RR, 4=Hood, 5=Trunk
    lv_obj_t *_doorViewFull = nullptr; // transparent container over center area
    lv_obj_t *_doorViewLim = nullptr;  // transparent container in limited screen
    lv_obj_t *_imgDoorFull[6] = {};    // overlay images on full screen
    lv_obj_t *_imgDoorLim[6] = {};     // overlay images on limited screen

    // ---- Notification overlay (Motor_5 warning messages) ----
    lv_obj_t *_notifOverlay = nullptr; // full-opacity container over center area
    lv_obj_t *_notifLabel = nullptr;   // message text label
    // Notification queue: bitmask, bit0=TDE_Text, bit1=Motortext1/2, bit2=Motortext3
    uint8_t _notifQueued = 0;
    bool _notifActive = false;
    uint8_t _notifCurrent = 0;
    unsigned long _notifStartMs = 0;
    static constexpr unsigned long NOTIF_DURATION_MS = 3000;
    // Rising-edge tracking for notification triggers
    bool _prevWarnTde = false;
    bool _prevWarnMotor12 = false;
    bool _prevWarnMotor3 = false;

    // ---- Menu-screen widgets ----
    lv_obj_t *_menuRowBg[3] = {};
    lv_obj_t *_lblMenuName[3] = {};
    lv_obj_t *_lblMenuVal[3] = {};
    lv_obj_t *_menuUnderline = nullptr;

    // ===== Backlight =====
    int _brightness = 255;
    int _dayBrightness = 255;
    int _nightBrightness = 128;
    bool _lastNightState = false;
    static constexpr int PWM_CHANNEL = 0;
    static constexpr int PWM_FREQ = 5000;
    static constexpr int PWM_RESOLUTION = 8;

    // ===== Timekeeping =====
    int64_t _timeOffsetMs = 0;

    // ===== Center page =====
    static constexpr uint8_t NUM_CENTER_PAGES = 5;
    uint8_t _centerPageIdx = 0;
    CenterPage _getCenterPage() const;

    // ===== Menu =====
    bool _menuActive = false;
    int _menuSelection = 0;
    static constexpr int NUM_MENU_ITEMS = 3;
    bool _adjustingValue = false;
    int _adjustingTimeField = 0;
    int _tempHours = 0;
    int _tempMinutes = 0;
    // Menu dirty tracking (performance optimization)
    int _lastMenuSelection = -1;
    bool _lastAdjustingValue = false;
    int _lastAdjustingTimeField = -1;

    // ===== Trip =====
    uint8_t _selectedTrip = 1;

    // ===== Display mode =====
    DisplayMode _currentMode = DisplayMode::FULL;
    bool _debugMode = false;
    static constexpr unsigned long CAN_TIMEOUT_MS = 7000;

    // ===== Dirty-state tracking =====
    int _lastHours = -1;
    int _lastMinutes = -1;
    int _lastCenterMode = -1;
    float _lastCenterValue = -999;
    float _lastTripDistance = -999;
    float _lastCruiseSpeed = -999;
    uint32_t _lastOdometer = 0xFFFFFFFFUL;
    bool _lastCruiseSlotOdo = false;
    float _lastOutsideTemp = -999;
    float _lastFuelLevel = -999;
    float _lastAverageSpeed = -999;
    uint32_t _lastTimeDriven = 0;
    float _lastCoolantTemp = -999;
    float _lastOilTemp = -999;
    float _lastInstantConsumption = -999;
    float _lastAvgConsumption = -999;
    int8_t _lastWarnLowFuel = -1;
    int8_t _lastWarnOil = -1;
    int8_t _lastWarnCoolant = -1;
    int8_t _lastWarnWasher = -1;
    uint8_t _lastWarnBrake = 0;
    uint8_t _lastSelectedTrip = 1;
    uint8_t _lastDoorState = 0xFF;      // bits: 0=FL,1=FR,2=RL,3=RR,4=Hood,5=Trunk
    uint8_t _doorAcknowledgedState = 0; // doors that were open when user acknowledged
    bool _doorViewVisible = false;
    unsigned long _lastDteUpdate = 0;
    unsigned long _lastAvgSpeedUpdate = 0;
    bool _lastShowTripIndicator = false;          // trip indicator visibility tracking
    bool _lastInstantConsumptionNegative = false; // track l/h vs l/100km

    // ===== LVGL callbacks =====
    static void _lvglFlush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *colorMap);
    static void _lvglTickCb(void *arg);
    static void _centerContYAnimCb(void *obj, int32_t y);

    // ===== Screen builders =====
    void _buildFullScreen();
    void _buildLimitedScreen();
    void _buildMenuScreen();
    void _applyScreenStyle(lv_obj_t *scr);
    lv_obj_t *_makeDivider(lv_obj_t *parent, int y);

    // ===== Update helpers =====
    void _updateFull(const VehicleData &data);
    void _updateLimited(const VehicleData &data);
    void _updateMenu();

    void _updateTime(lv_obj_t *lblTime);
    void _updateWarnings(const VehicleData &data);
    void _updateCenterData(const VehicleData &data);
    void _updateOutsideTemp(const VehicleData &data);
    void _updateCruiseOdo(const VehicleData &data);
    void _updateTripOdo(const VehicleData &data);
    void _updateDoors(const VehicleData &data, bool alwaysShow = false);

    // ===== Mode management =====
    DisplayMode _determineMode(const VehicleData &data);
    void _handleModeChange(DisplayMode newMode);
    void _resetDirtyState(bool forDoors = false);

    // ===== Notification overlay =====
    void _buildNotificationOverlay();
    void _updateNotifications(const VehicleData &data);
    void _showNextNotification();

    // ===== Demo mode =====
    VehicleData _demoData;
    void _fillDemoData(VehicleData &data);

    // ===== Helpers =====
    int64_t _clockMs() const { return (int64_t)millis() + _timeOffsetMs; }
    static uint8_t _packDoorState(const VehicleData &data);
    void _buildDoorView(lv_obj_t *scr, int imgX, int imgY, lv_obj_t **outView, lv_obj_t **outImgs);
    void _applyBrightness(int val);
};

#endif // DISPLAY_MANAGER_H
