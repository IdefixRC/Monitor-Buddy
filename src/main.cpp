// ============================================================
// Monitor-Buddy — Waveshare ESP32-C6-Touch-LCD-1.47
// by IdefixRC - https://github.com/IdefixRC
// Features: animated faces, clock, date, weather, moon,
//           stock ticker, GitHub stats.  
//           5 different themes available,
//           Enable/Disable pages to customize your Buddy
//           Touch swipe to change pages, tap the stock page
//           to see the next stock,
//           double tap to stop auto scrolling;
//           WifiManager creates a Wi-Fi hotspot with a
//           captive portal so you can set your Wi-Fi up;
//           tilt via QMI8658 IMU animates eyes.
//
// ------------------------------------------------------------
// ACKNOWLEDGEMENTS
// ------------------------------------------------------------
// Monitor Buddy uses ideas and code snippets from a few other creators
// Initial Baseline Idea: schematik.io - Tiny ESP DeskBuddy
// Additional Faces: https://github.com/EDISON-SCIENCE-CORNER/DESKBUDDY-1.0
//
// ------------------------------------------------------------
//  !! BEFORE YOU FLASH — READ THIS !!
// ------------------------------------------------------------
//  This is a PlatformIO project. Open the folder in VS Code with
//  the pioarduino IDE extension. The full step-by-step flashing
//  guide is in README.md, chapter 4. Short version:
//
//  1) Platform, board, partition table (huge_app.csv) and the
//     three libraries (Arduino_GFX, ArduinoJson v7, AyresWiFiManager
//     2.5.0) are all declared in platformio.ini and installed
//     automatically on the first build. Nothing to install by hand.
//     Note: AWM internally uses the older StaticJsonDocument /
//     DynamicJsonDocument names. Under ArduinoJson 7 those still
//     compile but emit *deprecation warnings*. Warnings only —
//     the build succeeds. Do not "fix" them by downgrading to v6,
//     that would break this sketch's JsonDocument usage.
//
//  2) There is no filesystem image to upload. The Wi-Fi setup
//     pages are built into AyresWiFiManager and follow the phone's
//     language (English, Spanish, German). Saved Wi-Fi and
//     brightness live on LittleFS and survive firmware updates.
//
// ------------------------------------------------------------
//  HOW TO CONFIGURE WI-FI
// ------------------------------------------------------------
//  Automatically: if there are no stored credentials, or the
//  stored ones fail to connect, the captive portal opens by
//  itself at boot (FallbackPolicy::ON_FAIL).
//
//  On demand: PRESS AND HOLD ANYWHERE ON THE TOUCH SCREEN for
//  ~2.5 s. Works from any page, at any time.
//
//  Hardware fallback: within 2 s of the screen showing CONNECTING
//  (or WIFI SETUP), press and hold the BOOT button (GPIO9): 2–5 s
//  opens the portal, >= 5 s erases the stored Wi-Fi (only
//  /wifi.json) and reboots. BOOT is not read once the Buddy runs.
//  (Do NOT hold BOOT *through* reset — that enters USB download
//  mode. Power up first, then press.)
//
//  Then: join the Wi-Fi network  "Monitor-Buddy-Setup"
//        password                "buddy1234"
//        browse to               http://192.168.4.1
//        (most phones pop the portal open automatically)
//  Pick your network, enter the password, save. The board stores
//  the credentials in LittleFS (/wifi.json) and reboots.
//
// ------------------------------------------------------------
//  HOW TO USE
// ------------------------------------------------------------
// To customize Monitor-Buddy to you (GitHub user, timezone, stocks (up to
// five, set in the web flasher) + Finnhub API key, weather location,
// theme, which pages to show): copy  config/config.h.example  to  config/config.h  and edit
// the values there. config/config.h is gitignored so your API key
// never lands on GitHub.
//
// Use Monitor-Buddy:
// Setup Wifi on first boot by connecting to the Monitor-Buddy access point (AP)
// Press and hold the touch screen for 3 sec at any time later to redo the Wifi Setup (AP will start and you can configure your Monitor-Buddy
// Swipe left/right to move through the different pages
// Double Tap to disable and enable auto scrolling
// On the Face Page: single press the screen to switch to different faces
// Stock page: tap for the next stock
//
// Enjoy and have fun with Monitor-Buddy
//
// ============================================================

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <math.h>
#include <string.h>

#include <LittleFS.h>
#include <AyresWiFiManager.h>
#include <esp_mac.h>
#include <hal/usb_serial_jtag_ll.h>
#include "settings.h"
#include "nightmode.h"
#include "xmas.h"
#include "protocol.h"
#include "display_fmt.h"
#include "coin.h"

// Set from the release tag by the release workflow (-DFW_VERSION=\"1.2.0\").
#ifndef FW_VERSION
  #define FW_VERSION "dev"
#endif

// USER CONFIGURATION --------> EDIT config/config.h
// Copy config/config.h.example to
// config/config.h and edit it there — that file is gitignored so
// your Finnhub API key never gets committed. If config/config.h is
// absent the build falls back to config/config.h.example, whose empty
// Finnhub key and GitHub user hide the stock and GitHub pages.
#if __has_include("config.h")
  #include "config.h"
#else
  #include "config.h.example"
#endif

// Mounting location (config.h): LEFT or RIGHT. The word is turned into a
// number by token pasting (RIGHT -> MOUNT_ID_RIGHT), so LEFT and RIGHT are
// never defined as macros of their own and can't clash with library names.
// Older config.h copies predate the setting, so default to LEFT.
#ifndef MOUNTING_LOCATION
  #define MOUNTING_LOCATION LEFT
#endif
#define MOUNT_ID_LEFT    1
#define MOUNT_ID_RIGHT   2
#define MOUNT_CAT_(a, b) a##b
#define MOUNT_CAT(a, b)  MOUNT_CAT_(a, b)
#define MOUNT_ID         MOUNT_CAT(MOUNT_ID_, MOUNTING_LOCATION)
#if MOUNT_ID != MOUNT_ID_LEFT && MOUNT_ID != MOUNT_ID_RIGHT
  #error "MOUNTING_LOCATION in config/config.h must be LEFT or RIGHT"
#endif
#define MOUNT_IS_RIGHT   (MOUNT_ID == MOUNT_ID_RIGHT)

// Optional POSIX time zone rule with daylight saving, e.g.
// "CET-1CEST,M3.5.0,M10.5.0/3". Older config.h copies don't have it; empty
// means "build a fixed rule from TZ_OFFSET_HOURS".
#ifndef TZ_RULE
  #define TZ_RULE ""
#endif

// OTHER CONFIGURATION ----> EDIT ONLY IF NECESSARY

// Access-point shown when the portal is open. Both can be set in config.h.
// AP_PASS: 8-26 characters (WPA2 needs at least 8, and the setup screen shows
// up to 26), or "" only if you want an open AP. AP_SSID: 1-26 characters.
#ifndef AP_SSID
  #define AP_SSID   "Monitor-Buddy-Setup"
#endif
#ifndef AP_PASS
  #define AP_PASS   "buddy1234"
#endif
static_assert(sizeof(AP_PASS) == 1 || (sizeof(AP_PASS) >= 9 && sizeof(AP_PASS) <= 27),
              "AP_PASS must be empty or 8-26 characters");
static_assert(sizeof(AP_SSID) >= 2 && sizeof(AP_SSID) <= 27, "AP_SSID must be 1-26 characters");
#define AWM_HOSTNAME "Monitor-Buddy"

// ── Personal-build options (config.h) ───────────────────────
// The defaults for what the web flasher can change on the board.
// CLOCK_12H       true shows 1-12 with AM/PM instead of 00-23.
// NIGHT_MODE      true dims the backlight and gives the face a sleepy look
//                 from NIGHT_START_HOUR until NIGHT_END_HOUR (local time).
//                 A tap brings the normal brightness back for
//                 NIGHT_WAKE_MS. Off until the clock has synced over NTP.
// NIGHT_BRIGHTNESS backlight level at night, 8-255.
#ifndef CLOCK_12H
  #define CLOCK_12H false
#endif
#ifndef NIGHT_MODE
  #define NIGHT_MODE false
#endif
#ifndef NIGHT_START_HOUR
  #define NIGHT_START_HOUR 23
#endif
#ifndef NIGHT_END_HOUR
  #define NIGHT_END_HOUR 7
#endif
#ifndef NIGHT_BRIGHTNESS
  #define NIGHT_BRIGHTNESS 26
#endif
#ifndef NIGHT_WAKE_MS
  #define NIGHT_WAKE_MS 30000UL
#endif
static_assert(NIGHT_START_HOUR >= 0 && NIGHT_START_HOUR <= 23, "NIGHT_START_HOUR must be 0-23");
static_assert(NIGHT_END_HOUR >= 0 && NIGHT_END_HOUR <= 23, "NIGHT_END_HOUR must be 0-23");
static_assert(NIGHT_BRIGHTNESS >= 8 && NIGHT_BRIGHTNESS <= 255, "NIGHT_BRIGHTNESS must be 8-255");
static_assert(NIGHT_START_HOUR != NIGHT_END_HOUR, "NIGHT_START_HOUR and NIGHT_END_HOUR must differ");

// How long the portal stays open with nobody using it, in seconds.
// The timer is reset by any connected AP client and by every HTTP
// request, so it will not close while you are actually using it.
#define PORTAL_TIMEOUT_S 300

// ── AWM GPIO assignment — DO NOT USE THE LIBRARY DEFAULTS ──
// AyresWiFiManager's constructor defaults are ledPin = 2 and
// buttonPin = 0. On this board GPIO2 is LCD_MOSI and GPIO1 is
// LCD_SCK: AWM's begin() calls pinMode(ledPin, OUTPUT) and
// digitalWrite(ledPin, LOW), which would clamp the SPI data line
// and blank the display. The pins below are passed explicitly to
// the constructor to avoid that.
//
// Pins already taken on the ESP32-C6-Touch-LCD-1.47:
//   1, 2, 14, 15, 22, 23  → LCD SPI / DC / CS / RST / backlight
//   18, 19, 20, 21        → touch I2C / RST / INT
//   5, 6                  → QMI8658 IMU interrupts
//   8                     → boot-mode strapping + onboard RGB LED
//   9                     → BOOT button
//   12, 13                → USB-Serial-JTAG
// GPIO3 is free, broken out, and is not a strapping pin, so it is
// used as a harmless "status LED" sink. Nothing is wired to it —
// AWM just toggles it. If you solder an LED to another free pin,
// change AWM_LED_PIN to match.
#define AWM_LED_PIN     3   // dummy/optional status LED — must NOT be an LCD or touch pin
#define AWM_BUTTON_PIN  9   // onboard BOOT button, active LOW

// Wi-Fi retry behaviour once we are running.
// AWM runs the reconnect in the background, so neither value blocks the UI.
#define WIFI_RETRY_INTERVAL_MS  60000UL  // wait after a failed attempt
#define WIFI_RETRY_WINDOW_MS    15000UL  // how long one attempt may take to connect

// Hold the touchscreen this long to open the portal on demand.
#define TOUCH_PORTAL_HOLD_MS     2500UL

// Stock Market Refresh Settings
// !! API QUOTA HEADS-UP !!  Finnhub's free tier allows 60 API calls per minute.
// One call per minute is well within that, so this configuration will not hit
// the rate limit. Fetches only happen while the stock page is actually shown.
#define STOCK_REFRESH_MS  60000UL   // minimum ms between stock API calls (60 s)
// The coin on screen: its price every minute, its hourly chart every 15 minutes.
static constexpr uint32_t COIN_REFRESH_MS       = 60000UL;
static constexpr uint32_t COIN_CHART_REFRESH_MS = 15UL * 60UL * 1000UL;

static constexpr uint8_t BRIGHTNESS_DEFAULT = 180;
static constexpr uint8_t BRIGHTNESS_MINIMUM = 8;
// Save brightness this long after the last step, so a drag writes once.
static constexpr uint32_t BRIGHTNESS_SAVE_DELAY_MS = 2000;

// Fetch timeouts. Fetches run in netTask, so these bound how long one stuck
// fetch can hold up the next, not the UI. Worst case per fetch is about 20 s.
static constexpr uint32_t HTTP_TIMEOUT_MS         = 5000UL;  // response wait
static constexpr int32_t  HTTP_CONNECT_TIMEOUT_MS = 4000;    // TCP connect (lib default 5 s)
static constexpr uint32_t TLS_HANDSHAKE_TIMEOUT_S = 8;       // TLS (lib default 120 s)
static constexpr uint32_t NTP_RETRY_INTERVAL_MS        = 60000UL;
// After a failed fetch, retry after FETCH_RETRY_MIN_MS, doubling each further
// failure up to FETCH_RETRY_MS (GitHub: GITHUB_RETRY_MAX_MS, to stay well under
// its 60 calls/hour unauthenticated limit). A success resets the backoff.
static constexpr uint32_t FETCH_RETRY_MIN_MS           = 10000UL;
static constexpr uint32_t FETCH_RETRY_MS               = 60000UL;
static constexpr uint32_t GITHUB_RETRY_MAX_MS          = 120000UL;
static constexpr uint32_t WEATHER_REFRESH_INTERVAL_MS = 15UL * 60UL * 1000UL;
static constexpr uint32_t GITHUB_REFRESH_INTERVAL_MS  = 30UL * 60UL * 1000UL;

// Background fetch task. With certificate checks off, an HTTPS fetch used
// about 3.3 KB; verifying the server's chain takes it to about 3.8 KB
// (measured: 8.4 KB unused of 12 KB). 12 KB keeps a wide margin.
// If "[net] ... stack free" ever drops below 2048 bytes, raise this.
static constexpr uint32_t    NET_TASK_STACK_BYTES = 12288;
static constexpr UBaseType_t NET_TASK_PRIORITY    = 1;     // same as loop()
static constexpr uint32_t    NET_HEALTH_LOG_MS    = 5UL * 60UL * 1000UL;

// ── Pin definitions ────────────────────────────────────────
#define LCD_BL    23
#define LCD_DC    15
#define LCD_CS    14
#define LCD_SCK    1
#define LCD_MOSI   2
#define LCD_RST   22

#define TOUCH_SDA 18
#define TOUCH_SCL 19
#define TOUCH_RST 20
#define TOUCH_INT 21


struct AccelData {
  float accelX;
  float accelY;
  float accelZ;
  uint32_t timestamp;
};

struct GyroData {
  float gyroX;
  float gyroY;
  float gyroZ;
  uint32_t timestamp;
};

struct calData {
  bool valid;
  float accelBias[3];
  float gyroBias[3];
};

struct TouchPoint {
  uint16_t x;
  uint16_t y;
};

struct touch_data_t {
  uint8_t    count;
  TouchPoint coords[1];  // first active touch point used by this UI
};


// Forward declarations
static uint8_t currentClockHour();

void triggerDoubleTap();

void resetSharedI2CBus();
void bsp_touch_init(TwoWire *wire, uint8_t rstPin, uint8_t intPin, uint8_t rotation, uint16_t dispW, uint16_t dispH);
void bsp_touch_read();
uint16_t clampTouchCoord(int32_t value, uint16_t maxValue);
uint16_t scaleTouchAxis(uint16_t raw, uint16_t rawMin, uint16_t rawMax, uint16_t outMax);
bool bsp_touch_get_coordinates(uint16_t *outX, uint16_t *outY);
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b);
float clampFloat(float v, float lo, float hi);
void lcdRegInit();
uint32_t compileTimeSeconds();
uint8_t compileMonthNumber();
int32_t daysFromCivil(int32_t y, uint8_t mo, uint8_t d);
void civilFromDays(int32_t z, int32_t *year, uint8_t *month, uint8_t *day);
int32_t compileDateDays();
void seedClockFromCompileTime();
void centeredText(const char *text, int y, uint8_t size);
void drawPageDots();
void drawHeader(const char *title);
void switchApp(int8_t delta);
void buildPageList();
void buildStockList();
void buildCoinList();
bool coinConfigured();
bool fetchCoin();
void drawCoin();
bool wifiConfigured();
bool githubConfigured();
bool stockConfigured();
bool ensureWifi();
void syncNTP();
void drawWeatherIcon(int cx, int cy, int code, bool isDay, uint16_t color);
bool fetchWeather();
bool fetchStock();
bool fetchGithub();
void drawFace(float tx, float ty);
void drawDigitSegment(int x, int y, int w, int h, int t, uint8_t seg, uint16_t color);
void drawDigit(int x, int y, uint8_t digit, int w, int h, int t, uint16_t color);
void drawClock();
void drawDatePage();
void drawWeather();
void drawMoonDisc(int cx, int cy, int radius, float phase, uint16_t color);
void drawMoon();
void drawStock();
void drawGithub();
void triggerFaceTap();
void readSensors();
void readTouch();
void updateFaceTimers();
void updateAutoPage();
void calibrateNeutral();
void loadDisplaySettings();
Settings defaultsFromConfig();
void loadSettings();
void serviceProtocol();
void saveDisplaySettings();
void setBrightness(int level);
void flushBrightnessSave(bool now);
void writeBacklight(uint8_t level);
uint8_t backlightTarget();
bool nightDimming();
void nightWake();
void updateNightMode();
void setNightBrightness(uint8_t level);
void flushNightSave(bool now);

// V2 additions
void drawBootMessage(const char *l1, const char *l2, const char *l3);
void drawPortalScreen();
void servicePortal();
void maintainWifi();
void openSetupPortal(const char *reason);

uint32_t lastI2CResetMs = 0;

void resetSharedI2CBus() {
  uint32_t now = millis();
  if (now - lastI2CResetMs < 250) return;
  lastI2CResetMs = now;
  Wire.end();
  delay(5);
  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  Wire.setClock(100000);
}

#define IMU_ADDRESS 0x6B

class QMI8658Mini {
 public:
  int init(calData cal, uint8_t address = IMU_ADDRESS) {
    imuAddress = address;
    calibration = cal;
    if (read8(0x00) != 0x05) return -1;  // WHO_AM_I
    write8(0x60, 0xFF);                  // soft reset
    delay(100);
    write8(0x02, 0x40);                  // CTRL1: auto-increment
    setAccelRange(4);
    setGyroRange(512);
    write8(0x06, 0x03);                  // CTRL5: accel/gyro low-pass defaults
    write8(0x08, 0x03);                  // CTRL7: enable accel + gyro
    delay(100);
    return 0;
  }

  int setAccelRange(int range) {
    uint8_t config = 0x10;
    if (range == 2) { accelScale = 2.0f / 32768.0f; config = 0x00; }
    else if (range == 4) { accelScale = 4.0f / 32768.0f; config = 0x10; }
    else if (range == 8) { accelScale = 8.0f / 32768.0f; config = 0x20; }
    else if (range == 16) { accelScale = 16.0f / 32768.0f; config = 0x30; }
    else return -1;
    write8(0x08, 0x00);
    rmw8(0x03, 0x70, config);            // CTRL2 accel range bits
    write8(0x08, 0x03);
    return 0;
  }

  int setGyroRange(int range) {
    uint8_t config = 0x50;
    if (range == 128 || range == 125) { gyroScale = 128.0f / 32768.0f; config = 0x30; }
    else if (range == 256 || range == 250) { gyroScale = 256.0f / 32768.0f; config = 0x40; }
    else if (range == 512 || range == 500) { gyroScale = 512.0f / 32768.0f; config = 0x50; }
    else if (range == 1024 || range == 1000) { gyroScale = 1024.0f / 32768.0f; config = 0x60; }
    else if (range == 2048 || range == 2000) { gyroScale = 2048.0f / 32768.0f; config = 0x70; }
    else return -1;
    write8(0x08, 0x00);
    rmw8(0x04, 0x70, config);            // CTRL3 gyro range bits
    write8(0x08, 0x03);
    return 0;
  }

  void update() {
    uint8_t status = read8(0x2E);        // STATUS0: accel/gyro ready bits
    if ((status & 0x03) == 0) return;
    uint8_t raw[12] = {0};
    if (!readBytes(0x35, raw, sizeof(raw))) return;

    int16_t ax = (int16_t)((raw[1] << 8) | raw[0]);
    int16_t ay = (int16_t)((raw[3] << 8) | raw[2]);
    int16_t az = (int16_t)((raw[5] << 8) | raw[4]);
    int16_t gx = (int16_t)((raw[7] << 8) | raw[6]);
    int16_t gy = (int16_t)((raw[9] << 8) | raw[8]);
    int16_t gz = (int16_t)((raw[11] << 8) | raw[10]);
    uint32_t now = micros();

    accel.accelX = ax * accelScale - calibration.accelBias[0];
    accel.accelY = ay * accelScale - calibration.accelBias[1];
    accel.accelZ = az * accelScale - calibration.accelBias[2];
    accel.timestamp = now;
    gyro.gyroX = gx * gyroScale - calibration.gyroBias[0];
    gyro.gyroY = gy * gyroScale - calibration.gyroBias[1];
    gyro.gyroZ = gz * gyroScale - calibration.gyroBias[2];
    gyro.timestamp = now;
  }

  void getAccel(AccelData *out) { *out = accel; }
  void getGyro(GyroData *out) { *out = gyro; }

 private:
  uint8_t imuAddress = IMU_ADDRESS;
  float accelScale = 4.0f / 32768.0f;
  float gyroScale = 512.0f / 32768.0f;
  calData calibration = {0};
  AccelData accel = {0};
  GyroData gyro = {0};

  uint8_t read8(uint8_t reg) {
    uint8_t value = 0;
    readBytes(reg, &value, 1);
    return value;
  }

  bool readBytes(uint8_t reg, uint8_t *buffer, uint8_t len) {
    Wire.beginTransmission(imuAddress);
    Wire.write(reg);
    if (Wire.endTransmission(true) != 0) { resetSharedI2CBus(); return false; }
    delayMicroseconds(300);
    if (Wire.requestFrom((uint8_t)imuAddress, len, (uint8_t)true) != len) {
      resetSharedI2CBus();
      return false;
    }
    for (uint8_t i = 0; i < len; i++) buffer[i] = Wire.read();
    return true;
  }

  void write8(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(imuAddress);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
  }

  void rmw8(uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t current = read8(reg);
    write8(reg, (current & ~mask) | (value & mask));
  }
};

// ── AXS5106L inline touch reader ──────────────────────────
// The AXS5106L is the capacitive touch controller on the
// Waveshare ESP32-C6-Touch-LCD-1.47. ESP-IDF components exist,
// but this Arduino starter inlines a small polling reader so it
// does not need the ESP-IDF/LVGL touch stack.
// Protocol: I2C @ 400 kHz, 7-bit device address 0x63.
// Touch packets are read from register 0x01. The packet starts
// with gesture_id, touch_count, then point data. This sketch uses
// the first active point for tap/swipe navigation.

#define AXS5106L_ADDR 0x63
#define AXS5106L_TOUCH_DATA_REG 0x01

static TwoWire *_touchWire = nullptr;
static uint8_t  _touchRst  = 255;
static uint8_t  _touchInt  = 255;
static uint16_t _touchW    = 320;
static uint16_t _touchH    = 172;
static uint8_t  _touchRot  = 0;

void bsp_touch_init(TwoWire *wire, uint8_t rstPin, uint8_t intPin,
                    uint8_t rotation, uint16_t dispW, uint16_t dispH) {
  _touchWire = wire;
  _touchRst  = rstPin;
  _touchInt  = intPin;
  _touchRot  = rotation;
  _touchW    = dispW;
  _touchH    = dispH;

  if (_touchRst != 255) {
    pinMode(_touchRst, OUTPUT);
    digitalWrite(_touchRst, LOW);
    delay(200);
    digitalWrite(_touchRst, HIGH);
    delay(300);
  }
  if (_touchInt != 255) {
    pinMode(_touchInt, INPUT_PULLUP);
  }
}

// bsp_touch_read — no-op for polling mode; INT pin can be
// checked externally if needed.
void bsp_touch_read() {}

uint16_t clampTouchCoord(int32_t value, uint16_t maxValue) {
  if (value < 0) return 0;
  if (value >= maxValue) return maxValue - 1;
  return (uint16_t)value;
}

uint16_t scaleTouchAxis(uint16_t raw, uint16_t rawMin, uint16_t rawMax, uint16_t outMax) {
  if (rawMax <= rawMin || outMax == 0) return 0;
  if (raw <= rawMin) return 0;
  if (raw >= rawMax) return outMax - 1;
  return (uint32_t)(raw - rawMin) * (outMax - 1) / (rawMax - rawMin);
}

// Returns true if at least one touch point is active.
bool bsp_touch_get_coordinates(uint16_t *outX, uint16_t *outY) {
  if (!_touchWire || !outX || !outY) return false;

  // Read the complete AXS5106L frame. Its second byte is a full-byte touch
  // count; reading the complete frame also keeps the controller's read pointer
  // aligned for the next poll.
  _touchWire->beginTransmission(AXS5106L_ADDR);
  _touchWire->write(AXS5106L_TOUCH_DATA_REG);
  if (_touchWire->endTransmission(true) != 0) {
    resetSharedI2CBus();
    return false;
  }
  delayMicroseconds(300);

  uint8_t len = _touchWire->requestFrom((uint8_t)AXS5106L_ADDR, (uint8_t)14, (uint8_t)true);
  if (len < 6) {
    resetSharedI2CBus();
    return false;
  }

  uint8_t buf[14];
  for (uint8_t i = 0; i < len && i < sizeof(buf); i++) buf[i] = _touchWire->read();

  uint8_t nPoints = buf[1];
  if (nPoints == 0 || nPoints > 2) return false;

  // First point begins at byte 2: x_hi/event, x_lo, y_hi/id, y_lo.
  uint16_t rawX = ((uint16_t)(buf[2] & 0x0F) << 8) | buf[3];
  uint16_t rawY = ((uint16_t)(buf[4] & 0x0F) << 8) | buf[5];
  if ((rawX == 0x0FFF && rawY == 0x0FFF) || rawX > 4090 || rawY > 4090) return false;

  // Small edge dead-zone compensation. The controller reports raw axes with a
  // few pixels of slack at the extremes; scaling them to the active screen area
  // makes edge swipes less sticky while preserving the current orientation.
  const uint16_t edge = 3;
  uint16_t mappedX = rawX;
  uint16_t mappedY = rawY;
  switch (_touchRot) {
    case 1:  // landscape, default for this board
      mappedX = scaleTouchAxis(rawY, edge, _touchW > edge ? _touchW - 1 - edge : _touchW - 1, _touchW);
      mappedY = scaleTouchAxis(rawX, edge, _touchH > edge ? _touchH - 1 - edge : _touchH - 1, _touchH);
      break;
    case 2:
      mappedX = _touchW - 1 - scaleTouchAxis(rawX, edge, _touchW > edge ? _touchW - 1 - edge : _touchW - 1, _touchW);
      mappedY = _touchH - 1 - scaleTouchAxis(rawY, edge, _touchH > edge ? _touchH - 1 - edge : _touchH - 1, _touchH);
      break;
    case 3:  // landscape turned 180° (right-side mount): case 1 with both axes flipped
      mappedX = _touchW - 1 - scaleTouchAxis(rawY, edge, _touchW > edge ? _touchW - 1 - edge : _touchW - 1, _touchW);
      mappedY = _touchH - 1 - scaleTouchAxis(rawX, edge, _touchH > edge ? _touchH - 1 - edge : _touchH - 1, _touchH);
      break;
    default:  // 0 — portrait
      mappedX = scaleTouchAxis(rawX, edge, _touchW > edge ? _touchW - 1 - edge : _touchW - 1, _touchW);
      mappedY = scaleTouchAxis(rawY, edge, _touchH > edge ? _touchH - 1 - edge : _touchH - 1, _touchH);
      break;
  }
  *outX = clampTouchCoord(mappedX, _touchW);
  *outY = clampTouchCoord(mappedY, _touchH);
  return true;
}
// ── End AXS5106L driver ────────────────────────────────────

static const int SCREEN_W         = 320;
static const int SCREEN_H         = 172;
static const uint8_t APP_COUNT    = 9;   // total number of pages defined

// Page identifiers, in fixed display order. These index the render switch in
// loop(); which are actually shown is decided by settings.pages.
static constexpr uint8_t PAGE_FACE    = 0;
static constexpr uint8_t PAGE_CLOCK   = 1;
static constexpr uint8_t PAGE_DATE    = 2;
static constexpr uint8_t PAGE_WEATHER = 3;
static constexpr uint8_t PAGE_MOON    = 4;
static constexpr uint8_t PAGE_STOCK   = 5;
static constexpr uint8_t PAGE_GITHUB  = 6;
static constexpr uint8_t PAGE_COIN    = 7;
static constexpr uint8_t PAGE_XMAS    = 8;

// -- Face expressions (ported from DESKBUDDY-1.0, Edison Science Corner) --
// 9 moods, cycled by single-tapping the face page. A fast spin of the board
// still snaps to SURPRISED (see readSensors).
#define MOOD_NORMAL      0
#define MOOD_HAPPY       1
#define MOOD_SURPRISED   2
#define MOOD_SLEEPY      3
#define MOOD_ANGRY       4
#define MOOD_SAD         5
#define MOOD_EXCITED     6
#define MOOD_LOVE        7
#define MOOD_SUSPICIOUS  8
static const uint8_t FACE_MOOD_COUNT = 9;
static const uint32_t PAGE_AUTO_INTERVAL_MS = 8000;
static const uint16_t FG = RGB565_WHITE;
static const uint16_t BG = RGB565_BLACK;
// Landscape, turned 180° for a right-side mount (settings.mount, applied
// in setup()). Drives the display and the touch mapping; tiltSign flips the
// IMU tilt to match.
uint8_t screenRotation = 1;
float   tiltSign       = 1.0f;

// ── Settings ──────────────────────────────────────────────
// Loaded once in setup() from /config.json, with the config.h values as the
// defaults. Only night.brightness changes while running, written from the
// loop by a night swipe, and netTask never reads it. The rest stays as loaded:
// every other save restarts the board, so netTask may read them without a lock.
// settings.brightness is only a copy of brightnessLevel for GET and for the
// file: /display.json is the one truth, so a swipe never creates /config.json
// and the copy in the file is ignored at boot. Refresh it before using it.
static const char *const CONFIG_PATH = "/config.json";
Settings  settings;
AddedKeys settingsAdded;   // keys /config.json lacked; reported by GET
bool settingsStored = false;   // /config.json was readable at boot, or a self-save wrote it; GET "stored"

static_assert(PAGE_FACE == 0 && PAGE_CLOCK == 1 && PAGE_DATE == 2 &&
              PAGE_WEATHER == 3 && PAGE_MOON == 4 && PAGE_STOCK == 5 &&
              PAGE_GITHUB == 6 && PAGE_COIN == 7 && PAGE_XMAS == 8, "settings.pages[] is indexed by PAGE_* ids");
static_assert(SETTINGS_PAGE_COUNT == APP_COUNT,
              "settings.pages[] needs one entry per page");

Arduino_DataBus *bus     = new Arduino_HWSPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI);
Arduino_GFX    *display  = new Arduino_ST7789(bus, LCD_RST, 0, false, 172, 320, 34, 0, 34, 0);
Arduino_Canvas *gfx      = new Arduino_Canvas(SCREEN_W, SCREEN_H, display);

// ── Wi-Fi manager instance ────────────────────────────────
// Explicit pins — see the AWM GPIO note near the top. Never let
// this default-construct, or it will grab GPIO2 (LCD_MOSI).
AyresWiFiManager wifiManager(AWM_LED_PIN, AWM_BUTTON_PIN);

QMI8658Mini imu;
calData calib = {0};
AccelData accel;
GyroData gyro;

bool     imuReady        = false;
bool     touchReady      = false;
bool     autoPageEnabled  = true;
bool     touchWasDown    = false;
bool     ntpSynced       = false;
bool     clockTrusted    = false;   // set by the first NTP sync and never cleared:
                                    // the system clock stays right through the 6 h resyncs
bool     touchPortalArmed = false;  // one-shot latch for touch-and-hold
bool     portalNeedsRelease = false; // ignore the finger that opened the portal
volatile uint8_t currentApp = 0;  // page shown (PAGE_*); also read by netTask
uint8_t  pageOrder[APP_COUNT];  // enabled page IDs, built from settings.pages at boot
uint8_t  pageCount       = 0;   // how many pages are enabled
uint8_t  currentPageIdx  = 0;   // index into pageOrder[] of the current page
uint8_t  faceMood        = 0;
uint16_t touchStartX     = 0;
uint16_t touchStartY     = 0;
uint16_t touchLastX      = 0;
uint16_t touchLastY      = 0;
uint32_t touchStartMs    = 0;
uint8_t  touchMissFrames  = 0;
bool     touchMoved       = false;
bool     touchSwipeDone   = false;  // page swipe fired; ignore this press until release
bool     touchDark        = false;  // this press began on a dimmed screen. Decided once,
                                    // so a window edge can't split a press in two
bool     touchNightStepped = false; // this press changed the night level, so it doesn't wake
uint8_t  tapCount        = 0;
uint32_t lastTapMs        = 0;
uint32_t autoPageBannerUntil = 0;
uint32_t nextBlink       = 1400;
uint32_t blinkUntil      = 0;
uint32_t nextGlance      = 900;
uint32_t nextAutoPage    = PAGE_AUTO_INTERVAL_MS;
uint8_t  brightnessLevel = BRIGHTNESS_DEFAULT;
uint32_t brightnessBannerUntil = 0;
uint8_t  savedBrightness       = BRIGHTNESS_DEFAULT;  // level in /display.json
bool     brightnessSavePending = false;
uint32_t brightnessChangedMs   = 0;
bool     nightActive     = false;   // inside the night window (needs a trusted clock)
bool     nightWoken      = false;   // a tap at night lifts the dimming...
uint32_t nightWokenAt    = 0;       // ...for NIGHT_WAKE_MS from this millis()
uint8_t  backlightOut    = 0;       // level last written to the backlight PWM
bool     nightBanner      = false;  // the brightness banner shows the night level
bool     nightSavePending = false;  // a swiped night level is waiting for flushNightSave()
uint8_t  savedNightBrightness = 0;  // night level in /config.json, or the default if none
bool     configReplaced   = false;  // a SET or DEFAULTS replaced /config.json: `settings`
                                    // no longer matches it, so no self-save before a restart
uint32_t lastSerialMs   = 0;
uint32_t clockStartMillis   = 0;
uint32_t clockStartSeconds  = 0;
int32_t  clockStartDays     = 0;   // days-from-civil at last clock seed (NTP or compile)
uint32_t lastNtpSyncMs      = 0;
uint32_t lastNtpAttemptMs    = 0;
float restAx    = 0.0f;
float restAy    = 0.0f;
float filteredAx = 0.0f;
float filteredAy = 0.0f;
float filteredGz = 0.0f;
float faceGlanceX  = 0.0f;
float faceGlanceY  = 0.0f;
float faceTargetX  = 0.0f;
float faceTargetY  = 0.0f;
float pressPulse   = 0.0f;

// ── Network data ──────────────────────────────────────────
// Fetch results live in netShared, written only after a successful fetch and
// only under netMutex. Once per frame the loop copies netShared into netView,
// and the draw functions read netView only, so a frame never mixes old and new
// values. Plain values only (no String), so a copy never touches the heap.
struct WeatherData { bool valid; int temp, humidity, wind, code; bool isDay; uint32_t updatedAt; };
struct StockData   { bool valid; float price, open, high, low, prevClose; uint32_t updatedAt; };
struct GithubData  { bool valid; int followers, repos;            uint32_t updatedAt; };
#include "github.h"

struct GithubSummary {
  bool valid, error;
  int success, failure, queued, running, pulls;
  int cancelled, timedOut, startupFailure;
  uint8_t failedRepos;        // repositories skipped as unavailable on the last pass
  uint32_t updatedAt;
};
struct CoinData {
  bool     valid, notFound;
  double   price;                 // a float keeps ~7 digits; BTC's cents need more
  float    open, high, low, ref;  // ref: Coinbase 24 h open, Finnhub previous close
  uint8_t  chartCount;            // Coinbase only; 0 = no chart yet
  float    chart[24];             // hourly closes, oldest first
  uint32_t updatedAt, chartAt;
};
// One quote per stock slot (indexed like settings.stocks), so tapping back to
// a stock shows its last value at once.
struct NetData     { WeatherData weather; StockData stocks[SETTINGS_STOCK_MAX]; GithubData github; GithubSummary githubSummary; CoinData coins[SETTINGS_COIN_MAX]; };

NetData           netShared = {};
NetData           netView   = {};
SemaphoreHandle_t netMutex  = nullptr;

// The stock slots that are on, in slot order, built once in setup(): taps,
// fetching, the entry dots and drawing use only these.
uint8_t          stockActive[SETTINGS_STOCK_MAX];
uint8_t          stockActiveCount = 0;
volatile uint8_t stockSub         = 0;   // position in stockActive; read by netTask
uint8_t          stockFetchIdx    = 0;   // the slot fetchStock() asks for (netTask only)
uint8_t          githubSub        = 0;   // 0 profile, 1 Actions, 2 pull requests
uint8_t          githubActionsPage = 0;  // on the Actions screen: 0 pass/fail/queue/run, 1 cancelled/timed out/startup failure

void buildStockList() {
  stockActiveCount = 0;
  for (uint8_t i = 0; i < settings.stockCount && i < SETTINGS_STOCK_MAX; i++)
    if (settings.stocks[i].on) stockActive[stockActiveCount++] = i;
  if (stockSub >= stockActiveCount) stockSub = 0;
}

// The slot of the stock on screen.
static uint8_t shownStock() { return stockActive[stockActiveCount ? stockSub % stockActiveCount : 0]; }

// The coin slots that can be shown: on, and Coinbase or (Finnhub with a key).
uint8_t          coinActive[SETTINGS_COIN_MAX];
uint8_t          coinActiveCount = 0;
volatile uint8_t coinSub         = 0;   // position in coinActive; read by netTask
uint8_t          coinFetchIdx    = 0;   // the slot fetchCoin() asks for (netTask only)

void buildCoinList() {
  coinActiveCount = 0;
  for (uint8_t i = 0; i < settings.coinCount && i < SETTINGS_COIN_MAX; i++) {
    const Coin &c = settings.coins[i];
    if (c.on && (c.source == COIN_COINBASE || settings.stockKey[0] != '\0')) coinActive[coinActiveCount++] = i;
  }
  if (coinSub >= coinActiveCount) coinSub = 0;
}
static uint8_t shownCoin() { return coinActive[coinActiveCount ? coinSub % coinActiveCount : 0]; }
bool coinConfigured() { return coinActiveCount > 0; }

// Store one fetch result for the UI. The lock covers only this copy.
template <typename T>
void publishNetData(T &slot, const T &value) {
  if (!netMutex) return;
  xSemaphoreTake(netMutex, portMAX_DELAY);
  slot = value;
  xSemaphoreGive(netMutex);
}

// Copy the latest fetch results for this frame's drawing.
void snapshotNetData() {
  if (!netMutex) return;
  xSemaphoreTake(netMutex, portMAX_DELAY);
  netView = netShared;
  xSemaphoreGive(netMutex);
}

// Themed colours, assigned once by applyTheme() from settings.theme.
uint16_t COL_TIME, COL_SEC, COL_DATE_WD, COL_DATE_BIG, COL_VALUE, COL_LABEL;
uint16_t COL_TEMP, COL_WICON, COL_WSUB, COL_MOON, COL_MOONLAB;
uint16_t COL_PRICE_UP, COL_PRICE_DOWN, COL_TICKER, COL_GHLOGO, COL_GHNUM;

// ── Helpers ────────────────────────────────────────────────

uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Assign the themed colours from settings.theme. Called once at boot.
// Everything defaults to classic white (FG) so theme 0 reproduces the
// original look exactly; each theme below overrides the roles it colours.
void applyTheme() {
  uint16_t W = FG;
  COL_TIME=COL_SEC=COL_DATE_WD=COL_DATE_BIG=COL_VALUE=COL_LABEL=W;
  COL_TEMP=COL_WICON=COL_WSUB=W;  COL_MOON=W;  COL_MOONLAB=W;
  COL_PRICE_UP=COL_PRICE_DOWN=COL_TICKER=COL_GHLOGO=COL_GHNUM=W;
  switch (settings.theme) {
    case 1: {
      uint16_t CY=rgb(0,200,255), GRAY=rgb(120,130,140);
      COL_SEC=CY; COL_DATE_WD=CY; COL_TEMP=CY; COL_MOONLAB=CY;
      COL_PRICE_UP=COL_PRICE_DOWN=CY; COL_GHNUM=CY;
      COL_LABEL=GRAY; COL_WSUB=GRAY; COL_MOON=rgb(220,220,220);
      break;
    }
    case 2: {
      uint16_t GRAY=rgb(120,130,140);
      COL_SEC=rgb(255,180,40); COL_DATE_WD=rgb(255,180,40);
      COL_TEMP=rgb(255,140,60); COL_WICON=rgb(255,210,90); COL_WSUB=rgb(60,200,200);
      COL_MOON=rgb(255,210,90); COL_MOONLAB=rgb(0,200,255);
      COL_PRICE_UP=rgb(60,220,120); COL_PRICE_DOWN=rgb(255,80,90);
      COL_GHNUM=rgb(60,220,120); COL_LABEL=GRAY;
      break;
    }
    case 3: {
      uint16_t AM=rgb(255,180,40), GO=rgb(255,210,90), CR=rgb(245,225,190);
      COL_TIME=AM; COL_SEC=GO; COL_DATE_WD=AM; COL_DATE_BIG=CR;
      COL_VALUE=rgb(235,215,180); COL_LABEL=rgb(150,120,80);
      COL_TEMP=AM; COL_WICON=GO; COL_WSUB=rgb(180,150,110);
      COL_MOON=GO; COL_MOONLAB=AM;
      COL_PRICE_UP=COL_PRICE_DOWN=AM; COL_TICKER=CR; COL_GHLOGO=CR; COL_GHNUM=AM;
      break;
    }
    case 4: {
      uint16_t CY=rgb(0,200,255), BL=rgb(90,170,255), TE=rgb(60,200,200),
               SL=rgb(150,160,185), LG=rgb(205,220,235);
      COL_TIME=CY; COL_SEC=TE; COL_DATE_WD=BL; COL_DATE_BIG=LG;
      COL_VALUE=LG; COL_LABEL=SL;
      COL_TEMP=CY; COL_WICON=BL; COL_WSUB=TE;
      COL_MOON=rgb(210,225,245); COL_MOONLAB=CY;
      COL_PRICE_UP=COL_PRICE_DOWN=CY; COL_TICKER=LG; COL_GHLOGO=LG; COL_GHNUM=CY;
      break;
    }
    default: break;   // 0 = Classic: everything stays white
  }
}

float clampFloat(float v, float lo, float hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

// True once millis() has reached `deadline`. Comparing the signed difference
// keeps working across the millis() wrap at ~49.7 days of uptime, where a
// plain `now > deadline` stops the blink, glance and auto-advance timers.
static inline bool timeReached(uint32_t now, uint32_t deadline) {
  return (int32_t)(now - deadline) >= 0;
}

// ── LCD init sequence for the AXS15231B panel ─────────────

void lcdRegInit() {
  static const uint8_t ops[] = {
      BEGIN_WRITE,
      WRITE_COMMAND_8, 0x11,
      END_WRITE,
      DELAY, 120,
      BEGIN_WRITE,
      WRITE_C8_D16, 0xDF, 0x98, 0x53,
      WRITE_C8_D8,  0xB2, 0x23,
      WRITE_COMMAND_8, 0xB7,
      WRITE_BYTES, 4, 0x00, 0x47, 0x00, 0x6F,
      WRITE_COMMAND_8, 0xBB,
      WRITE_BYTES, 6, 0x1C, 0x1A, 0x55, 0x73, 0x63, 0xF0,
      WRITE_C8_D16, 0xC0, 0x44, 0xA4,
      WRITE_C8_D8,  0xC1, 0x16,
      WRITE_COMMAND_8, 0xC3,
      WRITE_BYTES, 8, 0x7D, 0x07, 0x14, 0x06, 0xCF, 0x71, 0x72, 0x77,
      WRITE_COMMAND_8, 0xC4,
      WRITE_BYTES, 12, 0x00, 0x00, 0xA0, 0x79, 0x0B, 0x0A, 0x16, 0x79, 0x0B, 0x0A, 0x16, 0x82,
      WRITE_COMMAND_8, 0xC8,
      WRITE_BYTES, 32,
      0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00,
      0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00,
      WRITE_COMMAND_8, 0xD0,
      WRITE_BYTES, 5, 0x04, 0x06, 0x6B, 0x0F, 0x00,
      WRITE_C8_D16, 0xD7, 0x00, 0x30,
      WRITE_C8_D8,  0xE6, 0x14,
      WRITE_C8_D8,  0xDE, 0x01,
      WRITE_COMMAND_8, 0xB7,
      WRITE_BYTES, 5, 0x03, 0x13, 0xEF, 0x35, 0x35,
      WRITE_COMMAND_8, 0xC1,
      WRITE_BYTES, 3, 0x14, 0x15, 0xC0,
      WRITE_C8_D16, 0xC2, 0x06, 0x3A,
      WRITE_C8_D16, 0xC4, 0x72, 0x12,
      WRITE_C8_D8,  0xBE, 0x00,
      WRITE_C8_D8,  0xDE, 0x02,
      WRITE_COMMAND_8, 0xE5,
      WRITE_BYTES, 3, 0x00, 0x02, 0x00,
      WRITE_COMMAND_8, 0xE5,
      WRITE_BYTES, 3, 0x01, 0x02, 0x00,
      WRITE_C8_D8, 0xDE, 0x00,
      WRITE_C8_D8, 0x35, 0x00,
      WRITE_C8_D8, 0x3A, 0x05,
      WRITE_COMMAND_8, 0x2A,
      WRITE_BYTES, 4, 0x00, 0x22, 0x00, 0xCD,
      WRITE_COMMAND_8, 0x2B,
      WRITE_BYTES, 4, 0x00, 0x00, 0x01, 0x3F,
      WRITE_C8_D8, 0xDE, 0x02,
      WRITE_COMMAND_8, 0xE5,
      WRITE_BYTES, 3, 0x00, 0x02, 0x00,
      WRITE_C8_D8, 0xDE, 0x00,
      WRITE_C8_D8, 0x36, 0x00,
      WRITE_COMMAND_8, 0x21,
      END_WRITE,
      DELAY, 10,
      BEGIN_WRITE,
      WRITE_COMMAND_8, 0x29,
      END_WRITE};
  bus->batchOperation(ops, sizeof(ops));
}

// ── Compile-time clock seed ────────────────────────────────

uint32_t compileTimeSeconds() {
  const char *t = __TIME__;
  uint8_t hh = (t[0]-'0')*10 + (t[1]-'0');
  uint8_t mm = (t[3]-'0')*10 + (t[4]-'0');
  uint8_t ss = (t[6]-'0')*10 + (t[7]-'0');
  return (uint32_t)hh*3600UL + (uint32_t)mm*60UL + ss;
}

uint8_t compileMonthNumber() {
  const char *m = __DATE__;
  static const char names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  for (uint8_t i = 0; i < 12; i++)
    if (strncmp(m, names+i*3, 3) == 0) return i+1;
  return 1;
}

int32_t daysFromCivil(int32_t y, uint8_t mo, uint8_t d) {
  y -= mo <= 2;
  const int32_t era = (y >= 0 ? y : y-399)/400;
  const uint32_t yoe = (uint32_t)(y - era*400);
  const uint32_t doy = (153*(mo+(mo>2?-3:9))+2)/5 + d - 1;
  const uint32_t doe = yoe*365 + yoe/4 - yoe/100 + doy;
  return era*146097 + (int32_t)doe - 719468;
}

void civilFromDays(int32_t z, int32_t *year, uint8_t *month, uint8_t *day) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z-146096)/146097;
  const uint32_t doe = (uint32_t)(z - era*146097);
  const uint32_t yoe = (doe - doe/1460 + doe/36524 - doe/146096)/365;
  int32_t y = (int32_t)yoe + era*400;
  const uint32_t doy = doe - (365*yoe + yoe/4 - yoe/100);
  const uint32_t mp  = (5*doy+2)/153;
  const uint32_t d   = doy - (153*mp+2)/5 + 1;
  const uint32_t mo  = mp + (mp < 10 ? 3 : -9);
  y += mo <= 2;
  *year  = y;
  *month = (uint8_t)mo;
  *day   = (uint8_t)d;
}

int32_t compileDateDays() {
  const char *d = __DATE__;
  uint8_t day = (d[4]==' ' ? 0 : d[4]-'0')*10 + (d[5]-'0');
  int32_t y = (int32_t)(d[7]-'0')*1000 + (int32_t)(d[8]-'0')*100 +
              (int32_t)(d[9]-'0')*10   + (d[10]-'0');
  return daysFromCivil(y, compileMonthNumber(), day);
}

// Fallback clock until NTP syncs. __DATE__/__TIME__ are the build machine's
// clock (UTC on the release workflow), converted through the time zone rule.
// Needs TZ set (setup() does that before calling this).
void seedClockFromCompileTime() {
  time_t t = (time_t)compileDateDays() * 86400 + (time_t)compileTimeSeconds();
  struct tm lt;
  localtime_r(&t, &lt);
  clockStartSeconds = (uint32_t)lt.tm_hour * 3600UL + (uint32_t)lt.tm_min * 60UL + lt.tm_sec;
  clockStartDays    = daysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
}

// The local wall-clock time now, for the clock, date and moon pages.
// Once NTP has synced, it reads the system clock, which SNTP keeps right and
// the TZ rule turns into local time, so a daylight-saving change shows the
// moment it happens. Before that, it runs on from the compile-time seed.
// days = days since 1970-01-01 of the local date.
struct LocalNow { uint8_t hour, min, sec, wday, month, mday; int32_t year, days; };

LocalNow localNow() {
  LocalNow n;
  struct tm lt;
  time_t t = time(nullptr);
  if (clockTrusted && localtime_r(&t, &lt) != nullptr && lt.tm_year > 100) {
    n.hour = lt.tm_hour; n.min = lt.tm_min; n.sec = lt.tm_sec;
    n.year = lt.tm_year + 1900; n.month = lt.tm_mon + 1; n.mday = lt.tm_mday;
    n.days = daysFromCivil(n.year, n.month, n.mday);
  } else {
    uint32_t elapsed = (millis() - clockStartMillis) / 1000UL;
    uint32_t total   = clockStartSeconds + elapsed;
    uint32_t sod     = total % 86400UL;
    n.hour = sod / 3600UL; n.min = (sod / 60UL) % 60UL; n.sec = sod % 60UL;
    n.days = clockStartDays + (int32_t)(total / 86400UL);
    civilFromDays(n.days, &n.year, &n.month, &n.mday);
  }
  n.wday = (uint8_t)(((n.days % 7) + 11) % 7);   // 1970-01-01 was a Thursday (4)
  return n;
}

// The date the Christmas page goes by. A test build with -D XMAS_DEMO_DAYS steps
// from 30 Nov to 26 Dec, one day every 10 s, with a trusted clock. Never in a release.
XmasState xmasToday() {
#ifdef XMAS_DEMO_DAYS
  const uint8_t step = (uint8_t)((millis() / 10000UL) % 27);
  return step == 0 ? xmasState(true, 11, 30) : xmasState(true, 12, step);
#else
  const LocalNow n = localNow();
  return xmasState(clockTrusted, n.month, n.mday);
#endif
}

// ── Drawing primitives ────────────────────────────────────

void centeredText(const char *text, int y, uint8_t size) {
  gfx->setTextSize(size);
  gfx->setTextColor(FG);
  int width = (int)strlen(text)*6*size;
  gfx->setCursor((SCREEN_W-width)/2, y);
  gfx->print(text);
}

void centeredTextColor(const char *text, int y, uint8_t size, uint16_t color) {
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  int width = (int)strlen(text)*6*size;
  gfx->setCursor((SCREEN_W-width)/2, y);
  gfx->print(text);
}

void drawPageDots() {
  if (pageCount == 0) return;
  int startX = SCREEN_W/2 - ((pageCount-1)*16)/2;
  for (uint8_t i = 0; i < pageCount; i++) {
    if (i == currentPageIdx)
      gfx->fillCircle(startX+i*16, SCREEN_H-12, 3, FG);
    else
      gfx->drawCircle(startX+i*16, SCREEN_H-12, 2, rgb(90,90,90));
  }
  // Entry dots on the right edge on a page with several entries (spec D9):
  // filled = the stock shown, hollow = the others, like the page dots.
  const uint8_t entries = currentApp == PAGE_STOCK ? stockActiveCount : currentApp == PAGE_COIN ? coinActiveCount :
      currentApp == PAGE_GITHUB && settings.githubToken[0] && settings.githubRepoCount ? 3 : 0;
  const uint8_t shown   = currentApp == PAGE_STOCK ? stockSub : currentApp == PAGE_COIN ? coinSub : githubSub;
  if (entries >= 2) {
    for (uint8_t i = 0; i < entries; i++) {
      const int y = subDotY(i, entries, SCREEN_H);
      if (i == shown % entries) gfx->fillCircle(SCREEN_W - 8, y, 3, FG);
      else                      gfx->drawCircle(SCREEN_W - 8, y, 2, rgb(90, 90, 90));
    }
  }
}

void drawHeader(const char *title) {
  // Page headings and the divider line were removed by request. This now just
  // clears the page; the title argument is kept so callers stay unchanged.
  (void)title;
  gfx->fillScreen(BG);
}

// Simple three-line boot/status card, used while Wi-Fi is being set up.
// Center text, auto-shrinking the font only if needed so it fits the width.
void centeredFit(const char *text, int y, uint8_t maxSize) {
  uint8_t sz = maxSize;
  int len = (int)strlen(text);
  while (sz > 1 && len * 6 * sz > SCREEN_W - 12) sz--;
  centeredText(text, y, sz);
}

void drawBootMessage(const char *l1, const char *l2, const char *l3) {
  gfx->fillScreen(BG);
  if (l1) centeredFit(l1, 36, 4);   // headline, up to size 4
  if (l2) centeredFit(l2, 90, 3);   // up to size 3
  if (l3) centeredFit(l3, 128, 2);  // up to size 2
  gfx->flush();
}

// ── App navigation ────────────────────────────────────────

// The order pages are shown in, separate from their storage index (the coin
// page joins after the stock page in phase 2).
static const uint8_t PAGE_SHOW_ORDER[] = {PAGE_FACE, PAGE_XMAS, PAGE_CLOCK, PAGE_DATE, PAGE_WEATHER,
                                          PAGE_MOON, PAGE_STOCK, PAGE_COIN, PAGE_GITHUB};
static_assert(sizeof(PAGE_SHOW_ORDER) == SETTINGS_PAGE_COUNT, "every page has a place in the order");

// Build the list of enabled pages (in fixed order) from settings.pages.
// Falls back to the Face page if everything is switched off, so the screen is
// never left blank.
void buildPageList() {
  pageCount = 0;
  for (uint8_t n = 0; n < SETTINGS_PAGE_COUNT; n++) {
    const uint8_t i = PAGE_SHOW_ORDER[n];
    if (!settings.pages[i]) continue;
    if (i == PAGE_XMAS && xmasToday().kind == XMAS_HIDDEN) continue;  // 1-25 Dec only
    if (i == PAGE_COIN && !coinConfigured()) continue;      // nothing to show hides the page
    if (i == PAGE_GITHUB && !githubConfigured()) continue;  // "" hides the page
    if (i == PAGE_STOCK && !stockConfigured()) continue;    // no key hides the page
    pageOrder[pageCount++] = i;
  }
  if (pageCount == 0) pageOrder[pageCount++] = PAGE_FACE;  // never leave it empty
  if (currentPageIdx >= pageCount) currentPageIdx = 0;
  currentApp = pageOrder[currentPageIdx];
}

// Move to the next/previous ENABLED page (wraps around the enabled list).
void switchApp(int8_t delta) {
  if (pageCount == 0) return;
  currentPageIdx = (currentPageIdx + pageCount + delta) % pageCount;
  currentApp = pageOrder[currentPageIdx];
  pressPulse = 1.0f;
  nextAutoPage = millis() + PAGE_AUTO_INTERVAL_MS;
}

// Rebuilds the page list and stays on the page shown if it is still listed;
// otherwise the page at the same position (the next one) is shown.
void rebuildPagesKeepingCurrent() {
  const uint8_t shown = currentApp;
  buildPageList();
  for (uint8_t i = 0; i < pageCount; i++)
    if (pageOrder[i] == shown) { currentPageIdx = i; currentApp = shown; return; }
  currentApp = pageOrder[currentPageIdx];
}

#ifdef XMAS_DEMO_DAYS
static const uint32_t XMAS_CHECK_MS = 1000;
#else
static const uint32_t XMAS_CHECK_MS = 60000;
#endif
uint32_t xmasCheckAt = 0;
uint8_t  xmasShownKind = 0xFF;   // XMAS_HIDDEN or XMAS_COUNTDOWN as last used by buildPageList; 0xFF = never

// The Christmas page comes and goes with the date (and the clock becoming trusted).
void updateXmasPage() {
  if (!settings.pages[PAGE_XMAS]) return;
  if (!timeReached(millis(), xmasCheckAt)) return;
  xmasCheckAt = millis() + XMAS_CHECK_MS;
  const bool listed = xmasToday().kind != XMAS_HIDDEN;
  const bool was = xmasShownKind != 0xFF && xmasShownKind != XMAS_HIDDEN;
  if (xmasShownKind == 0xFF || listed != was) {
    xmasShownKind = listed ? XMAS_COUNTDOWN : XMAS_HIDDEN;
    rebuildPagesKeepingCurrent();
  }
}

// ── Wi-Fi ─────────────────────────────────────────────────
// Credentials now come from AyresWiFiManager (LittleFS /wifi.json),
// entered through the captive portal. No compile-time SSID/password.

// True when the device has usable stored credentials.
// AWM's tieneCredenciales() checks that /wifi.json exists AND that a
// non-empty ssid+password were parsed from it at begin().
bool wifiConfigured() { return wifiManager.tieneCredenciales(); }
bool githubConfigured() { return settings.githubUser[0] != '\0'; }
// The Actions summary screen is on show (it takes vertical swipes).
bool githubActionsShown() {
  return currentApp == PAGE_GITHUB && githubSub == 1 && githubConfigured() &&
         settings.githubToken[0] && settings.githubRepoCount;
}
bool stockConfigured() { return settings.stockKey[0] != '\0' && stockActiveCount > 0; }

// Network fetches call this before doing anything. It is a pure status
// check — AWM owns connecting and reconnecting. It refuses while the captive
// portal is up, because the radio is then in AP / AP_STA mode.
// Called from netTask as well as loop(): isPortalActive() only reads a bool,
// and isConnected() reads WiFi.status() (task-safe) and writes AWM's
// `connected` flag, which loop() also writes with the same derived value.
// Benign; goes away with the AWM upgrade.
bool ensureWifi() {
  if (wifiManager.isPortalActive()) return false;
  return wifiManager.isConnected();
}

// Open the portal on demand and log why.
void openSetupPortal(const char *reason) {
  if (wifiManager.isPortalActive()) return;
  Serial.printf("Opening Wi-Fi setup portal (%s)\n", reason);
  wifiManager.openPortal();
  // Cancel any in-flight touch gesture so the portal screen starts clean.
  touchWasDown = false;
  touchMoved   = false;
  touchMissFrames = 0;
  touchPortalArmed = false;
  // The finger that triggered this is still on the glass — make the portal
  // screen wait for a release before it will accept a "hold to close".
  portalNeedsRelease = true;
}

// ── NTP time sync ─────────────────────────────────────────
// The time zone is settings.tzRule, a POSIX rule such as
// "CET-1CEST,M3.5.0,M10.5.0/3", so daylight saving switches by itself.
//
// AyresWiFiManager's own time sync is switched off in setup()
// (setTimeSync(false)), so this is the only code that touches the clock.

void syncNTP() {
  if (ntpSynced) return;
  if (!wifiManager.isConnected()) return;

  // NTP answers later: check every loop, restart the request only every 60 s.
  bool startOrRetry = lastNtpAttemptMs == 0
                   || millis() - lastNtpAttemptMs >= NTP_RETRY_INTERVAL_MS;
  if (startOrRetry) {
    lastNtpAttemptMs = millis();
    // configTzTime() sets TZ to the POSIX rule (daylight saving included).
    // configTime() with an offset would overwrite TZ with a fixed one.
    configTzTime(settings.tzRule, "pool.ntp.org", "time.cloudflare.com");
  }

  // The system clock survives esp_restart() and flashing, so a plausible year
  // proves nothing. Only trust it once SNTP reports a completed sync. The
  // status is read-and-clear: it reports COMPLETED once, which is enough here
  // because we stop asking after that. configTzTime() above starts SNTP over,
  // so the status is pending again after every (re)start.
  struct tm ti;
  memset(&ti, 0, sizeof(ti));
  if (sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED
      || !getLocalTime(&ti, 0) || ti.tm_year <= 100) {
    if (startOrRetry) Serial.println("NTP: pending — using compile-time seed");
    return;
  }

  // Convert to seconds-of-day (0–86399) for the running clock, plus the civil
  // day number so the date page rolls over from the real NTP date rather than
  // the compile date.
  uint32_t sod = (uint32_t)ti.tm_hour * 3600UL
               + (uint32_t)ti.tm_min  * 60UL
               + (uint32_t)ti.tm_sec;
  clockStartMillis  = millis();
  clockStartSeconds = sod;
  clockStartDays    = daysFromCivil(ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday);
  ntpSynced    = true;
  clockTrusted = true;
  xmasCheckAt = millis();   // list the Christmas page as soon as the clock is trusted
  updateXmasPage();
  lastNtpSyncMs = millis();
  Serial.printf("NTP synced: %02d:%02d:%02d (%s / %s)\n",
                ti.tm_hour, ti.tm_min, ti.tm_sec, settings.tzRule, settings.tzName);
}

// ── Weather fetch (Open-Meteo) ────────────────────────────

const char *weatherCodeText(int code) {
  if (code == 0)                             return "CLEAR";
  if (code == 1 || code == 2)               return "PARTLY CLOUDY";
  if (code == 3)                             return "CLOUDY";
  if (code == 45 || code == 48)             return "FOG";
  if ((code>=51&&code<=67)||(code>=80&&code<=82)) return "RAIN";
  if (code >= 71 && code <= 77)             return "SNOW";
  if (code >= 95)                            return "STORM";
  return "WEATHER";
}

void drawWeatherIcon(int cx, int cy, int code, bool isDay, uint16_t color) {
  if (code == 0) {
    gfx->drawCircle(cx, cy, 22, color);
    for (uint8_t i = 0; i < 8; i++) {
      float a = i*0.7854f;
      gfx->drawLine(cx+(int)(cos(a)*30), cy+(int)(sin(a)*30),
                    cx+(int)(cos(a)*40), cy+(int)(sin(a)*40), color);
    }
    if (!isDay) gfx->fillCircle(cx+11, cy-8, 18, BG);
    return;
  }
  gfx->fillCircle(cx-19, cy+5, 19, color);
  gfx->fillCircle(cx+2,  cy-6, 25, color);
  gfx->fillCircle(cx+27, cy+8, 17, color);
  gfx->fillRoundRect(cx-42, cy+8, 87, 25, 12, color);
  if ((code>=51&&code<=67)||(code>=80&&code<=82)) {
    for (int x=-25; x<=25; x+=17) {
      gfx->drawLine(cx+x, cy+45, cx+x-8, cy+62, color);
      gfx->drawLine(cx+x+1, cy+45, cx+x-7, cy+62, color);
    }
  } else if (code>=71 && code<=77) {
    for (int x=-24; x<=24; x+=24) {
      gfx->drawLine(cx+x-6, cy+53, cx+x+6, cy+53, color);
      gfx->drawLine(cx+x, cy+47, cx+x, cy+59, color);
      gfx->drawLine(cx+x-5, cy+48, cx+x+5, cy+58, color);
      gfx->drawLine(cx+x+5, cy+48, cx+x-5, cy+58, color);
    }
  }
}

bool fetchWeather() {
  if (!ensureWifi()) return false;
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();     // verify the server against the Mozilla roots
  client.setHandshakeTimeout(TLS_HANDSHAKE_TIMEOUT_S);
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
  // '+' means a space in a URL query, so encode it (Etc/GMT+8, +48.1).
  String latEnc = settings.lat;
  latEnc.replace("+", "%2B");
  String lonEnc = settings.lon;
  lonEnc.replace("+", "%2B");
  String tzEncoded = String(settings.tzName);
  tzEncoded.replace("/", "%2F");
  tzEncoded.replace("+", "%2B");
  String weatherUrl = String("https://api.open-meteo.com/v1/forecast?")
    + "latitude=" + latEnc + "&longitude=" + lonEnc
    + "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,is_day"
    + "&temperature_unit=" + (settings.tempUnit == TEMP_FAHRENHEIT ? "fahrenheit" : "celsius")
    + "&wind_speed_unit=" + (settings.windUnit == WIND_MPH ? "mph" : "kmh")
    + "&timezone=" + tzEncoded;
  if (!http.begin(client, weatherUrl))
    return false;
  if (http.GET() != HTTP_CODE_OK) { http.end(); return false; }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err) return false;
  WeatherData w;
  w.temp      = (int)round(doc["current"]["temperature_2m"].as<float>());
  w.humidity  = doc["current"]["relative_humidity_2m"].as<int>();
  w.wind      = (int)round(doc["current"]["wind_speed_10m"].as<float>());
  w.code      = doc["current"]["weather_code"].as<int>();
  w.isDay     = doc["current"]["is_day"].as<int>() != 0;
  w.updatedAt = millis();
  w.valid     = true;
  publishNetData(netShared.weather, w);
  return true;
}

// ── Stock fetch (Finnhub JSON) ────────────────────────────────────
// Uses Finnhub's /quote endpoint, which returns a flat JSON object:
//   {"c":327.74,"d":1.15,"dp":0.3521,"h":329.6,"l":322.2204,
//    "o":323.13,"pc":326.59,"t":1784664000}
//   c  = current/last price   o  = open      h = high    l = low
//   d  = abs change           dp = % change  pc = prev close   t = epoch
// NOTE: settings.stockKey holds the Finnhub API token. Never log it.

bool fetchStock() {
  if (!ensureWifi()) return false;
  const uint8_t slot = stockFetchIdx;
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();   // verify the server against the Mozilla roots
  client.setHandshakeTimeout(TLS_HANDSHAKE_TIMEOUT_S);
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
  String url = String("https://finnhub.io/api/v1/quote?symbol=") + settings.stocks[slot].symbol
             + "&token=" + settings.stockKey;
  if (!http.begin(client, url))
    return false;
  if (http.GET() != HTTP_CODE_OK) { http.end(); return false; }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err) return false;

  // "c" is the last price. Finnhub returns c=0 for an unknown symbol or an
  // empty/invalid response, so treat non-positive as a failed fetch.
  if (doc["c"].isNull()) return false;
  float last = doc["c"].as<float>();
  if (last <= 0.0f) return false;

  StockData s;
  s.price     = last;                    // "c" → last price
  s.open      = doc["o"].as<float>();    // "o" → open
  s.high      = doc["h"].as<float>();    // "h" → high
  s.low       = doc["l"].as<float>();    // "l" → low
  s.prevClose = doc["pc"].as<float>();   // "pc" → previous close (0 if missing)
  s.updatedAt = millis();
  s.valid     = true;
  publishNetData(netShared.stocks[slot], s);
  return true;
}

// ── Coin fetch ────────────────────────────────────────────
// Coinbase Exchange (no key): /products/<pair>/stats for the price, and
// /candles?granularity=3600 for the 24 h chart, scanned in place by
// parseCandleCloses (a response is about 21 KB). Finnhub (key) gives the same
// quote shape as a stock, for COINBASE:<pair>, but no chart.

// One HTTPS GET into `body`. False on any failure; *status gets the HTTP code
// (0 if no response), so a 404 can be told apart.
static bool coinbaseGet(const char *url, String &body, int *status) {
  *status = 0;
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();   // verify the server against the Mozilla roots
  client.setHandshakeTimeout(TLS_HANDSHAKE_TIMEOUT_S);
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
  http.setUserAgent("Monitor-Buddy/" FW_VERSION);   // Coinbase rejects requests without one
  if (!http.begin(client, url)) return false;
  *status = http.GET();
  if (*status != HTTP_CODE_OK) { http.end(); return false; }
  body = http.getString();
  http.end();
  return body.length() > 0;
}

// The coin on screen (coinFetchIdx), from its source. Unknown pair -> notFound.
// NOTE: settings.stockKey holds the Finnhub API token. Never log it.
bool fetchCoin() {
  if (!ensureWifi()) return false;
  const uint8_t slot = coinFetchIdx;
  const Coin &c = settings.coins[slot];
  CoinData d = netShared.coins[slot];   // netTask is the only writer
  if (c.source == COIN_FINNHUB) {
    // Same reply as a stock quote; all zeros for a pair Finnhub doesn't know.
    WiFiClientSecure client; client.useBuiltinCACertBundle(); client.setHandshakeTimeout(TLS_HANDSHAKE_TIMEOUT_S);
    HTTPClient http; http.setTimeout(HTTP_TIMEOUT_MS); http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
    String url = String("https://finnhub.io/api/v1/quote?symbol=COINBASE:") + c.pair + "&token=" + settings.stockKey;
    if (!http.begin(client, url)) return false;
    if (http.GET() != HTTP_CODE_OK) { http.end(); return false; }
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, http.getString());
    http.end();
    if (err) return false;
    const double last = doc["c"] | 0.0;
    if (last <= 0.0) { d.notFound = true; publishNetData(netShared.coins[slot], d); return true; }
    d.price = last; d.open = doc["o"] | 0.0f; d.high = doc["h"] | 0.0f; d.low = doc["l"] | 0.0f;
    d.ref = doc["pc"] | 0.0f;
  } else {
    char url[96];
    snprintf(url, sizeof url, "https://api.exchange.coinbase.com/products/%s/stats", c.pair);
    String body; int status = 0;
    if (!coinbaseGet(url, body, &status)) {
      if (status == 404) { d.notFound = true; publishNetData(netShared.coins[slot], d); return true; }
      return false;
    }
    JsonDocument doc;
    if (deserializeJson(doc, body)) return false;
    const double last = strtod(doc["last"] | "0", nullptr);
    if (last <= 0.0) return false;
    d.price = last;
    d.open = d.ref = strtof(doc["open"] | "0", nullptr);
    d.high = strtof(doc["high"] | "0", nullptr);
    d.low  = strtof(doc["low"]  | "0", nullptr);
    // The chart changes hourly; it needs the clock for its time range.
    if (clockTrusted && (d.chartCount == 0 || millis() - d.chartAt >= COIN_CHART_REFRESH_MS)) {
      char from[24], to[24];
      const long long now = (long long)time(nullptr);
      if (formatIsoUtc(now - 24LL * 3600, from, sizeof from) && formatIsoUtc(now, to, sizeof to)) {
        char curl[192];
        snprintf(curl, sizeof curl, "https://api.exchange.coinbase.com/products/%s/candles?granularity=3600&start=%s&end=%s", c.pair, from, to);
        String candles; int cs = 0;
        if (coinbaseGet(curl, candles, &cs)) {
          float pts[24];
          const uint8_t n = parseCandleCloses(candles.c_str(), pts, 24);
          if (n >= 2) { memcpy(d.chart, pts, n * sizeof(float)); d.chartCount = n; d.chartAt = millis(); }
          else Serial.println("[net] coin: candles response not understood");
        }
      }
    }
  }
  d.updatedAt = millis();
  d.valid = true;
  publishNetData(netShared.coins[slot], d);
  return true;
}

// ── GitHub fetch ──────────────────────────────────────────

bool fetchGithub() {
  if (!githubConfigured()) return false;
  if (!ensureWifi()) return false;
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();   // verify the server against the Mozilla roots
  client.setHandshakeTimeout(TLS_HANDSHAKE_TIMEOUT_S);
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
  String url = String("https://api.github.com/users/") + settings.githubUser;
  if (!http.begin(client, url)) return false;
  http.addHeader("User-Agent", "ESP32-C6-Touch-LCD");
  if (http.GET() != HTTP_CODE_OK) { http.end(); return false; }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err) return false;
  GithubData g;
  g.followers = doc["followers"].as<int>();
  g.repos     = doc["public_repos"].as<int>();
  g.updatedAt = millis();
  g.valid     = true;
  publishNetData(netShared.github, g);
  return true;
}

// NetworkClient::readBytes, which ArduinoJson calls, stops at the first read()
// below 0, but NetworkClientSecure::read returns -1 whenever the next TLS record
// has not arrived yet. Bodies longer than one record (an Actions run is ~14 KB)
// then end early as IncompleteInput. Stream::readBytes waits instead.
struct WaitingStream : Stream {
  Stream &in;
  explicit WaitingStream(Stream &s) : in(s) { setTimeout(HTTP_TIMEOUT_MS); }
  int available() override { return in.available(); }
  int read() override { return in.read(); }
  int peek() override { return in.peek(); }
  size_t write(uint8_t) override { return 0; }
};

// One GitHub API count request. The body is parsed as it streams in, through a
// filter that keeps only the count, so a ~14 KB Actions run never sits in RAM
// (this board has no PSRAM). `search` also requires incomplete_results: false.
// Returns the HTTP status (< 0: no response); `count` is the count, or -1
// unless the status is 200 and the body has one.
static int githubCount(const char *url, const char *token, bool search, int &count) {
  count = -1;
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();   // verify the server against the Mozilla roots
  client.setHandshakeTimeout(TLS_HANDSHAKE_TIMEOUT_S);
  HTTPClient http;
  http.useHTTP10(true);   // no chunked framing, so getStream() is the plain body
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
  if (!http.begin(client, url)) return HTTPC_ERROR_CONNECTION_REFUSED;
  http.addHeader("User-Agent", "Monitor-Buddy/" FW_VERSION);
  http.addHeader("Accept", "application/vnd.github+json");
  if (token[0]) http.addHeader("Authorization", String("Bearer ") + token);
  const int status = http.GET();
  if (status == HTTP_CODE_OK) {
    JsonDocument filter, doc;
    filter["total_count"] = true;
    if (search) filter["incomplete_results"] = true;
    WaitingStream body(http.getStream());
    if (!deserializeJson(doc, body, DeserializationOption::Filter(filter)))
      count = githubTotalCount(doc, search);
  }
  http.end();
  return status;
}

// Fetch one count per pass so other background sources can run between requests.
bool fetchGithubSummary() {
  static GithubProgress progress;
  static char since[24];
  if (!clockTrusted) return false;
  // Offline is a wait, not an error: the screen keeps its counts unmarked.
  if (!ensureWifi()) return false;
  // A kept pass (see below) may outlive a settings change that removed repositories.
  if (progress.repo >= settings.githubRepoCount) progress.reset();
  if (progress.repo == 0 && progress.step == 0) {
    if (!formatIsoUtc((long long)time(nullptr) - 24LL * 3600, since, sizeof since)) return false;
  }
  const uint8_t step = progress.step;
  const char *name = settings.githubRepos[progress.repo];
  const char *runStatus = githubRunStatus(step);
  String url;
  if (runStatus) {
    url = String("https://api.github.com/repos/") + name + "/actions/runs?per_page=1&status=" +
          runStatus + "&created=%3E%3D" + since;
  } else {
    url = String("https://api.github.com/search/issues?per_page=1&q=is%3Apr+is%3Aopen+repo%3A") + name;
  }
  int count;
  const int status = githubCount(url.c_str(), settings.githubToken, step == GH_STEP_PULLS, count);
  const GithubResult result = githubClassify(status);
  const bool ok = result == GH_RESULT_OK && count >= 0;
  const bool skip = result == GH_RESULT_REPO_ERROR;
  if (skip) {
    // One repository gone, renamed or out of the token's reach must not
    // blank the screen for the others: skip it and say so on the screen.
    Serial.printf("[net] github summary: %s unavailable (HTTP %d), skipped\n", name, status);
  } else if (!ok) {
    Serial.printf("[net] github summary HTTP %d%s\n", status, result == GH_RESULT_OK ? ", no usable count" : "");
  }
  if (!ok && !skip) {
    GithubSummary current = netShared.githubSummary;
    current.error = true;
    publishNetData(netShared.githubSummary, current);
    // Keep the pass: the retry repeats this step, not the requests that worked.
    return false;
  }
  const bool done = skip ? progress.skipRepo(settings.githubRepoCount)
                         : progress.add(count, settings.githubRepoCount);
  if (done) {
    GithubSummary pending{};
    pending.success = progress.counts.success;
    pending.failure = progress.counts.failure;
    pending.queued = progress.counts.queued;
    pending.running = progress.counts.running;
    pending.cancelled = progress.counts.cancelled;
    pending.timedOut = progress.counts.timedOut;
    pending.startupFailure = progress.counts.startupFailure;
    pending.pulls = progress.counts.pulls;
    pending.failedRepos = progress.failedRepos;
    pending.valid = true;
    pending.updatedAt = millis();
    publishNetData(netShared.githubSummary, pending);
    progress.reset();
  }
  return true;
}

// -- Face rendering (DESKBUDDY-style expressive eyes) -------
// Ported and scaled up from DESKBUDDY-1.0 (Edison Science Corner):
//   https://github.com/EDISON-SCIENCE-CORNER/DESKBUDDY-1.0
// The original targets a 128x64 mono OLED; here everything is scaled
// ~2.5x for this 320x172 colour panel and driven by the same spring
// physics: springy eyes, laggy pupils, blink, saccades and breathing.
// IMU tilt is folded into the gaze so the eyes still follow the board.

// Emotion particle bitmaps (16x16, 1-bit), drawn scaled 2x.
static const unsigned char bmp_heart[] PROGMEM = {
  0x00,0x00,0x0c,0x60,0x1e,0xf0,0x3f,0xf8,0x7f,0xfc,0x7f,0xfc,0x7f,0xfc,0x3f,0xf8,
  0x1f,0xf0,0x0f,0xe0,0x07,0xc0,0x03,0x80,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char bmp_zzz[] PROGMEM = {
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3c,0x00,0x0c,0x00,0x18,0x00,0x30,0x00,0x7e,
  0x00,0x00,0x3c,0x00,0x0c,0x00,0x18,0x00,0x30,0x00,0x7c,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char bmp_anger[] PROGMEM = {
  0x00,0x00,0x11,0x10,0x2a,0x90,0x44,0x40,0x80,0x20,0x80,0x20,0x44,0x40,0x2a,0x90,
  0x11,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };

// GitHub 'mark' logo, 56x56 1-bit (octicons mark-github, rasterised).
static const unsigned char bmp_github[] PROGMEM = {
  0x00,0x00,0x01,0xff,0x80,0x00,0x00,
  0x00,0x00,0x1f,0xff,0xf8,0x00,0x00,
  0x00,0x00,0xff,0xff,0xff,0x00,0x00,
  0x00,0x03,0xff,0xff,0xff,0xc0,0x00,
  0x00,0x07,0xff,0xff,0xff,0xe0,0x00,
  0x00,0x1f,0xff,0xff,0xff,0xf8,0x00,
  0x00,0x3f,0xff,0xff,0xff,0xfc,0x00,
  0x00,0x7f,0xff,0xff,0xff,0xfe,0x00,
  0x00,0xff,0xff,0xff,0xff,0xff,0x00,
  0x01,0xff,0xff,0xff,0xff,0xff,0x80,
  0x03,0xff,0xff,0xff,0xff,0xff,0xc0,
  0x07,0xff,0xff,0xff,0xff,0xff,0xe0,
  0x07,0xf8,0x3f,0xff,0xfc,0x1f,0xe0,
  0x0f,0xf8,0x0f,0xff,0xf8,0x1f,0xf0,
  0x1f,0xf8,0x00,0x00,0x00,0x0f,0xf8,
  0x1f,0xf8,0x00,0x00,0x00,0x0f,0xf8,
  0x3f,0xf8,0x00,0x00,0x00,0x0f,0xfc,
  0x3f,0xf8,0x00,0x00,0x00,0x1f,0xfc,
  0x3f,0xf8,0x00,0x00,0x00,0x1f,0xfc,
  0x7f,0xf8,0x00,0x00,0x00,0x1f,0xfe,
  0x7f,0xf0,0x00,0x00,0x00,0x0f,0xfe,
  0x7f,0xe0,0x00,0x00,0x00,0x07,0xfe,
  0x7f,0xe0,0x00,0x00,0x00,0x07,0xfe,
  0xff,0xe0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xc0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xc0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xc0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xc0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xc0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xc0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xe0,0x00,0x00,0x00,0x03,0xff,
  0xff,0xe0,0x00,0x00,0x00,0x07,0xff,
  0xff,0xe0,0x00,0x00,0x00,0x07,0xff,
  0x7f,0xe0,0x00,0x00,0x00,0x07,0xfe,
  0x7f,0xf0,0x00,0x00,0x00,0x0f,0xfe,
  0x7f,0xf8,0x00,0x00,0x00,0x1f,0xfe,
  0x7f,0xfc,0x00,0x00,0x00,0x1f,0xfe,
  0x3f,0xfe,0x00,0x00,0x00,0x7f,0xfc,
  0x3f,0xff,0x00,0x00,0x00,0xff,0xfc,
  0x3f,0x1f,0xe0,0x00,0x07,0xff,0xfc,
  0x1f,0x0f,0xfc,0x00,0x3f,0xff,0xf8,
  0x1f,0xc7,0xfc,0x00,0x3f,0xff,0xf8,
  0x0f,0xc7,0xfc,0x00,0x1f,0xff,0xf0,
  0x07,0xe3,0xf8,0x00,0x1f,0xff,0xe0,
  0x07,0xf0,0xf0,0x00,0x1f,0xff,0xe0,
  0x03,0xf0,0x00,0x00,0x1f,0xff,0xc0,
  0x01,0xf8,0x00,0x00,0x1f,0xff,0x80,
  0x00,0xfc,0x00,0x00,0x1f,0xff,0x00,
  0x00,0x7f,0xf8,0x00,0x1f,0xfe,0x00,
  0x00,0x3f,0xf8,0x00,0x1f,0xfc,0x00,
  0x00,0x1f,0xf8,0x00,0x1f,0xf8,0x00,
  0x00,0x07,0xf8,0x00,0x1f,0xe0,0x00,
  0x00,0x03,0xf8,0x00,0x1f,0xc0,0x00,
  0x00,0x00,0xf8,0x00,0x1f,0x00,0x00,
  0x00,0x00,0x10,0x00,0x08,0x00,0x00,
  0x00,0x00,0x00,0x00,0x00,0x00,0x00,
};
static const int GH_W = 56, GH_H = 56;


// Eye geometry on the 320x172 canvas (centres, not top-left).
static const float FACE_LEFT_CX  = 105.0f;
static const float FACE_RIGHT_CX = 215.0f;
static const float FACE_EYES_CY  = 80.0f;

// One eye: animated CENTRE (x,y) + size (w,h), plus a pupil that lags behind.
// Each quantity is a critically-ish damped spring toward its target.
struct Eye {
  float x, y, w, h;
  float targetX, targetY, targetW, targetH;
  float pupilX, pupilY, targetPupilX, targetPupilY;
  float velX = 0, velY = 0, velW = 0, velH = 0, pVelX = 0, pVelY = 0;
  float k  = 0.12f;   // eye spring
  float d  = 0.60f;   // eye damping (heavier feel)
  float pk = 0.08f;   // pupil spring (softer/laggier)
  float pd = 0.50f;   // pupil damping
  bool  blinking = false;
  unsigned long lastBlink = 0, nextBlinkTime = 0;

  void init(float _x, float _y, float _w, float _h) {
    x = targetX = _x; y = targetY = _y;
    w = targetW = _w; h = targetH = _h;
    pupilX = targetPupilX = 0; pupilY = targetPupilY = 0;
    nextBlinkTime = millis() + random(1000, 4000);
  }
  void update() {
    velX = (velX + (targetX - x) * k) * d;
    velY = (velY + (targetY - y) * k) * d;
    velW = (velW + (targetW - w) * k) * d;
    velH = (velH + (targetH - h) * k) * d;
    x += velX; y += velY; w += velW; h += velH;
    pVelX = (pVelX + (targetPupilX - pupilX) * pk) * pd;
    pVelY = (pVelY + (targetPupilY - pupilY) * pk) * pd;
    pupilX += pVelX; pupilY += pVelY;
  }
};

Eye leftEye, rightEye;
static unsigned long lastSaccade     = 0;
static unsigned long saccadeInterval = 3000;
static float gazeLX = 0.0f, gazeLY = 0.0f;   // current saccade gaze target
static float breathVal = 0.0f;

// Draw a 1-bit bitmap scaled by an integer factor (nearest neighbour).
void drawBitmapScaled(int x, int y, const uint8_t *bmp, int w, int h, int scale, uint16_t color) {
  int bytesPerRow = (w + 7) / 8;
  for (int row = 0; row < h; row++)
    for (int col = 0; col < w; col++) {
      uint8_t b = pgm_read_byte(bmp + row * bytesPerRow + (col >> 3));
      if (b & (0x80 >> (col & 7)))
        gfx->fillRect(x + col * scale, y + row * scale, scale, scale, color);
    }
}

// Black "eyelid" fills that carve each mood's expression into the sclera.
// Proportional to eye size so they scale with the mood shapes.
void drawEyelidMask(int ix, int iy, int iw, int ih, uint8_t mood, bool isLeft) {
  int slant = (int)(iw * 0.167f);
  int band  = (int)(ih * 0.44f);
  if (mood == MOOD_ANGRY) {                       // angry: lids lowered towards the nose (a frown)
    for (int i = 0; i < band; i++)
      if (isLeft) gfx->drawLine(ix, iy - slant + i, ix + iw, iy + i,         BG);
      else        gfx->drawLine(ix, iy + i,         ix + iw, iy - slant + i, BG);
  } else if (mood == MOOD_SAD) {                  // sad: lids lowered at the outer corners (a droop)
    for (int i = 0; i < band; i++)
      if (isLeft) gfx->drawLine(ix, iy + i,         ix + iw, iy - slant + i, BG);
      else        gfx->drawLine(ix, iy - slant + i, ix + iw, iy + i,         BG);
  } else if (mood == MOOD_SLEEPY) {               // heavy top lids
    gfx->fillRect(ix, iy, iw, ih / 2 + 5, BG);
  } else if (mood == MOOD_SUSPICIOUS) {           // one squint, one wide
    if (isLeft) gfx->fillRect(ix, iy, iw, ih / 2 - 5, BG);
    else        gfx->fillRect(ix, iy + ih - (int)(ih * 0.22f), iw, (int)(ih * 0.22f), BG);
  }
}

// Draw one eye: white sclera, laggy black pupil, glint, then the eyelid mask.
void drawEyeShape(Eye &e, bool isLeft) {
  int iw = (int)e.w, ih = (int)e.h;
  if (iw < 2 || ih < 2) return;
  int ix = (int)(e.x - e.w / 2.0f);
  int iy = (int)(e.y - e.h / 2.0f);

  int r  = (iw < 50) ? 6 : 16;
  // Angry = red eyes (hard-coded face colour, not affected by the theme).
  uint16_t sclera = (faceMood == MOOD_ANGRY) ? rgb(255, 80, 90) : FG;
  gfx->fillRoundRect(ix, iy, iw, ih, r, sclera);

  int cx = ix + iw / 2, cy = iy + ih / 2;
  int pw = (int)(iw / 2.2f), ph = (int)(ih / 2.2f);

  if (faceMood == MOOD_HAPPY) {
    // Bright, cheerful open eyes: normal pupil, twin glints, no eyelid mask.
    // Rosy blush cheeks are added in drawFace().
    int px = cx + (int)e.pupilX - pw / 2;
    int py = cy + (int)e.pupilY - ph / 2;
    if (px < ix) px = ix;
    if (px + pw > ix + iw) px = ix + iw - pw;
    if (py < iy) py = iy;
    if (py + ph > iy + ih) py = iy + ih - ph;
    gfx->fillRoundRect(px, py, pw, ph, r / 2, BG);
    gfx->fillCircle(px + pw - 10, py + 10, 5, FG);   // main glint
    gfx->fillCircle(px + 9, py + ph - 11, 3, FG);    // second glint
    return;
  }

  if (faceMood == MOOD_EXCITED) {
    // Wide, shiny eyes: an oversized pupil, twin gold glints, and a gold sparkle
    // (hard-coded face colour, not affected by the theme).
    uint16_t gold = rgb(255, 210, 60);
    pw = (int)(iw / 1.85f); ph = (int)(ih / 1.85f);
    int px = cx + (int)e.pupilX - pw / 2;
    int py = cy + (int)e.pupilY - ph / 2;
    if (px < ix) px = ix;
    if (px + pw > ix + iw) px = ix + iw - pw;
    if (py < iy) py = iy;
    if (py + ph > iy + ih) py = iy + ih - ph;
    gfx->fillRoundRect(px, py, pw, ph, r / 2, BG);
    gfx->fillCircle(px + pw - 10, py + 10, 5, gold);   // main glint (gold)
    gfx->fillCircle(px + 9, py + ph - 11, 3, gold);    // second glint (gold)
    int sx = isLeft ? (ix - 2) : (ix + iw + 2);      // sparkle on the outer side
    int sy = iy + 2;
    gfx->fillRect(sx - 7, sy - 1, 15, 3, gold);
    gfx->fillRect(sx - 1, sy - 7, 3, 15, gold);
    return;
  }

  if (faceMood == MOOD_LOVE) {
    // Heart-shaped pupil: reuse the 16x16 heart icon, drawn in BG on the sclera,
    // scaled to the pupil size and following the same gaze offset. Eyes stay fully
    // open (no eyelid mask for LOVE), so both hearts are always visible.
    int scale = pw / 6;
    if (scale < 2) scale = 2;
    if (scale > 4) scale = 4;
    int hw = 16 * scale, hh = 16 * scale;
    int hx = cx + (int)e.pupilX - hw / 2;
    int hy = cy + (int)e.pupilY - hh / 2;
    if (hx < ix) hx = ix;
    if (hx + hw > ix + iw) hx = ix + iw - hw;
    if (hy < iy) hy = iy;
    if (hy + hh > iy + ih) hy = iy + ih - hh;
    drawBitmapScaled(hx, hy, bmp_heart, 16, 16, scale, BG);
  } else {
    int px = cx + (int)e.pupilX - pw / 2;
    int py = cy + (int)e.pupilY - ph / 2;
    if (px < ix) px = ix;
    if (px + pw > ix + iw) px = ix + iw - pw;
    if (py < iy) py = iy;
    if (py + ph > iy + ih) py = iy + ih - ph;
    gfx->fillRoundRect(px, py, pw, ph, r / 2, BG);
    if (iw > 30 && ih > 30) gfx->fillCircle(px + pw - 10, py + 10, 5, FG);   // glint
  }

  drawEyelidMask(ix, iy, iw, ih, faceMood, isLeft);
}

// Advance springs, blink, saccades, breathing and the per-mood eye shapes.
// tiltX/tiltY are the IMU-derived tilt (-1..1) so the gaze tracks the board.
void updateFacePhysics(float tiltX, float tiltY) {
  unsigned long now = millis();
  breathVal = sin(now / 800.0f) * 3.5f;

  // Blink (both eyes together, off the left eye's timer).
  if (timeReached(now, leftEye.nextBlinkTime)) {
    leftEye.blinking = rightEye.blinking = true;
    leftEye.lastBlink = now;
    leftEye.nextBlinkTime = now + random(2000, 6000);
  }
  if (leftEye.blinking && now - leftEye.lastBlink > 120)
    leftEye.blinking = rightEye.blinking = false;

  // Saccade: occasionally jump the gaze to a new random direction.
  if (!leftEye.blinking && now - lastSaccade > saccadeInterval) {
    lastSaccade = now;
    saccadeInterval = random(500, 3000);
    int dir = random(0, 10);
    if      (dir < 4)  { gazeLX = 0;   gazeLY = 0;   }   // centre
    else if (dir == 4) { gazeLX = -15; gazeLY = -10; }   // TL
    else if (dir == 5) { gazeLX = 15;  gazeLY = -10; }   // TR
    else if (dir == 6) { gazeLX = -15; gazeLY = 10;  }   // BL
    else if (dir == 7) { gazeLX = 15;  gazeLY = 10;  }   // BR
    else if (dir == 8) { gazeLX = 20;  gazeLY = 0;   }   // R
    else               { gazeLX = -20; gazeLY = 0;   }   // L
  }

  // Gaze target = saccade offset + live IMU tilt, applied every frame.
  float pupX = gazeLX + tiltX * 20.0f;
  float pupY = gazeLY + tiltY * 12.0f;
  leftEye.targetPupilX  = rightEye.targetPupilX = pupX;
  leftEye.targetPupilY  = rightEye.targetPupilY = pupY;
  leftEye.targetX  = FACE_LEFT_CX  + gazeLX * 0.3f + tiltX * 8.0f;
  rightEye.targetX = FACE_RIGHT_CX + gazeLX * 0.3f + tiltX * 8.0f;
  leftEye.targetY  = rightEye.targetY = FACE_EYES_CY + gazeLY * 0.3f + tiltY * 6.0f;

  if (leftEye.blinking) {
    leftEye.targetH = rightEye.targetH = 4;                 // slam shut
  } else {
    switch (faceMood) {
      case MOOD_HAPPY:
        // Big open eyes + blush cheeks (drawn in drawEyeShape / drawFace).
        leftEye.targetW = rightEye.targetW = 92;
        leftEye.targetH = rightEye.targetH = 92;
        leftEye.targetPupilY  -= 6;   // gaze slightly up = cheerful
        rightEye.targetPupilY -= 6;   break;
      case MOOD_LOVE:
        // Wide-open, fully-visible round eyes (heart pupils drawn in drawEyeShape).
        leftEye.targetW = rightEye.targetW = 96;
        leftEye.targetH = rightEye.targetH = 96;  break;
      case MOOD_SURPRISED:
        leftEye.targetW = rightEye.targetW = 75;
        leftEye.targetH = rightEye.targetH = 112;
        leftEye.targetPupilX  += random(-3, 4);             // jitter
        rightEye.targetPupilX += random(-3, 4); break;
      case MOOD_SLEEPY:
        leftEye.targetW = rightEye.targetW = 95;
        leftEye.targetH = rightEye.targetH = 75;  break;
      case MOOD_ANGRY:
        leftEye.targetW = rightEye.targetW = 85;
        leftEye.targetH = rightEye.targetH = 80;  break;
      case MOOD_SAD:
        leftEye.targetW = rightEye.targetW = 85;
        leftEye.targetH = rightEye.targetH = 100; break;
      case MOOD_EXCITED:
        // Tall, wide-open shiny eyes (big pupil + twin glints + sparkle).
        leftEye.targetW = rightEye.targetW = 90;
        leftEye.targetH = rightEye.targetH = 106 + breathVal;
        leftEye.targetPupilY  += random(-2, 3);
        rightEye.targetPupilY += random(-2, 3); break;
      case MOOD_SUSPICIOUS:
        leftEye.targetW  = 90;  leftEye.targetH  = 50;      // squint
        rightEye.targetW = 90;  rightEye.targetH = 105;     // wide
        break;
      case MOOD_NORMAL:
      default:
        leftEye.targetW = rightEye.targetW = 90;
        leftEye.targetH = rightEye.targetH = 90 + breathVal; break;
    }
  }

  leftEye.update();
  rightEye.update();
}

void drawFace(float tx, float ty) {
  gfx->fillScreen(BG);
  updateFacePhysics(tx, ty);

  // Floating emotion particles (scaled 2x from DESKBUDDY's 16x16 icons).
  if (faceMood == MOOD_LOVE) {
    drawBitmapScaled(18,  8, bmp_heart, 16, 16, 2, FG);
    drawBitmapScaled(270, 8, bmp_heart, 16, 16, 2, FG);
  } else if (faceMood == MOOD_SLEEPY) {
    drawBitmapScaled(144, 6, bmp_zzz, 16, 16, 2, FG);   // centred between the eyes
  } else if (faceMood == MOOD_ANGRY) {
    drawBitmapScaled(144, 8, bmp_anger, 16, 16, 2, FG); // centred between the eyes
  }

  drawEyeShape(leftEye, true);
  drawEyeShape(rightEye, false);

  // HAPPY: soft rosy blush cheeks at the lower-outer corners of the eyes.
  if (faceMood == MOOD_HAPPY) {
    uint16_t blush = rgb(255, 120, 150);
    gfx->fillCircle(70,  126, 13, blush);
    gfx->fillCircle(250, 126, 13, blush);
  }

  // Small offline hint on the face page so the user knows setup is available.
  if (!wifiManager.isConnected()) {
    gfx->setTextSize(1);
    gfx->setTextColor(rgb(150,150,150));
    const char *msg = wifiConfigured() ? "WIFI OFFLINE" : "HOLD TO SET UP WIFI";
    int w = (int)strlen(msg)*6;
    gfx->setCursor((SCREEN_W-w)/2, 6);
    gfx->print(msg);
  }
  drawPageDots();
}

// ── 7-segment clock ───────────────────────────────────────

void drawDigitSegment(int x, int y, int w, int h, int t, uint8_t seg, uint16_t color) {
  int half = h/2, r = t/2;
  switch (seg) {
    case 0: gfx->fillRoundRect(x+t, y, w-2*t, t, r, color); break;
    case 1: gfx->fillRoundRect(x+w-t, y+t, t, half-t, r, color); break;
    case 2: gfx->fillRoundRect(x+w-t, y+half, t, half-t, r, color); break;
    case 3: gfx->fillRoundRect(x+t, y+h-t, w-2*t, t, r, color); break;
    case 4: gfx->fillRoundRect(x, y+half, t, half-t, r, color); break;
    case 5: gfx->fillRoundRect(x, y+t, t, half-t, r, color); break;
    case 6: gfx->fillRoundRect(x+t, y+half-t/2, w-2*t, t, r, color); break;
  }
}

void drawDigit(int x, int y, uint8_t digit, int w, int h, int t, uint16_t color) {
  static const uint8_t masks[10] = {
    0b00111111,0b00000110,0b01011011,0b01001111,0b01100110,
    0b01101101,0b01111101,0b00000111,0b01111111,0b01101111};
  for (uint8_t seg = 0; seg < 7; seg++)
    if (masks[digit%10] & (1<<seg)) drawDigitSegment(x, y, w, h, t, seg, color);
}

void drawClock() {
  const LocalNow now = localNow();
  uint8_t hh = now.hour;
  const uint8_t mm = now.min, ss = now.sec;
  const bool h12 = settings.clockFormat == CLOCK_12H_FORMAT;
  const bool pm = hh >= 12;
  if (h12) hh = hour12(hh);
  gfx->fillScreen(BG);
  const int W = 54, H = 100, T = 10, Y = 18;   // bigger 7-seg digits
  // HH:MM shifted left to make room for the seconds after the minutes.
  // 12-hour: no leading zero (" 9:41", not "09:41").
  if (!h12 || hh >= 10) drawDigit(8, Y, hh/10, W, H, T, COL_TIME);
  drawDigit(70,  Y, hh%10, W, H, T, COL_TIME);
  if (h12) {
    // AM/PM above the seconds, top-aligned with the digits.
    gfx->setTextSize(2); gfx->setTextColor(COL_SEC);
    gfx->setCursor(282, Y + 4);
    gfx->print(pm ? "PM" : "AM");
  }
  if ((ss%2)==0) {
    gfx->fillRoundRect(134, Y+28, 11, 11, 5, COL_TIME);
    gfx->fillRoundRect(134, Y+62, 11, 11, 5, COL_TIME);
  }
  drawDigit(154, Y, mm/10, W, H, T, COL_TIME);
  drawDigit(216, Y, mm%10, W, H, T, COL_TIME);
  // Seconds (same size 3) tucked in behind the minutes, bottom-aligned.
  char sbuf[4];
  snprintf(sbuf, sizeof(sbuf), "%02u", (unsigned)ss);
  gfx->setTextSize(3); gfx->setTextColor(COL_SEC);
  gfx->setCursor(278, Y + H - 24);
  gfx->print(sbuf);
  drawPageDots();
}

// ── Date page ─────────────────────────────────────────────

void drawDatePage() {
  static const char *wd[]  = {"SUNDAY","MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY"};
  static const char *mon[] = {"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
  const LocalNow now = localNow();
  int32_t year = now.year; uint8_t month = now.month, day = now.mday;
  uint8_t weekday = now.wday;
  gfx->fillScreen(BG);
  centeredTextColor(wd[weekday], 14, 4, COL_DATE_WD);
  char line[24];
  snprintf(line, sizeof(line), "%s %02u", mon[month-1], day);
  centeredTextColor(line, 62, 6, COL_DATE_BIG);
  snprintf(line, sizeof(line), "%ld", (long)year);
  centeredTextColor(line, 126, 3, COL_VALUE);
  drawPageDots();
}

// ── Christmas countdown page (1-25 Dec, pages.xmas) ───────
static uint16_t rgbHex(uint32_t c) { return rgb((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); }

void drawXmas() {
  gfx->fillScreen(BG);
  const uint32_t ms = millis();
  const uint16_t snow = rgb(150, 150, 165);   // the night dimming is the backlight, so it dims the snow too
  for (uint8_t i = 0; i < XMAS_SNOW_COUNT; i++) {
    int16_t x, y; xmasSnow(i, ms, &x, &y);
    gfx->fillRect(x, y, 2, 2, snow);
  }
  const XmasState st = xmasToday();
  if (st.kind == XMAS_HIDDEN) { drawPageDots(); return; }   // only for a frame before the rebuild
  const XmasIcon &ic = XMAS_ICONS[st.icon];
  const int S = 6, ox = 18, oy = 30 + xmasBob(ic, ms) * S;
  for (uint8_t y = 0; y < XMAS_ICON_SIZE; y++)
    for (uint8_t x = 0; x < XMAS_ICON_SIZE; x++) {
      const int32_t c = xmasPixel(ic, x, y, ms);
      if (c >= 0) gfx->fillRect(ox + x * S, oy + y * S, S, S, rgbHex((uint32_t)c));
    }
  const uint16_t red = rgb(224, 38, 43), green = rgb(47, 191, 85), gold = rgb(255, 210, 63);
  if (st.kind == XMAS_COUNTDOWN) {
    char n[4]; snprintf(n, sizeof(n), "%u", st.daysLeft);
    gfx->setTextSize(8); gfx->setTextColor(red);   gfx->setCursor(132, 18);  gfx->print(n);
    gfx->setTextSize(3); gfx->setTextColor(FG);    gfx->setCursor(132, 86);  gfx->print("DAYS TILL");
                         gfx->setTextColor(green); gfx->setCursor(132, 114); gfx->print("CHRISTMAS");
  } else if (st.kind == XMAS_EVE) {
    gfx->setTextSize(3); gfx->setTextColor(red);   gfx->setCursor(132, 44);  gfx->print("CHRISTMAS");
    gfx->setTextSize(6); gfx->setTextColor(green); gfx->setCursor(132, 78);  gfx->print("EVE");
  } else {
    gfx->setTextSize(5); gfx->setTextColor(gold);  gfx->setCursor(132, 40);  gfx->print("MERRY");
    gfx->setTextSize(3); gfx->setTextColor(green); gfx->setCursor(132, 92);  gfx->print("CHRISTMAS");
  }
  drawPageDots();
}

// ── Shared "network page needs Wi-Fi" panel ───────────────
// Replaces the old "NO WIFI CONFIG / EDIT CONFIG" message, which told
// the user to edit a #define that no longer exists.
bool drawWifiGate() {
  if (wifiManager.isPortalActive()) {
    centeredText("SETUP MODE", 40, 4);
    centeredText("JOIN WIFI", 92, 2);
    centeredText(AP_SSID, 118, 2);
    drawPageDots();
    return true;
  }
  if (!wifiConfigured()) {
    centeredText("WIFI SETUP", 40, 4);
    centeredText("HOLD SCREEN 3s", 92, 2);
    centeredText("TO CONFIGURE", 118, 2);
    drawPageDots();
    return true;
  }
  if (!wifiManager.isConnected()) {
    centeredText("CONNECTING", 40, 4);
    centeredText("HOLD SCREEN 3s", 92, 2);
    centeredText("FOR WIFI SETUP", 118, 2);
    drawPageDots();
    return true;
  }
  return false;
}

// ── Weather page ──────────────────────────────────────────

void drawWeather() {
  gfx->fillScreen(BG);
  if (drawWifiGate()) return;
  const WeatherData &w = netView.weather;
  if (!w.valid) { centeredText("UPDATING", 74, 3); drawPageDots(); return; }
  drawWeatherIcon(250, 66, w.code, w.isDay, COL_WICON);
  gfx->setTextSize(8); gfx->setTextColor(COL_TEMP);
  gfx->setCursor(14, 34); gfx->print(w.temp);
  gfx->setTextSize(3); gfx->print(settings.tempUnit == TEMP_FAHRENHEIT ? "F" : "C");
  gfx->setTextSize(2); gfx->setTextColor(COL_WSUB);
  gfx->setCursor(14, 116); gfx->print(weatherCodeText(w.code));
  gfx->setTextColor(COL_LABEL);
  gfx->setCursor(14,  140); gfx->print("H "); gfx->print(w.humidity); gfx->print("%");
  // Wind, right-aligned: same 14 px gap from the right edge as humidity has from the left.
  { String wu = settings.windUnit == WIND_MPH ? "MPH" : "KMH";
    String windStr = String("W ") + w.wind + wu;
    int windW = (int)windStr.length() * 12;          // size-2 chars are 12 px wide
    gfx->setCursor(SCREEN_W - 14 - windW, 140);
    gfx->print(windStr); }
  drawPageDots();
}

// ── Moon phase page ───────────────────────────────────────

const char *moonPhaseLabel(float phase) {
  if (phase<0.03f||phase>0.97f) return "NEW MOON";
  if (phase<0.22f)              return "WAXING CRESCENT";
  if (phase<0.28f)              return "FIRST QUARTER";
  if (phase<0.47f)              return "WAXING GIBBOUS";
  if (phase<0.53f)              return "FULL MOON";
  if (phase<0.72f)              return "WANING GIBBOUS";
  if (phase<0.78f)              return "LAST QUARTER";
  return "WANING CRESCENT";
}

void drawMoonDisc(int cx, int cy, int radius, float phase, uint16_t color) {
  phase = phase - floor(phase);
  gfx->drawCircle(cx, cy, radius+3, rgb(72,72,72));
  gfx->fillCircle(cx, cy, radius, color);
  if (phase<0.03f||phase>0.97f) {
    gfx->fillCircle(cx, cy, radius-2, BG);
    gfx->drawCircle(cx, cy, radius, color);
    return;
  }
  if (phase>0.47f && phase<0.53f) return;
  int shadowX = (phase < 0.5f)
    ? cx - (int)(4.0f*radius*phase)
    : cx + (int)(2.0f*radius - 4.0f*radius*(phase-0.5f));
  gfx->fillCircle(shadowX, cy, radius, BG);
  gfx->drawCircle(cx, cy, radius, color);
}

void drawMoon() {
  const float syn = 29.53058867f;
  const LocalNow now = localNow();
  // Days since 1970 UTC; 10962.7597 is the 2000-01-06 18:14 UTC new moon on
  // that scale. Before NTP, the local seed is the best there is (hours off).
  double days = clockTrusted
      ? (double)time(nullptr) / 86400.0
      : (double)now.days + ((double)now.hour * 3600.0 + now.min * 60.0 + now.sec) / 86400.0;
  float age  = (float)fmod(days - 10962.7597, (double)syn);
  if (age < 0.0f) age += syn;
  float phase       = age/syn;
  int   illumination = (int)round((1.0f-cos(phase*6.2831853f))*50.0f);
  gfx->fillScreen(BG);
  drawMoonDisc(240, 74, 58, phase, COL_MOON);
  gfx->setTextSize(2); gfx->setTextColor(COL_MOONLAB);
  gfx->setCursor(10, 24);  gfx->print(moonPhaseLabel(phase));
  gfx->setTextColor(COL_VALUE);
  gfx->setCursor(10, 92);  gfx->print("AGE "); gfx->print(age, 1); gfx->print(" DAYS");
  gfx->setCursor(10, 120); gfx->print("LIGHT "); gfx->print(illumination); gfx->print("%");
  drawPageDots();
}

// ── Stock page ────────────────────────────────────────────

void drawStock() {
  gfx->fillScreen(BG);
  if (drawWifiGate()) return;
  const uint8_t slot = shownStock();
  const StockData &s = netView.stocks[slot];
  const char *symbol = settings.stocks[slot].symbol;
  if (!s.valid) { centeredText("UPDATING", 74, 3); drawPageDots(); return; }
  char pbuf[16];
  snprintf(pbuf, sizeof(pbuf), "$%.2f", s.price);
  // Up/down is measured against yesterday's close, like any quote screen;
  // the open is only a stand-in if Finnhub left "pc" out.
  const float ref = s.prevClose > 0.0f ? s.prevClose : s.open;
  const bool  up  = s.price >= ref;
  uint16_t priceCol = up ? COL_PRICE_UP : COL_PRICE_DOWN;
  centeredTextColor(pbuf, 26, 6, priceCol);      // big price (up=green/down=red in semantic)
  // Ticker symbol on the left. Size 4 (twice the Open/High/Low text) for
  // symbols up to 5 characters; 6+ characters shrink so the text still fits
  // the left column, which must end before the O/H/L block at x=150.
  int tlen  = (int)strlen(symbol);
  int tsize = 4;
  while (tsize > 1 && tlen * 6 * tsize > 132) tsize--;   // ~132 px available
  gfx->setTextSize(tsize); gfx->setTextColor(COL_TICKER);
  gfx->setCursor(14, (ref > 0.0f ? 112 : 124) - 4 * tsize);  // centred, with or without the % line
  gfx->print(symbol);
  // Day change in percent under the ticker, e.g. "+0.35%".
  if (ref > 0.0f) {
    char cbuf[12];
    snprintf(cbuf, sizeof(cbuf), "%+.2f%%", (s.price - ref) / ref * 100.0f);
    gfx->setTextSize(2); gfx->setTextColor(priceCol);
    gfx->setCursor(14, 132);
    gfx->print(cbuf);
  }
  // Open / High / Low on the right side.
  gfx->setTextSize(2); gfx->setTextColor(COL_VALUE);
  gfx->setCursor(150, 92);  gfx->print("OPEN  "); gfx->print(s.open, 2);
  gfx->setCursor(150, 116); gfx->print("HIGH  "); gfx->print(s.high, 2);
  gfx->setCursor(150, 140); gfx->print("LOW   "); gfx->print(s.low, 2);
  drawPageDots();
}

// ── GitHub page ───────────────────────────────────────────

// 5x7 glyphs the display font lacks, drawn at the font's scale (bit 4 = left).
static const uint8_t GLYPH_EURO[7]  = {0x07, 0x08, 0x1E, 0x08, 0x1E, 0x08, 0x07};
static const uint8_t GLYPH_POUND[7] = {0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x1F};
static void drawGlyph5x7(const uint8_t *rows, int x, int y, uint8_t size, uint16_t color) {
  for (uint8_t r = 0; r < 7; r++)
    for (uint8_t c = 0; c < 5; c++)
      if (rows[r] & (0x10 >> c)) gfx->fillRect(x + c * size, y + r * size, size, size, color);
}
// The currency before a price: "$", a drawn £ or €, or "SGD ". Returns its width.
static int drawCurrencyMark(CurrencyMark m, const char *code, int x, int y, uint8_t size, uint16_t color) {
  if (m == CUR_EURO)  { drawGlyph5x7(GLYPH_EURO, x, y, size, color);  return 6 * size; }
  if (m == CUR_POUND) { drawGlyph5x7(GLYPH_POUND, x, y, size, color); return 6 * size; }
  gfx->setTextSize(size); gfx->setTextColor(color); gfx->setCursor(x, y);
  if (m == CUR_DOLLAR) { gfx->print('$'); return 6 * size; }
  gfx->print(code); gfx->print(' ');
  return (int)(strlen(code) + 1) * 6 * size;
}

// 24 h line of hourly closes plus the live price, scaled into the box, with a
// dim line at the reference (24 h open) when it falls inside the range.
static void drawCoinChart(const CoinData &d, bool haveRef, uint16_t col, int sx, int sy, int sw, int sh) {
  if (d.chartCount < 2) {
    gfx->setTextSize(1); gfx->setTextColor(COL_LABEL);
    gfx->setCursor(sx + 30, sy + sh / 2 - 4);
    gfx->print("CHART LOADING");
    return;
  }
  float pts[25];
  uint8_t n = d.chartCount > 24 ? 24 : d.chartCount;
  memcpy(pts, d.chart, n * sizeof(float));
  pts[n++] = (float)d.price;                  // end the line at the live price
  float lo = pts[0], hi = pts[0];
  for (uint8_t i = 1; i < n; i++) { lo = fminf(lo, pts[i]); hi = fmaxf(hi, pts[i]); }
  // Flat market: keep it on screen, padded in proportion to the price.
  if (hi - lo <= hi * 1e-6f) { const float pad = hi * 5e-4f + 1e-9f; hi += pad; lo -= pad; }
  if (haveRef && d.ref >= lo && d.ref <= hi) {
    const int ry = sy + sh - 1 - (int)lroundf((d.ref - lo) / (hi - lo) * (sh - 1));
    for (int x = sx; x < sx + sw; x += 4) gfx->drawPixel(x, ry, rgb(80, 80, 80));
  }
  int px = 0, py = 0;
  for (uint8_t i = 0; i < n; i++) {
    const int x = sx + (int)lroundf((float)i * (sw - 1) / (n - 1));
    const int y = sy + sh - 1 - (int)lroundf((pts[i] - lo) / (hi - lo) * (sh - 1));
    if (i > 0) {
      gfx->drawLine(px, py, x, y, col);
      gfx->drawLine(px, py + 1, x, y + 1, col);   // 2 px thick
    }
    px = x; py = y;
  }
  gfx->fillCircle(px, py, 3, col);                // the live price
}

void drawCoin() {
  gfx->fillScreen(BG);
  if (drawWifiGate()) return;
  const uint8_t slot = shownCoin();
  const Coin &c = settings.coins[slot];
  const CoinData &d = netView.coins[slot];
  if (d.notFound) {
    centeredText("NOT FOUND", 56, 3);
    centeredText(c.pair, 100, 2);
    drawPageDots(); return;
  }
  if (!d.valid) { centeredText("UPDATING", 74, 3); drawPageDots(); return; }

  // Finnhub measures against the previous close, falling back to the open.
  const float ref = (c.source == COIN_FINNHUB && d.ref <= 0.0f) ? d.open : d.ref;
  const bool  haveRef = ref > 0.0f;
  const bool  up = !haveRef || d.price >= ref;
  const uint16_t col = up ? COL_PRICE_UP : COL_PRICE_DOWN;

  // Price line: currency mark + number, the largest size that fits [0, 304).
  char num[24]; formatCoinPrice(d.price, num, sizeof num);
  char code[8]; const CurrencyMark m = currencyOf(c.pair, code, sizeof code);
  const int markUnits = (m == CUR_CODE) ? (int)strlen(code) + 1 : 1;
  const int numLen = (int)strlen(num);
  uint8_t psize = 6;
  while (psize > 3 && (markUnits + numLen) * 6 * psize > 304 - 16) psize--;
  const int lineW = (markUnits + numLen) * 6 * psize;
  const int py = 18 + (6 - psize) * 4;
  int x0 = (304 - lineW) / 2; if (x0 < 0) x0 = 0;
  const int mw = drawCurrencyMark(m, code, x0, py, psize, col);
  gfx->setTextSize(psize); gfx->setTextColor(col);
  gfx->setCursor(x0 + mw, py);
  gfx->print(num);

  // Base code: the part of the pair before '-'.
  char base[12];
  { size_t i = 0; while (c.pair[i] && c.pair[i] != '-' && i < sizeof(base) - 1) { base[i] = c.pair[i]; i++; } base[i] = '\0'; }

  char cbuf[12];
  snprintf(cbuf, sizeof(cbuf), "%+.2f%%", haveRef ? (d.price - ref) / ref * 100.0 : 0.0);

  if (c.source == COIN_COINBASE) {
    int bsize = 4;
    while (bsize > 1 && (int)strlen(base) * 6 * bsize > 112) bsize--;   // chart starts at x 132
    gfx->setTextSize(bsize); gfx->setTextColor(COL_TICKER);
    gfx->setCursor(14, 82 + (4 - bsize) * 4);
    gfx->print(base);
    if (haveRef) {
      gfx->setTextSize(2); gfx->setTextColor(col);
      gfx->setCursor(14, 120);
      gfx->print(cbuf);
    }
    if (d.high > 0.0f && d.low > 0.0f) {
      char hi[16], lo[16], line[40];
      formatCoinPrice(d.high, hi, sizeof hi);
      formatCoinPrice(d.low, lo, sizeof lo);
      snprintf(line, sizeof line, "H %s  L %s", hi, lo);
      gfx->setTextSize(1); gfx->setTextColor(COL_LABEL);
      gfx->setCursor(14, 144);
      gfx->print(line);
    }
    const int sx = 132, sy = 82, sw = SCREEN_W - 17 - sx, sh = 58;
    drawCoinChart(d, haveRef, col, sx, sy, sw, sh);
  } else {
    // Finnhub: the stock page's layout. Ref is the previous close, else the open.
    const float fref = ref;
    const uint16_t fcol = col;
    int tsize = 4;
    while (tsize > 1 && (int)strlen(base) * 6 * tsize > 132) tsize--;
    gfx->setTextSize(tsize); gfx->setTextColor(COL_TICKER);
    gfx->setCursor(14, (fref > 0.0f ? 112 : 124) - 4 * tsize);
    gfx->print(base);
    if (fref > 0.0f) {
      snprintf(cbuf, sizeof(cbuf), "%+.2f%%", (d.price - fref) / fref * 100.0);
      gfx->setTextSize(2); gfx->setTextColor(fcol);
      gfx->setCursor(14, 132);
      gfx->print(cbuf);
    }
    char vo[16], vh[16], vl[16];
    formatCoinPrice(d.open, vo, sizeof vo);
    formatCoinPrice(d.high, vh, sizeof vh);
    formatCoinPrice(d.low, vl, sizeof vl);
    size_t mx = strlen(vo); if (strlen(vh) > mx) mx = strlen(vh); if (strlen(vl) > mx) mx = strlen(vl);
    // Labels of 6 chars ("OPEN  ") plus the value must end before x 306.
    const uint8_t vsize = ((6 + (int)mx) * 12 <= 306 - 150) ? 2 : 1;
    gfx->setTextSize(vsize); gfx->setTextColor(COL_VALUE);
    const int ys[3] = {92, 116, 140};
    gfx->setCursor(150, ys[0]); gfx->print("OPEN  "); gfx->print(vo);
    gfx->setCursor(150, ys[1]); gfx->print("HIGH  "); gfx->print(vh);
    gfx->setCursor(150, ys[2]); gfx->print("LOW   "); gfx->print(vl);
  }
  drawPageDots();
}

void drawGithub() {
  gfx->fillScreen(BG);
  if (!githubConfigured()) {
    centeredText("NO GITHUB USER", 60, 3);
    centeredText("SET GITHUB USER", 100, 2);
    drawPageDots(); return;
  }
  if (drawWifiGate()) return;
  if (githubSub && settings.githubToken[0] && settings.githubRepoCount) {
    const GithubSummary &s = netView.githubSummary;
    if (!s.valid) {
      centeredText(s.error ? "GITHUB ERROR" : "UPDATING", 64, 3);
      if (s.error) centeredText("CHECK TOKEN / REPOS", 110, 2);
      drawPageDots(); return;
    }
    if (s.failedRepos >= settings.githubRepoCount) {
      // Every repository was skipped: zeros would look like a quiet day.
      centeredText("REPOS UNAVAILABLE", 64, 2);
      centeredText("CHECK NAMES / TOKEN", 100, 2);
      drawPageDots(); return;
    }
    const int scale = 2;
    drawBitmapScaled(14, (SCREEN_H - GH_H * scale) / 2, bmp_github, GH_W, GH_H, scale, COL_GHLOGO);
    char count[16];
    if (githubSub == 1) {
      // Two Actions screens: swipe down for the runs that ended without a
      // pass or fail, up to come back (handleTouch).
      const bool more = githubActionsPage == 1;
      gfx->setTextColor(COL_LABEL); gfx->setTextSize(1);
      gfx->setCursor(150, 14); gfx->print(more ? "ACTIONS - LAST 24H 2/2" : "ACTIONS - LAST 24H 1/2");
      const int values[] = {s.success, s.failure, s.queued, s.running};
      const char *labels[] = {"PASS", "FAIL", "QUEUE", "RUN"};
      const uint16_t colors[] = {COL_PRICE_UP, COL_PRICE_DOWN, COL_GHNUM, COL_VALUE};
      const int moreValues[] = {s.cancelled, s.timedOut, s.startupFailure};
      const char *moreLabels[] = {"CANCELLED", "TIMED OUT", "START FAIL"};
      const uint16_t moreColors[] = {COL_VALUE, COL_PRICE_DOWN, COL_PRICE_DOWN};
      const int n = more ? 3 : 4;
      for (int i = 0; i < n; i++) {
        const int x = i % 2 == 0 ? 150 : 230;
        const int y = i < 2 ? 35 : 94;
        formatCount(more ? moreValues[i] : values[i], count, sizeof(count));
        const size_t len = strlen(count);
        gfx->setTextColor(more ? moreColors[i] : colors[i]); gfx->setTextSize(len <= 3 ? 4 : len <= 4 ? 3 : 2);
        gfx->setCursor(x, y); gfx->print(count);
        gfx->setTextColor(COL_LABEL); gfx->setTextSize(1);
        gfx->setCursor(x, y + 34); gfx->print(more ? moreLabels[i] : labels[i]);
      }
    } else {
      formatCount(s.pulls, count, sizeof(count));
      gfx->setTextColor(COL_GHNUM); gfx->setTextSize(followerTextSize(count));
      gfx->setCursor(150, 22); gfx->print(count);
      gfx->setTextColor(COL_LABEL); gfx->setTextSize(2);
      gfx->setCursor(150, 78); gfx->print("OPEN");
      gfx->setTextSize(1);
      gfx->setCursor(150, 110); gfx->print("PULL REQUESTS");
    }
    if (s.error) {
      centeredText("UPDATE FAILED", 145, 1);
    } else if (s.failedRepos) {
      char note[32];
      snprintf(note, sizeof note, "%u REPO%s UNAVAILABLE", (unsigned)s.failedRepos, s.failedRepos == 1 ? "" : "S");
      centeredText(note, 145, 1);
    }
    drawPageDots(); return;
  }
  const GithubData &g = netView.github;
  if (!g.valid) { centeredText("UPDATING", 74, 3); drawPageDots(); return; }

  // GitHub logo on the left, filling the vertical space.
  const int scale = 2;                          // 56x56 bitmap -> 112 px on screen
  const int lh = GH_H * scale;
  drawBitmapScaled(14, (SCREEN_H - lh) / 2, bmp_github, GH_W, GH_H, scale, COL_GHLOGO);

  // Stats on the right: followers large, repos smaller beneath.
  const int rx = 150;
  char fbuf[16], rbuf[16];
  formatCount(g.followers, fbuf, sizeof(fbuf));
  formatCount(g.repos, rbuf, sizeof(rbuf));
  gfx->setTextColor(COL_GHNUM);
  gfx->setTextSize(followerTextSize(fbuf));      // 5 digits at size 6 would run off the screen
  gfx->setCursor(rx, 22);  gfx->print(fbuf);
  gfx->setTextColor(COL_LABEL);
  gfx->setTextSize(2);
  gfx->setCursor(rx, 78);  gfx->print("FOLLOWERS");
  gfx->setTextColor(COL_VALUE);
  gfx->setTextSize(3);
  gfx->setCursor(rx, 110); gfx->print(rbuf);
  gfx->setTextColor(COL_LABEL);
  gfx->setTextSize(1);
  gfx->setCursor(rx, 140); gfx->print("REPOS");
  drawPageDots();
}

// ── Captive-portal screen ─────────────────────────────────
// Shown full-screen while AWM's portal is running, so the user can read
// the AP name/password off the device itself.

void drawPortalScreen() {
  gfx->fillScreen(BG);
  gfx->drawLine(0, 24, SCREEN_W, 24, rgb(0,180,255));
  centeredTextColor("WIFI SETUP", 5, 2, rgb(0,180,255));

  // Blinking "portal is live" dot, mirrors AWM's BLINK_SLOW LED state.
  if ((millis() / 500) % 2 == 0) gfx->fillCircle(SCREEN_W-16, 12, 5, rgb(0,220,120));

  // 1) Wi-Fi network name (large) -- all centred
  centeredTextColor("1  JOIN THIS WIFI", 32, 1, rgb(150,160,175));
  centeredTextColor(AP_SSID, 44, 2, FG);

  // 2) password (large)
  centeredTextColor("PASSWORD", 68, 1, rgb(150,160,175));
  centeredTextColor(AP_PASS, 80, 2, FG);

  // 3) address to open (large)
  centeredTextColor("2  OPEN IN BROWSER", 104, 1, rgb(150,160,175));
  centeredTextColor("192.168.4.1", 116, 2, rgb(0,200,255));

  // status line
  char cbuf[32];
  uint8_t clients = WiFi.softAPgetStationNum();
  snprintf(cbuf, sizeof(cbuf), "CONNECTED CLIENTS: %u", (unsigned)clients);
  centeredTextColor(cbuf, 142, 1, clients ? rgb(0,220,120) : rgb(120,120,120));
  centeredTextColor("hold screen 3s to close", 158, 1, rgb(110,110,110));
}

// While the portal is up, this owns the main loop: AWM needs update()
// called as fast as possible to serve DNS + HTTP without timeouts.
void servicePortal() {
  wifiManager.update();

  // Touch-and-hold closes the portal again (escape hatch if it was
  // opened by accident, or the router came back).
  static uint32_t holdStart = 0;
  uint16_t tx = 0, ty = 0;
  bool touching = touchReady && bsp_touch_get_coordinates(&tx, &ty);

  // Wait for the user to lift the finger that opened the portal, otherwise
  // one long press would open and immediately close it again.
  if (portalNeedsRelease) {
    if (!touching) portalNeedsRelease = false;
    touching = false;
    holdStart = 0;
  }

  if (touching) {
    if (holdStart == 0) holdStart = millis();
    else if (millis() - holdStart > TOUCH_PORTAL_HOLD_MS) {
      holdStart = 0;
      Serial.println("Closing Wi-Fi setup portal (touch hold)");
      wifiManager.closePortal();
      // Try to get back on the network straight away.
      if (wifiConfigured()) wifiManager.forzarReconexion();
      return;
    }
  } else {
    holdStart = 0;
  }

  drawPortalScreen();
  gfx->flush();
  delay(8);   // keep HTTP responsive; do not use the 24 ms UI delay here
}

// ── Wi-Fi upkeep while running ────────────────────────────
// AWM's reintentarConexionSiNecesario() is a non-blocking state machine
// with its own backoff (setReconnectBackoffMs). It only advances when
// called, so it runs on every loop pass.

void maintainWifi() {
  if (wifiManager.isPortalActive()) return;
  if (!wifiConfigured()) return;          // nothing to reconnect to
  wifiManager.reintentarConexionSiNecesario();
}

// The config.h values: the defaults for anything /config.json doesn't set,
// and everything on a board that has no /config.json (a source build).
Settings defaultsFromConfig() {
  Settings d{};
  d.mount = MOUNT_IS_RIGHT ? MOUNT_RIGHT : MOUNT_LEFT;
  d.theme      = THEME;
  strlcpy(d.githubUser, GITHUB_USER, sizeof(d.githubUser));
  strlcpy(d.tzName,     TIMEZONE,    sizeof(d.tzName));
  if (strlen(TZ_RULE) > 0)
    strlcpy(d.tzRule, TZ_RULE, sizeof(d.tzRule));
  else if (!tzRuleFromOffset(TZ_OFFSET_HOURS, d.tzRule, sizeof(d.tzRule)))
    strlcpy(d.tzRule, "UTC0", sizeof(d.tzRule));
  strlcpy(d.ticker,   TICKER,   sizeof(d.ticker));
  strlcpy(d.stocks[0].symbol, TICKER, sizeof(d.stocks[0].symbol));   // config.h's ticker is the first stock
  d.stocks[0].on = true;
  d.stockCount   = 1;
  strlcpy(d.coins[0].pair, "BTC-USD", sizeof(d.coins[0].pair));
  d.coins[0].source = COIN_COINBASE;
  d.coins[0].on     = true;
  d.coinCount       = 1;
  // Before 1.2 the template's key was the placeholder "xxxxxxx": no key at all,
  // so it hides the stock page like "" does (the web flasher maps it the same).
  strlcpy(d.stockKey, strcmp(STOCKKEY, "xxxxxxx") == 0 ? "" : STOCKKEY, sizeof(d.stockKey));
  strlcpy(d.lat,      LAT,      sizeof(d.lat));
  strlcpy(d.lon,      LONG,     sizeof(d.lon));
  d.clockFormat = CLOCK_12H ? CLOCK_12H_FORMAT : CLOCK_24H;
  d.brightness = BRIGHTNESS_DEFAULT;
  d.night = {NIGHT_MODE, NIGHT_START_HOUR, NIGHT_END_HOUR, NIGHT_BRIGHTNESS};
  d.tempUnit = TEMP[0] == 'f' ? TEMP_FAHRENHEIT : TEMP_CELSIUS;
  d.windUnit = strcmp(WIND, "mph") == 0 ? WIND_MPH : WIND_KMH;
  const bool pages[SETTINGS_PAGE_COUNT] = {SHOW_FACE, SHOW_CLOCK, SHOW_DATE,
      SHOW_WEATHER, SHOW_MOON, SHOW_STOCK, SHOW_GITHUB, true, false};
  memcpy(d.pages, pages, sizeof(pages));
  return d;
}

// settings = config.h defaults overlaid with /config.json. LittleFS must be
// mounted. Logs what it used, but never the Finnhub key itself.
void loadSettings() {
  JsonDocument stored;                   // stays null without a readable file
  bool haveFile = false;
  if (LittleFS.exists(CONFIG_PATH)) {
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (f) {
      DeserializationError e = deserializeJson(stored, f);
      f.close();
      if (e) {
        Serial.printf("settings: %s unreadable (%s), using config.h\n", CONFIG_PATH, e.c_str());
        stored.clear();
      } else {
        haveFile = true;
      }
    }
  }
  settingsStored = haveFile;
  JsonDocument invalid;
  settingsLoad(defaultsFromConfig(), stored.as<JsonVariantConst>(), settings,
               settingsAdded, invalid.to<JsonObject>());
  Serial.println(haveFile ? "settings: from /config.json (config.h only fills gaps)"
                          : "settings: config.h values (no /config.json)");
  for (JsonPairConst kv : invalid.as<JsonObjectConst>())
    Serial.printf("settings: ignored invalid %s (%s)\n", kv.key().c_str(),
                  kv.value().as<const char *>());
  for (uint8_t i = 0; i < settingsAdded.count; i++)
    Serial.printf("settings: %s not in file, using default\n", settingsAdded.keys[i]);
  Serial.printf("settings: tz %s, stock_key %s\n", settings.tzRule,
                settings.stockKey[0] ? "set" : "empty");
}

// ── Serial settings protocol (the web flasher) ────────────
// "@MB <COMMAND>[ <json>]" in, "@MB <json>" out; see lib/protocol and the
// design spec. Serviced at the top of loop(), so it also answers while the
// setup hotspot is open. Nothing answers while setup() is still running.
static const char *const WIFI_PATH = "/wifi.json";
LineReader mbReader;
uint32_t   restartAtMs = 0;    // non-zero: restart once millis() reaches it

// The request being answered. Set once per command in serviceProtocol();
// mbReply() reads it, so no handler can leave "cmd" or "id" out.
struct MbRequest {
  char    cmd[17];                // the command word as sent, up to 16 characters
  bool    hasId;
  int32_t id;
};
MbRequest mbReq = {"", false, 0};

// Sends {"ok":ok,"cmd":...,["id":...,] ...fields}, in that order. One write per
// reply, so other output can't land inside the line.
void mbReply(bool ok, JsonDocument &fields) {
  JsonDocument doc;
  doc["ok"]  = ok;
  doc["cmd"] = (const char *)mbReq.cmd;
  if (mbReq.hasId) doc["id"] = mbReq.id;
  for (JsonPair kv : fields.as<JsonObject>()) doc[kv.key()] = kv.value();
  static char out[LineReader::CAPACITY];
  memcpy(out, MB_PREFIX, 4);
  size_t n = serializeJson(doc, out + 4, sizeof(out) - 5);
  out[4 + n] = '\n';
  // HWCDC::write() takes a TX lock and, because of setTxTimeoutMs(0) in setup(),
  // returns 0 at once if another task (netTask, mid Serial.print) holds it. A
  // single write would then drop the whole reply. Retry the unwritten rest,
  // yielding 1 ms so that task can finish and release the lock. A short write
  // under host backpressure advances by what went out. Give up after about
  // 100 ms (host not reading) so the loop never stalls for long (#12).
  const uint8_t *p = (const uint8_t *)out;
  size_t left = 5 + n;
  const uint32_t start = millis();
  while (left > 0) {
    size_t w = Serial.write(p, left);
    p += w;
    left -= w;
    if (left == 0 || millis() - start >= 100) break;
    if (w == 0) delay(1);
  }
}

void mbOk() {
  JsonDocument none;
  mbReply(true, none);
}

void mbError(const char *message) {
  JsonDocument fields;
  fields["error"] = message;
  mbReply(false, fields);
}

void scheduleRestart() {
  restartAtMs = millis() + 300;           // time for the reply to leave
  if (restartAtMs == 0) restartAtMs = 1;
}

// Writes to path.tmp, then renames it over path, so a power cut leaves either
// the old file or the new one.
bool writeJsonAtomic(const char *path, JsonDocument &doc) {
  String tmp = String(path) + ".tmp";
  File f = LittleFS.open(tmp, "w");
  if (!f) return false;
  size_t n = serializeJson(doc, f);
  f.close();
  if (n == 0 || n != measureJson(doc)) { LittleFS.remove(tmp); return false; }  // short write
  if (LittleFS.rename(tmp, path)) return true;
  // Fallback in case the filesystem won't rename over an existing file.
  LittleFS.remove(path);
  return LittleFS.rename(tmp, path);
}

// The saved SSID from AWM's /wifi.json (plain format: {"ssid","password"}).
// Empty if there is none, or if the file can't be read as plain JSON.
// (AWM's encryption is never enabled here.)
void readSavedSsid(char *ssid, size_t len) {
  ssid[0] = '\0';
  if (!LittleFS.exists(WIFI_PATH)) return;   // no VFS error log on every INFO
  File f = LittleFS.open(WIFI_PATH, "r");
  if (!f) return;
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, f);
  f.close();
  if (!e && doc["ssid"].is<const char *>()) strlcpy(ssid, doc["ssid"], len);
}

void mbInfo() {
  JsonDocument doc;
  doc["fw"]    = FW_VERSION;
  doc["cfg_v"] = CONFIG_VERSION;
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02x:%02x:%02x:%02x:%02x:%02x",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  doc["mac"] = macStr;
  JsonObject w = doc["wifi"].to<JsonObject>();
  char ssid[33];
  readSavedSsid(ssid, sizeof(ssid));
  w["saved"] = wifiManager.tieneCredenciales();
  w["ssid"]  = (const char *)ssid;
  bool up = !wifiManager.isPortalActive() && wifiManager.isConnected();
  w["connected"] = up;
  if (up) w["rssi"] = wifiManager.getSignalStrength();
  mbReply(true, doc);
}

void mbGet() {
  JsonDocument doc;
  doc["v"]      = CONFIG_VERSION;
  doc["stored"] = settingsStored;
  settings.brightness = brightnessLevel;   // it may have been swiped since boot
  settingsToJson(settings, doc["config"].to<JsonObject>());
  JsonArray added = doc["added"].to<JsonArray>();
  for (uint8_t i = 0; i < settingsAdded.count; i++) added.add(settingsAdded.keys[i]);
  mbReply(true, doc);
}

// {"config":{...partial...}, "wifi":{"ssid","password"}}, both optional (plus
// the request "id"). Everything is validated before anything is written; then
// a restart. `req` is the argument mbParseArg() already parsed.
void mbSet(JsonDocument &req) {
  if (!req.is<JsonObject>()) { mbError("bad json"); return; }   // SET needs a body
  JsonVariantConst cfg  = req["config"];
  JsonVariantConst wifi = req["wifi"];

  settings.brightness = brightnessLevel;   // a partial SET keeps it
  JsonDocument res;
  JsonObject errors = res["errors"].to<JsonObject>();
  Settings next = settings;
  char ssid[33], pass[64];
  bool ok = true;
  if (!cfg.isNull() && !settingsMerge(settings, cfg, next, errors)) ok = false;
  if (!wifi.isNull() && !wifiValidate(wifi, ssid, sizeof(ssid), pass, sizeof(pass), errors)) ok = false;
  if (!ok) { mbReply(false, res); return; }

  if (!cfg.isNull()) {
    JsonDocument file;
    settingsToJson(next, file.to<JsonObject>());
    if (!writeJsonAtomic(CONFIG_PATH, file)) { mbError("could not save settings"); return; }
    configReplaced = true;                // `next` went out with the swiped level in it
    if (next.brightness != brightnessLevel) {   // /display.json holds it, written by the restart's flush
      brightnessLevel = next.brightness;
      brightnessSavePending = true;
    }
  }
  if (!wifi.isNull()) {
    JsonDocument file;                    // AWM's plain format
    file["ssid"]     = (const char *)ssid;
    file["password"] = (const char *)pass;
    if (!writeJsonAtomic(WIFI_PATH, file)) { mbError("could not save wifi"); return; }
  }
  mbOk();
  Serial.printf("settings: saved%s%s, restarting\n",
                cfg.isNull() ? "" : " config", wifi.isNull() ? "" : " wifi");
  scheduleRestart();
}

// Deletes the saved settings, so the next boot uses the config.h values.
// Wi-Fi (/wifi.json) and brightness (/display.json) stay. With no file it is
// still ok and still restarts, which keeps the command idempotent.
void mbDefaults() {
  const String tmp = String(CONFIG_PATH) + ".tmp";
  if (LittleFS.exists(tmp)) LittleFS.remove(tmp);       // a leftover from a failed save
  if (LittleFS.exists(CONFIG_PATH) && !LittleFS.remove(CONFIG_PATH)) {
    mbError("could not reset settings");
    return;
  }
  configReplaced = true;
  mbOk();
  Serial.println("settings: reset to config.h values, restarting");
  scheduleRestart();
}

void serviceProtocol() {
  while (Serial.available() > 0) {
    LineReader::Result r = mbReader.feed((char)Serial.read());
    if (r == LineReader::TOO_LONG) {
      // Too long to parse, so no id; "cmd" is the first word of the line.
      mbReq.hasId = false;
      mbCommandWord(mbReader.line(), mbReq.cmd, sizeof(mbReq.cmd));
      mbError(restartAtMs != 0 ? "restarting" : "line too long");
      continue;
    }
    if (r != LineReader::LINE) continue;
    const char *arg = "";
    MbCommand cmd = mbParse(mbReader.line(), &arg);
    if (cmd == MB_NONE) continue;

    mbCommandWord(mbReader.line(), mbReq.cmd, sizeof(mbReq.cmd));
    JsonDocument body;                    // the parsed argument, null when empty
    MbArgResult parsed = mbParseArg(arg, body, mbReq.hasId, mbReq.id);
    // A restart is pending: answer "restarting" instead of acting. A second
    // SET would merge into the stale boot-time settings and lose the first
    // one's changes; a GET would report values that are about to change.
    // The id is echoed only if the argument parsed and held a valid one.
    if (restartAtMs != 0) { mbError("restarting"); continue; }
    if (parsed == MB_ARG_BAD_JSON) { mbError("bad json"); continue; }
    if (parsed == MB_ARG_BAD_ID)   { mbError("bad id"); continue; }
    switch (cmd) {
      case MB_INFO:     mbInfo(); break;
      case MB_GET:      mbGet(); break;
      case MB_SET:      mbSet(body); break;
      case MB_REBOOT:   mbOk(); scheduleRestart(); break;
      case MB_DEFAULTS: mbDefaults(); break;
      default:          mbError("unknown command"); break;
    }
  }
  if (restartAtMs != 0 && (int32_t)(millis() - restartAtMs) >= 0) {
    flushBrightnessSave(true);            // don't lose a just-swiped brightness
    flushNightSave(true);
    ESP.restart();
  }
}

void saveDisplaySettings() {
  JsonDocument doc;
  doc["brightness"] = brightnessLevel;
  File file = LittleFS.open("/display.json", "w");
  if (!file) return;
  serializeJson(doc, file);
  file.close();
}

void loadDisplaySettings() {
  if (!LittleFS.exists("/display.json")) return;
  File file = LittleFS.open("/display.json", "r");
  if (!file) return;
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error) return;
  int level = doc["brightness"] | BRIGHTNESS_DEFAULT;
  brightnessLevel = (uint8_t)constrain(level, BRIGHTNESS_MINIMUM, 255);
}

void setBrightness(int level) {
  brightnessLevel = (uint8_t)constrain(level, BRIGHTNESS_MINIMUM, 255);
  nightBanner = false;
  brightnessSavePending = true;           // written by flushBrightnessSave()
  brightnessChangedMs   = millis();
  brightnessBannerUntil = (millis() + 1200) | 1;   // 0 means no banner
  Serial.printf("Brightness: %u/255\n", brightnessLevel);
}

// Writes a pending brightness change once the drag has been still for
// BRIGHTNESS_SAVE_DELAY_MS, or at once when `now` is set. Skips the write
// when the level ended where it started.
void flushBrightnessSave(bool now) {
  if (!brightnessSavePending) return;
  if (!now && millis() - brightnessChangedMs < BRIGHTNESS_SAVE_DELAY_MS) return;
  brightnessSavePending = false;
  if (brightnessLevel == savedBrightness) return;
  saveDisplaySettings();
  savedBrightness = brightnessLevel;
  Serial.printf("Brightness saved: %u/255\n", brightnessLevel);
}

// ── Interaction handlers ──────────────────────────────────

void triggerDoubleTap() {
  autoPageEnabled = !autoPageEnabled;
  autoPageBannerUntil = (millis() + 1400) | 1;     // 0 means no banner
  if (autoPageEnabled) nextAutoPage = millis() + PAGE_AUTO_INTERVAL_MS;
  Serial.printf("Auto-advance: %s\n", autoPageEnabled ? "ON" : "OFF");
}

void triggerFaceTap() {
  uint32_t now = millis();
  // Double-tap detection: two taps within 400 ms
  if (now - lastTapMs < 400UL) {
    tapCount++;
    if (tapCount >= 2) {
      tapCount = 0;
      lastTapMs = 0;
      triggerDoubleTap();
      return;
    }
  } else {
    tapCount = 1;
  }
  lastTapMs = now;
  // Single tap: the next entry on a page that has several (face moods, the
  // stocks that are on), else the next page (spec stocks-and-coins §5.1).
  if (currentApp == PAGE_FACE) {
    faceMood = (faceMood + 1) % FACE_MOOD_COUNT;
    pressPulse = 1.0f;
  } else if (currentApp == PAGE_STOCK && stockActiveCount >= 2) {
    stockSub = (stockSub + 1) % stockActiveCount;
    pressPulse = 1.0f;
  } else if (currentApp == PAGE_COIN && coinActiveCount >= 2) {
    coinSub = (coinSub + 1) % coinActiveCount;
    pressPulse = 1.0f;
  } else if (currentApp == PAGE_GITHUB && settings.githubToken[0] && settings.githubRepoCount) {
    githubSub = (githubSub + 1) % 3;
    githubActionsPage = 0;              // the Actions screen always opens on its first page
    pressPulse = 1.0f;
  } else {
    switchApp(1);
  }
  nextAutoPage = millis() + PAGE_AUTO_INTERVAL_MS;
}

void readSensors() {
  if (!imuReady) {
    // Animate eyes sinusoidally when IMU is absent
    filteredAx = sin(millis()*0.0012f)*0.12f;
    filteredAy = cos(millis()*0.0010f)*0.12f;
    return;
  }
  imu.update();
  imu.getAccel(&accel);
  imu.getGyro(&gyro);
  filteredAx = filteredAx*0.88f + accel.accelX*0.12f;
  filteredAy = filteredAy*0.88f + accel.accelY*0.12f;
  filteredGz = filteredGz*0.82f + gyro.gyroZ*0.18f;
  // Fast spin → surprised face
  if (fabs(filteredGz) > 130.0f) { faceMood = 2; pressPulse = 1.0f; }
}

void readTouch() {
  if (!touchReady) return;
  //if (!touchWasDown && TOUCH_INT != 255 && digitalRead(TOUCH_INT) != LOW) return;
  uint16_t x = 0, y = 0;
  bsp_touch_read();
  if (bsp_touch_get_coordinates(&x, &y)) {
    uint32_t now = millis();
    const bool dimming = nightDimming();  // first: this retires a wake that has run out
    if (nightWoken) nightWokenAt = now;   // still in use: keep the night wake going
    touchLastX = x; touchLastY = y;
    touchMissFrames = 0;
    if (!touchWasDown) {
      touchStartX = x; touchStartY = y; touchStartMs = now;
      touchMoved = false;
      touchSwipeDone = false;
      touchWasDown = true;
      touchDark = dimming;
      touchNightStepped = false;
      touchPortalArmed = !dimming;   // this press is eligible to open the portal
      return;
    }
    // A page swipe already fired for this press: the rest of the contact is
    // part of that swipe, not a new press, until the finger lifts.
    if (touchSwipeDone) return;
    int16_t dx = (int16_t)x-(int16_t)touchStartX;
    int16_t dy = (int16_t)y-(int16_t)touchStartY;
    if (abs(dx) > 12 || abs(dy) > 12) touchMoved = true;

    // Touch-and-hold (still, ~2.5 s) → open the Wi-Fi setup portal.
    // Fires once per press; a swipe cancels it.
    if (touchPortalArmed && !dimming && !touchMoved && (now - touchStartMs) > TOUCH_PORTAL_HOLD_MS) {
      touchPortalArmed = false;
      openSetupPortal("touch hold");
      return;
    }

    // A swipe keeps the press alive (touchWasDown stays true) and marks it as
    // moved, so holding still afterwards can't open the portal and lifting
    // can't count as a tap. The press ends only when the finger lifts.
    if (abs(dx) > 55 && abs(dx) > abs(dy)+18) {
      if (touchDark) nightWake();                 // the dark: wake, don't flip the page
      else switchApp(dx < 0 ? 1 : -1);
      touchSwipeDone = true;     // one page per swipe
      touchMoved = true;
      touchPortalArmed = false;
    } else if (abs(dy) > 55 && abs(dy) > abs(dx)+18 && !touchDark && githubActionsShown()) {
      // The Actions screen owns vertical swipes: down shows the second page,
      // up the first. Brightness swipes work on every other screen.
      githubActionsPage = dy > 0 ? 1 : 0;
      pressPulse = 1.0f;
      nextAutoPage = now + PAGE_AUTO_INTERVAL_MS;
      touchSwipeDone = true;     // one flip per swipe
      touchMoved = true;
      touchPortalArmed = false;
    } else if (abs(dy) > 55 && abs(dy) > abs(dx)+18) {
      if (settings.night.enabled && nightActive) {
        // The whole night window, woken or not: back to the night level, so
        // the swipe shows what it changes.
        nightWoken = false;
        setNightBrightness(nightStep(settings.night.brightness, dy < 0));
        touchNightStepped = true;
      } else {
        setBrightness((int)brightnessLevel + (dy < 0 ? 24 : -24));
      }
      // Re-base so a continued drag steps brightness again every 55 px.
      touchStartX = x; touchStartY = y;
      touchMoved = true;
      touchPortalArmed = false;
    }
  } else if (touchWasDown) {
    // The AXS5106L INT/read path can miss the odd frame. Require a few
    // consecutive misses before treating it as release, otherwise taps/swipes
    // get chopped up and feel flaky.
    if (++touchMissFrames < 3) return;
    uint32_t pressMs = millis() - touchStartMs;
    int16_t dx = (int16_t)touchLastX-(int16_t)touchStartX;
    int16_t dy = (int16_t)touchLastY-(int16_t)touchStartY;
    if (touchDark) {
      // The dark: a press wakes, however long, and never counts as half a
      // double tap. A short up or down drag doesn't: it was a swipe that fell
      // short of a step, not a request to wake.
      const bool shortDrag = touchMoved && abs(dy) > abs(dx);
      if (pressMs >= 35 && !touchSwipeDone && !touchNightStepped && !shortDrag) {
        nightWake();
        tapCount = 0;
        lastTapMs = 0;
      }
    } else if (pressMs >= 35 && pressMs <= 650 && !touchMoved && abs(dx) < 35 && abs(dy) < 35) {
      triggerFaceTap();
    }
    touchWasDown = false;
    touchMissFrames = 0;
    touchMoved = false;
    touchSwipeDone = false;
    touchPortalArmed = false;
  }
}

// ── Night mode ────────────────────────────────────────────
// The only place that writes the backlight, so backlightOut stays true.
void writeBacklight(uint8_t level) {
  if (level == backlightOut) return;
  ledcWrite(LCD_BL, level);
  backlightOut = level;
}

// True while night mode has the screen dimmed. A tap lifts it for NIGHT_WAKE_MS.
bool nightDimming() {
  if (nightWoken && millis() - nightWokenAt >= NIGHT_WAKE_MS) nightWoken = false;
  return settings.night.enabled && nightActive && !nightWoken;
}

// The backlight level right now: the night level as the user set it (it may be
// above the day brightness), or the day brightness.
uint8_t backlightTarget() {
  return nightDimming() ? settings.night.brightness : brightnessLevel;
}

void nightWake() {
  if (!settings.night.enabled || !nightActive) return;
  nightWoken   = true;
  nightWokenAt = millis();
}

// A swipe at night: changes the level now, saved once the swipes settle.
void setNightBrightness(uint8_t level) {
  settings.night.brightness = level;
  nightSavePending = true;
  brightnessChangedMs = millis();
  brightnessBannerUntil = (millis() + 1200) | 1;
  nightBanner = true;
  Serial.printf("Night brightness: %u/255\n", (unsigned)level);
}

// Writes a pending night level once the swipes have settled: one write, never
// one per swipe, and none while the finger is down. Skips the write when the
// level ended where it started. settingsToJson writes every setting, so unknown
// keys in the file are dropped, as by a SET.
void flushNightSave(bool now) {
  if (!now && touchWasDown) return;
  if (!nightSavePending) return;
  if (configReplaced) { nightSavePending = false; return; }
  if (!now && millis() - brightnessChangedMs < BRIGHTNESS_SAVE_DELAY_MS) return;
  nightSavePending = false;
  if (settings.night.brightness == savedNightBrightness) return;
  settings.brightness = brightnessLevel;
  JsonDocument file;
  settingsToJson(settings, file.to<JsonObject>());
  if (file.overflowed()) { Serial.println("night: could not save"); return; }
  if (!writeJsonAtomic(CONFIG_PATH, file)) { Serial.println("night: could not save"); return; }
  savedNightBrightness = settings.night.brightness;
  settingsStored = true;                  // a source build now has a file
  settingsAdded.count = 0;                // the file has every key now
  Serial.printf("Night brightness saved: %u/255\n", (unsigned)settings.night.brightness);
}

void updateNightMode() {
  if (settings.night.enabled && clockTrusted) {
    const bool inWindow = inNightWindow(currentClockHour(), settings.night.start, settings.night.end);
    if (inWindow != nightActive) {
      nightActive = inWindow;
      nightWoken  = false;                                  // a wake ends with its night
      if (inWindow) faceMood = MOOD_SLEEPY;                 // a tap still changes it
      else if (faceMood == MOOD_SLEEPY) faceMood = MOOD_NORMAL;
      Serial.printf("Night mode: %s\n", inWindow ? "on" : "off");
    }
  }
  writeBacklight(backlightTarget());
}

void updateFaceTimers() {
  uint32_t now = millis();
  if (timeReached(now, nextBlink)) {
    blinkUntil = now + (random(0,6)==0 ? 220 : 105);
    nextBlink  = now + 1000 + random(0, 2600);
  }
  if (timeReached(now, nextGlance)) {
    faceTargetX = (float)random(-8, 9);
    faceTargetY = (float)random(-4, 5);
    nextGlance  = now + 650 + random(0, 1500);
  }
  faceGlanceX = faceGlanceX*0.84f + faceTargetX*0.16f;
  faceGlanceY = faceGlanceY*0.84f + faceTargetY*0.16f;
  pressPulse *= 0.86f;
}

void updateAutoPage() {
  if (autoPageEnabled && timeReached(millis(), nextAutoPage)) switchApp(1);
}

// Returns the current local hour (0-23).
static uint8_t currentClockHour() {
  return localNow().hour;
}

// ── Background fetch task ────────────────────────────────
// Owns the fetch schedule so loop() never waits on the network:
//   stock   the stock on screen, when its quote is STOCK_REFRESH_MS old
//   weather prefetched every WEATHER_REFRESH_INTERVAL_MS
//   GitHub  prefetched every GITHUB_REFRESH_INTERVAL_MS
// A failed fetch backs off 10 s, 20 s, 40 s, ... (see FETCH_RETRY_MIN_MS). At
// most one fetch per pass, so only one HTTPS connection exists at a time.

// Retry pacing for one data source.
struct FetchPacer {
  uint32_t attemptedAt = 0;                    // 0 = never attempted
  uint32_t waitMs      = 0;                    // wait after attemptedAt before the next try
  uint32_t failWaitMs  = FETCH_RETRY_MIN_MS;   // wait to use after the next failure

  bool ready(uint32_t now) const { return attemptedAt == 0 || now - attemptedAt >= waitMs; }

  // okWaitMs: wait after a success; maxFailWaitMs: backoff ceiling.
  void record(uint32_t now, bool ok, uint32_t okWaitMs, uint32_t maxFailWaitMs) {
    attemptedAt = now;
    if (ok) {
      waitMs     = okWaitMs;
      failWaitMs = FETCH_RETRY_MIN_MS;
    } else {
      waitMs     = failWaitMs;
      failWaitMs = (failWaitMs * 2 > maxFailWaitMs) ? maxFailWaitMs : failWaitMs * 2;
    }
  }
};

// Run one fetch, update its pacer and log the result, e.g.
// "[net] weather ok 640 ms" or "[net] weather FAIL 4005 ms, retry in 10 s".
static void runFetch(const char *name, bool (*fetch)(), FetchPacer &pacer, uint32_t now,
                     uint32_t okWaitMs, uint32_t maxFailWaitMs) {
  bool ok = fetch();
  uint32_t tookMs = millis() - now;
  pacer.record(now, ok, okWaitMs, maxFailWaitMs);
  if (ok) Serial.printf("[net] %s ok %lu ms\n", name, (unsigned long)tookMs);
  else    Serial.printf("[net] %s FAIL %lu ms, retry in %lu s\n", name, (unsigned long)tookMs,
                        (unsigned long)(pacer.waitMs / 1000UL));
}

// Free heap, lowest free heap since boot, and this task's unused stack.
static void logNetHealth() {
  Serial.printf("[net] heap %luk (min %luk), stack free %lu bytes\n",
                (unsigned long)(ESP.getFreeHeap() / 1024),
                (unsigned long)(ESP.getMinFreeHeap() / 1024),
                (unsigned long)uxTaskGetStackHighWaterMark(nullptr));
}

void netTask(void *) {
  FetchPacer weatherPacer, stockPacer, githubPacer, githubSummaryPacer, finnhubCoinPacer, coinbasePacer;
  uint32_t lastHealthLogMs = millis();
  bool tlsHealthLogged = false;

  for (;;) {
    if (!ensureWifi()) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }

    // This task is netShared's only writer, so it may read it without the lock.
    const uint32_t now = millis();
    bool ran = false, usedTls = false;
    // Stock is paced by each stock's own age (okWaitMs 0), weather and GitHub by data age; all back off after a failure.
    // The stock on screen, when its own quote is a minute old (or missing).
    const uint8_t slot = shownStock();
    const StockData &shownQuote = netShared.stocks[slot];
    const bool stockDue = settings.pages[PAGE_STOCK] && stockConfigured() && currentApp == PAGE_STOCK
        && (!shownQuote.valid || now - shownQuote.updatedAt >= STOCK_REFRESH_MS) && stockPacer.ready(now);
    const uint8_t cslot = shownCoin();
    const CoinData &cq = netShared.coins[cslot];
    const bool coinFinnhub = settings.coins[cslot].source == COIN_FINNHUB;
    FetchPacer &coinPacer = coinFinnhub ? finnhubCoinPacer : coinbasePacer;
    const bool coinDue = settings.pages[PAGE_COIN] && coinConfigured() && currentApp == PAGE_COIN
        && !cq.notFound && (!cq.valid || now - cq.updatedAt >= COIN_REFRESH_MS) && coinPacer.ready(now);
    if (coinDue) {
      coinFetchIdx = cslot;
      runFetch("coin", fetchCoin, coinPacer, now, 0, FETCH_RETRY_MS);
      ran = usedTls = true;
    } else if (stockDue) {
      stockFetchIdx = slot;
      runFetch("stock", fetchStock, stockPacer, now, 0, FETCH_RETRY_MS);
      ran = usedTls = true;
    } else if (settings.pages[PAGE_WEATHER]
        && (!netShared.weather.valid || now - netShared.weather.updatedAt >= WEATHER_REFRESH_INTERVAL_MS)
        && weatherPacer.ready(now)) {
      runFetch("weather", fetchWeather, weatherPacer, now, 0, FETCH_RETRY_MS);
      ran = usedTls = true;
    } else if (settings.pages[PAGE_GITHUB] && githubConfigured()
        && (!netShared.github.valid || now - netShared.github.updatedAt >= GITHUB_REFRESH_INTERVAL_MS)
        && githubPacer.ready(now)) {
      runFetch("github", fetchGithub, githubPacer, now, 0, GITHUB_RETRY_MAX_MS);
      ran = usedTls = true;
    } else if (settings.pages[PAGE_GITHUB] && githubConfigured() && settings.githubToken[0] &&
        settings.githubRepoCount && clockTrusted &&
        (!netShared.githubSummary.valid || now - netShared.githubSummary.updatedAt >= GITHUB_REFRESH_INTERVAL_MS) &&
        githubSummaryPacer.ready(now)) {
      runFetch("github summary", fetchGithubSummary, githubSummaryPacer, now, 0, GITHUB_RETRY_MAX_MS);
      ran = usedTls = true;
    }

    // Stack use peaks during the first HTTPS handshake; log then, and every 5 min.
    if ((usedTls && !tlsHealthLogged) || millis() - lastHealthLogMs >= NET_HEALTH_LOG_MS) {
      logNetHealth();
      lastHealthLogMs = millis();
      if (usedTls) tlsHealthLogged = true;
    }
    vTaskDelay(pdMS_TO_TICKS(ran ? 250 : 500));
  }
}

void calibrateNeutral() {
  gfx->fillScreen(BG);
  centeredText("HOLD STILL", 76, 2);
  gfx->flush();
  delay(900);
  for (uint8_t i = 0; i < 100; i++) { imu.update(); delay(5); }
  float sumX=0.0f, sumY=0.0f;
  for (uint8_t i = 0; i < 140; i++) {
    imu.update(); imu.getAccel(&accel);
    sumX += accel.accelX; sumY += accel.accelY;
    delay(5);
  }
  restAx = sumX/140.0f; restAy = sumY/140.0f;
  filteredAx = restAx;  filteredAy = restAy;
}

// Arduino core 3.3.13 broke USB serial input after a reset
// (espressif/arduino-esp32#13137). HWCDC::begin() now clears the "packet
// received" flag, so a packet the host sent between the reset and begin()
// stays in the 64-byte RX FIFO unread. Until that FIFO is read, the
// peripheral refuses every later packet: the board keeps printing but never
// sees input again until a replug. The web flasher writes INFO right after
// its post-flash reset, inside that window. Read and drop such a packet once,
// right after begin(); the host asks again. Returns the bytes dropped.
// Remove once the pinned core has the upstream fix.
static uint32_t drainStaleUsbRx() {
  static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  uint8_t junk[64];
  uint32_t n = 0;
  portENTER_CRITICAL(&mux);
  if (usb_serial_jtag_ll_rxfifo_data_available()) n = usb_serial_jtag_ll_read_rxfifo(junk, sizeof junk);
  portEXIT_CRITICAL(&mux);
  return n;
}

// ── Arduino entry points ──────────────────────────────────

void setup() {
  // TX: room for a whole protocol line, so a GET reply is never cut
  // short by setTxTimeoutMs(0) below. RX: twice that, so an over-long line
  // that arrives in one burst still fits whole, newline included, and gets
  // its "line too long" reply instead of being truncated by the driver.
  // Both must be set before begin().
  Serial.setRxBufferSize(2 * LineReader::CAPACITY);
  Serial.setTxBufferSize(LineReader::CAPACITY);
  Serial.begin(115200);
  // Never wait on the USB serial. Once a serial monitor has read the port,
  // the core treats it as connected; when the monitor closes, every print
  // then blocks for up to 2 s, slowing the loop to a crawl (no blinking,
  // touch ignored) until the next reset. With no wait, output nobody reads
  // is simply dropped.
  Serial.setTxTimeoutMs(0);
  const uint32_t staleRx = drainStaleUsbRx();
  delay(150);
  Serial.println("ESP32-C6 Monitor-Buddy " FW_VERSION " starting");
  if (staleRx) Serial.printf("USB: dropped %u bytes sent before the serial port was ready\n", (unsigned)staleRx);
  netMutex = xSemaphoreCreateMutex();
  if (!netMutex) Serial.println("ERROR: no memory for netMutex - network pages disabled");

  // Settings first: the mounting side decides the rotation below. AWM's
  // begin() mounts LittleFS again later; that is a no-op once mounted.
  if (!LittleFS.begin(true)) Serial.println("LittleFS mount failed - using config.h values");
  loadSettings();
  savedNightBrightness = settings.night.brightness;
  screenRotation = settings.mount == MOUNT_RIGHT ? 3 : 1;
  tiltSign       = settings.mount == MOUNT_RIGHT ? -1.0f : 1.0f;
  setenv("TZ", settings.tzRule, 1);
  tzset();
  applyTheme();   // themed colours from settings.theme

  if (!gfx->begin(40000000)) Serial.println("Display init failed — check wiring");
  lcdRegInit();
  display->setRotation(screenRotation);
  ledcAttach(LCD_BL, 5000, 8);
  writeBacklight(brightnessLevel);
  gfx->fillScreen(BG);
  gfx->flush();

  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  Wire.setClock(100000);
  bsp_touch_init(&Wire, TOUCH_RST, TOUCH_INT, screenRotation, gfx->width(), gfx->height());
  touchReady = true;
  Serial.println("Touch controller initialised");

  int err = imu.init(calib, IMU_ADDRESS);
  if (err == 0) {
    imuReady = (imu.setAccelRange(4)==0 && imu.setGyroRange(512)==0);
    if (imuReady) calibrateNeutral();
  }
  if (!imuReady) Serial.println("IMU unavailable — using animated fallback motion");

  randomSeed(micros());
  // Initialise the DESKBUDDY-style eyes, centred on the face page.
  leftEye.init(FACE_LEFT_CX,  FACE_EYES_CY, 90, 90);
  rightEye.init(FACE_RIGHT_CX, FACE_EYES_CY, 90, 90);

  // Build the enabled-page list from settings.pages.
  buildStockList();
  buildCoinList();
  buildPageList();
  // Seed the clock from the compile time as a safe fallback. syncNTP()
  // replaces it with the real time once Wi-Fi is up.
  clockStartMillis = millis();
  seedClockFromCompileTime();
  nextBlink         = millis() + 1200;
  nextGlance        = millis() + 600;
  nextAutoPage      = millis() + PAGE_AUTO_INTERVAL_MS;

  // ── AyresWiFiManager setup ──────────────────────────────
  // Order matters: all setters first, then begin() (mounts LittleFS and
  // loads /wifi.json), then run() (connects, or applies the fallback).
  drawBootMessage("Monitor-Buddy", "starting up...", nullptr);

  wifiManager.setHostname(AWM_HOSTNAME);
  wifiManager.setAPCredentials(AP_SSID, AP_PASS);
  wifiManager.setCaptivePortal(true);            // DNS catch-all → auto-popup portal
  wifiManager.setPortalTimeout(PORTAL_TIMEOUT_S);
  wifiManager.setAPClientCheck(true);            // don't close while a phone is joined
  wifiManager.setWebClientCheck(true);           // every HTTP request resets the timer

  // ON_FAIL is the policy that matches "open the portal whenever the board
  // cannot get onto Wi-Fi". It covers BOTH cases:
  //   - no credentials stored yet  → connectToWiFi() returns false → portal
  //   - credentials stored but the AP is gone / password wrong → portal
  // (NO_CREDENTIALS_ONLY, the library default, would silently give up on a
  // bad password, which is exactly the situation we need the portal for.)
  wifiManager.setFallbackPolicy(AyresWiFiManager::FallbackPolicy::ON_FAIL);
  wifiManager.setAutoReconnect(true);
  wifiManager.enableButtonPortal(true);          // BOOT button 2–5 s opens portal
  wifiManager.setLedAuto(true);

  wifiManager.setReconnectAttemptMs(WIFI_RETRY_WINDOW_MS);
  wifiManager.setReconnectBackoffMs(WIFI_RETRY_INTERVAL_MS);

  // syncNTP() owns the clock and the timezone; AWM stays out of it.
  wifiManager.setTimeSync(false);

  // Note: deliberately NOT calling setProtectedJsons().
  // Protecting /wifi.json would make the portal's "erase credentials"
  // button do nothing. Protecting /display.json would keep a near-black
  // brightness across the portal's erase, which is the case that reset is
  // meant to recover. (The >=5 s BOOT hold only ever deletes /wifi.json.)

  wifiManager.begin();   // mounts LittleFS, loads stored credentials
  loadDisplaySettings();
  savedBrightness = brightnessLevel;
  settings.brightness = brightnessLevel;
  writeBacklight(brightnessLevel);

  // Firmware up to 1.0.2 uploaded its own English-only setup pages to
  // LittleFS. AWM serves those in preference to its built-in, multilingual
  // pages, so remove them. /wifi.json and /display.json stay.
  for (const char *page : {"/index.html", "/success.html", "/error.html"}) {
    if (LittleFS.exists(page) && LittleFS.remove(page)) {
      Serial.printf("Removed old setup page %s\n", page);
    }
  }

  if (wifiManager.tieneCredenciales()) {
    drawBootMessage("CONNECTING", "to saved WiFi...", nullptr);
  } else {
    drawBootMessage("WIFI SETUP", "no saved network", "starting portal...");
  }

  // Blocks: up to 2 s button window, then up to 15 s connect attempt.
  // On failure it opens the captive portal per the ON_FAIL policy above.
  wifiManager.run();

  if (wifiManager.isConnected()) {
    Serial.printf("Wi-Fi connected. IP: %s  RSSI: %d\n",
                  WiFi.localIP().toString().c_str(), wifiManager.getSignalStrength());
    syncNTP();
  } else if (wifiManager.isPortalActive()) {
    Serial.println("Captive portal open — join " AP_SSID " and browse to 192.168.4.1");
  } else {
    Serial.println("Wi-Fi unavailable — running offline, hold the screen to configure");
  }

  // Start the fetch task last, once Wi-Fi state exists. It idles while the
  // portal is open or Wi-Fi is down.
  if (!netMutex) {
    Serial.println("ERROR: no netMutex - network pages disabled");
  } else if (xTaskCreate(netTask, "net", NET_TASK_STACK_BYTES, nullptr,
                         NET_TASK_PRIORITY, nullptr) != pdPASS) {
    Serial.println("ERROR: could not start fetch task - network pages disabled");
  }
}

void loop() {
  // The web flasher's serial protocol. First, so it also answers while the
  // setup hotspot is open.
  serviceProtocol();

  // ── Captive-portal mode takes over the whole loop ───────
  // AWM must service DNS + HTTP promptly, and the network pages are
  // meaningless while the radio is in AP mode.
  if (wifiManager.isPortalActive()) {
    // Save now, long before anyone can press "erase" in the portal, so a
    // factory reset still removes /display.json.
    flushBrightnessSave(true);
    flushNightSave(true);
    writeBacklight(brightnessLevel);      // never run setup at night brightness
    servicePortal();
    return;
  }

  // Normal operation. update() still runs so the LED state machine and
  // any late portal shutdown are handled.
  wifiManager.update();
  maintainWifi();

  readSensors();
  readTouch();
  flushBrightnessSave(false);
  flushNightSave(false);

  // A touch-hold inside readTouch() may have just opened the portal.
  if (wifiManager.isPortalActive()) return;

  updateAutoPage();
  updateFaceTimers();
  updateNightMode();
  updateXmasPage();

  // Retry NTP if Wi-Fi came up after boot, and resync every 6 h to
  // correct drift and to undo any UTC-only resync done by AWM.
  if (ntpSynced && millis() - lastNtpSyncMs > 6UL * 3600UL * 1000UL) ntpSynced = false;
  if (!ntpSynced) syncNTP();


  float tx=0.0f, ty=0.0f;
  if (imuReady) {
    tx = clampFloat(-tiltSign*(filteredAy-restAy)*2.2f, -1.0f, 1.0f);
    ty = clampFloat( tiltSign*(filteredAx-restAx)*2.2f, -1.0f, 1.0f);
  } else {
    tx = sin(millis()*0.0014f)*0.25f;
    ty = cos(millis()*0.0011f)*0.16f;
  }

  snapshotNetData();
  switch (currentApp) {
    case 0: drawFace(tx, ty); break;
    case 1: drawClock();      break;
    case 2: drawDatePage();   break;
    case 3: drawWeather();    break;
    case 4: drawMoon();       break;
    case 5: drawStock();      break;
    case 6: drawGithub();     break;  // PAGE_GITHUB
    case 7: drawCoin();       break;  // PAGE_COIN
    case 8: drawXmas();       break;  // PAGE_XMAS
    default: drawFace(tx, ty); break;
  }
  // Brightness or auto-advance feedback banner — shown briefly after a gesture.
  // A deadline is cleared once it passes, so it never goes stale long enough
  // for the signed comparison in timeReached() to wrap.
  if (brightnessBannerUntil && timeReached(millis(), brightnessBannerUntil)) brightnessBannerUntil = 0;
  if (autoPageBannerUntil && timeReached(millis(), autoPageBannerUntil)) autoPageBannerUntil = 0;
  if (brightnessBannerUntil) {
    char msg[20];
    if (nightBanner) snprintf(msg, sizeof(msg), "NIGHT %u%%", (unsigned)levelPercent(settings.night.brightness));
    else             snprintf(msg, sizeof(msg), "BRIGHTNESS %u%%", (unsigned)levelPercent(brightnessLevel));
    uint16_t bannerColor = rgb(0,200,255);
    gfx->setTextSize(1);
    gfx->setTextColor(bannerColor);
    int bw = (int)strlen(msg)*6;
    gfx->fillRoundRect((SCREEN_W-bw-12)/2, SCREEN_H/2-10, bw+12, 20, 4, BG);
    gfx->drawRoundRect((SCREEN_W-bw-12)/2, SCREEN_H/2-10, bw+12, 20, 4, bannerColor);
    gfx->setCursor((SCREEN_W-bw)/2, SCREEN_H/2-4);
    gfx->print(msg);
  } else if (autoPageBannerUntil) {
    const char *msg = autoPageEnabled ? "AUTO: ON" : "AUTO: OFF";
    uint16_t bannerColor = autoPageEnabled ? rgb(0,200,80) : rgb(200,60,60);
    gfx->setTextSize(1);
    gfx->setTextColor(bannerColor);
    int bw = (int)strlen(msg)*6;
    gfx->fillRoundRect((SCREEN_W-bw-12)/2, SCREEN_H/2-10, bw+12, 20, 4, BG);
    gfx->drawRoundRect((SCREEN_W-bw-12)/2, SCREEN_H/2-10, bw+12, 20, 4, bannerColor);
    gfx->setCursor((SCREEN_W-bw)/2, SCREEN_H/2-4);
    gfx->print(msg);
  }
  gfx->flush();

  if (millis()-lastSerialMs > 1200) {
    lastSerialMs = millis();
    Serial.print("app="); Serial.print(currentApp);
    Serial.print(" mood="); Serial.print(faceMood);
    Serial.print(" wifi="); Serial.print(wifiManager.isConnected() ? "up" : "down");
    // Uptime and why the chip last started, so a restart nobody watched still
    // shows up the next time a serial monitor is opened.
    Serial.printf(" up=%lus rst=%d\n", (unsigned long)(millis() / 1000), (int)esp_reset_reason());
  }
  delay(24);
}