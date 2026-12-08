#include <Arduino.h>
#include <Adafruit_Protomatter.h>
#include <NimBLEDevice.h>
#include <Preferences.h>

// Pins for custom PCB (ESP32-S3-WROOM-1U-N16R8), verified against MatrixPortalS3_custom.net.
// GPIO35/36/37 are octal PSRAM lines on N16R8: PSRAM must stay disabled (see platformio.ini).
// rgbPins order: R1, G1, B1, R2, G2, B2
uint8_t rgbPins[]  = {42, 41, 40, 38, 39, 37};
// addrPins order: A, B, C, D, E
uint8_t addrPins[] = {36, 35, 45, 48, 21};
uint8_t clockPin   = 2;
uint8_t latchPin   = 47;
uint8_t oePin      = 14;

#ifndef PIN_BUTTON_UP
#define PIN_BUTTON_UP 6
#endif
#ifndef PIN_BUTTON_DOWN
#define PIN_BUTTON_DOWN 7
#endif

// PANEL_MAPPING: 0 = native 1/16 scan, 1..4 = 1/8 scan group layouts (try each until text is correct)
// PANEL_MIRROR_X: 1 = mirror x inside each 64 px group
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
// 1/8 scan 64x32 is driven as a 128x16 panel
#define PANEL_BUFFER_WIDTH 128
#define PANEL_ADDR_LINES 3
#endif

Adafruit_Protomatter panel(
  PANEL_BUFFER_WIDTH, 4, 1, rgbPins, PANEL_ADDR_LINES, addrPins, clockPin, latchPin, oePin, false);

// Per 8-row group of the 64x32 image: bit1 = rows 8-15 of the 128x16 buffer, bit0 = right 64 columns.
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

struct RgbColor {
  uint8_t red;
  uint8_t green;
  uint8_t blue;
};

static const RgbColor COLOR_COUNTER        = {255, 255, 255};
static const RgbColor COLOR_TIME           = {0, 255, 0};
static const RgbColor COLOR_TIME_FLASH     = {255, 0, 0};
static const RgbColor COLOR_COUNTDOWN      = {255, 255, 0};
static const RgbColor COLOR_IDLE           = {0, 128, 255};
static const RgbColor COLOR_SCANNING       = {255, 255, 0};
static const RgbColor COLOR_CONNECTED      = {0, 255, 0};
static const RgbColor COLOR_FAILED         = {255, 0, 0};
static const RgbColor COLOR_STOPPED_BORDER = {128, 0, 0};

// PANEL_COLOR_ORDER: 0 = RGB, 1 = RBG, 2 = GRB, 3 = GBR, 4 = BRG, 5 = BGR (channel order the panel expects)
#ifndef PANEL_COLOR_ORDER
#define PANEL_COLOR_ORDER 1
#endif

uint16_t toColor565(const RgbColor& color) {
  const uint8_t r = color.red, g = color.green, b = color.blue;
#if PANEL_COLOR_ORDER == 0
  return matrix.color565(r, g, b);
#elif PANEL_COLOR_ORDER == 1
  return matrix.color565(r, b, g);
#elif PANEL_COLOR_ORDER == 2
  return matrix.color565(g, r, b);
#elif PANEL_COLOR_ORDER == 3
  return matrix.color565(g, b, r);
#elif PANEL_COLOR_ORDER == 4
  return matrix.color565(b, r, g);
#else
  return matrix.color565(b, g, r);
#endif
}

// SpecialPie SP M1A2 shot timer BLE protocol (see PROTOCOL.md)
static const char*      SPECIALPIE_NAME_PREFIX = "SP M1A2";
static const NimBLEUUID UUID_SPECIALPIE_SERVICE_EVENTS("0000fff0-0000-1000-8000-00805f9b34fb");
static const NimBLEUUID UUID_SPECIALPIE_CHAR_NOTIFY("0000fff1-0000-1000-8000-00805f9b34fb");
static const NimBLEUUID UUID_SERVICE_INFO("0917fe11-5d37-816d-8000-00805f9b34fb");
static const NimBLEUUID UUID_CHAR_FIRMWARE("09170002-5d37-816d-8000-00805f9b34fb");

// Shooters Global SG-SST shot timer BLE protocol (see PROTOCOL_ShootersGlobal.md)
static const char*      SHOOTERS_GLOBAL_NAME_PREFIX = "SG-SST";
static const NimBLEUUID UUID_SG_SERVICE_EVENTS("0000ffe0-0000-1000-8000-00805f9b34fb");
static const NimBLEUUID UUID_SG_CHAR_NOTIFY("0000ffe1-0000-1000-8000-00805f9b34fb");
static const NimBLEUUID UUID_SG_SERVICE_RICH_EVENTS("7520ffff-14d2-4cda-8b6b-697c554c9311");
static const NimBLEUUID UUID_SG_CHAR_RICH_NOTIFY("75200001-14d2-4cda-8b6b-697c554c9311");
// Double Alpha Academy EDGE shot timer BLE protocol (see PROTOCOL_DoubleAlpha.md)
static const char*      DOUBLE_ALPHA_NAME_PREFIX = "EDGE";
static const NimBLEUUID UUID_DA_SERVICE_EVENTS((uint16_t)0x8018);
static const NimBLEUUID UUID_DA_CHAR_EVENTS((uint16_t)0x8022);
// AMG Lab Commander BLE protocol (see PROTOCOL_AMG.md); needs "BLE push" enabled on the timer.
static const char*      AMG_NAME_PREFIX = "AMG Lab";
static const NimBLEUUID UUID_AMG_SERVICE_UART("6e400001-b5a3-f393-e0a9-e50e24dcca9e");
static const NimBLEUUID UUID_AMG_CHAR_UART_TX("6e400003-b5a3-f393-e0a9-e50e24dcca9e");
static const uint32_t DIRECT_CONNECT_TIMEOUT_MS = 3000;
static const uint32_t RECONNECT_INTERVAL_MS = 10000;
static const uint32_t DOUBLE_ALPHA_POLL_INTERVAL_MS = 1500;
static const uint32_t DOUBLE_ALPHA_POST_STOP_ARMED_CS = 100;
static const uint16_t MAX_STATIC_COUNTDOWN_SECONDS = 999;

static const uint8_t MSG_TIMER_START   = 0x34;
static const uint8_t MSG_SHOT_DETECTED = 0x36;
static const uint8_t MSG_TIMER_STOP    = 0x18;

NimBLEClient*           timerClient       = nullptr;
bool                     timerConnected    = false;
bool                     connectInProgress = false;
NimBLEAdvertisedDevice*  pendingDevice     = nullptr;
bool                     sgSecondarySubscribed = false;
NimBLERemoteCharacteristic* doubleAlphaEventChar = nullptr;
uint32_t doubleAlphaLastPollAt = 0;

enum TimerProtocol { TIMER_SPECIALPIE, TIMER_SHOOTERS_GLOBAL, TIMER_DOUBLE_ALPHA, TIMER_AMG };
TimerProtocol timerProtocol = TIMER_SPECIALPIE;
TimerProtocol lastConnectedProtocol = TIMER_SPECIALPIE;

Preferences timerPreferences;
String savedTimerAddress;
uint8_t savedTimerAddressType = BLE_ADDR_PUBLIC;
bool hasSavedTimer = false;
bool connectedDuringRuntime = false;
uint32_t lastReconnectAttemptAt = 0;

void loadSavedTimer() {
  timerPreferences.begin("shotDisp", false);
  savedTimerAddress = timerPreferences.getString("timerMac", "");
  uint8_t savedProtocol = timerPreferences.getUChar("timerProto", TIMER_SPECIALPIE);
  savedTimerAddressType = timerPreferences.getUChar("timerType", BLE_ADDR_PUBLIC);
  hasSavedTimer = savedTimerAddress.length() > 0 && savedProtocol <= TIMER_AMG;
  if (hasSavedTimer) timerProtocol = static_cast<TimerProtocol>(savedProtocol);
}

void saveTimer(const NimBLEAddress& address, uint8_t addressType) {
  timerPreferences.putString("timerMac", address.toString().c_str());
  timerPreferences.putUChar("timerType", addressType);
  timerPreferences.putUChar("timerProto", static_cast<uint8_t>(timerProtocol));
  savedTimerAddress = address.toString().c_str();
  savedTimerAddressType = addressType;
  hasSavedTimer = true;
  lastConnectedProtocol = timerProtocol;
  connectedDuringRuntime = true;
  lastReconnectAttemptAt = millis();
}

enum DisplayState { DISP_IDLE, DISP_SCANNING, DISP_CONNECTED, DISP_FAILED, DISP_COUNTDOWN, DISP_STATIC_COUNTDOWN, DISP_RUNNING, DISP_STOPPED };

DisplayState displayState = DISP_IDLE;
bool stateChanged = true;
uint8_t curShotCount = 0;
float curShotElapsed = 0.0f;
uint32_t shotFlashUntil = 0;
uint16_t countdownDeciseconds = 0;
uint32_t countdownStartedAt = 0;
uint16_t staticCountdownSeconds = 0;
portMUX_TYPE displayStateMutex = portMUX_INITIALIZER_UNLOCKED;

struct DisplaySnapshot {
  DisplayState state;
  bool changed;
  uint8_t shotCount;
  float shotElapsed;
  uint32_t flashUntil;
  uint16_t countdownDeciseconds;
  uint32_t countdownStartedAt;
  uint16_t staticCountdownSeconds;
};

void setDisplayState(DisplayState state) {
  portENTER_CRITICAL(&displayStateMutex);
  displayState = state;
  stateChanged = true;
  portEXIT_CRITICAL(&displayStateMutex);
}

void startRunningDisplay() {
  portENTER_CRITICAL(&displayStateMutex);
  curShotCount = 0;
  curShotElapsed = 0.0f;
  displayState = DISP_RUNNING;
  stateChanged = true;
  portEXIT_CRITICAL(&displayStateMutex);
}

uint8_t updateShotDisplay(uint8_t shotCount, float elapsed) {
  uint32_t flashUntil = millis() + 200;
  portENTER_CRITICAL(&displayStateMutex);
  curShotCount = shotCount;
  curShotElapsed = elapsed;
  shotFlashUntil = flashUntil;
  displayState = DISP_RUNNING;
  uint8_t updatedShotCount = curShotCount;
  portEXIT_CRITICAL(&displayStateMutex);
  return updatedShotCount;
}

void startCountdownDisplay(uint16_t deciseconds) {
  uint32_t startedAt = millis();
  portENTER_CRITICAL(&displayStateMutex);
  countdownDeciseconds = deciseconds;
  countdownStartedAt = startedAt;
  displayState = DISP_COUNTDOWN;
  stateChanged = true;
  portEXIT_CRITICAL(&displayStateMutex);
}

void startSpecialPieTimerDisplay() {
  uint32_t startedAt = millis();
  portENTER_CRITICAL(&displayStateMutex);
  curShotCount = 0;
  curShotElapsed = 0.0f;
  if (staticCountdownSeconds > 0) {
    countdownDeciseconds = staticCountdownSeconds * 10;
    countdownStartedAt = startedAt;
    displayState = DISP_COUNTDOWN;
  } else {
    displayState = DISP_RUNNING;
  }
  stateChanged = true;
  portEXIT_CRITICAL(&displayStateMutex);
}

void adjustStaticCountdown(int16_t delta) {
  portENTER_CRITICAL(&displayStateMutex);
  if (delta > 0 && staticCountdownSeconds < MAX_STATIC_COUNTDOWN_SECONDS) {
    staticCountdownSeconds++;
  } else if (delta < 0 && staticCountdownSeconds > 0) {
    staticCountdownSeconds--;
  }
  displayState = staticCountdownSeconds == 0 ? DISP_CONNECTED : DISP_STATIC_COUNTDOWN;
  stateChanged = true;
  portEXIT_CRITICAL(&displayStateMutex);
}

DisplaySnapshot takeDisplaySnapshot() {
  portENTER_CRITICAL(&displayStateMutex);
  DisplaySnapshot snapshot = {
    displayState, stateChanged, curShotCount, curShotElapsed, shotFlashUntil,
    countdownDeciseconds, countdownStartedAt, staticCountdownSeconds
  };
  if (displayState != DISP_RUNNING && displayState != DISP_COUNTDOWN) stateChanged = false;
  portEXIT_CRITICAL(&displayStateMutex);
  return snapshot;
}

uint8_t borderWidth = 1; // thickness in pixels of the stopped-state frame
static const bool DEBUG_FONT_PREVIEW = false;

// Default GFX font advances by 6px/char (5px glyph + 1px gap) regardless of
// glyph ink, so use that instead of getTextBounds() ink-bounds for centering:
// ink bounds vary per digit (e.g. '1' vs '2'), which shifted the centering.
uint16_t textAdvanceWidth(const char* text, uint8_t size) {
  return strlen(text) * 6 * size;
}

// Bitmap fonts: one bit per column per row, most significant bit leftmost.
struct BitmapFont {
  const uint16_t (*rows)[7];  // rows[glyph][row]; glyphs 0-9 are digits, 10 is '#'
  uint8_t glyphCount;
  uint8_t width;   // columns per glyph
  uint8_t gap;     // unscaled px between neighbouring digits
  uint8_t xScale;  // px per column
  uint8_t yScale;  // px per row
};

// font1: old 5-column font, drawn 1:1 for the shot counter.
static const uint16_t font1Digits[11][7] = {
  {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},  // 0
  {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},  // 1
  {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},  // 2
  {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},  // 3
  {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},  // 4
  {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},  // 5
  {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E},  // 6
  {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},  // 7
  {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},  // 8
  {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},  // 9
  {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}   // #
};

// font2: 9-column font with 2 px strokes and a slashed zero, drawn 1 px wide x 2 px tall for the timer.
static const uint16_t font2Digits[10][7] = {
  {0x0FE, 0x18F, 0x19B, 0x1B3, 0x1E3, 0x1C3, 0x0FE},  // 0
  {0x018, 0x078, 0x018, 0x018, 0x018, 0x018, 0x07E},  // 1
  {0x0FE, 0x183, 0x003, 0x01E, 0x078, 0x1C0, 0x1FF},  // 2
  {0x0FE, 0x003, 0x003, 0x03E, 0x003, 0x003, 0x0FE},  // 3
  {0x006, 0x01E, 0x066, 0x186, 0x1FF, 0x006, 0x006},  // 4
  {0x1FF, 0x180, 0x1FE, 0x003, 0x003, 0x183, 0x0FE},  // 5
  {0x0FE, 0x180, 0x180, 0x1FE, 0x183, 0x183, 0x0FE},  // 6
  {0x1FF, 0x003, 0x006, 0x00C, 0x018, 0x030, 0x030},  // 7
  {0x0FE, 0x183, 0x183, 0x0FE, 0x183, 0x183, 0x0FE},  // 8
  {0x0FE, 0x183, 0x183, 0x0FF, 0x003, 0x003, 0x0FE}   // 9
};

static const BitmapFont FONT1 = {font1Digits, 11, 5, 1, 1, 1};
static const BitmapFont FONT2 = {font2Digits, 10, 9, 2, 1, 2};

static int8_t compactGlyphIndex(const BitmapFont& font, char value) {
  int8_t index = -1;
  if (value >= '0' && value <= '9') index = value - '0';
  else if (value == '#') index = 10;
  return index < font.glyphCount ? index : -1;
}

// Digits are separated by a gap; '.' and ' ' carry their own spacing.
static uint8_t compactAdvance(const BitmapFont& font, const char* text) {
  if (*text == '.') return 2 * font.yScale;
  if (*text == ' ') return font.width * font.xScale + font.gap;
  if (compactGlyphIndex(font, *text) < 0) return 0;
  return font.width * font.xScale + (compactGlyphIndex(font, *(text + 1)) >= 0 ? font.gap : 0);
}

uint8_t compactTimeWidth(const BitmapFont& font, const char* text) {
  uint8_t width = 0;
  for (; *text != '\0'; text++) width += compactAdvance(font, text);
  return width;
}

int16_t compactDecimalOffset(const BitmapFont& font, const char* text) {
  int16_t offset = 0;
  for (; *text != '\0'; text++) {
    if (*text == '.') return offset + font.yScale / 2;
    offset += compactAdvance(font, text);
  }
  return 0;
}

void drawCompactTime(const BitmapFont& font, const char* text, int16_t x, int16_t y, uint16_t color) {
  for (; *text != '\0'; text++) {
    const int8_t index = compactGlyphIndex(font, *text);
    if (*text == '.') {
      matrix.fillRect(x + font.yScale / 2, y + 6 * font.yScale, font.yScale, font.yScale, color);
    } else if (index >= 0) {
      for (uint8_t row = 0; row < 7; row++) {
        for (uint8_t column = 0; column < font.width; column++) {
          if (font.rows[index][row] & (1 << (font.width - 1 - column))) {
            matrix.fillRect(x + column * font.xScale, y + row * font.yScale,
                            font.xScale, font.yScale, color);
          }
        }
      }
    }
    x += compactAdvance(font, text);
  }
}

void showMessage(const char* msg, const RgbColor& color) {
  matrix.fillScreen(0);
  matrix.setTextSize(2);
  matrix.setTextColor(toColor565(color));
  uint16_t w = textAdvanceWidth(msg, 2);
  matrix.setCursor((matrix.width() - w + 1) / 2, (matrix.height() - 7 * 2) / 2);
  matrix.print(msg);
  matrix.show();
}

void showRunning(uint8_t shotCount, float elapsed, bool flash, uint16_t frameColor = 0) {
  matrix.fillScreen(0);

  char shotBuf[8];
  snprintf(shotBuf, sizeof(shotBuf), "#%u", shotCount);
  uint16_t shotW = compactTimeWidth(FONT1, shotBuf) + FONT1.gap;
  drawCompactTime(FONT1, shotBuf, (matrix.width() - shotW + 1) / 2, 2, toColor565(COLOR_COUNTER));

  char timeBuf[8];
  snprintf(timeBuf, sizeof(timeBuf), "%6.2f", elapsed);
  uint16_t timeW = compactTimeWidth(FONT2, timeBuf);
  int16_t timeX = matrix.width() - timeW - 4;
  drawCompactTime(FONT2, timeBuf, timeX, 14, toColor565(flash ? COLOR_TIME_FLASH : COLOR_TIME));

  if (frameColor != 0) {
    for (uint8_t i = 0; i < borderWidth; i++) {
      matrix.drawRect(i, i, matrix.width() - 2 * i, matrix.height() - 2 * i, frameColor);
    }
  }

  matrix.show();
}

void showCountdown(float remaining) {
  matrix.fillScreen(0);
  // 0.05 s is where "%.1f" below starts printing 0.0.
  if (remaining >= 0.05f) {
    matrix.setTextSize(1);
    matrix.setTextColor(toColor565(COLOR_COUNTER));
    matrix.setCursor((matrix.width() - textAdvanceWidth("READY", 1) + 1) / 2, 2);
    matrix.print("READY");
  }

  char timeBuf[8];
  snprintf(timeBuf, sizeof(timeBuf), "%.1f", remaining);
  matrix.setTextSize(1);
  int16_t timerX = matrix.width() - compactTimeWidth(FONT2, "999.99") - 4;
  int16_t timerDecimalX = timerX + compactDecimalOffset(FONT2, "999.99");
  int16_t countdownX = timerDecimalX - compactDecimalOffset(FONT2, timeBuf);
  drawCompactTime(FONT2, timeBuf, countdownX, 14,
                  toColor565(COLOR_COUNTDOWN));
  matrix.show();
}

void handleSpecialPieFrame(uint8_t* data, size_t length) {
  if (length < 4 || data[0] != 0xF8 || data[1] != 0xF9) {
    Serial.println("[BLE] malformed SpecialPie frame, ignoring");
    return;
  }

  switch (data[2]) {
    case MSG_TIMER_START:
      if (length >= 6) {
        Serial.printf("[BLE] TIMER START  start_count=%u\n", data[3]);
        startSpecialPieTimerDisplay();
      }
      break;
    case MSG_SHOT_DETECTED:
      if (length >= 10) {
        uint16_t seconds = (data[3] << 8) | data[4];
        float elapsed = seconds + data[5] / 100.0f;
        Serial.printf("[BLE] SHOT #%u  %.2fs  (start_count=%u)\n", data[6], elapsed, data[7]);
        updateShotDisplay(data[6], elapsed);
      }
      break;
    case MSG_TIMER_STOP:
      Serial.println("[BLE] TIMER STOP");
      setDisplayState(DISP_STOPPED);
      break;
    default:
      Serial.printf("[BLE] unknown SpecialPie message type 0x%02X\n", data[2]);
      break;
  }
}

void handleShootersGlobalFrame(uint8_t* data, size_t length) {
  if (length < 2 || data[0] != 0xFF) {
    Serial.println("[BLE] malformed Shooters Global frame, ignoring");
    return;
  }

  switch (data[1]) {
    case 0x00:
      if (length >= 9) {
        Serial.printf("[BLE] COUNTDOWN %.1fs\n", data[8] / 10.0f);
        startCountdownDisplay(data[8]);
      }
      break;
    case 0x24:
      Serial.println("[BLE] TIMER START");
      startRunningDisplay();
      break;
    case 0x04:
      if (length >= 8 && !sgSecondarySubscribed) {
        uint16_t milliseconds = (data[4] << 8) | data[5];
        float elapsed = milliseconds / 1000.0f;
        uint32_t flashUntil = millis() + 200;
        uint8_t shotCount;
        portENTER_CRITICAL(&displayStateMutex);
        shotCount = ++curShotCount;
        curShotElapsed = elapsed;
        shotFlashUntil = flashUntil;
        portEXIT_CRITICAL(&displayStateMutex);
        Serial.printf("[BLE] SHOT #%u  %.2fs\n", shotCount, elapsed);
      }
      break;
    case 0x01:
      Serial.println("[BLE] TIMER STOP");
      setDisplayState(DISP_STOPPED);
      break;
    default:
      Serial.printf("[BLE] unknown Shooters Global message type 0x%02X\n", data[1]);
      break;
  }
}

void handleShootersGlobalRichFrame(uint8_t* data, size_t length) {
  if (length != 12 || data[0] != 0x0B || data[1] != 0x04) {
    Serial.println("[BLE] malformed Shooters Global rich frame, ignoring");
    return;
  }

  uint16_t milliseconds = (data[10] << 8) | data[11];
  float elapsed = milliseconds / 1000.0f;
  updateShotDisplay(data[7], elapsed);
  Serial.printf("[BLE] SHOT #%u  %.2fs\n", data[7], elapsed);
}

uint16_t crc16Xmodem(const uint8_t* data, size_t length) {
  uint16_t crc = 0;
  while (length-- > 0) {
    crc ^= static_cast<uint16_t>(*data++) << 8;
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1;
    }
  }
  return crc;
}

bool sendDoubleAlphaRequest(const uint8_t* request, size_t length) {
  if (doubleAlphaEventChar == nullptr) return false;
  uint8_t frame[20];
  if (length + 2 > sizeof(frame)) return false;
  memcpy(frame, request, length);
  uint16_t crc = crc16Xmodem(frame, length);
  frame[length] = crc & 0xFF;
  frame[length + 1] = crc >> 8;
  return doubleAlphaEventChar->writeValue(frame, length + 2, true);
}

uint32_t readLittleEndian(const uint8_t* data, size_t length) {
  uint32_t value = 0;
  for (size_t index = 0; index < length && index < sizeof(value); index++) {
    value |= static_cast<uint32_t>(data[index]) << (index * 8);
  }
  return value;
}

void handleDoubleAlphaFrame(uint8_t* data, size_t length) {
  if (length < 3) {
    Serial.println("[BLE] malformed Double Alpha frame, ignoring");
    return;
  }

  size_t offset = 1;
  size_t payloadEnd = length - 2;
  uint8_t eventId = 0;
  uint32_t eventUptime = 0;
  uint8_t shotCount = 0;
  float shotElapsed = 0.0f;
  bool hasSessionEvent = false;
  bool hasShotEvent = false;

  while (offset + 2 <= payloadEnd) {
    uint8_t tag = data[offset++];
    uint8_t valueLength = data[offset++];
    if (offset + valueLength > payloadEnd) {
      Serial.println("[BLE] malformed Double Alpha TLV, ignoring");
      return;
    }
    const uint8_t* value = data + offset;
    if (data[0] == 0x1F && tag == 0x0D && valueLength >= 9) {
      eventId = value[0];
      eventUptime = readLittleEndian(value + 1, 4);
      shotCount = static_cast<uint8_t>(readLittleEndian(value + 7, 2));
      hasSessionEvent = true;
    } else if (data[0] == 0x1F && tag == 0x01 && valueLength > 0) {
      shotCount = static_cast<uint8_t>(readLittleEndian(value, valueLength));
    } else if (data[0] == 0x1F && tag == 0x05 && valueLength >= 3) {
      shotElapsed = readLittleEndian(value, 3) / 100.0f;
      hasShotEvent = true;
    }
    offset += valueLength;
  }

  if (hasSessionEvent) {
    static bool hasStopUptime = false;
    static uint32_t stopUptime = 0;
    if (eventId == 0x01) {
      // The timer also sends ARMED right after STOP for the next string; that is not a start.
      if (hasStopUptime && eventUptime - stopUptime <= DOUBLE_ALPHA_POST_STOP_ARMED_CS) {
        Serial.println("[BLE] ARMED after STOP, ignoring");
      } else {
        Serial.println("[BLE] TIMER ARMED");
        startSpecialPieTimerDisplay();
      }
    } else if (eventId == 0x02) {
      Serial.println("[BLE] TIMER START");
      startRunningDisplay();
    } else if (eventId == 0x03) {
      Serial.println("[BLE] TIMER MUTE");
      setDisplayState(DISP_STOPPED);
    } else if (eventId == 0x04) {
      Serial.println("[BLE] TIMER UNMUTE");
      setDisplayState(DISP_RUNNING);
    } else if (eventId == 0x05) {
      Serial.printf("[BLE] TIMER STOP  shots=%u\n", shotCount);
      hasStopUptime = true;
      stopUptime = eventUptime;
      setDisplayState(DISP_STOPPED);
    }
  } else if (hasShotEvent) {
    Serial.printf("[BLE] SHOT #%u  %.2fs\n", shotCount, shotElapsed);
    updateShotDisplay(shotCount, shotElapsed);
  }
}

void handleAmgFrame(uint8_t* data, size_t length) {
  if (length < 2 || data[0] != 0x01) {
    Serial.println("[BLE] malformed AMG frame, ignoring");
    return;
  }

  switch (data[1]) {
    case 0x05:
      Serial.println("[BLE] TIMER START");
      startRunningDisplay();
      break;
    case 0x03:
      if (length >= 6) {
        float elapsed = ((data[4] << 8) | data[5]) / 100.0f;
        Serial.printf("[BLE] SHOT #%u  %.2fs\n", data[2], elapsed);
        updateShotDisplay(data[2], elapsed);
      }
      break;
    case 0x08:
      Serial.println("[BLE] TIMER STOP");
      setDisplayState(DISP_STOPPED);
      break;
    default:
      Serial.printf("[BLE] unknown AMG message type 0x%02X\n", data[1]);
      break;
  }
}

void notifyCallback(NimBLERemoteCharacteristic* chr, uint8_t* data, size_t length, bool isNotify) {
  Serial.print("[BLE] notify: ");
  for (size_t i = 0; i < length; i++) {
    if (data[i] < 0x10) Serial.print('0');
    Serial.print(data[i], HEX);
    Serial.print(' ');
  }
  Serial.println();

  if (timerProtocol == TIMER_SPECIALPIE) handleSpecialPieFrame(data, length);
  else if (timerProtocol == TIMER_SHOOTERS_GLOBAL) {
    if (data[0] == 0xFF) handleShootersGlobalFrame(data, length);
    else handleShootersGlobalRichFrame(data, length);
  } else if (timerProtocol == TIMER_AMG) handleAmgFrame(data, length);
  else handleDoubleAlphaFrame(data, length);
}

class TimerClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient* client, int reason) override {
    Serial.printf("[BLE] disconnected from timer (reason=%d)\n", reason);
    timerConnected = false;
    setDisplayState(DISP_IDLE);
  }
};

bool connectToTimer(const NimBLEAddress& address, uint8_t addressType, int rssi) {
  Serial.print("[BLE] connecting to ");
  Serial.print(address.toString().c_str());
  Serial.printf(" (addr type=%d, rssi=%d)\n", addressType, rssi);

  if (timerClient == nullptr) {
    timerClient = NimBLEDevice::createClient();
    if (timerClient == nullptr) {
      Serial.println("[BLE] failed to create client");
      setDisplayState(DISP_FAILED);
      return false;
    }
    timerClient->setClientCallbacks(new TimerClientCallbacks(), true);
    timerClient->setConnectTimeout(DIRECT_CONNECT_TIMEOUT_MS);
  }

  if (!timerClient->connect(address)) {
    Serial.println("[BLE] connect() failed");
    setDisplayState(DISP_FAILED);
    return false;
  }
  Serial.println("[BLE] connect() succeeded");

  if (timerProtocol == TIMER_SHOOTERS_GLOBAL && !timerClient->secureConnection(60000)) {
    Serial.println("[BLE] pairing failed");
    timerClient->disconnect();
    setDisplayState(DISP_FAILED);
    return false;
  }

  NimBLERemoteService* infoService = timerClient->getService(UUID_SERVICE_INFO);
  if (infoService != nullptr) {
    NimBLERemoteCharacteristic* fwChar = infoService->getCharacteristic(UUID_CHAR_FIRMWARE);
    if (fwChar != nullptr && fwChar->canRead()) {
      std::string fw = fwChar->readValue();
      Serial.print("[BLE] firmware: ");
      Serial.println(fw.size() > 2 ? fw.substr(2).c_str() : fw.c_str());
    }
  }

  NimBLEUUID eventsServiceUuid = UUID_SPECIALPIE_SERVICE_EVENTS;
  NimBLEUUID notifyCharUuid = UUID_SPECIALPIE_CHAR_NOTIFY;
  if (timerProtocol == TIMER_SHOOTERS_GLOBAL) {
    eventsServiceUuid = UUID_SG_SERVICE_EVENTS;
    notifyCharUuid = UUID_SG_CHAR_NOTIFY;
  } else if (timerProtocol == TIMER_DOUBLE_ALPHA) {
    eventsServiceUuid = UUID_DA_SERVICE_EVENTS;
    notifyCharUuid = UUID_DA_CHAR_EVENTS;
  } else if (timerProtocol == TIMER_AMG) {
    eventsServiceUuid = UUID_AMG_SERVICE_UART;
    notifyCharUuid = UUID_AMG_CHAR_UART_TX;
  }
  NimBLERemoteService* eventsService = timerClient->getService(eventsServiceUuid);
  if (eventsService == nullptr) {
    Serial.println("[BLE] events service not found");
    timerClient->disconnect();
    setDisplayState(DISP_FAILED);
    return false;
  }

  NimBLERemoteCharacteristic* notifyChar = eventsService->getCharacteristic(notifyCharUuid);
  bool supportsEvents = timerProtocol == TIMER_DOUBLE_ALPHA ? notifyChar != nullptr && notifyChar->canIndicate()
                                                              : notifyChar != nullptr && notifyChar->canNotify();
  if (!supportsEvents) {
    Serial.println("[BLE] notify characteristic not found");
    timerClient->disconnect();
    setDisplayState(DISP_FAILED);
    return false;
  }

  bool subscribed = timerProtocol == TIMER_DOUBLE_ALPHA
    ? notifyChar->subscribe(false, notifyCallback) : notifyChar->subscribe(true, notifyCallback);
  if (!subscribed) {
    Serial.println("[BLE] event subscription failed");
    timerClient->disconnect();
    setDisplayState(DISP_FAILED);
    return false;
  }
  sgSecondarySubscribed = false;
  doubleAlphaEventChar = nullptr;
  if (timerProtocol == TIMER_SHOOTERS_GLOBAL) {
    NimBLERemoteService* richEventsService = timerClient->getService(UUID_SG_SERVICE_RICH_EVENTS);
    NimBLERemoteCharacteristic* richNotifyChar = richEventsService == nullptr
      ? nullptr : richEventsService->getCharacteristic(UUID_SG_CHAR_RICH_NOTIFY);
    if (richNotifyChar != nullptr && richNotifyChar->canNotify()) {
      sgSecondarySubscribed = richNotifyChar->subscribe(true, notifyCallback);
      Serial.printf("[BLE] rich shot stream %s\n", sgSecondarySubscribed ? "subscribed" : "unavailable");
    }
  } else if (timerProtocol == TIMER_DOUBLE_ALPHA) {
    doubleAlphaEventChar = notifyChar;
    const uint8_t hello[] = {0x20, 0x70, 0x01, 0x0B};
    if (!sendDoubleAlphaRequest(hello, sizeof(hello))) {
      Serial.println("[BLE] Double Alpha hello failed");
      timerClient->disconnect();
      setDisplayState(DISP_FAILED);
      return false;
    }
    doubleAlphaLastPollAt = 0;
    Serial.println("[BLE] Double Alpha hello sent");
    delay(100);
    const uint8_t stopCommand[] = {0x17, 0x0F, 0x01, 0x03};
    sendDoubleAlphaRequest(stopCommand, sizeof(stopCommand));
    Serial.println("[BLE] Double Alpha stop sent");
  }
  Serial.println("[BLE] subscribed to shot timer events");
  saveTimer(address, addressType);
  setDisplayState(DISP_CONNECTED);
  return true;
}

class TimerScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* device) override {
    if (!device->haveName()) return;
    String name(device->getName().c_str());
    if (name.indexOf(SPECIALPIE_NAME_PREFIX) >= 0) timerProtocol = TIMER_SPECIALPIE;
    else if (name.indexOf(SHOOTERS_GLOBAL_NAME_PREFIX) >= 0) timerProtocol = TIMER_SHOOTERS_GLOBAL;
    else if (name.startsWith(DOUBLE_ALPHA_NAME_PREFIX)) timerProtocol = TIMER_DOUBLE_ALPHA;
    else if (name.startsWith(AMG_NAME_PREFIX)) timerProtocol = TIMER_AMG;
    else return;

    Serial.print("[BLE] found timer: ");
    Serial.println(device->getName().c_str());

    NimBLEDevice::getScan()->stop();
    // Connecting must not happen inside the BLE scan task callback; hand off to loop().
    if (pendingDevice != nullptr) delete pendingDevice;
    pendingDevice = new NimBLEAdvertisedDevice(*device);
  }
};

void startTimerScan() {
  Serial.println("[BLE] scanning for shot timer...");
  connectInProgress = true;
  setDisplayState(DISP_SCANNING);
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(new TimerScanCallbacks());
  scan->setActiveScan(true);
  scan->start(10000, false);
}

// Splash glyphs: '#' is a lit pixel, one string per row; glyph width is the length of row 0.
template <size_t Rows>
struct SplashGlyph {
  char ch;
  const char* rows[Rows];
};

// Title font: 13 rows (ascender 3, x-height 7, descender 3), 2 px strokes.
static const SplashGlyph<13> TITLE_GLYPHS[] = {
  {'s', {".......", ".......", ".......", ".#####.", "##...##", "##.....", ".#####.", ".....##", "##...##", ".#####.", ".......", ".......", "......."}},
  {'h', {"##.....", "##.....", "##.....", "##.###.", "###..##", "##...##", "##...##", "##...##", "##...##", "##...##", ".......", ".......", "......."}},
  {'o', {".......", ".......", ".......", ".#####.", "##...##", "##...##", "##...##", "##...##", "##...##", ".#####.", ".......", ".......", "......."}},
  {'t', {".....", ".##..", ".##..", "#####", ".##..", ".##..", ".##..", ".##..", ".##.#", "..###", ".....", ".....", "....."}},
  {'D', {"######..", "##...##.", "##....##", "##....##", "##....##", "##....##", "##....##", "##....##", "##...##.", "######..", "........", "........", "........"}},
  {'i', {"##", "##", "..", "##", "##", "##", "##", "##", "##", "##", "..", "..", ".."}},
  {'p', {".......", ".......", ".......", "######.", "##...##", "##...##", "##...##", "##...##", "##...##", "######.", "##.....", "##.....", "##....."}},
};

// Credit font: 6 rows, 3 px wide.
static const SplashGlyph<6> CREDIT_GLYPHS[] = {
  {'b', {"#..", "#..", "##.", "#.#", "##.", "..."}},
  {'y', {"...", "#.#", "#.#", ".##", "..#", "##."}},
  {' ', {"..", "..", "..", "..", "..", ".."}},
  {'C', {".##", "#..", "#..", "#..", ".##", "..."}},
  {'.', {".", ".", ".", ".", "#", "."}},
  {'D', {"##.", "#.#", "#.#", "#.#", "##.", "..."}},
  {'e', {"...", ".##", "###", "#..", ".##", "..."}},
  {'u', {"...", "#.#", "#.#", "#.#", "###", "..."}},
  {'s', {"...", ".##", "##.", ".##", "##.", "..."}},
  {'n', {"...", "##.", "#.#", "#.#", "#.#", "..."}},
};

template <size_t Rows, size_t Count>
const SplashGlyph<Rows>* findSplashGlyph(const SplashGlyph<Rows> (&glyphs)[Count], char ch) {
  for (size_t i = 0; i < Count; i++) {
    if (glyphs[i].ch == ch) return &glyphs[i];
  }
  return nullptr;
}

template <size_t Rows, size_t Count>
int16_t splashTextWidth(const SplashGlyph<Rows> (&glyphs)[Count], const char* text) {
  int16_t width = 0;
  for (; *text != '\0'; text++) {
    const SplashGlyph<Rows>* glyph = findSplashGlyph(glyphs, *text);
    if (glyph != nullptr) width += strlen(glyph->rows[0]) + 1;
  }
  return width > 0 ? width - 1 : 0;
}

template <size_t Rows, size_t Count>
void drawSplashText(const SplashGlyph<Rows> (&glyphs)[Count], const char* text,
                    int16_t x, int16_t y, uint16_t color) {
  for (; *text != '\0'; text++) {
    const SplashGlyph<Rows>* glyph = findSplashGlyph(glyphs, *text);
    if (glyph == nullptr) continue;
    for (size_t row = 0; row < Rows; row++) {
      for (size_t column = 0; glyph->rows[row][column] != '\0'; column++) {
        if (glyph->rows[row][column] == '#') matrix.drawPixel(x + column, y + row, color);
      }
    }
    x += strlen(glyph->rows[0]) + 1;
  }
}

void showSplash() {
  matrix.fillScreen(0);
  const char* title = "shotDisp";
  const char* credit = "by C. Deussen";
  drawSplashText(TITLE_GLYPHS, title,
                 (matrix.width() - splashTextWidth(TITLE_GLYPHS, title)) / 2, 5, toColor565(COLOR_IDLE));
  drawSplashText(CREDIT_GLYPHS, credit,
                 (matrix.width() - splashTextWidth(CREDIT_GLYPHS, credit)) / 2, 22, toColor565(COLOR_COUNTER));
  matrix.show();
}

void setup(void) {
  Serial.begin(115200);

  pinMode(PIN_BUTTON_UP, INPUT_PULLUP);
  pinMode(PIN_BUTTON_DOWN, INPUT_PULLUP);

  // Initialize matrix...
  ProtomatterStatus status = matrix.begin();
  Serial.print("Protomatter begin() status: ");
  Serial.println((int)status);
  if(status != PROTOMATTER_OK) {
    for(;;);
  }
  matrix.setTextWrap(false); // clip instead of wrapping to a second line when text is too wide
  showSplash();
  delay(2000);
  matrix.show();

  NimBLEDevice::init("shotDisp");
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setSecurityAuth(true, false, true);
  loadSavedTimer();
  if (hasSavedTimer) {
    Serial.printf("[BLE] trying saved timer %s\n", savedTimerAddress.c_str());
    connectInProgress = true;
    setDisplayState(DISP_SCANNING);
    showMessage("SCAN", COLOR_SCANNING);
    NimBLEAddress savedAddress(savedTimerAddress.c_str(), savedTimerAddressType);
    timerConnected = connectToTimer(savedAddress, savedTimerAddressType, 0);
    connectInProgress = false;
  } else {
    showMessage("IDLE", COLOR_IDLE);
  }
}

void loop(void) {
  if (DEBUG_FONT_PREVIEW) {
    static const float previewTimes[] = {1.03f, 45.67f, 892.19f};
    uint8_t previewIndex = (millis() / 1000) % 3;
    showRunning(previewIndex + 1, previewTimes[previewIndex], false);
    delay(20);
    return;
  }

  static bool lastButtonState = HIGH;
  static bool lastDownButtonState = HIGH;
  bool buttonState = digitalRead(PIN_BUTTON_UP);
  bool downButtonState = digitalRead(PIN_BUTTON_DOWN);
  bool usesStaticCountdown = timerProtocol == TIMER_SPECIALPIE || timerProtocol == TIMER_DOUBLE_ALPHA;

  if (lastButtonState == HIGH && buttonState == LOW && !timerConnected && !connectInProgress) {
    Serial.println("[BTN] Up pressed, starting BLE scan");
    startTimerScan();
  } else if (lastButtonState == HIGH && buttonState == LOW && timerConnected &&
             usesStaticCountdown) {
    adjustStaticCountdown(1);
  }
  if (lastDownButtonState == HIGH && downButtonState == LOW && timerConnected &&
      usesStaticCountdown) {
    adjustStaticCountdown(-1);
  }
  lastButtonState = buttonState;
  lastDownButtonState = downButtonState;

  if (pendingDevice != nullptr) {
    timerConnected = connectToTimer(
      pendingDevice->getAddress(), pendingDevice->getAddressType(), pendingDevice->getRSSI());
    delete pendingDevice;
    pendingDevice = nullptr;
    connectInProgress = false;
  }

  if (timerConnected && timerProtocol == TIMER_DOUBLE_ALPHA &&
      millis() - doubleAlphaLastPollAt >= DOUBLE_ALPHA_POLL_INTERVAL_MS) {
    const uint8_t statusPoll[] = {0x15};
    if (sendDoubleAlphaRequest(statusPoll, sizeof(statusPoll))) {
      doubleAlphaLastPollAt = millis();
    }
  }

  DisplaySnapshot display = takeDisplaySnapshot();
  if (display.state == DISP_IDLE && connectedDuringRuntime &&
      !timerConnected && !connectInProgress &&
      millis() - lastReconnectAttemptAt >= RECONNECT_INTERVAL_MS) {
    Serial.printf("[BLE] reconnecting to %s\n", savedTimerAddress.c_str());
    connectInProgress = true;
    timerProtocol = lastConnectedProtocol;
    setDisplayState(DISP_SCANNING);
    showMessage("SCAN", COLOR_SCANNING);
    NimBLEAddress savedAddress(savedTimerAddress.c_str(), savedTimerAddressType);
    timerConnected = connectToTimer(savedAddress, savedTimerAddressType, 0);
    lastReconnectAttemptAt = millis();
    connectInProgress = false;
    if (!timerConnected) setDisplayState(DISP_IDLE);
    display = takeDisplaySnapshot();
  }
  if (display.state == DISP_RUNNING) {
    // Only device-reported seconds/shot number are shown; no local clock,
    // since the timer's start-delay countdown would desync a millis()-based one.
    showRunning(display.shotCount, display.shotElapsed, millis() < display.flashUntil);
  } else if (display.state == DISP_STATIC_COUNTDOWN) {
    showCountdown(display.staticCountdownSeconds);
  } else if (display.state == DISP_COUNTDOWN) {
    float elapsed = (millis() - display.countdownStartedAt) / 1000.0f;
    float remaining = display.countdownDeciseconds / 10.0f - elapsed;
    showCountdown(remaining > 0.0f ? remaining : 0.0f);
  } else if (display.changed) {
    switch (display.state) {
      case DISP_IDLE:      showMessage("IDLE", COLOR_IDLE); break;
      case DISP_SCANNING:  showMessage("SCAN", COLOR_SCANNING); break;
      case DISP_CONNECTED: showMessage("CONN", COLOR_CONNECTED); break;
      case DISP_FAILED:    showMessage("FAIL", COLOR_FAILED); break;
      case DISP_STOPPED:
        // Keep the last running frame as-is, just add a red border.
        showRunning(display.shotCount, display.shotElapsed, false, toColor565(COLOR_STOPPED_BORDER));
        break;
      default: break;
    }
  }

  delay(20); // simple debounce
}
