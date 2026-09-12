#include <Arduino.h>
#include <Adafruit_Protomatter.h>
#include <NimBLEDevice.h>

// Pins for Adafruit MatrixPortal S3
uint8_t rgbPins[]  = {42, 41, 40, 38, 39, 37};
uint8_t addrPins[] = {45, 36, 48, 35, 21};
uint8_t clockPin   = 2;
uint8_t latchPin   = 47;
uint8_t oePin      = 14;

Adafruit_Protomatter matrix(
  64, 4, 1, rgbPins, 4, addrPins, clockPin, latchPin, oePin, false);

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

static const uint8_t MSG_TIMER_START   = 0x34;
static const uint8_t MSG_SHOT_DETECTED = 0x36;
static const uint8_t MSG_TIMER_STOP    = 0x18;

NimBLEClient*           timerClient       = nullptr;
bool                     timerConnected    = false;
bool                     connectInProgress = false;
NimBLEAdvertisedDevice*  pendingDevice     = nullptr;
bool                     sgSecondarySubscribed = false;

enum TimerProtocol { TIMER_SPECIALPIE, TIMER_SHOOTERS_GLOBAL };
TimerProtocol timerProtocol = TIMER_SPECIALPIE;

enum DisplayState { DISP_IDLE, DISP_SCANNING, DISP_CONNECTED, DISP_FAILED, DISP_COUNTDOWN, DISP_RUNNING, DISP_STOPPED };

// Set from loop() (safe to touch the matrix) and from the BLE task (flags/data only).
volatile DisplayState displayState  = DISP_IDLE;
volatile bool          stateChanged  = true;
volatile uint8_t       curShotCount   = 0;
volatile float         curShotElapsed = 0.0f;
volatile uint32_t      shotFlashUntil = 0;
volatile uint8_t       countdownDeciseconds = 0;
volatile uint32_t      countdownStartedAt   = 0;

uint8_t borderWidth = 1; // thickness in pixels of the stopped-state frame

// Default GFX font advances by 6px/char (5px glyph + 1px gap) regardless of
// glyph ink, so use that instead of getTextBounds() ink-bounds for centering:
// ink bounds vary per digit (e.g. '1' vs '2'), which shifted the centering.
uint16_t textAdvanceWidth(const char* text, uint8_t size) {
  return strlen(text) * 6 * size;
}

void showMessage(const char* msg, uint16_t color) {
  matrix.fillScreen(0);
  matrix.setTextSize(2);
  matrix.setTextColor(color);
  uint16_t w = textAdvanceWidth(msg, 2);
  matrix.setCursor((matrix.width() - w + 1) / 2, (matrix.height() - 7 * 2) / 2);
  matrix.print(msg);
  matrix.show();
}

void showRunning(uint8_t shotCount, float elapsed, bool flash, uint16_t frameColor = 0) {
  matrix.fillScreen(0);

  char shotBuf[8];
  snprintf(shotBuf, sizeof(shotBuf), "#%u", shotCount);
  matrix.setTextSize(1);
  matrix.setTextColor(matrix.color565(255, 255, 255));
  uint16_t shotW = textAdvanceWidth(shotBuf, 1);
  matrix.setCursor((matrix.width() - shotW + 1) / 2, 2);
  matrix.print(shotBuf);

  char timeBuf[8];
  snprintf(timeBuf, sizeof(timeBuf), "%.2f", elapsed);
  matrix.setTextSize(2);
  matrix.setTextColor(flash ? matrix.color565(255, 0, 0) : matrix.color565(0, 255, 0));
  uint16_t timeW = textAdvanceWidth(timeBuf, 2);
  int16_t timeX = (matrix.width() - timeW + 1) / 2;
  // Visual nudge: two-digit-second times (20.00-99.99) look off-center by 1px otherwise.
  if (elapsed >= 20.0f && elapsed < 100.0f) timeX += 1;
  matrix.setCursor(timeX, 14);
  matrix.print(timeBuf);

  if (frameColor != 0) {
    for (uint8_t i = 0; i < borderWidth; i++) {
      matrix.drawRect(i, i, matrix.width() - 2 * i, matrix.height() - 2 * i, frameColor);
    }
  }

  matrix.show();
}

void showCountdown(float remaining) {
  matrix.fillScreen(0);
  matrix.setTextSize(1);
  matrix.setTextColor(matrix.color565(255, 255, 255));
  matrix.setCursor((matrix.width() - textAdvanceWidth("READY", 1) + 1) / 2, 2);
  matrix.print("READY");

  char timeBuf[8];
  snprintf(timeBuf, sizeof(timeBuf), "%.1f", remaining);
  matrix.setTextSize(2);
  matrix.setTextColor(matrix.color565(255, 255, 0));
  matrix.setCursor((matrix.width() - textAdvanceWidth(timeBuf, 2) + 1) / 2, 14);
  matrix.print(timeBuf);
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
        curShotCount   = 0;
        curShotElapsed = 0.0f;
        displayState   = DISP_RUNNING;
        stateChanged   = true;
      }
      break;
    case MSG_SHOT_DETECTED:
      if (length >= 10) {
        uint16_t seconds = (data[3] << 8) | data[4];
        float elapsed = seconds + data[5] / 100.0f;
        Serial.printf("[BLE] SHOT #%u  %.2fs  (start_count=%u)\n", data[6], elapsed, data[7]);
        curShotCount   = data[6];
        curShotElapsed = elapsed;
        shotFlashUntil = millis() + 200;
      }
      break;
    case MSG_TIMER_STOP:
      Serial.println("[BLE] TIMER STOP");
      displayState = DISP_STOPPED;
      stateChanged = true;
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
        countdownDeciseconds = data[8];
        countdownStartedAt = millis();
        Serial.printf("[BLE] COUNTDOWN %.1fs\n", countdownDeciseconds / 10.0f);
        displayState = DISP_COUNTDOWN;
        stateChanged = true;
      }
      break;
    case 0x24:
      Serial.println("[BLE] TIMER START");
      curShotCount = 0;
      curShotElapsed = 0.0f;
      displayState = DISP_RUNNING;
      stateChanged = true;
      break;
    case 0x04:
      if (length >= 8 && !sgSecondarySubscribed) {
        uint16_t milliseconds = (data[4] << 8) | data[5];
        curShotCount++;
        curShotElapsed = milliseconds / 1000.0f;
        shotFlashUntil = millis() + 200;
        Serial.printf("[BLE] SHOT #%u  %.2fs\n", curShotCount, curShotElapsed);
      }
      break;
    case 0x01:
      Serial.println("[BLE] TIMER STOP");
      displayState = DISP_STOPPED;
      stateChanged = true;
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
  curShotCount = data[7];
  curShotElapsed = milliseconds / 1000.0f;
  shotFlashUntil = millis() + 200;
  Serial.printf("[BLE] SHOT #%u  %.2fs\n", curShotCount, curShotElapsed);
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
  else if (data[0] == 0xFF) handleShootersGlobalFrame(data, length);
  else handleShootersGlobalRichFrame(data, length);
}

class TimerClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient* client, int reason) override {
    Serial.printf("[BLE] disconnected from timer (reason=%d)\n", reason);
    timerConnected = false;
    displayState   = DISP_IDLE;
    stateChanged   = true;
  }
};

bool connectToTimer(NimBLEAdvertisedDevice* device) {
  Serial.print("[BLE] connecting to ");
  Serial.print(device->getAddress().toString().c_str());
  Serial.printf(" (addr type=%d, rssi=%d)\n", device->getAddressType(), device->getRSSI());

  timerClient = NimBLEDevice::createClient();
  timerClient->setClientCallbacks(new TimerClientCallbacks(), false);

  if (!timerClient->connect(device)) {
    Serial.println("[BLE] connect() failed");
    displayState = DISP_FAILED;
    stateChanged = true;
    return false;
  }
  Serial.println("[BLE] connect() succeeded");

  if (timerProtocol == TIMER_SHOOTERS_GLOBAL && !timerClient->secureConnection(60000)) {
    Serial.println("[BLE] pairing failed");
    timerClient->disconnect();
    displayState = DISP_FAILED;
    stateChanged = true;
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

  NimBLEUUID eventsServiceUuid = timerProtocol == TIMER_SPECIALPIE
    ? UUID_SPECIALPIE_SERVICE_EVENTS : UUID_SG_SERVICE_EVENTS;
  NimBLEUUID notifyCharUuid = timerProtocol == TIMER_SPECIALPIE
    ? UUID_SPECIALPIE_CHAR_NOTIFY : UUID_SG_CHAR_NOTIFY;
  NimBLERemoteService* eventsService = timerClient->getService(eventsServiceUuid);
  if (eventsService == nullptr) {
    Serial.println("[BLE] events service not found");
    timerClient->disconnect();
    displayState = DISP_FAILED;
    stateChanged = true;
    return false;
  }

  NimBLERemoteCharacteristic* notifyChar = eventsService->getCharacteristic(notifyCharUuid);
  if (notifyChar == nullptr || !notifyChar->canNotify()) {
    Serial.println("[BLE] notify characteristic not found");
    timerClient->disconnect();
    displayState = DISP_FAILED;
    stateChanged = true;
    return false;
  }

  notifyChar->subscribe(true, notifyCallback);
  sgSecondarySubscribed = false;
  if (timerProtocol == TIMER_SHOOTERS_GLOBAL) {
    NimBLERemoteService* richEventsService = timerClient->getService(UUID_SG_SERVICE_RICH_EVENTS);
    NimBLERemoteCharacteristic* richNotifyChar = richEventsService == nullptr
      ? nullptr : richEventsService->getCharacteristic(UUID_SG_CHAR_RICH_NOTIFY);
    if (richNotifyChar != nullptr && richNotifyChar->canNotify()) {
      sgSecondarySubscribed = richNotifyChar->subscribe(true, notifyCallback);
      Serial.printf("[BLE] rich shot stream %s\n", sgSecondarySubscribed ? "subscribed" : "unavailable");
    }
  }
  Serial.println("[BLE] subscribed to shot timer events");
  displayState = DISP_CONNECTED;
  stateChanged = true;
  return true;
}

class TimerScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* device) override {
    if (!device->haveName()) return;
    String name(device->getName().c_str());
    if (name.indexOf(SPECIALPIE_NAME_PREFIX) >= 0) timerProtocol = TIMER_SPECIALPIE;
    else if (name.indexOf(SHOOTERS_GLOBAL_NAME_PREFIX) >= 0) timerProtocol = TIMER_SHOOTERS_GLOBAL;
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
  displayState = DISP_SCANNING;
  stateChanged = true;
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(new TimerScanCallbacks());
  scan->setActiveScan(true);
  scan->start(10000, false);
}

void setup(void) {
  Serial.begin(115200);

  pinMode(PIN_BUTTON_UP, INPUT_PULLUP);

  // Initialize matrix...
  ProtomatterStatus status = matrix.begin();
  Serial.print("Protomatter begin() status: ");
  Serial.println((int)status);
  if(status != PROTOMATTER_OK) {
    for(;;);
  }
  matrix.setTextWrap(false); // clip instead of wrapping to a second line when text is too wide
  matrix.show();

  NimBLEDevice::init("shotDisp");
  NimBLEDevice::setSecurityAuth(true, false, true);
  showMessage("IDLE", matrix.color565(0, 128, 255));
}

void loop(void) {
  static bool lastButtonState = HIGH;
  bool buttonState = digitalRead(PIN_BUTTON_UP);

  if (lastButtonState == HIGH && buttonState == LOW && !timerConnected && !connectInProgress) {
    Serial.println("[BTN] Up pressed, starting BLE scan");
    startTimerScan();
  }
  lastButtonState = buttonState;

  if (pendingDevice != nullptr) {
    timerConnected = connectToTimer(pendingDevice);
    delete pendingDevice;
    pendingDevice = nullptr;
    connectInProgress = false;
  }

  if (displayState == DISP_RUNNING) {
    // Only device-reported seconds/shot number are shown; no local clock,
    // since the timer's start-delay countdown would desync a millis()-based one.
    showRunning(curShotCount, curShotElapsed, millis() < shotFlashUntil);
  } else if (displayState == DISP_COUNTDOWN) {
    float elapsed = (millis() - countdownStartedAt) / 1000.0f;
    float remaining = countdownDeciseconds / 10.0f - elapsed;
    showCountdown(remaining > 0.0f ? remaining : 0.0f);
  } else if (stateChanged) {
    switch (displayState) {
      case DISP_IDLE:      showMessage("IDLE", matrix.color565(0, 128, 255)); break;
      case DISP_SCANNING:  showMessage("SCAN", matrix.color565(255, 255, 0)); break;
      case DISP_CONNECTED: showMessage("CONN", matrix.color565(0, 255, 0));   break;
      case DISP_FAILED:    showMessage("FAIL", matrix.color565(255, 0, 0));   break;
      case DISP_STOPPED:
        // Keep the last running frame as-is, just add a red border.
        showRunning(curShotCount, curShotElapsed, false, matrix.color565(255, 0, 0));
        break;
      default: break;
    }
    stateChanged = false;
  }

  delay(20); // simple debounce
}
