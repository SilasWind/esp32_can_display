#include "display_manager.h"
#include <Preferences.h>
#include <lvgl.h>

// LVGL-converted image assets (src/images/*.c)
LV_IMG_DECLARE(base);
LV_IMG_DECLARE(door_fl);
LV_IMG_DECLARE(door_fr);
LV_IMG_DECLARE(door_rl);
LV_IMG_DECLARE(door_rr);
LV_IMG_DECLARE(hood);
LV_IMG_DECLARE(trunk);

static const lv_img_dsc_t *const kDoorImgSrc[6] = {
    &door_fl, &door_fr, &door_rl, &door_rr, &hood, &trunk};

// ============================================================
//  LVGL flush callback
// ============================================================
void DisplayManager::_lvglFlush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *colorMap)
{
    LGFX *tft = static_cast<LGFX *>(drv->user_data);
    int32_t w = area->x2 - area->x1 + 1;
    int32_t h = area->y2 - area->y1 + 1;
    tft->startWrite();
    tft->setAddrWindow(area->x1, area->y1, w, h);
    tft->writePixels(reinterpret_cast<lgfx::rgb565_t *>(colorMap), w * h);
    tft->endWrite();
    lv_disp_flush_ready(drv);
}

// ============================================================
//  esp_timer periodic callback → lv_tick_inc(1)
// ============================================================
void DisplayManager::_lvglTickCb(void * /*arg*/)
{
    static uint32_t lastUs = 0;
    uint32_t now = (uint32_t)(esp_timer_get_time());
    uint32_t elapsed = (now - lastUs) / 1000; // µs → ms
    if (elapsed > 0)
    {
        lv_tick_inc(elapsed);
        lastUs = now;
    }
}

// ============================================================
//  LVGL animation exec callback — sets _centerCont Y position
// ============================================================
void DisplayManager::_centerContYAnimCb(void *obj, int32_t y)
{
    lv_obj_set_y(static_cast<lv_obj_t *>(obj), y);
}

// ============================================================
//  Constructor
// ============================================================
DisplayManager::DisplayManager()
{
    Preferences prefs;
    prefs.begin("display", true);
    _dayBrightness = prefs.getUInt("dayBright", 255);
    _nightBrightness = prefs.getUInt("nightBright", 128);
    prefs.end();
    _brightness = _dayBrightness;

    Serial.printf("Loaded brightness: Day=%d/255, Night=%d/255\n",
                  _dayBrightness, _nightBrightness);
}

// ============================================================
//  begin()
// ============================================================
void DisplayManager::begin()
{
    // --- Backlight (LEDC) ---
    ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(TFT_LED_PIN, PWM_CHANNEL);
    ledcWrite(PWM_CHANNEL, _brightness);
    Serial.println("✓ Backlight initialised");

    // --- LovyanGFX ---
    _tft.init();
    _tft.setRotation(0);
    _tft.fillScreen(lgfx::color565(0x27, 0x33, 0x45));
    Serial.println("✓ LGFX initialised");

    // --- LVGL ---
    lv_init();
    _buf1 = static_cast<lv_color_t *>(heap_caps_malloc(320 * BUF_LINES * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    _buf2 = static_cast<lv_color_t *>(heap_caps_malloc(320 * BUF_LINES * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    lv_disp_draw_buf_init(&_drawBuf, _buf1, _buf2, 320 * BUF_LINES);

    lv_disp_drv_init(&_dispDrv);
    _dispDrv.hor_res = 320;
    _dispDrv.ver_res = 480;
    _dispDrv.flush_cb = _lvglFlush;
    _dispDrv.draw_buf = &_drawBuf;
    _dispDrv.user_data = &_tft;
    _disp = lv_disp_drv_register(&_dispDrv);

    // LVGL tick via esp_timer (1 ms)
    esp_timer_create_args_t timerArgs = {};
    timerArgs.callback = _lvglTickCb;
    timerArgs.name = "lvgl_tick";
    esp_timer_create(&timerArgs, &_lvglTickTimer);
    esp_timer_start_periodic(_lvglTickTimer, 1000);
    Serial.println("✓ LVGL initialised");

    // --- Build static screens ---
    _buildFullScreen();
    _buildLimitedScreen();
    _buildMenuScreen();

    // Door view: full screen center (x=102, y=40 within container at y=70)
    // Container covers y=70..385 (315 px tall); image centred: y=(315-234)/2=40
    _buildDoorView(_scrFull, 102, 40, &_doorViewFull, _imgDoorFull);
    // Limited screen: same position as full screen for consistency
    _buildDoorView(_scrLimited, 102, 40, &_doorViewLim, _imgDoorLim);

    // Notification overlay — built last so it is z-ordered above door views
    _buildNotificationOverlay();

    lv_scr_load(_scrFull);
    lv_timer_handler();
    Serial.println("✓ Display initialised");
}

// ============================================================
//  Screen style helpers
// ============================================================
void DisplayManager::_applyScreenStyle(lv_obj_t *scr)
{
    lv_obj_set_style_bg_color(scr, lv_color_hex(COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(scr, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr, 0, LV_PART_MAIN);
}

lv_obj_t *DisplayManager::_makeDivider(lv_obj_t *parent, int y)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_set_size(d, 300, 1);
    lv_obj_set_pos(d, 10, y);
    lv_obj_set_style_bg_color(d, lv_color_hex(COLOR_DIVIDER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(d, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(d, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(d, 0, LV_PART_MAIN);
    return d;
}

// ============================================================
//  _buildFullScreen
// ============================================================
void DisplayManager::_buildFullScreen()
{
    _scrFull = lv_obj_create(NULL);
    _applyScreenStyle(_scrFull);

    _makeDivider(_scrFull, 70);
    _makeDivider(_scrFull, 385);
    _makeDivider(_scrFull, 435);

    // Clock
    _lblTime = lv_label_create(_scrFull);
    lv_obj_set_style_text_font(_lblTime, &lv_font_montserrat_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblTime, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblTime, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblTime, 20, 22);
    lv_label_set_text_static(_lblTime, "--:--");

    // Warning icons
    const int warnY = 14, warnX0 = 120, warnGap = 40;
    auto makeWarn = [&](int x) -> lv_obj_t *
    {
        lv_obj_t *l = lv_label_create(_scrFull);
        lv_obj_set_style_text_font(l, &icons_32, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(l, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_pos(l, x, warnY);
        lv_label_set_text_static(l, "");
        lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        return l;
    };
    _lblWarnOil = makeWarn(warnX0);
    _lblWarnCoolant = makeWarn(warnX0 + warnGap);
    _lblWarnWasher = makeWarn(warnX0 + warnGap * 2);
    _lblWarnFuel = makeWarn(warnX0 + warnGap * 3);

    // Center clipping container — fixed at y=71..385, clips animated content
    _centerClip = lv_obj_create(_scrFull);
    lv_obj_set_size(_centerClip, 320, 314);
    lv_obj_set_pos(_centerClip, 0, 71);
    lv_obj_set_style_bg_color(_centerClip, lv_color_hex(COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_centerClip, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(_centerClip, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(_centerClip, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(_centerClip, 0, LV_PART_MAIN);
    lv_obj_clear_flag(_centerClip, LV_OBJ_FLAG_SCROLLABLE);

    // Center animated container — slides inside _centerClip
    _centerCont = lv_obj_create(_centerClip);
    lv_obj_set_size(_centerCont, 320, 314);
    lv_obj_set_pos(_centerCont, 0, 0);
    lv_obj_set_style_bg_color(_centerCont, lv_color_hex(COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_centerCont, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(_centerCont, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(_centerCont, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(_centerCont, 0, LV_PART_MAIN);
    lv_obj_clear_flag(_centerCont, LV_OBJ_FLAG_SCROLLABLE);

    // Page title  (y relative to _centerCont: original 88 - 71 = 17)
    _lblPageTitle = lv_label_create(_centerCont);
    lv_obj_set_style_text_font(_lblPageTitle, &google_sans_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblPageTitle, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblPageTitle, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_lblPageTitle, 240);
    lv_obj_set_style_text_align(_lblPageTitle, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_pos(_lblPageTitle, 40, 17);
    lv_label_set_text_static(_lblPageTitle, "");

    // Trip indicator
    _lblTripIndicator = lv_label_create(_centerCont);
    lv_obj_set_style_text_font(_lblTripIndicator, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblTripIndicator, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblTripIndicator, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblTripIndicator, 26, 17);
    lv_label_set_text_static(_lblTripIndicator, "");
    lv_obj_add_flag(_lblTripIndicator, LV_OBJ_FLAG_HIDDEN);

    // Big centre value  (original y=170 → 99)
    _lblCenterValue = lv_label_create(_centerCont);
    lv_obj_set_style_text_font(_lblCenterValue, &google_sans_110, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblCenterValue, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblCenterValue, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_lblCenterValue, 300);
    lv_obj_set_style_text_align(_lblCenterValue, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_pos(_lblCenterValue, 10, 99);
    lv_label_set_text_static(_lblCenterValue, "");
    lv_obj_add_flag(_lblCenterValue, LV_OBJ_FLAG_HIDDEN);

    // Centre unit  (original y=280 → 209)
    _lblCenterUnit = lv_label_create(_centerCont);
    lv_obj_set_style_text_font(_lblCenterUnit, &google_sans_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblCenterUnit, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblCenterUnit, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_lblCenterUnit, 300);
    lv_obj_set_style_text_align(_lblCenterUnit, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_pos(_lblCenterUnit, 10, 209);
    lv_label_set_text_static(_lblCenterUnit, "");
    lv_obj_add_flag(_lblCenterUnit, LV_OBJ_FLAG_HIDDEN);

    // Fuel level (DTE page)  (original y=318/320 → 247/249)
    _lblCenterFuelIcon = lv_label_create(_centerCont);
    lv_obj_set_style_text_font(_lblCenterFuelIcon, &icons_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblCenterFuelIcon, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblCenterFuelIcon, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblCenterFuelIcon, 105, 250);
    lv_label_set_text_static(_lblCenterFuelIcon, "\x21");
    lv_obj_add_flag(_lblCenterFuelIcon, LV_OBJ_FLAG_HIDDEN);

    _lblCenterFuel = lv_label_create(_centerCont);
    lv_obj_set_style_text_font(_lblCenterFuel, &lv_font_montserrat_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblCenterFuel, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblCenterFuel, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_lblCenterFuel, 160);
    lv_obj_set_style_text_align(_lblCenterFuel, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_set_pos(_lblCenterFuel, 142, 249);
    lv_label_set_text_static(_lblCenterFuel, "");
    lv_obj_add_flag(_lblCenterFuel, LV_OBJ_FLAG_HIDDEN);

    // Dual-row icons + values  (original y-offsets: icon1=155→84, val1=148→77,
    //                           icon2=270→199, val2=263→192)
    auto makeIcon32 = [&](int x, int y) -> lv_obj_t *
    {
        lv_obj_t *l = lv_label_create(_centerCont);
        lv_obj_set_style_text_font(l, &icons_32, LV_PART_MAIN);
        lv_obj_set_style_text_color(l, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(l, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_pos(l, x, y);
        lv_label_set_text_static(l, "");
        lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        return l;
    };
    auto makeVal36 = [&](int x, int y) -> lv_obj_t *
    {
        lv_obj_t *l = lv_label_create(_centerCont);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_42, LV_PART_MAIN);
        lv_obj_set_style_text_color(l, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(l, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_pos(l, x, y);
        lv_label_set_text_static(l, "");
        lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        return l;
    };
    _lblIcon1 = makeIcon32(80, 84);
    _lblVal1 = makeVal36(125, 77);
    _lblIcon2 = makeIcon32(80, 199);
    _lblVal2 = makeVal36(125, 192);

    _lblUnitRow = lv_label_create(_centerCont);
    lv_obj_set_style_text_font(_lblUnitRow, &google_sans_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblUnitRow, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblUnitRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_lblUnitRow, 300);
    lv_obj_set_style_text_align(_lblUnitRow, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_pos(_lblUnitRow, 10, 264);
    lv_label_set_text_static(_lblUnitRow, "");
    lv_obj_add_flag(_lblUnitRow, LV_OBJ_FLAG_HIDDEN);

    // Snowflake icon
    _lblSnowIcon = lv_label_create(_scrFull);
    lv_obj_set_style_text_font(_lblSnowIcon, &icons_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblSnowIcon, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblSnowIcon, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblSnowIcon, 92, 392);
    lv_label_set_text_static(_lblSnowIcon, "\u002A"); // U+002A
    lv_obj_add_flag(_lblSnowIcon, LV_OBJ_FLAG_HIDDEN);

    // Outside temperature
    _lblOutsideTemp = lv_label_create(_scrFull);
    lv_obj_set_style_text_font(_lblOutsideTemp, &lv_font_montserrat_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblOutsideTemp, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblOutsideTemp, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblOutsideTemp, 130, 392);
    lv_label_set_text_static(_lblOutsideTemp, "--");

    // Cruise icon (bottom-left, shown only when cruise is active)
    _lblCruiseIcon = lv_label_create(_scrFull);
    lv_obj_set_style_text_font(_lblCruiseIcon, &icons_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblCruiseIcon, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblCruiseIcon, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblCruiseIcon, 10, 447);
    lv_label_set_text_static(_lblCruiseIcon, " "); // 0x20 = cruise control icon
    lv_obj_add_flag(_lblCruiseIcon, LV_OBJ_FLAG_HIDDEN);

    // Cruise / ODO (bottom-left)
    _lblCruiseOdo = lv_label_create(_scrFull);
    lv_obj_set_style_text_font(_lblCruiseOdo, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblCruiseOdo, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblCruiseOdo, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblCruiseOdo, 10, 447);
    lv_label_set_text_static(_lblCruiseOdo, "");

    // Trip ODO (bottom-right, right-aligned)
    _lblTripOdo = lv_label_create(_scrFull);
    lv_obj_set_style_text_font(_lblTripOdo, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblTripOdo, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblTripOdo, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_lblTripOdo, 130);
    lv_obj_set_style_text_align(_lblTripOdo, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_pos(_lblTripOdo, 180, 447);
    lv_label_set_text_static(_lblTripOdo, "");
}

// ============================================================
//  _buildLimitedScreen
// ============================================================
void DisplayManager::_buildLimitedScreen()
{
    _scrLimited = lv_obj_create(NULL);
    _applyScreenStyle(_scrLimited);
    _makeDivider(_scrLimited, 70);
    _makeDivider(_scrLimited, 385); // Temperature area divider (maintains consistent layout)
    _makeDivider(_scrLimited, 435);

    _lblLimTime = lv_label_create(_scrLimited);
    lv_obj_set_style_text_font(_lblLimTime, &lv_font_montserrat_32, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblLimTime, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblLimTime, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblLimTime, 20, 22);
    lv_label_set_text_static(_lblLimTime, "--:--");

    _lblLimOdo = lv_label_create(_scrLimited);
    lv_obj_set_style_text_font(_lblLimOdo, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblLimOdo, lv_color_hex(COLOR_TEXT_MUTED), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblLimOdo, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(_lblLimOdo, 10, 447);
    lv_label_set_text_static(_lblLimOdo, "");

    _lblLimTrip = lv_label_create(_scrLimited);
    lv_obj_set_style_text_font(_lblLimTrip, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(_lblLimTrip, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_lblLimTrip, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_lblLimTrip, 130);
    lv_obj_set_style_text_align(_lblLimTrip, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_pos(_lblLimTrip, 180, 447);
    lv_label_set_text_static(_lblLimTrip, "");
}

// ============================================================
//  _buildMenuScreen
// ============================================================
void DisplayManager::_buildMenuScreen()
{
    _scrMenu = lv_obj_create(NULL);
    _applyScreenStyle(_scrMenu);

    lv_obj_t *hdr = lv_label_create(_scrMenu);
    lv_obj_set_style_text_font(hdr, &lv_font_montserrat_18, LV_PART_MAIN);
    lv_obj_set_style_text_color(hdr, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_pos(hdr, 20, 20);
    lv_label_set_text_static(hdr, "Einstellungen");
    _makeDivider(_scrMenu, 60);

    static const char *kRowNames[3] = {"Tag-Helligkeit", "Nacht-Helligkeit", "Uhrzeit"};
    const int rowX = 10, rowW = 300, rowH = 72, row0Y = 110, rowGap = 10;

    for (int i = 0; i < 3; i++)
    {
        int y = row0Y + i * (rowH + rowGap);

        lv_obj_t *bg = lv_obj_create(_scrMenu);
        lv_obj_set_size(bg, rowW, rowH);
        lv_obj_set_pos(bg, rowX, y);
        lv_obj_set_style_bg_color(bg, lv_color_hex(COLOR_BG), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bg, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(bg, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(bg, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(bg, 0, LV_PART_MAIN);
        _menuRowBg[i] = bg;
        _makeDivider(_scrMenu, y + rowH);

        lv_obj_t *nm = lv_label_create(bg);
        lv_obj_set_style_text_font(nm, &lv_font_montserrat_18, LV_PART_MAIN);
        lv_obj_set_style_text_color(nm, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(nm, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_pos(nm, 12, 22);
        lv_label_set_text_static(nm, kRowNames[i]);
        _lblMenuName[i] = nm;

        lv_obj_t *vl = lv_label_create(bg);
        lv_obj_set_style_text_font(vl, &lv_font_montserrat_18, LV_PART_MAIN);
        lv_obj_set_style_text_color(vl, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(vl, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_width(vl, 80);
        lv_obj_set_style_text_align(vl, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
        lv_obj_set_pos(vl, 210, 22);
        lv_label_set_text_static(vl, "");
        _lblMenuVal[i] = vl;
    }

    // Underline for time field
    _menuUnderline = lv_obj_create(_scrMenu);
    lv_obj_set_size(_menuUnderline, 30, 2);
    lv_obj_set_style_bg_color(_menuUnderline, lv_color_hex(COLOR_CAUTION), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_menuUnderline, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(_menuUnderline, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(_menuUnderline, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(_menuUnderline, 0, LV_PART_MAIN);
    lv_obj_add_flag(_menuUnderline, LV_OBJ_FLAG_HIDDEN);
}

// ============================================================
//  _buildDoorView
//  Creates a transparent container on `scr` that holds the base
//  car image plus one overlay image per door.
//  imgX/imgY: position of the images inside the container.
//  The container itself spans the full width and sits from y=70.
// ============================================================
void DisplayManager::_buildDoorView(lv_obj_t *scr, int imgX, int imgY,
                                    lv_obj_t **outView, lv_obj_t **outImgs)
{
    // Transparent container — full width, positioned below header divider
    lv_obj_t *cont = lv_obj_create(scr);
    lv_obj_set_size(cont, 320, 315);
    lv_obj_set_pos(cont, 0, 70);
    lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_color(cont, lv_color_hex(COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(cont, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(cont, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(cont, 0, LV_PART_MAIN);
    lv_obj_add_flag(cont, LV_OBJ_FLAG_HIDDEN);
    *outView = cont;

    // Base car image (always visible inside the container)
    lv_obj_t *car_img = lv_img_create(cont);
    lv_img_set_src(car_img, &base);
    lv_obj_set_pos(car_img, imgX, imgY);

    // Door overlay images — start hidden
    for (int i = 0; i < 6; i++)
    {
        lv_obj_t *img = lv_img_create(cont);
        lv_img_set_src(img, kDoorImgSrc[i]);
        lv_obj_set_pos(img, imgX, imgY);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        outImgs[i] = img;
    }
}

// ============================================================
//  _packDoorState
// ============================================================
uint8_t DisplayManager::_packDoorState(const VehicleData &data)
{
    return (uint8_t)(((uint8_t)data.door_driver & 1u) |
                     (((uint8_t)data.door_passenger & 1u) << 1) |
                     (((uint8_t)data.door_rear_left & 1u) << 2) |
                     (((uint8_t)data.door_rear_right & 1u) << 3) |
                     (((uint8_t)data.door_hood & 1u) << 4) |
                     (((uint8_t)data.door_trunk & 1u) << 5));
}

// ============================================================
//  _updateDoors
//  Shows/hides the door view container and individual door
//  overlays based on current door state.  In full mode the
//  container covers the centre-data area; we hide those widgets
//  while the container is visible and force a re-draw when it
//  disappears.
// ============================================================
void DisplayManager::_updateDoors(const VehicleData &data, bool alwaysShow)
{
    uint8_t state = _packDoorState(data);
    if (state == _lastDoorState && !(alwaysShow && !_doorViewVisible))
        return;
    if (state != _lastDoorState)
    {
        _lastDoorState = state;

        // Drop acknowledgment bits for doors that have since closed
        _doorAcknowledgedState &= state;
    }

    // In limited mode always keep the door view visible
    bool shouldShow = alwaysShow || ((state != 0) && ((state & ~_doorAcknowledgedState) != 0));

    // Update per-door overlays (both screens share the same state)
    for (int i = 0; i < 6; i++)
    {
        bool open = (state >> i) & 1u;
        if (open)
        {
            lv_obj_clear_flag(_imgDoorFull[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(_imgDoorLim[i], LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(_imgDoorFull[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_imgDoorLim[i], LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (shouldShow == _doorViewVisible)
        return;

    _doorViewVisible = shouldShow;

    if (shouldShow)
    {
        // Show door containers
        lv_obj_clear_flag(_doorViewFull, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_doorViewLim, LV_OBJ_FLAG_HIDDEN);

        // Hide centre-data widgets only when FULL screen is active.
        // Modifying FULL-screen widgets while LIMITED is active causes
        // them to stay hidden after the next mode switch to FULL.
        if (_currentMode == DisplayMode::FULL)
        {
            lv_obj_add_flag(_lblPageTitle, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblTripIndicator, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblCenterValue, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblCenterUnit, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblCenterFuel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblCenterFuelIcon, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblIcon1, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblIcon2, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblVal1, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblVal2, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(_lblUnitRow, LV_OBJ_FLAG_HIDDEN);
        }
    }
    else
    {
        // Hide door containers, restore centre-data widgets and force refresh
        lv_obj_add_flag(_doorViewFull, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(_doorViewLim, LV_OBJ_FLAG_HIDDEN);
        if (_currentMode == DisplayMode::FULL)
        {
            lv_obj_clear_flag(_lblPageTitle, LV_OBJ_FLAG_HIDDEN);
            _lastCenterMode = -1;
        }
    }
}

// ============================================================
//  _fillDemoData — synthesise animated vehicle data for testing
// ============================================================
void DisplayManager::_fillDemoData(VehicleData &data)
{
    float t = millis() / 1000.0f; // seconds since boot

    data.ignition_on = true;
    data.data_valid = true;
    data.last_can_message_time = millis();
    data.last_can_activity_time = millis();
    data.low_beam_on = false;
    data.raw_dimming_level = 0;
    data.dimming_level = 100;

    // Doors: staggered 2-second open windows within an 8 s cycle
    if (millis() < 5000UL)
    {
        data.door_driver = (fmodf(t, 8.0f) < 2.0f);
        data.door_passenger = (fmodf(t + 2.0f, 8.0f) < 2.0f);
        data.door_rear_left = (fmodf(t + 4.0f, 8.0f) < 2.0f);
        data.door_rear_right = (fmodf(t + 6.0f, 8.0f) < 2.0f);
        data.door_hood = (fmodf(t + 1.0f, 16.0f) < 2.0f);
        data.door_trunk = (fmodf(t + 9.0f, 16.0f) < 2.0f);
    }
    else
    {
        data.door_driver = false;
        data.door_passenger = false;
        data.door_rear_left = false;
        data.door_rear_right = false;
        data.door_hood = false;
        data.door_trunk = false;
    }

    // Speed: 0..200 km/h, 20 s period
    data.speed = 100.0f + 100.0f * sinf(t * (2.0f * (float)M_PI / 20.0f));
    data.displayed_speed = roundf(data.speed);

    // Outside temp: -10..40 °C, 30 s period (crosses 4 ° to show/hide snowflake)
    data.outside_temp = 15.0f + 25.0f * sinf(t * (2.0f * (float)M_PI / 30.0f));

    // Coolant / oil temps
    data.coolant_temp = 70.0f + 50.0f * sinf(t * (2.0f * (float)M_PI / 40.0f));
    data.oil_temp = 90.0f + 70.0f * sinf(t * (2.0f * (float)M_PI / 50.0f));

    // Fuel & range
    data.fuel_level = 35.0f + 25.0f * sinf(t * (2.0f * (float)M_PI / 60.0f));
    data.distance_to_empty = 425.0f + 375.0f * sinf(t * (2.0f * (float)M_PI / 60.0f));

    // Instant consumption: -5..25 l/100km  (negative = l/h at idle)
    data.instant_consumption = 10.0f + 15.0f * sinf(t * (2.0f * (float)M_PI / 15.0f));

    // Trip 1
    data.trip1.average_consumption = 8.0f + 4.0f * sinf(t * (2.0f * (float)M_PI / 25.0f));
    data.trip1.average_speed = 75.0f + 45.0f * sinf(t * (2.0f * (float)M_PI / 20.0f));
    data.trip1.time_driven = (uint32_t)fmodf(t * 10.0f, 86400.0f);
    data.trip1.distance = fmodf(t * 2.0f, 999.9f);
    data.trip1.fuel_used = data.trip1.distance * data.trip1.average_consumption / 100.0f;

    // Trip 2
    data.trip2.average_consumption = 7.0f + 3.0f * sinf(t * (2.0f * (float)M_PI / 35.0f));
    data.trip2.average_speed = 65.0f + 35.0f * sinf(t * (2.0f * (float)M_PI / 25.0f));
    data.trip2.time_driven = (uint32_t)fmodf(t * 6.0f, 86400.0f);
    data.trip2.distance = fmodf(t * 1.3f, 999.9f);
    data.trip2.fuel_used = data.trip2.distance * data.trip2.average_consumption / 100.0f;

    // Odometer
    data.odometer = 150000UL + (uint32_t)(t / 3.6f);

    // Cruise control: active 10 s on, 10 s off
    bool cruiseActive = (((uint32_t)(t / 10.0f)) % 2 == 0);
    data.cruise_set_speed = cruiseActive ? 110.0f : 0.0f;
    data.cruise_control_status = cruiseActive ? 1 : 0;

    // Warnings: each on for 3 s out of every 10 s, staggered
    data.warning_oil_pressure = (fmodf(t, 10.0f) < 3.0f);
    data.warning_coolant = (fmodf(t + 2.5f, 10.0f) < 3.0f);
    data.warning_washer_fluid = (fmodf(t + 5.0f, 10.0f) < 3.0f);
    data.warning_low_fuel = (fmodf(t + 7.5f, 10.0f) < 3.0f);
    data.warning_brake = 0;
    data.rpm = 800.0f + 5200.0f * (0.5f + 0.5f * sinf(t * (2.0f * (float)M_PI / 12.0f)));
}

// ============================================================
//  update() — called every loop
// ============================================================
void DisplayManager::update(const VehicleData &data)
{
    if (_debugMode)
        _fillDemoData(_demoData);
    const VehicleData &d = _debugMode ? _demoData : data;

    DisplayMode newMode = _determineMode(d);
    if (newMode != _currentMode)
        _handleModeChange(newMode);

    // Auto-close menu when mode is not FULL (ignition off or CAN timeout)
    // Allow menu to stay open if actively adjusting a value
    if (_menuActive && newMode != DisplayMode::FULL && !_adjustingValue)
    {
        _menuActive = false;
        _adjustingValue = false;
        _lastMenuSelection = -1;
        _lastAdjustingValue = false;
        _lastAdjustingTimeField = -1;
        Serial.println("Menu auto-closed (ignition off or CAN timeout)");
    }

    // Brightness
    bool isNight = d.low_beam_on || (d.raw_dimming_level != 0);
    int base = isNight ? _nightBrightness : _dayBrightness;
    int target = static_cast<int>(base * (d.dimming_level / 100.0f));
    if ((isNight != _lastNightState || target != _brightness) && _brightness != 0)
    {
        _lastNightState = isNight;
        _brightness = target;
        ledcWrite(PWM_CHANNEL, _brightness);
    }

    if (_menuActive)
    {
        if (lv_scr_act() != _scrMenu)
            lv_scr_load_anim(_scrMenu, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
        _updateMenu();
    }
    else
    {
        switch (_currentMode)
        {
        case DisplayMode::OFF:
            if (_brightness != 0)
                backlightOff();
            break;
        case DisplayMode::LIMITED:
            if (lv_scr_act() != _scrLimited)
                lv_scr_load_anim(_scrLimited, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
            _updateLimited(d);
            break;
        case DisplayMode::FULL:
            if (lv_scr_act() != _scrFull)
            {
                lv_scr_load_anim(_scrFull, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
                // Force door view re-evaluation when switching to full mode
                // Explicitly hide the full screen's door view first
                lv_obj_add_flag(_doorViewFull, LV_OBJ_FLAG_HIDDEN);
                _lastDoorState = 0xFF;
                _doorViewVisible = false;
            }
            _updateFull(d);
            break;
        }
    }
    lv_timer_handler();

    // Turn backlight on AFTER the first frame is painted to avoid a
    // stale-frame flash (OFF→LIMITED/FULL transition) and to reduce
    // the current spike that can trigger a brownout reset.
    if (_currentMode != DisplayMode::OFF && _brightness == 0)
        backlightOn();
}

// ============================================================
//  _updateFull
// ============================================================
void DisplayManager::_updateFull(const VehicleData &data)
{
    _updateTime(_lblTime);
    _updateWarnings(data);
    _updateDoors(data);
    if (!_doorViewVisible)
        _updateCenterData(data);
    _updateOutsideTemp(data);
    _updateCruiseOdo(data);
    _updateTripOdo(data);
    _updateNotifications(data);
}

// ============================================================
//  _updateTime
// ============================================================
void DisplayManager::_updateTime(lv_obj_t *lblTime)
{
    int64_t ms = _clockMs();
    int secs = (int)(ms / 1000);
    int hours = (secs / 3600) % 24;
    int minutes = (secs / 60) % 60;

    if (hours != _lastHours || minutes != _lastMinutes)
    {
        char buf[6];
        snprintf(buf, sizeof(buf), "%02d:%02d", hours, minutes);
        lv_label_set_text(lblTime, buf);
        _lastHours = hours;
        _lastMinutes = minutes;
    }
}

// ============================================================
//  _updateWarnings
// ============================================================
void DisplayManager::_updateWarnings(const VehicleData &data)
{
    auto setWarn = [](lv_obj_t *lbl, bool active, uint32_t col, const char *icon)
    {
        if (active)
        {
            lv_obj_set_style_text_color(lbl, lv_color_hex(col), LV_PART_MAIN);
            lv_label_set_text_static(lbl, icon);
            lv_obj_clear_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        }
    };

    if (data.warning_oil_pressure != _lastWarnOil)
    {
        setWarn(_lblWarnOil, data.warning_oil_pressure, COLOR_WARNING, "&");
        _lastWarnOil = data.warning_oil_pressure;
    }
    if (data.warning_coolant != _lastWarnCoolant)
    {
        setWarn(_lblWarnCoolant, data.warning_coolant, COLOR_WARNING, "\"");
        _lastWarnCoolant = data.warning_coolant;
    }
    if (data.warning_washer_fluid != _lastWarnWasher)
    {
        setWarn(_lblWarnWasher, data.warning_washer_fluid, COLOR_CAUTION, ".");
        _lastWarnWasher = data.warning_washer_fluid;
    }
    if (data.warning_low_fuel != _lastWarnLowFuel)
    {
        setWarn(_lblWarnFuel, data.warning_low_fuel, COLOR_CAUTION, "!");
        _lastWarnLowFuel = data.warning_low_fuel;
    }
}

// ============================================================
//  Centre layout helper (file-scope)
// ============================================================
enum class CenterLayout
{
    BigValue,
    DualRow
};

static void applyCenterLayout(
    lv_obj_t *cv, lv_obj_t *cu, lv_obj_t *cf, lv_obj_t *cfi,
    lv_obj_t *i1, lv_obj_t *i2, lv_obj_t *v1, lv_obj_t *v2, lv_obj_t *ur,
    CenterLayout layout)
{
    if (layout == CenterLayout::BigValue)
    {
        lv_obj_clear_flag(cv, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(cu, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(i1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(i2, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(v1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(v2, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ur, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(cf, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(cfi, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(cv, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(cu, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(cf, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(cfi, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(i1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(i2, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(v1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(v2, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(ur, LV_OBJ_FLAG_HIDDEN);
    }
}

// ============================================================
//  _updateCenterData
// ============================================================
void DisplayManager::_updateCenterData(const VehicleData &data)
{
    CenterPage mode = _getCenterPage();
    bool modeChanged = ((int)mode != _lastCenterMode);
    bool tripChanged = (_selectedTrip != _lastSelectedTrip);

    if (modeChanged)
    {
        _lastCenterMode = (int)mode;
        _lastCenterValue = -999;
        _lastFuelLevel = -999;
        _lastAverageSpeed = -999;
        _lastTimeDriven = 0xFFFFFFFF;
        _lastCoolantTemp = -999;
        _lastOilTemp = -999;
        _lastInstantConsumption = -999;
        _lastAvgConsumption = -999;
    }

    // Slide the center container in from below or above when the user cycles pages
    if (modeChanged && _centerPageDir != 0)
    {
        int32_t startY = (_centerPageDir > 0) ? 314 : -314;
        lv_anim_del(_centerCont, _centerContYAnimCb);
        lv_obj_set_y(_centerCont, startY);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, _centerCont);
        lv_anim_set_exec_cb(&a, _centerContYAnimCb);
        lv_anim_set_values(&a, startY, 0);
        lv_anim_set_time(&a, 150);
        lv_anim_set_path_cb(&a, lv_anim_path_linear);
        lv_anim_start(&a);
        _centerPageDir = 0;
    }

    if (tripChanged)
        _lastSelectedTrip = _selectedTrip;

    const TripData &trip = (_selectedTrip == 1) ? data.trip1 : data.trip2;

    // Trip indicator visibility - only update when changed
    bool showTrip = (mode == CenterPage::Consumption || mode == CenterPage::AvgSpeedAndTime);
    if (showTrip != _lastShowTripIndicator || (showTrip && tripChanged))
    {
        _lastShowTripIndicator = showTrip;
        if (showTrip)
        {
            char buf[2];
            snprintf(buf, sizeof(buf), "%d", _selectedTrip);
            lv_label_set_text(_lblTripIndicator, buf);
            lv_obj_clear_flag(_lblTripIndicator, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(_lblTripIndicator, LV_OBJ_FLAG_HIDDEN);
        }
    }

    switch (mode)
    {
    // ---- Speed ----
    case CenterPage::Speed:
    {
        if (modeChanged)
        {
            applyCenterLayout(_lblCenterValue, _lblCenterUnit, _lblCenterFuel, _lblCenterFuelIcon,
                              _lblIcon1, _lblIcon2, _lblVal1, _lblVal2, _lblUnitRow,
                              CenterLayout::BigValue);
            lv_label_set_text_static(_lblPageTitle, "Geschwindigkeit");
            lv_label_set_text_static(_lblCenterUnit, "km/h");
        }
        float v = data.displayed_speed;
        if (modeChanged || fabsf(v - _lastCenterValue) > 0.5f)
        {
            char buf[8];
            snprintf(buf, sizeof(buf), "%.0f", v);
            lv_label_set_text(_lblCenterValue, buf);
            _lastCenterValue = v;
        }
        break;
    }

    // ---- Distance to Empty ----
    case CenterPage::DistanceToEmpty:
    {
        if (modeChanged)
        {
            applyCenterLayout(_lblCenterValue, _lblCenterUnit, _lblCenterFuel, _lblCenterFuelIcon,
                              _lblIcon1, _lblIcon2, _lblVal1, _lblVal2, _lblUnitRow,
                              CenterLayout::BigValue);
            lv_label_set_text_static(_lblPageTitle, "Reichweite");
            lv_label_set_text_static(_lblCenterUnit, "km");
            lv_obj_clear_flag(_lblCenterFuel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(_lblCenterFuelIcon, LV_OBJ_FLAG_HIDDEN);
        }
        unsigned long now = millis();
        bool valChanged = fabsf(data.distance_to_empty - _lastCenterValue) > 0.5f;
        if (!modeChanged && (now - _lastDteUpdate < 30000UL))
            valChanged = false;
        if (valChanged || modeChanged)
        {
            _lastDteUpdate = now;
            char buf[8];
            snprintf(buf, sizeof(buf), "%.0f", data.distance_to_empty);
            lv_label_set_text(_lblCenterValue, buf);
            _lastCenterValue = data.distance_to_empty;
        }
        if (modeChanged || fabsf(data.fuel_level - _lastFuelLevel) > 0.5f)
        {
            char buf[20];
            snprintf(buf, sizeof(buf), "%.0f l", data.fuel_level);
            lv_label_set_text(_lblCenterFuel, buf);
            _lastFuelLevel = data.fuel_level;
        }
        break;
    }

    // ---- Consumption ----
    case CenterPage::Consumption:
    {
        if (modeChanged || tripChanged)
        {
            applyCenterLayout(_lblCenterValue, _lblCenterUnit, _lblCenterFuel, _lblCenterFuelIcon,
                              _lblIcon1, _lblIcon2, _lblVal1, _lblVal2, _lblUnitRow,
                              CenterLayout::DualRow);
            lv_label_set_text_static(_lblPageTitle, "Verbrauch");
            lv_label_set_text_static(_lblIcon1, ")"); // average icon
            lv_label_set_text_static(_lblIcon2, "$"); // clock icon
        }
        bool avgChg = fabsf(trip.average_consumption - _lastAvgConsumption) > 0.1f;
        bool instChg = fabsf(data.instant_consumption - _lastInstantConsumption) > 0.1f;

        if (modeChanged || tripChanged || avgChg)
        {
            char buf[16];
            if (trip.average_consumption < 0.1f)
                snprintf(buf, sizeof(buf), "--");
            else
                snprintf(buf, sizeof(buf), "%.1f", trip.average_consumption);
            lv_label_set_text(_lblVal1, buf);
            _lastAvgConsumption = trip.average_consumption;
        }
        if (modeChanged || tripChanged || instChg)
        {
            float d = data.instant_consumption;
            bool isNegative = (d < 0);
            if (isNegative)
                d = -d;
            char buf[16];
            if (d < 0.1f)
                snprintf(buf, sizeof(buf), "--");
            else
                snprintf(buf, sizeof(buf), "%.1f", d);
            lv_label_set_text(_lblVal2, buf);
            // Only update unit label if sign changed (l/h vs l/100km)
            if (modeChanged || tripChanged || (isNegative != _lastInstantConsumptionNegative))
            {
                lv_label_set_text_static(_lblUnitRow, isNegative ? "l/h" : "l/100km");
                _lastInstantConsumptionNegative = isNegative;
            }
            _lastInstantConsumption = data.instant_consumption;
        }
        break;
    }

    // ---- Temperatures ----
    case CenterPage::Temperatures:
    {
        if (modeChanged)
        {
            applyCenterLayout(_lblCenterValue, _lblCenterUnit, _lblCenterFuel, _lblCenterFuelIcon,
                              _lblIcon1, _lblIcon2, _lblVal1, _lblVal2, _lblUnitRow,
                              CenterLayout::DualRow);
            lv_label_set_text_static(_lblPageTitle, "Temperaturen");
            lv_label_set_text_static(_lblIcon1, "+"); // coolant icon
            lv_label_set_text_static(_lblIcon2, "&"); // oil icon
            lv_obj_add_flag(_lblUnitRow, LV_OBJ_FLAG_HIDDEN);
        }
        if (modeChanged || fabsf(data.coolant_temp - _lastCoolantTemp) > 0.5f)
        {
            char buf[16];
            if (data.coolant_temp < -20.0f)
                snprintf(buf, sizeof(buf), "--");
            else
                snprintf(buf, sizeof(buf), "%.0f\xc2\xb0\x43", data.coolant_temp);
            lv_label_set_text(_lblVal1, buf);
            _lastCoolantTemp = data.coolant_temp;
        }
        if (modeChanged || fabsf(data.oil_temp - _lastOilTemp) > 0.5f)
        {
            char buf[16];
            if (data.oil_temp < -20.0f)
                snprintf(buf, sizeof(buf), "--");
            else
                snprintf(buf, sizeof(buf), "%.0f\xc2\xb0\x43", data.oil_temp);
            lv_label_set_text(_lblVal2, buf);
            _lastOilTemp = data.oil_temp;
        }
        break;
    }

    // ---- Avg Speed & Time ----
    case CenterPage::AvgSpeedAndTime:
    {
        if (modeChanged || tripChanged)
        {
            applyCenterLayout(_lblCenterValue, _lblCenterUnit, _lblCenterFuel, _lblCenterFuelIcon,
                              _lblIcon1, _lblIcon2, _lblVal1, _lblVal2, _lblUnitRow,
                              CenterLayout::DualRow);
            lv_label_set_text_static(_lblPageTitle, "Übersicht");
            lv_label_set_text_static(_lblIcon1, ")");
            lv_label_set_text_static(_lblIcon2, "$");
            lv_obj_add_flag(_lblUnitRow, LV_OBJ_FLAG_HIDDEN);
        }
        unsigned long now = millis();
        bool avgChg = fabsf(trip.average_speed - _lastAverageSpeed) > 0.5f;
        if (!modeChanged && !tripChanged && (now - _lastAvgSpeedUpdate < 10000UL))
            avgChg = false;
        if (avgChg || modeChanged || tripChanged)
        {
            _lastAvgSpeedUpdate = now;
            char buf[20];
            snprintf(buf, sizeof(buf), "%.0f km/h", trip.average_speed);
            lv_label_set_text(_lblVal1, buf);
            _lastAverageSpeed = trip.average_speed;
        }
        if (modeChanged || tripChanged || trip.time_driven != _lastTimeDriven)
        {
            uint32_t h = trip.time_driven / 3600;
            uint32_t m = (trip.time_driven % 3600) / 60;
            char buf[16];
            snprintf(buf, sizeof(buf), "%u:%02u h", h, m);
            lv_label_set_text(_lblVal2, buf);
            _lastTimeDriven = trip.time_driven;
        }
        break;
    }
    } // switch
}

// ============================================================
//  _updateOutsideTemp
// ============================================================
void DisplayManager::_updateOutsideTemp(const VehicleData &data)
{
    if (fabsf(data.outside_temp - _lastOutsideTemp) < 0.5f)
        return;
    _lastOutsideTemp = data.outside_temp;

    bool snow = (data.outside_temp <= 4.0f);
    if (snow)
        lv_obj_clear_flag(_lblSnowIcon, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(_lblSnowIcon, LV_OBJ_FLAG_HIDDEN);

    char buf[16];
    if (data.outside_temp > 50.0f)
        snprintf(buf, sizeof(buf), "--");
    else
        snprintf(buf, sizeof(buf), "%.1f\xc2\xb0\x43", data.outside_temp);
    lv_label_set_text(_lblOutsideTemp, buf);
}

// ============================================================
//  _updateCruiseOdo
// ============================================================
void DisplayManager::_updateCruiseOdo(const VehicleData &data)
{
    float cruise = data.cruise_set_speed;
    bool cruiseActive = (cruise > 0.5f) && (data.cruise_control_status != 0);
    bool showOdo = !cruiseActive;

    bool needsRedraw = showOdo
                           ? (!_lastCruiseSlotOdo || data.odometer != _lastOdometer)
                           : (_lastCruiseSlotOdo || cruise != _lastCruiseSpeed);
    if (!needsRedraw)
        return;

    _lastCruiseSlotOdo = showOdo;
    _lastCruiseSpeed = cruise;
    _lastOdometer = data.odometer;

    char buf[24];
    if (cruiseActive)
    {
        float mult = (data.speed > 5.0f) ? data.displayed_speed / data.speed : 1.075f;
        snprintf(buf, sizeof(buf), "%.0f km/h", cruise * mult);
        lv_obj_set_pos(_lblCruiseOdo, 38, 447);
        lv_obj_set_style_text_color(_lblCruiseOdo, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        lv_obj_clear_flag(_lblCruiseIcon, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_set_pos(_lblCruiseOdo, 10, 447);
        lv_obj_add_flag(_lblCruiseIcon, LV_OBJ_FLAG_HIDDEN);
        if (data.odometer == 0)
        {
            snprintf(buf, sizeof(buf), "-- km");
            lv_obj_set_style_text_color(_lblCruiseOdo, lv_color_hex(COLOR_TEXT_MUTED), LV_PART_MAIN);
        }
        else
        {
            snprintf(buf, sizeof(buf), "%lu km", (unsigned long)data.odometer);
            lv_obj_set_style_text_color(_lblCruiseOdo, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        }
    }
    lv_label_set_text(_lblCruiseOdo, buf);
}

// ============================================================
//  _updateTripOdo
// ============================================================
void DisplayManager::_updateTripOdo(const VehicleData &data)
{
    if (fabsf(data.trip2.distance - _lastTripDistance) < 0.05f)
        return;
    _lastTripDistance = data.trip2.distance;
    char buf[16];
    snprintf(buf, sizeof(buf), "%.1f", data.trip2.distance);
    lv_label_set_text(_lblTripOdo, buf);
}

// ============================================================
//  _updateLimited
// ============================================================
void DisplayManager::_updateLimited(const VehicleData &data)
{
    _updateTime(_lblLimTime);
    _updateDoors(data, true);

    if (data.odometer != _lastOdometer)
    {
        _lastOdometer = data.odometer;
        char buf[20];
        if (data.odometer == 0)
        {
            snprintf(buf, sizeof(buf), "-- km");
            lv_obj_set_style_text_color(_lblLimOdo, lv_color_hex(COLOR_TEXT_MUTED), LV_PART_MAIN);
        }
        else
        {
            snprintf(buf, sizeof(buf), "%lu km", (unsigned long)data.odometer);
            lv_obj_set_style_text_color(_lblLimOdo, lv_color_hex(COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        }
        lv_label_set_text(_lblLimOdo, buf);
    }

    if (fabsf(data.trip2.distance - _lastTripDistance) >= 0.05f)
    {
        _lastTripDistance = data.trip2.distance;
        char buf[16];
        snprintf(buf, sizeof(buf), "%.1f", data.trip2.distance);
        lv_label_set_text(_lblLimTrip, buf);
    }
}

// ============================================================
//  _updateMenu
// ============================================================
void DisplayManager::_updateMenu()
{
    // Only update menu when something changed (significant performance improvement)
    bool selectionChanged = (_menuSelection != _lastMenuSelection);
    bool adjustingChanged = (_adjustingValue != _lastAdjustingValue);
    bool timeFieldChanged = (_adjustingTimeField != _lastAdjustingTimeField);
    bool needsUpdate = selectionChanged || adjustingChanged || timeFieldChanged;

    // Always update time field if adjusting (updates every second)
    if (_adjustingValue && _menuSelection == 2)
        needsUpdate = true;

    // Skip expensive updates if nothing changed
    if (!needsUpdate)
        return;

    _lastMenuSelection = _menuSelection;
    _lastAdjustingValue = _adjustingValue;
    _lastAdjustingTimeField = _adjustingTimeField;

    for (int i = 0; i < NUM_MENU_ITEMS; i++)
    {
        bool sel = (i == _menuSelection);
        lv_obj_set_style_bg_color(_menuRowBg[i],
                                  lv_color_hex(sel ? COLOR_HIGHLIGHT_BG : COLOR_BG), LV_PART_MAIN);
        uint32_t vc = (_adjustingValue && sel) ? COLOR_CAUTION : COLOR_TEXT_PRIMARY;
        lv_obj_set_style_text_color(_lblMenuVal[i], lv_color_hex(vc), LV_PART_MAIN);

        char buf[16];
        if (i == 0)
            snprintf(buf, sizeof(buf), "%3d%%", getDayBrightness());
        else if (i == 1)
            snprintf(buf, sizeof(buf), "%3d%%", getNightBrightness());
        else
        {
            int64_t ms = _clockMs();
            int h = _adjustingValue ? _tempHours : (int)((ms / 3600000LL) % 24);
            int m = _adjustingValue ? _tempMinutes : (int)((ms / 60000LL) % 60);
            snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
        }
        lv_label_set_text(_lblMenuVal[i], buf);
    }

    if (_menuSelection == 2 && _adjustingValue)
    {
        int rowY = 110 + 2 * (72 + 10);
        int fieldX = (_adjustingTimeField == 0) ? 250 : 280;
        lv_obj_set_pos(_menuUnderline, fieldX, rowY + 71);
        lv_obj_clear_flag(_menuUnderline, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(_menuUnderline, LV_OBJ_FLAG_HIDDEN);
    }
}

// ============================================================
//  Mode management
// ============================================================
DisplayManager::DisplayMode DisplayManager::_determineMode(const VehicleData &data)
{
    if (_debugMode)
        return DisplayMode::FULL;
    unsigned long dt = millis() - data.last_can_message_time;
    bool canActive = (dt < CAN_TIMEOUT_MS);
    if (!canActive)
        return DisplayMode::OFF;
    if (!data.ignition_on)
        return DisplayMode::LIMITED;
    return DisplayMode::FULL;
}

void DisplayManager::_handleModeChange(DisplayMode newMode)
{
    Serial.printf("Display mode: %d → %d\n", (int)_currentMode, (int)newMode);
    _currentMode = newMode;
    if (newMode == DisplayMode::OFF)
    {
        // Clear any pending notifications when display turns off
        _notifQueued = 0;
        _notifActive = false;
        if (_notifOverlay)
            lv_obj_add_flag(_notifOverlay, LV_OBJ_FLAG_HIDDEN);
    }
    if (newMode != DisplayMode::OFF)
        _resetDirtyState();
}

void DisplayManager::_resetDirtyState(bool /*forDoors*/)
{
    _lastHours = -1;
    _lastMinutes = -1;
    _lastCenterMode = -1;
    _lastCenterValue = -999;
    _lastTripDistance = -999;
    _lastCruiseSpeed = -999;
    _lastOdometer = 0xFFFFFFFFUL;
    _lastCruiseSlotOdo = false;
    _lastOutsideTemp = -999;
    _lastFuelLevel = -999;
    _lastAverageSpeed = -999;
    _lastTimeDriven = 0;
    _lastCoolantTemp = -999;
    _lastOilTemp = -999;
    _lastInstantConsumption = -999;
    _lastAvgConsumption = -999;
    _lastWarnLowFuel = -1;
    _lastWarnOil = -1;
    _lastWarnCoolant = -1;
    _lastWarnWasher = -1;
    _lastSelectedTrip = 255;
    _lastDoorState = 0xFF;
    _doorAcknowledgedState = 0;
    _doorViewVisible = false;
    // Restore page title visibility — it may have been hidden by the door
    // view on the FULL screen while a different screen was active
    if (_lblPageTitle)
        lv_obj_clear_flag(_lblPageTitle, LV_OBJ_FLAG_HIDDEN);
    _lastShowTripIndicator = false;
    _lastInstantConsumptionNegative = false;
}

// ============================================================
//  acknowledgeDoors — dismiss door overlay; rehides until a NEW door opens
// ============================================================
void DisplayManager::acknowledgeDoors()
{
    if (!_doorViewVisible)
        return;
    // Mark all currently-open doors as acknowledged
    _doorAcknowledgedState = _lastDoorState;
    _doorViewVisible = false;
    lv_obj_add_flag(_doorViewFull, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_doorViewLim, LV_OBJ_FLAG_HIDDEN);
    _lastCenterMode = -1; // force centre-data redraw
    Serial.println("Door status acknowledged");
}

// ============================================================
//  _buildNotificationOverlay
//  Creates a solid overlay over the centre area for Motor_5
//  warning messages.  Z-ordered above door views (built last).
// ============================================================
void DisplayManager::_buildNotificationOverlay()
{
    _notifOverlay = lv_obj_create(_scrFull);
    lv_obj_set_size(_notifOverlay, 320, 315);
    lv_obj_set_pos(_notifOverlay, 0, 70);
    lv_obj_set_style_bg_color(_notifOverlay, lv_color_hex(COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_notifOverlay, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(_notifOverlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(_notifOverlay, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(_notifOverlay, 0, LV_PART_MAIN);
    lv_obj_add_flag(_notifOverlay, LV_OBJ_FLAG_HIDDEN);

    _notifLabel = lv_label_create(_notifOverlay);
    lv_obj_set_style_text_font(_notifLabel, &google_sans_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(_notifLabel, lv_color_hex(COLOR_CAUTION), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_notifLabel, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_width(_notifLabel, 280);
    lv_obj_set_style_text_align(_notifLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(_notifLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(_notifLabel, 20, 135); // vertically centred in 315 px
    lv_label_set_text_static(_notifLabel, "");
}

// ============================================================
//  _updateNotifications
//  Detects rising edges on Motor_5 warning flags, queues them,
//  and auto-dismisses after NOTIF_DURATION_MS.
// ============================================================
void DisplayManager::_updateNotifications(const VehicleData &data)
{
    bool tde = data.warning_tde_text;
    bool motor12 = data.warning_motortext1 || data.warning_motortext2;
    bool motor3 = data.warning_motortext3;

    // Detect rising edges → add to queue (bitmask prevents duplicates)
    if (tde && !_prevWarnTde)
        _notifQueued |= 0x01;
    if (motor12 && !_prevWarnMotor12)
        _notifQueued |= 0x02;
    if (motor3 && !_prevWarnMotor3)
        _notifQueued |= 0x04;

    _prevWarnTde = tde;
    _prevWarnMotor12 = motor12;
    _prevWarnMotor3 = motor3;

    // Auto-dismiss current notification after 3 seconds
    if (_notifActive && (millis() - _notifStartMs >= NOTIF_DURATION_MS))
        _showNextNotification();

    // Start showing if something is queued and nothing is active
    if (!_notifActive && _notifQueued != 0)
        _showNextNotification();
}

// ============================================================
//  _showNextNotification
//  Clears the current notification and shows the next queued
//  one, or hides the overlay if the queue is empty.
// ============================================================
void DisplayManager::_showNextNotification()
{
    static const char *const kNotifTexts[3] = {
        "Tankdeckel prüfen.",          // bit 0: TDE_Text
        "Motorstörung.",               // bit 1: Motortext1/2
        "Störung im Kraftstoffsystem." // bit 2: Motortext3
    };

    // Dequeue the notification that just finished
    if (_notifActive)
    {
        _notifQueued &= ~(1u << _notifCurrent);
        _notifActive = false;
    }

    if (_notifQueued == 0)
    {
        lv_obj_add_flag(_notifOverlay, LV_OBJ_FLAG_HIDDEN);
        _lastCenterMode = -1; // force centre-data redraw
        return;
    }

    // Pick the first pending message
    for (int i = 0; i < 3; i++)
    {
        if (_notifQueued & (1u << i))
        {
            _notifCurrent = i;
            break;
        }
    }

    _notifActive = true;
    _notifStartMs = millis();
    lv_label_set_text_static(_notifLabel, kNotifTexts[_notifCurrent]);
    lv_obj_clear_flag(_notifOverlay, LV_OBJ_FLAG_HIDDEN);
    Serial.printf("Notification: %s\n", kNotifTexts[_notifCurrent]);
}

// ============================================================
//  acknowledgeNotification — dismiss current message on OK press
// ============================================================
void DisplayManager::acknowledgeNotification()
{
    if (!_notifActive)
        return;
    _showNextNotification();
    Serial.println("Notification acknowledged");
}

// ============================================================
//  Center page cycling
// ============================================================
DisplayManager::CenterPage DisplayManager::_getCenterPage() const
{
    static constexpr CenterPage kOrder[NUM_CENTER_PAGES] = {
        CenterPage::Speed,
        CenterPage::Consumption,
        CenterPage::DistanceToEmpty,
        CenterPage::Temperatures,
        CenterPage::AvgSpeedAndTime,
    };
    return kOrder[_centerPageIdx % NUM_CENTER_PAGES];
}

void DisplayManager::cycleCenterDataUp()
{
    _centerPageDir = 1;
    _centerPageIdx = (_centerPageIdx + 1) % NUM_CENTER_PAGES;
    _lastCenterMode = -1;
    Serial.printf("Center page → %u\n", _centerPageIdx);
}

void DisplayManager::cycleCenterDataDown()
{
    _centerPageDir = -1;
    _centerPageIdx = (_centerPageIdx + NUM_CENTER_PAGES - 1) % NUM_CENTER_PAGES;
    _lastCenterMode = -1;
    Serial.printf("Center page → %u\n", _centerPageIdx);
}

void DisplayManager::cycleTripDisplay()
{
    _selectedTrip = (_selectedTrip == 1) ? 2 : 1;
    _lastCenterMode = -1;
    Serial.printf("Trip display → Trip %d\n", _selectedTrip);
}

// ============================================================
//  Backlight
// ============================================================
void DisplayManager::_applyBrightness(int val)
{
    _brightness = val;
    ledcWrite(PWM_CHANNEL, _brightness);
}

void DisplayManager::backlightOn()
{
    _brightness = _lastNightState ? _nightBrightness : _dayBrightness;
    ledcWrite(PWM_CHANNEL, _brightness);
}

void DisplayManager::backlightOff()
{
    _brightness = 0;
    ledcWrite(PWM_CHANNEL, 0);
}

void DisplayManager::setDayBrightness(int level)
{
    if (level < 5)
        level = 5;
    if (level > 100)
        level = 100;
    _dayBrightness = (level * 255) / 100;
    Preferences prefs;
    prefs.begin("display", false);
    prefs.putUInt("dayBright", _dayBrightness);
    prefs.end();
    Serial.printf("Day brightness: %d%% (%d/255)\n", level, _dayBrightness);
}

void DisplayManager::setNightBrightness(int level)
{
    if (level < 5)
        level = 5;
    if (level > 100)
        level = 100;
    _nightBrightness = (level * 255) / 100;
    Preferences prefs;
    prefs.begin("display", false);
    prefs.putUInt("nightBright", _nightBrightness);
    prefs.end();
    Serial.printf("Night brightness: %d%% (%d/255)\n", level, _nightBrightness);
}

// ============================================================
//  Time
// ============================================================
void DisplayManager::setTime(int hours, int minutes)
{
    int64_t desired = (int64_t)(hours * 3600 + minutes * 60) * 1000LL;
    _timeOffsetMs = desired - (int64_t)millis();
    _lastHours = -1;
    _lastMinutes = -1;
}

// ============================================================
//  Menu
// ============================================================
void DisplayManager::toggleMenu()
{
    _menuActive = !_menuActive;
    if (_menuActive)
    {
        _menuSelection = 0;
        _adjustingValue = false;
        _adjustingTimeField = 0;
        int64_t ms = _clockMs();
        _tempHours = (int)(ms / 3600000LL) % 24;
        _tempMinutes = (int)(ms / 60000LL) % 60;
        // Reset menu tracking to force initial render
        _lastMenuSelection = -1;
        _lastAdjustingValue = false;
        _lastAdjustingTimeField = -1;
        lv_scr_load_anim(_scrMenu, LV_SCR_LOAD_ANIM_OVER_LEFT, 150, 0, false);
    }
    else
    {
        _adjustingValue = false;
        _resetDirtyState();
        lv_scr_load_anim(_scrFull, LV_SCR_LOAD_ANIM_OVER_RIGHT, 150, 0, false);
    }
}

void DisplayManager::menuUp()
{
    if (!_menuActive)
        return;
    if (!_adjustingValue)
    {
        _menuSelection = (_menuSelection - 1 + NUM_MENU_ITEMS) % NUM_MENU_ITEMS;
        return;
    }
    if (_menuSelection == 0)
    {
        int p = getDayBrightness() + 5;
        if (p > 100)
            p = 100;
        setDayBrightness(p);
        if (!_lastNightState)
        {
            _brightness = _dayBrightness;
            ledcWrite(PWM_CHANNEL, _brightness);
        }
    }
    else if (_menuSelection == 1)
    {
        int p = getNightBrightness() + 5;
        if (p > 100)
            p = 100;
        setNightBrightness(p);
        if (_lastNightState)
        {
            _brightness = _nightBrightness;
            ledcWrite(PWM_CHANNEL, _brightness);
        }
    }
    else if (_menuSelection == 2)
    {
        if (_adjustingTimeField == 0)
            _tempHours = (_tempHours + 1) % 24;
        else
            _tempMinutes = (_tempMinutes + 1) % 60;
    }
}

void DisplayManager::menuDown()
{
    if (!_menuActive)
        return;
    if (!_adjustingValue)
    {
        _menuSelection = (_menuSelection + 1) % NUM_MENU_ITEMS;
        return;
    }
    if (_menuSelection == 0)
    {
        int p = getDayBrightness() - 5;
        if (p < 5)
            p = 5;
        setDayBrightness(p);
        if (!_lastNightState)
        {
            _brightness = _dayBrightness;
            ledcWrite(PWM_CHANNEL, _brightness);
        }
    }
    else if (_menuSelection == 1)
    {
        int p = getNightBrightness() - 5;
        if (p < 5)
            p = 5;
        setNightBrightness(p);
        if (_lastNightState)
        {
            _brightness = _nightBrightness;
            ledcWrite(PWM_CHANNEL, _brightness);
        }
    }
    else if (_menuSelection == 2)
    {
        if (_adjustingTimeField == 0)
            _tempHours = (_tempHours - 1 + 24) % 24;
        else
            _tempMinutes = (_tempMinutes - 1 + 60) % 60;
    }
}

void DisplayManager::menuConfirm()
{
    if (!_menuActive)
        return;
    if (!_adjustingValue)
    {
        _adjustingValue = true;
        if (_menuSelection == 2)
        {
            _adjustingTimeField = 0;
            int64_t ms = _clockMs();
            _tempHours = (int)(ms / 3600000LL) % 24;
            _tempMinutes = (int)(ms / 60000LL) % 60;
        }
        return;
    }
    if (_menuSelection == 0 || _menuSelection == 1)
    {
        _adjustingValue = false;
    }
    else if (_menuSelection == 2)
    {
        if (_adjustingTimeField == 0)
        {
            _adjustingTimeField = 1;
        }
        else
        {
            setTime(_tempHours, _tempMinutes);
            _adjustingValue = false;
            _adjustingTimeField = 0;
        }
    }
}
