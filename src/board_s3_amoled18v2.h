// ============================================================
// Board layer for the Waveshare ESP32-S3-Touch-AMOLED-1.8 (v2)
// ------------------------------------------------------------
// Included by main.cpp when BOARD_S3_AMOLED_18_V2 is defined.
//
// The app draws into its usual 320x172 landscape canvas. ScaledAmoledOutput
// takes each finished frame, scales it 1.4x and rotates it onto the 368x448
// portrait AMOLED (CO5300 over QSPI), as a 240x448 band in the middle of the
// panel. The strips either side stay black, which on AMOLED means off.
//
// Touch is a CST816S on the shared I2C bus; its coordinates are mapped back
// into canvas space so the app's tap/swipe code works unchanged.
//
// Pin map and panel init follow the board's XiaoZhi port (MIT licence).
// ============================================================
#pragma once

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <esp_heap_caps.h>

// ── Pins ──────────────────────────────────────────────────────
#define AMOLED_CS    12
#define AMOLED_SCK   11
#define AMOLED_D0     4
#define AMOLED_D1     5
#define AMOLED_D2     6
#define AMOLED_D3     7

#define TOUCH_SDA    15   // shared I2C: touch, IMU, PMIC, IO expander, codec
#define TOUCH_SCL    14
#define TOUCH_RST    39
#define TOUCH_INT    13

#define SPEAKER_PA   46   // audio amplifier enable; kept off

#define TCA9554_ADDR 0x20 // IO expander: pins 0-2 drive panel/touch resets
#define CST816S_ADDR 0x15

// ── Panel geometry ────────────────────────────────────────────
static const int16_t PANEL_W     = 368;
static const int16_t PANEL_H     = 448;
static const int16_t PANEL_COL_OFFSET = 16;
static const int16_t BAND_W      = 240;                    // 172 canvas rows -> 240 panel columns
static const int16_t BAND_X      = (PANEL_W - BAND_W) / 2; // 64, keeps CO5300's 2-pixel alignment

// Reset the panel and touch through the TCA9554, before the panel is initialised.
static void boardPreInit() {
  pinMode(SPEAKER_PA, OUTPUT);
  digitalWrite(SPEAKER_PA, LOW);

  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  Wire.setClock(100000);
  auto tcaWrite = [](uint8_t reg, uint8_t val) {
    Wire.beginTransmission(TCA9554_ADDR);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
  };
  if (!tcaWrite(0x03, 0xF8)) {            // pins 0-2 outputs, rest inputs
    Serial.println("TCA9554 not found - panel may not reset");
    return;
  }
  tcaWrite(0x01, 0x07); delay(100);
  tcaWrite(0x01, 0x00); delay(300);
  tcaWrite(0x01, 0x07); delay(50);
}

// ── Display output: scale + rotate the 320x172 canvas ─────────
class ScaledAmoledOutput : public Arduino_GFX {
 public:
  ScaledAmoledOutput(int16_t srcW, int16_t srcH)
      : Arduino_GFX(srcW, srcH), _srcW(srcW), _srcH(srcH) {
    _bus   = new Arduino_ESP32QSPI(AMOLED_CS, AMOLED_SCK, AMOLED_D0, AMOLED_D1, AMOLED_D2, AMOLED_D3);
    _panel = new Arduino_CO5300(_bus, GFX_NOT_DEFINED /* reset via TCA9554 */, 0,
                                PANEL_W, PANEL_H, PANEL_COL_OFFSET, 0, PANEL_COL_OFFSET, 0);
  }

  bool begin(int32_t speed = GFX_NOT_DEFINED) override {
    boardPreInit();
    if (!_panel->begin(speed)) return false;
    vendorInit();
    _panel->fillScreen(RGB565_BLACK);

    _band = (uint16_t *)heap_caps_malloc(BAND_W * PANEL_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    _colToSrcRow = (uint16_t *)malloc(BAND_W * sizeof(uint16_t));
    _rowToSrcCol = (uint16_t *)malloc(PANEL_H * sizeof(uint16_t));
    if (!_band || !_colToSrcRow || !_rowToSrcCol) return false;
    buildLuts();
    return true;
  }

  // Monitor-Buddy uses 1 (mounted left of the monitor) or 3 (right, turned 180°).
  // Only the mapping changes; the canvas keeps its size.
  void setRotation(uint8_t r) override {
    _flip = (r == 3);
    if (_band) buildLuts();
  }

  void writePixelPreclipped(int16_t, int16_t, uint16_t) override {}  // only full frames are drawn

  // Called by Arduino_Canvas::flush() with the whole canvas.
  void draw16bitRGBBitmap(int16_t x, int16_t y, uint16_t *bitmap, int16_t w, int16_t h) override {
    if (!_band || x != 0 || y != 0 || w != _srcW || h != _srcH) return;
    uint16_t *out = _band;
    for (int16_t py = 0; py < PANEL_H; py++) {
      const uint16_t *srcCol = bitmap + _rowToSrcCol[py];
      for (int16_t bx = 0; bx < BAND_W; bx++) {
        *out++ = srcCol[(uint32_t)_colToSrcRow[bx] * _srcW];
      }
    }
    _panel->draw16bitRGBBitmap(BAND_X, 0, _band, BAND_W, PANEL_H);
  }

  void setBrightness(uint8_t level) { _panel->setBrightness(level); }

  // Panel (portrait) touch point -> canvas point. Returns false outside the panel.
  bool panelToCanvas(int16_t px, int16_t py, uint16_t *cx, uint16_t *cy) const {
    if (px < 0 || py < 0 || px >= PANEL_W || py >= PANEL_H) return false;
    int16_t bx = constrain(px - BAND_X, 0, BAND_W - 1);
    int32_t sx = (int32_t)py * _srcW / PANEL_H;
    int32_t sy = (int32_t)(BAND_W - 1 - bx) * _srcH / BAND_W;
    if (_flip) { sx = _srcW - 1 - sx; sy = _srcH - 1 - sy; }
    *cx = (uint16_t)constrain(sx, 0, _srcW - 1);
    *cy = (uint16_t)constrain(sy, 0, _srcH - 1);
    return true;
  }

 private:
  // Extra panel registers from the vendor init that Arduino_CO5300 does not send.
  void vendorInit() {
    _bus->beginWrite();
    _bus->writeC8D8(0xFE, 0x20);
    _bus->writeC8D8(0x19, 0x10);
    _bus->writeC8D8(0x1C, 0xA0);
    _bus->writeC8D8(0xFE, 0x00);
    _bus->writeC8D8(0x35, 0x00);  // tearing effect on
    _bus->writeC8D8(0x63, 0xFF);
    _bus->endWrite();
  }

  // Nearest-neighbour lookup tables: panel row -> canvas column, band column -> canvas row.
  // Canvas top edge sits at the right of the band (rotation 1); _flip turns it 180°.
  void buildLuts() {
    for (int16_t py = 0; py < PANEL_H; py++) {
      int32_t sx = (int32_t)py * _srcW / PANEL_H;
      _rowToSrcCol[py] = _flip ? _srcW - 1 - sx : sx;
    }
    for (int16_t bx = 0; bx < BAND_W; bx++) {
      int32_t sy = (int32_t)(BAND_W - 1 - bx) * _srcH / BAND_W;
      _colToSrcRow[bx] = _flip ? _srcH - 1 - sy : sy;
    }
  }

  int16_t _srcW, _srcH;
  bool _flip = false;
  Arduino_DataBus *_bus;
  Arduino_CO5300 *_panel;
  uint16_t *_band = nullptr;
  uint16_t *_colToSrcRow = nullptr;
  uint16_t *_rowToSrcCol = nullptr;
};

// ── CST816S touch (same interface as main.cpp's AXS5106L reader) ──
static TwoWire *_touchWire = nullptr;
static ScaledAmoledOutput *_touchMap = nullptr;
void resetSharedI2CBus();

void bsp_touch_init(TwoWire *wire, uint8_t rstPin, uint8_t intPin,
                    uint8_t /*rotation*/, uint16_t /*dispW*/, uint16_t /*dispH*/) {
  _touchWire = wire;
  pinMode(rstPin, OUTPUT);
  digitalWrite(rstPin, LOW);
  delay(20);
  digitalWrite(rstPin, HIGH);
  delay(100);
  pinMode(intPin, INPUT_PULLUP);
  // Keep the controller awake so polling never hits a sleeping (NACKing) chip.
  _touchWire->beginTransmission(CST816S_ADDR);
  _touchWire->write(0xFE);
  _touchWire->write(0x01);
  if (_touchWire->endTransmission() != 0) Serial.println("CST816S did not answer");
}

void bsp_touch_read() {}

// The mapping follows ScaledAmoledOutput::setRotation(), so nothing to do here.
void bsp_touch_set_rotation(uint8_t) {}

bool bsp_touch_get_coordinates(uint16_t *outX, uint16_t *outY) {
  if (!_touchWire || !_touchMap || !outX || !outY) return false;
  _touchWire->beginTransmission(CST816S_ADDR);
  _touchWire->write(0x02);
  if (_touchWire->endTransmission(false) != 0) {
    resetSharedI2CBus();
    return false;
  }
  uint8_t buf[5];
  if (_touchWire->requestFrom((uint8_t)CST816S_ADDR, (uint8_t)5, (uint8_t)true) != 5) {
    resetSharedI2CBus();
    return false;
  }
  for (uint8_t i = 0; i < 5; i++) buf[i] = _touchWire->read();
  if ((buf[0] & 0x0F) == 0) return false;
  int16_t px = ((buf[1] & 0x0F) << 8) | buf[2];
  int16_t py = ((buf[3] & 0x0F) << 8) | buf[4];
  return _touchMap->panelToCanvas(px, py, outX, outY);
}
