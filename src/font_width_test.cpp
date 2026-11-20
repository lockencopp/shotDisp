// Visual A/B test: font1 at its old 2x2 size (top, green) vs font2 at the timer scale (bottom, yellow).
#include <Arduino.h>
#include <Adafruit_Protomatter.h>
#include <esp_system.h>
#include "fonts.h"

static uint8_t rgbPins[]  = {42, 41, 40, 38, 39, 37};
static uint8_t addrPins[] = {36, 35, 45, 48, 21};
static const uint8_t clockPin = 2;
static const uint8_t latchPin = 47;
static const uint8_t oePin    = 14;

#ifndef PIN_BUTTON_UP
#define PIN_BUTTON_UP 6
#endif
#ifndef PIN_BUTTON_DOWN
#define PIN_BUTTON_DOWN 7
#endif

#ifndef PANEL_MAPPING
#define PANEL_MAPPING 0
#endif
#ifndef PANEL_MIRROR_X
#define PANEL_MIRROR_X 0
#endif

#if PANEL_MAPPING == 0
#define PANEL_BUFFER_WIDTH 64
#define PANEL_ADDR_LINES 4
#else
#define PANEL_BUFFER_WIDTH 128
#define PANEL_ADDR_LINES 3
#endif

Adafruit_Protomatter panel(
  PANEL_BUFFER_WIDTH, 4, 1, rgbPins, PANEL_ADDR_LINES, addrPins, clockPin, latchPin, oePin, false);

static const uint8_t SCAN_GROUP_MAP[][4] = {
  {1, 0, 3, 2},
  {0, 1, 2, 3},
  {0, 2, 1, 3},
  {1, 3, 0, 2},
};

class ScanMatrix : public Adafruit_GFX {
public:
  ScanMatrix() : Adafruit_GFX(64, 32) {}

  ProtomatterStatus begin() { return panel.begin(); }
  void show() { panel.show(); }
  void fillScreen(uint16_t color) override { panel.fillScreen(color); }

  static uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  }

  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || x >= 64 || y < 0 || y >= 32) return;
#if PANEL_MAPPING == 0
    panel.drawPixel(x, y, color);
#else
    uint8_t slot = SCAN_GROUP_MAP[PANEL_MAPPING - 1][y >> 3];
    int16_t px = PANEL_MIRROR_X ? 63 - x : x;
    panel.drawPixel(px + ((slot & 1) ? 64 : 0), (y & 7) + ((slot & 2) ? 8 : 0), color);
#endif
  }
};

ScanMatrix matrix;

// Below 255 to limit panel current; dense patterns like 000.00 light the most pixels.
static const uint8_t TEST_BRIGHTNESS = 128;
static const uint8_t FONT1_TIMER_SCALE = 2;

static void showComparison(const char* text) {
  matrix.fillScreen(0);

  const int16_t font1X =
    matrix.width() - fontTextWidth(FONT1, text, FONT1_TIMER_SCALE, FONT1_TIMER_SCALE) - 4;
  const int16_t font2X = font1X + fontDecimalOffset(FONT1, text, FONT1_TIMER_SCALE, FONT1_TIMER_SCALE)
                         - fontDecimalOffset(FONT2, text, TIMER_X_SCALE, TIMER_Y_SCALE);

  drawFontText(matrix, FONT1, text, font1X, 1, ScanMatrix::color565(0, TEST_BRIGHTNESS, 0),
               FONT1_TIMER_SCALE, FONT1_TIMER_SCALE);
  drawFontText(matrix, FONT2, text, font2X, 17,
               ScanMatrix::color565(TEST_BRIGHTNESS, TEST_BRIGHTNESS, 0), TIMER_X_SCALE, TIMER_Y_SCALE);
  matrix.show();
}

void setup() {
  Serial.begin(115200);
  Serial.printf("[FONT TEST] reset reason=%d (4=panic, 5-7=watchdog, 9=brownout)\n",
                static_cast<int>(esp_reset_reason()));
  pinMode(PIN_BUTTON_UP, INPUT_PULLUP);
  pinMode(PIN_BUTTON_DOWN, INPUT_PULLUP);
  const ProtomatterStatus status = matrix.begin();
  Serial.printf("[FONT TEST] begin status=%d\n", static_cast<int>(status));
  if (status != PROTOMATTER_OK) {
    for (;;) delay(1000);
  }
}

void loop() {
  static const char* samples[] = {"919.99", "000.00", "123.45", "067.90", "000.00", "506.07"};
  static const uint8_t sampleCount = sizeof(samples) / sizeof(samples[0]);
  static uint8_t sample = 0;
  static bool needsDraw = true;
  static bool lastUp = HIGH;
  static bool lastDown = HIGH;

  const bool up = digitalRead(PIN_BUTTON_UP);
  const bool down = digitalRead(PIN_BUTTON_DOWN);
  if (lastUp == HIGH && up == LOW) {
    sample = (sample + 1) % sampleCount;
    needsDraw = true;
  }
  if (lastDown == HIGH && down == LOW) {
    sample = (sample + sampleCount - 1) % sampleCount;
    needsDraw = true;
  }
  lastUp = up;
  lastDown = down;

  if (needsDraw) {
    Serial.printf("[FONT TEST] %s font1=%upx font2=%upx\n", samples[sample],
                  fontTextWidth(FONT1, samples[sample], FONT1_TIMER_SCALE, FONT1_TIMER_SCALE),
                  fontTextWidth(FONT2, samples[sample], TIMER_X_SCALE, TIMER_Y_SCALE));
    showComparison(samples[sample]);
    needsDraw = false;
  }

  delay(20);
}
