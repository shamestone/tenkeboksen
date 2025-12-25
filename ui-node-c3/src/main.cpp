#include <Arduino.h>
#include <stdio.h>
#include <lvgl.h>
#include <Bounce2.h>
#include <Preferences.h>
#include <vector>
#include "display.h"
#include "touch.h"
#include "pin_config.h"
#include "ui/images/rakel_start.h"
#include "ui/images/rakel_pakker.h"
#include "ui/images/christian_start.h"
#include "ui/images/christian_pakker.h"
#include "ui/images/opening.h"
#include "ui/images/feil_kode.h"

// ---------- Build-time switches ----------
constexpr bool TEST_MODE = false;              // disable when running code+timer logic
constexpr uint32_t COMBO_TIMEOUT_MS = 30000;   // 30s to enter combo in PACKS

// ---------- Constants ----------
constexpr uint32_t OVERLAY_FLASH_MS   = 120;
constexpr uint32_t START_TO_PACKS_DELAY_MS = 500;
constexpr uint32_t PRE_UNLOCK_MS      = 3000;   // show opening image for 3s before sending UNLOCK
constexpr uint32_t OPENING_MS         = 10000;
constexpr uint32_t FAIL_MS            = 3000;   // show fail image for 3s
constexpr uint16_t BG_ZOOM            = 258;    // 256 = 1.0x, slightly zoom in to hide panel edge ring
constexpr uint16_t BG_ZOOM_FAIL       = 256;
// Haptic visuals (tweak if needed to match pack art)
constexpr int PACK_LEFT_CX  = 60;
constexpr int PACK_RIGHT_CX = 180;
constexpr int PACK_CY       = 160;
constexpr int PACK_R        = 48;
constexpr uint32_t ACK_TIMEOUT_MS     = 500;
constexpr uint32_t PING_INTERVAL_MS   = 300;
constexpr uint32_t PONG_LOSS_MS       = 2000;
constexpr uint32_t TOUCH_RELEASE_ARM_MS = 120;  // require stable release before accepting a tap
constexpr uint32_t TOUCH_MIN_PRESS_MS  = 35;    // ignore very short glitches
constexpr uint32_t TOUCH_MAX_PRESS_MS  = 1200;  // treat longer holds as non-taps
constexpr uint32_t TOUCH_DEBOUNCE_MS   = 250;   // ignore taps too close together

// ---------- Types ----------
enum class Profile { Rakel = 0, Christian = 1 };
enum class UiState { Start, StartDelay, Packs, Opening, Fail };

struct ProfileConfig {
    const lv_img_dsc_t *startImg;
    const lv_img_dsc_t *packsImg;
    const char *name;
    std::vector<char> code;
};

// 10-tap per profile (L=Venstre, R=Høyre)
static const ProfileConfig PROFILE_RAKEL{&rakel_start, &rakel_pakker, "Rakel", {'R', 'L', 'R', 'R', 'L', 'R', 'L', 'L', 'R', 'L'}};
static const ProfileConfig PROFILE_CHRISTIAN{&christian_start, &christian_pakker, "Christian", {'L', 'L', 'R', 'L', 'R', 'R', 'L', 'R', 'R', 'L'}};
static const std::vector<char> SIMPLE_CODE{'L', 'R', 'R', 'L', 'L'}; // fallback/default

// ---------- Globals ----------
static UiState uiState = UiState::Start;
static Profile currentProfile = Profile::Rakel;
static uint32_t stateStartedAt = 0;
static uint32_t startToPacksAt = 0;
static uint32_t overlayLeftHideAt = 0;
static uint32_t overlayRightHideAt = 0;
static uint32_t openingSendAt = 0;
static uint32_t openingUntil = 0;
static bool openingUnlockSent = false;
static uint32_t failUntil = 0;

static bool c6Ready = false;
static uint32_t lastPingMs = 0;
static uint32_t lastPongMs = 0;
static bool awaitingAck = false;
static String awaitingCmd;
static uint32_t ackDeadline = 0;
static int ackRetries = 0;

static std::vector<char> codeProgress;
static uint32_t packsUntil = 0;
static uint8_t lastPacksSeconds = 0;
static uint32_t lastAcceptedTapMs = 0;

static Preferences prefs;
static HardwareSerial c6Serial(1);
static TouchController touch;
static Bounce bootButton;

// LVGL objects
static lv_disp_draw_buf_t drawBuf;
static lv_color_t buf1[SCREEN_WIDTH * 40];
static lv_color_t buf2[SCREEN_WIDTH * 40];
static lv_disp_drv_t dispDrv;
static lv_obj_t *bgImg = nullptr;
static lv_obj_t *timerLabel = nullptr;
static lv_obj_t *overlayLeft = nullptr;
static lv_obj_t *overlayRight = nullptr;
static bool touchEnabled = (TOUCH_SDA >= 0 && TOUCH_SCL >= 0);
static bool touchReady = false;
static uint32_t lastBacklightKick = 0;

// ---------- Helpers ----------
const ProfileConfig &profileCfg(Profile p)
{
    return (p == Profile::Rakel) ? PROFILE_RAKEL : PROFILE_CHRISTIAN;
}

const std::vector<char> &activeCode()
{
    const auto &cfg = profileCfg(currentProfile);
    return cfg.code.empty() ? SIMPLE_CODE : cfg.code;
}

void showTimer(bool show)
{
    if (show) {
        lv_obj_clear_flag(timerLabel, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(timerLabel, LV_OBJ_FLAG_HIDDEN);
    }
}

void setTimerSeconds(uint8_t secs)
{
    char buf[4];
    snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(secs));
    lv_label_set_text(timerLabel, buf);
}

void hideOverlaysIfNeeded()
{
    const uint32_t now = millis();
    if (overlayLeftHideAt && now >= overlayLeftHideAt) {
        lv_obj_add_flag(overlayLeft, LV_OBJ_FLAG_HIDDEN);
        overlayLeftHideAt = 0;
    }
    if (overlayRightHideAt && now >= overlayRightHideAt) {
        lv_obj_add_flag(overlayRight, LV_OBJ_FLAG_HIDDEN);
        overlayRightHideAt = 0;
    }
}

void flashOverlay(bool left)
{
    if (uiState != UiState::Packs) return; // only show haptic flashes on packs screen
    lv_obj_t *overlay = left ? overlayLeft : overlayRight;
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    if (left) {
        overlayLeftHideAt = millis() + OVERLAY_FLASH_MS;
    } else {
        overlayRightHideAt = millis() + OVERLAY_FLASH_MS;
    }
}

void saveProfile(Profile p)
{
    prefs.putUChar("profile", static_cast<uint8_t>(p));
}

void showBackground(const lv_img_dsc_t *img, uint16_t zoom)
{
    lv_img_set_src(bgImg, img);
    lv_img_set_pivot(bgImg, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    lv_img_set_zoom(bgImg, zoom);
    lv_obj_center(bgImg);
}

void goToStart()
{
    uiState = UiState::Start;
    stateStartedAt = millis();
    startToPacksAt = 0;
    codeProgress.clear();
    overlayLeftHideAt = overlayRightHideAt = 0;
    lv_obj_add_flag(overlayLeft, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(overlayRight, LV_OBJ_FLAG_HIDDEN);
    openingSendAt = 0;
    openingUntil = 0;
    openingUnlockSent = false;
    failUntil = 0;
    packsUntil = 0;
    lastPacksSeconds = 0;
    showBackground(profileCfg(currentProfile).startImg, BG_ZOOM);
    showTimer(false);
}

void enterPacks()
{
    uiState = UiState::Packs;
    stateStartedAt = millis();
    codeProgress.clear();
    packsUntil = stateStartedAt + COMBO_TIMEOUT_MS;
    lastPacksSeconds = 0;
    showBackground(profileCfg(currentProfile).packsImg, BG_ZOOM);
    showTimer(true);
    setTimerSeconds(static_cast<uint8_t>(COMBO_TIMEOUT_MS / 1000));
}

void toggleProfile()
{
    currentProfile = (currentProfile == Profile::Rakel) ? Profile::Christian : Profile::Rakel;
    saveProfile(currentProfile);
    goToStart();
}

void enterOpening()
{
    uiState = UiState::Opening;
    const uint32_t now = millis();
    openingSendAt = now + PRE_UNLOCK_MS;
    openingUntil = openingSendAt + OPENING_MS;
    openingUnlockSent = false;
    overlayLeftHideAt = overlayRightHideAt = 0;
    lv_obj_add_flag(overlayLeft, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(overlayRight, LV_OBJ_FLAG_HIDDEN);
    showBackground(&opening, BG_ZOOM);
    showTimer(false); // no visible timer on opening screen
}

void enterFail()
{
    uiState = UiState::Fail;
    failUntil = millis() + FAIL_MS;
    overlayLeftHideAt = overlayRightHideAt = 0;
    lv_obj_add_flag(overlayLeft, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(overlayRight, LV_OBJ_FLAG_HIDDEN);
    showBackground(&feil_kode, BG_ZOOM_FAIL);
    showTimer(false);
}

void sendCommand(const char *cmd, bool expectAck)
{
    c6Serial.print(cmd);
    c6Serial.print('\n');
    if (expectAck) {
        awaitingAck = true;
        awaitingCmd = cmd;
        ackDeadline = millis() + ACK_TIMEOUT_MS;
        ackRetries = 1;
    }
}

void sendUnlock()
{
    sendCommand("UNLOCK", false); // midlertidig uten ACK-venting
}

void handleAckTimeout()
{
    if (!awaitingAck) return;
    const uint32_t now = millis();
    if (now < ackDeadline) return;
    if (ackRetries > 0) {
        // Retry once if no ACK
        ackRetries--;
        ackDeadline = now + ACK_TIMEOUT_MS;
        c6Serial.print(awaitingCmd);
        c6Serial.print('\n');
    } else {
        awaitingAck = false;
    }
}

void processC6Serial()
{
    static String line;
    while (c6Serial.available()) {
        char c = static_cast<char>(c6Serial.read());
        if (c == '\r') continue;
        if (c != '\n') {
            line += c;
            if (line.length() > 64) line.clear();
            continue;
        }

        line.trim();
        line.toUpperCase();
        if (line == "PONG") {
            c6Ready = true;
            lastPongMs = millis();
        } else if (line.startsWith("ACK")) {
            awaitingAck = false;
        }
        line.clear();
    }
}

void managePing()
{
    const uint32_t now = millis();
    if (now - lastPingMs >= PING_INTERVAL_MS) {
        c6Serial.print("PING\n");
        lastPingMs = now;
    }
    if (c6Ready && (now - lastPongMs) > PONG_LOSS_MS) {
        c6Ready = false;
    }
}

void updateOpeningCountdown()
{
    if (uiState != UiState::Opening) return;
    const uint32_t now = millis();
    if (!openingUnlockSent) {
        if (now >= openingSendAt) {
            sendUnlock();
            openingUnlockSent = true;
        } else {
            return;
        }
    }

    if (now >= openingUntil) {
        goToStart();
        return;
    }
}

void updateFailTimer()
{
    if (uiState != UiState::Fail) return;
    if (millis() >= failUntil) {
        goToStart();
    }
}

void updatePacksCountdown()
{
    if (uiState != UiState::Packs) return;
    if (TEST_MODE) return;

    const uint32_t now = millis();
    if (now >= packsUntil) {
        goToStart();
        return;
    }

    const uint32_t remainingMs = packsUntil - now;
    const uint8_t secs = static_cast<uint8_t>((remainingMs + 999) / 1000);
    if (secs != lastPacksSeconds) {
        lastPacksSeconds = secs;
        setTimerSeconds(secs);
    }
}

void handleTap(uint16_t x, uint16_t y)
{
    const bool left = x < (SCREEN_WIDTH / 2);

    if (uiState == UiState::Opening || uiState == UiState::Fail || uiState == UiState::StartDelay) return;

    if (uiState == UiState::Start) {
        uiState = UiState::StartDelay;
        startToPacksAt = millis() + START_TO_PACKS_DELAY_MS;
        return;
    }

    flashOverlay(left);

    if (TEST_MODE) {
        // Testmodus: begge halvdeler trigget UNLOCK for enkel verifisering
        sendUnlock();
        return;
    }

    // Combination mode
    if (millis() >= packsUntil) {
        goToStart();
        return;
    }

    const char tapChar = left ? 'L' : 'R';
    const auto &expected = activeCode();
    codeProgress.push_back(tapChar);

    if (codeProgress.size() > expected.size() || codeProgress.back() != expected[codeProgress.size() - 1]) {
        enterFail();
        return;
    }

    if (codeProgress.size() == expected.size()) {
        enterOpening();
    }
}

// LVGL callbacks
void flushDisplay(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p)
{
    const uint16_t w = static_cast<uint16_t>(area->x2 - area->x1 + 1);
    const uint16_t h = static_cast<uint16_t>(area->y2 - area->y1 + 1);
    display.startWrite();
    display.pushImage(area->x1, area->y1, w, h, reinterpret_cast<const uint16_t *>(color_p));
    display.endWrite();
    lv_disp_flush_ready(disp);
}

void processTouchTaps()
{
    static bool wasPressed = false;
    static uint32_t pressedAt = 0;
    static uint16_t pressedX = 0;
    static uint16_t pressedY = 0;
    static uint32_t releasedAt = 0;

    TouchPoint p;
    const bool pressedNow = (touch.read(p) && p.touched);
    const uint32_t now = millis();

    if (pressedNow) {
        if (!wasPressed) {
            if (releasedAt != 0 && (now - releasedAt) < TOUCH_RELEASE_ARM_MS) {
                return; // ignore glitches shortly after release
            }
            pressedAt = now;
            pressedX = p.x;
            pressedY = p.y;
        }
    } else {
        if (wasPressed) {
            releasedAt = now;
            const uint32_t held = now - pressedAt;
            if (held >= TOUCH_MIN_PRESS_MS && held <= TOUCH_MAX_PRESS_MS &&
                (now - lastAcceptedTapMs) >= TOUCH_DEBOUNCE_MS) {
                lastAcceptedTapMs = now;
                handleTap(pressedX, pressedY);
            }
        }
    }

    wasPressed = pressedNow;
}

void buildUi()
{
    bgImg = lv_img_create(lv_scr_act());
    lv_obj_align(bgImg, LV_ALIGN_CENTER, 0, 0);

    timerLabel = lv_label_create(lv_scr_act());
    lv_obj_set_style_text_color(timerLabel, lv_color_white(), 0);
    lv_obj_set_style_text_font(timerLabel, &lv_font_montserrat_18, 0);
    lv_obj_set_style_bg_color(timerLabel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(timerLabel, LV_OPA_40, 0);
    lv_obj_set_style_pad_all(timerLabel, 8, 0);
    lv_obj_set_style_radius(timerLabel, 10, 0);
    lv_obj_align(timerLabel, LV_ALIGN_CENTER, 0, -60);
    lv_obj_add_flag(timerLabel, LV_OBJ_FLAG_HIDDEN);

    overlayLeft = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(overlayLeft);
    lv_obj_set_style_bg_color(overlayLeft, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(overlayLeft, LV_OPA_20, 0);
    lv_obj_set_style_radius(overlayLeft, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(overlayLeft, PACK_R * 2, PACK_R * 2);
    lv_obj_set_pos(overlayLeft, PACK_LEFT_CX - PACK_R, PACK_CY - PACK_R);
    lv_obj_add_flag(overlayLeft, LV_OBJ_FLAG_HIDDEN);

    overlayRight = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(overlayRight);
    lv_obj_set_style_bg_color(overlayRight, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(overlayRight, LV_OPA_20, 0);
    lv_obj_set_style_radius(overlayRight, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(overlayRight, PACK_R * 2, PACK_R * 2);
    lv_obj_set_pos(overlayRight, PACK_RIGHT_CX - PACK_R, PACK_CY - PACK_R);
    lv_obj_add_flag(overlayRight, LV_OBJ_FLAG_HIDDEN);
}

void setupDisplay()
{
    display.init();
    display.setRotation(0);
    display.setColorDepth(16);
    display.setSwapBytes(true);
    display.setBrightness(255);
    display.fillScreen(0x0000);
}

void setupLvgl()
{
    lv_init();
    lv_disp_draw_buf_init(&drawBuf, buf1, buf2, SCREEN_WIDTH * 40);
    lv_disp_drv_init(&dispDrv);
    dispDrv.hor_res = SCREEN_WIDTH;
    dispDrv.ver_res = SCREEN_HEIGHT;
    dispDrv.flush_cb = flushDisplay;
    dispDrv.draw_buf = &drawBuf;
    lv_disp_drv_register(&dispDrv);
}

void setupBootButton()
{
    bootButton.attach(BOOT_BUTTON_PIN, INPUT_PULLUP);
    bootButton.interval(10);
}

void setupPreferences()
{
    prefs.begin("ui", false);
    const uint8_t stored = prefs.getUChar("profile", static_cast<uint8_t>(currentProfile));
    if (stored <= static_cast<uint8_t>(Profile::Christian)) {
        currentProfile = static_cast<Profile>(stored);
    }
}

void setup()
{
    // Keep backlight on solid (avoid PWM while debugging touch)
    pinMode(DISP_BL, OUTPUT);
    digitalWrite(DISP_BL, HIGH);
    lastBacklightKick = millis();

    Serial.begin(115200);
    c6Serial.begin(115200, SERIAL_8N1, C6_UART_RX_PIN, C6_UART_TX_PIN);

    setupDisplay();
    setupLvgl();
    buildUi();
    if (touchEnabled) {
        touchReady = touch.begin();
    }
    setupBootButton();
    setupPreferences();

    goToStart();
}

void loop()
{
    // Backlight keepalive: battery power-up can sometimes leave BL dark until a button press.
    // Re-assert HIGH periodically (safe while we run fixed full brightness).
    if (millis() - lastBacklightKick >= 500) {
        digitalWrite(DISP_BL, HIGH);
        lastBacklightKick = millis();
    }

    processC6Serial();
    managePing();
    handleAckTimeout();
    hideOverlaysIfNeeded();
    if (uiState == UiState::StartDelay && startToPacksAt && millis() >= startToPacksAt) {
        enterPacks();
    }
    updatePacksCountdown();
    updateOpeningCountdown();
    updateFailTimer();

    bootButton.update();
    if (bootButton.rose()) {
        toggleProfile(); // BOOT toggles Rakel <-> Christian
    }

    if (touchReady) {
        processTouchTaps();
    }
    lv_timer_handler();
    delay(1);
}
