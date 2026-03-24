#include <Arduino.h>
#include <FastLED.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLEClient.h>
#include <BLE2902.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include "driver/rtc_io.h"

// ============================================================================
// PIN & LED CONFIG
// ============================================================================
#define LED_PIN      5
#define BUTTON_PIN   4
#define BATT_PIN     2
#define NUM_LEDS     12
#define WAKEUP_PIN   GPIO_NUM_4

#define COLOR_GOLD   0xff9100
#define COLOR_PURPLE 0x4c00ff
#define COLOR_BLUE   0x0329ff

CRGB leds[NUM_LEDS];
Preferences prefs;

// ============================================================================
// STATE
// ============================================================================
int currentMode  = 0;
int numModes     = 12;
int currentColor = 0;
int brightnessLevels[]     = {38, 127, 191};
int currentBrightnessIndex = 0;
bool lightsOn = true;
uint8_t hue   = 0;

// Shared animation state synced over BLE
uint8_t breatheVal  = 5;
int8_t  breatheDir  = 1;
uint8_t wavePos     = 0;
uint8_t cylonPos    = 0;
int8_t  cylonDir    = 1;
int8_t  zigzagPos   = 0;
int8_t  zigzagDir   = 1;
uint8_t strobeIndex = 0;

// Master timing
unsigned long lastUpdate = 0;

// Per-mode interval (ms)
const uint16_t modeInterval[] = {
  50,   // 0  solidColor
  50,   // 1  colorCycle
  100,  // 2  zigzag
  20,   // 3  rainbow
  20,   // 4  rainbowChase
  5,    // 5  breathing
  5,    // 6  colorWaves
  30,   // 7  sparkle
  50,   // 8  fire
  10,   // 9  cylon
  50,   // 10 twinkle
  8,    // 11 strobe
};

// ============================================================================
// BLE CONFIG
// ============================================================================
#define SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"
#define CMD_CHAR_UUID       "beb5483e-36e1-4688-b7f5-ea07361b26a9"
#define DEVICE_NAME         "Staff_End"

bool isMaster     = false;
bool bleConnected = false;

BLECharacteristic       *pStateChar;
BLECharacteristic       *pCmdChar;
BLERemoteCharacteristic *pRemoteStateChar;
BLERemoteCharacteristic *pRemoteCmdChar;

struct SlaveState {
  uint8_t mode, color, brightness, lightsOn, hue;
  uint8_t breatheVal, breatheDir, wavePos;
  uint8_t cylonPos, cylonDir, zigzagPos, zigzagDir, strobeIndex;
};
SlaveState rx;

#define CMD_NONE       0
#define CMD_MODE       1
#define CMD_COLOR      2
#define CMD_BRIGHTNESS 3
#define CMD_POWER      4
#define CMD_SHUTDOWN   5
volatile uint8_t pendingCmd = CMD_NONE;

volatile bool shutdownPending = false;

// ============================================================================
// FUNCTION DECLARATIONS
// ============================================================================
void handleButton();
void changeMode();
void changeColor();
void changeBrightness();
void togglePower();
void goToSleep();
void fadeOut();
void renderCurrentMode();
void advanceState();
void sendState();
void sendShutdownToSlave();
void sendCommand(uint8_t cmd);
void savePrefs();
void loadPrefs();
void bootAnimation();
bool tryConnectToExisting();
void setupBLEMaster();
void determineRole();
void mode_solidColor();
void mode_colorCycle();
void mode_rainbow();
void mode_rainbowChase();
void mode_breathing();
void mode_colorWaves();
void mode_sparkle();
void mode_fire();
void mode_cylon();
void mode_twinkle();
void mode_strobe();
void mode_zigzag();

// ============================================================================
// BLE CALLBACKS
// ============================================================================
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* s)    { bleConnected = true; }
  void onDisconnect(BLEServer* s) {
    bleConnected = false;
    BLEDevice::startAdvertising();
  }
};

class CmdCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) {
    if (c->getLength() >= 1) pendingCmd = c->getData()[0];
  }
};

class ClientCallbacks : public BLEClientCallbacks {
  void onConnect(BLEClient* c)    { bleConnected = true; }
  void onDisconnect(BLEClient* c) { bleConnected = false; }
};

void stateNotifyCallback(BLERemoteCharacteristic* c, uint8_t* data, size_t len, bool isNotify) {
  if (len >= 13) {
    if (data[12] == 255) {
      shutdownPending = true;
      return;
    }
    rx.mode        = data[0];
    rx.color       = data[1];
    rx.brightness  = data[2];
    rx.lightsOn    = data[3];
    rx.hue         = data[4];
    rx.breatheVal  = data[5];
    rx.breatheDir  = (int8_t)data[6];
    rx.wavePos     = data[7];
    rx.cylonPos    = data[8];
    rx.cylonDir    = (int8_t)data[9];
    rx.zigzagPos   = data[10];
    rx.zigzagDir   = (int8_t)data[11];
    rx.strobeIndex = data[12];
    FastLED.setBrightness(rx.brightness);
  }
}

// ============================================================================
// PREFERENCES
// ============================================================================
void savePrefs() {
  prefs.begin("staff", false);
  prefs.putInt("mode",  currentMode);
  prefs.putInt("color", currentColor);
  prefs.putInt("bri",   currentBrightnessIndex);
  prefs.end();
}

void loadPrefs() {
  prefs.begin("staff", false);
  currentMode            = prefs.getInt("mode",  0);
  currentColor           = prefs.getInt("color", 0);
  currentBrightnessIndex = prefs.getInt("bri",   0);
  prefs.end();
  currentMode            = constrain(currentMode, 0, numModes - 1);
  currentColor           = constrain(currentColor, 0, 7);
  currentBrightnessIndex = constrain(currentBrightnessIndex, 0, 2);
}

// ============================================================================
// SLEEP
// ============================================================================
void fadeOut() {
  int b = brightnessLevels[currentBrightnessIndex];
  for (int i = b; i >= 0; i -= 1) {
    FastLED.setBrightness(i);
    FastLED.show();
    delay(30);
  }
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.setBrightness(brightnessLevels[currentBrightnessIndex]);
  FastLED.show();
}

void goToSleep() {
  savePrefs();
  while (digitalRead(BUTTON_PIN) == LOW) delay(10);
  delay(500);
  rtc_gpio_init(WAKEUP_PIN);
  rtc_gpio_set_direction(WAKEUP_PIN, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(WAKEUP_PIN);
  rtc_gpio_pulldown_dis(WAKEUP_PIN);
  esp_sleep_enable_ext0_wakeup(WAKEUP_PIN, LOW);
  esp_deep_sleep_start();
}

// ============================================================================
// BOOT ANIMATION — battery level meter
// ============================================================================
void bootAnimation() {
  analogReadResolution(12);

  int raw = 0;
  for (int i = 0; i < 16; i++) {
    raw += analogRead(BATT_PIN);
    delay(5);
  }
  raw /= 16;

  float voltage = (raw / 4095.0) * 3.6 * 2.0;
  float pct = (voltage - 3.0) / (4.2 - 3.0);
  pct = constrain(pct, 0.0, 1.0);
  int bars = round(pct * 6);
  bars = constrain(bars, 0, 6);

  fill_solid(leds, NUM_LEDS, CRGB::Black);

  CRGB meterColor;
  if (bars >= 5)      meterColor = CRGB::Green;
  else if (bars == 4) meterColor = CRGB(80, 255, 0);
  else if (bars == 3) meterColor = CRGB::Yellow;
  else if (bars == 2) meterColor = CRGB(255, 80, 0);
  else                meterColor = CRGB::Red;

  for (int b = 0; b < bars; b++) {
    int inner = 5 - b;
    int outer = 6 + b;
    if (inner >= 0)       leds[inner] = meterColor;
    if (outer < NUM_LEDS) leds[outer] = meterColor;
  }

  FastLED.setBrightness(150);
  FastLED.show();
  delay(3000);
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();
  FastLED.setBrightness(brightnessLevels[currentBrightnessIndex]);
}

// ============================================================================
// BLE ROLE NEGOTIATION
// ============================================================================
bool tryConnectToExisting() {
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  delay(random(300, 500));
  BLEScanResults results = scan->start(1);
  for (int i = 0; i < results.getCount(); i++) {
    if (results.getDevice(i).getName() == DEVICE_NAME) {
      BLEClient* client = BLEDevice::createClient();
      client->setClientCallbacks(new ClientCallbacks());
      BLEAdvertisedDevice device = results.getDevice(i);
      if (!client->connect(&device)) return false;
      BLERemoteService* svc = client->getService(SERVICE_UUID);
      if (!svc) { client->disconnect(); return false; }
      pRemoteStateChar = svc->getCharacteristic(CHARACTERISTIC_UUID);
      if (!pRemoteStateChar) { client->disconnect(); return false; }
      pRemoteStateChar->registerForNotify(stateNotifyCallback);
      pRemoteCmdChar = svc->getCharacteristic(CMD_CHAR_UUID);
      return true;
    }
  }
  return false;
}

void setupBLEMaster() {
  isMaster = true;
  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService* svc = server->createService(BLEUUID(SERVICE_UUID), 20);
  pStateChar = svc->createCharacteristic(
    CHARACTERISTIC_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  pStateChar->addDescriptor(new BLE2902());
  pCmdChar = svc->createCharacteristic(
    CMD_CHAR_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  pCmdChar->setCallbacks(new CmdCallbacks());
  svc->start();
  BLEDevice::startAdvertising();
}

void determineRole() {
  BLEDevice::init(DEVICE_NAME);
  if (tryConnectToExisting()) isMaster = false;
  else setupBLEMaster();

  // Uncomment to debug role (red=master, blue=slave)
  // CRGB roleColor = isMaster ? CRGB::Red : CRGB::Blue;
  // for (int i = 0; i < 3; i++) {
  //   fill_solid(leds, NUM_LEDS, roleColor); FastLED.show(); delay(200);
  //   fill_solid(leds, NUM_LEDS, CRGB::Black); FastLED.show(); delay(200);
  // }
}

// ============================================================================
// SEND STATE / COMMAND
// ============================================================================
void sendState() {
  if (!isMaster || !bleConnected) return;
  uint8_t data[13] = {
    (uint8_t)currentMode,
    (uint8_t)currentColor,
    (uint8_t)brightnessLevels[currentBrightnessIndex],
    (uint8_t)lightsOn,
    (uint8_t)hue,
    (uint8_t)breatheVal,
    (uint8_t)breatheDir,
    (uint8_t)wavePos,
    (uint8_t)cylonPos,
    (uint8_t)cylonDir,
    (uint8_t)zigzagPos,
    (uint8_t)zigzagDir,
    (uint8_t)strobeIndex
  };
  pStateChar->setValue(data, 13);
  pStateChar->notify();
}

void sendShutdownToSlave() {
  if (!isMaster || !bleConnected) return;
  uint8_t data[13] = {0,0,0,0,0,0,0,0,0,0,0,0,255};
  pStateChar->setValue(data, 13);
  pStateChar->notify();
}

void sendCommand(uint8_t cmd) {
  if (isMaster || !bleConnected || !pRemoteCmdChar) return;
  pRemoteCmdChar->writeValue(&cmd, 1, false);
}

// ============================================================================
// SETUP
// ============================================================================
void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  rtc_gpio_deinit(WAKEUP_PIN);

  // If woken by button, require long press to fully boot
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
    unsigned long pressStart = millis();
    while (digitalRead(BUTTON_PIN) == LOW) {
      if (millis() - pressStart >= 3000) break;
      delay(10);
    }
    if (millis() - pressStart < 3000) {
      rtc_gpio_init(WAKEUP_PIN);
      rtc_gpio_set_direction(WAKEUP_PIN, RTC_GPIO_MODE_INPUT_ONLY);
      rtc_gpio_pullup_en(WAKEUP_PIN);
      rtc_gpio_pulldown_dis(WAKEUP_PIN);
      esp_sleep_enable_ext0_wakeup(WAKEUP_PIN, LOW);
      esp_deep_sleep_start();
    }
  }

  Serial.begin(115200);
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, NUM_LEDS);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  loadPrefs();
  FastLED.setBrightness(brightnessLevels[currentBrightnessIndex]);
  determineRole();
  bootAnimation();
  lightsOn = true;
}

// ============================================================================
// LOOP
// ============================================================================
void loop() {
  if (isMaster) {
    if (pendingCmd != CMD_NONE) {
      switch (pendingCmd) {
        case CMD_MODE:       changeMode();       break;
        case CMD_COLOR:      changeColor();      break;
        case CMD_BRIGHTNESS: changeBrightness(); break;
        case CMD_POWER:      togglePower();      break;
        case CMD_SHUTDOWN:
          fadeOut();
          goToSleep();
          break;
      }
      pendingCmd = CMD_NONE;
    }

    handleButton();

    unsigned long now = millis();
    if (now - lastUpdate >= modeInterval[currentMode]) {
      lastUpdate = now;
      if (lightsOn) advanceState();
    }

    if (lightsOn) renderCurrentMode();
    else fill_solid(leds, NUM_LEDS, CRGB::Black);

    FastLED.show();
    sendState();

  } else {
    if (shutdownPending) {
      shutdownPending = false;
      fadeOut();
      goToSleep();
    }

    currentMode  = rx.mode;
    currentColor = rx.color;
    lightsOn     = rx.lightsOn;
    hue          = rx.hue;
    breatheVal   = rx.breatheVal;
    breatheDir   = rx.breatheDir;
    wavePos      = rx.wavePos;
    cylonPos     = rx.cylonPos;
    cylonDir     = rx.cylonDir;
    zigzagPos    = rx.zigzagPos;
    zigzagDir    = rx.zigzagDir;

    if (currentMode == 11 && lightsOn) {
      static unsigned long lastStrobe = 0;
      unsigned long now = millis();
      if (now - lastStrobe >= 8) {
        strobeIndex = (strobeIndex + 1) % 3;
        lastStrobe = now;
      }
    }

    static int lastMode = -1;
    if (currentMode != lastMode) {
      strobeIndex = 0;
      lastMode = currentMode;
    }

    if (lightsOn) renderCurrentMode();
    else fill_solid(leds, NUM_LEDS, CRGB::Black);

    FastLED.show();

    static unsigned long firstPressTime = 0;
    static unsigned long lastPressTime  = 0;
    static int  pressCount = 0;
    static bool pressed    = false;

    bool buttonState  = (digitalRead(BUTTON_PIN) == LOW);
    unsigned long now = millis();

    if (buttonState && !pressed) {
      pressed = true;
      if (now - lastPressTime < 500) pressCount++;
      else { pressCount = 1; firstPressTime = now; }
      lastPressTime = now;
    }
    if (!buttonState && pressed) pressed = false;

    if (pressed && pressCount == 1 && (now - firstPressTime > 3000)) {
      sendCommand(CMD_SHUTDOWN);
      delay(200);
      fadeOut();
      goToSleep();
    }
    if (pressCount > 0 && !pressed && (now - lastPressTime > 500)) {
      if      (pressCount == 1) sendCommand(CMD_MODE);
      else if (pressCount == 2) sendCommand(CMD_COLOR);
      else if (pressCount >= 3) sendCommand(CMD_BRIGHTNESS);
      pressCount = 0;
    }
  }
}

// ============================================================================
// MASTER BUTTON HANDLER
// ============================================================================
void handleButton() {
  static unsigned long firstPressTime = 0;
  static unsigned long lastPressTime  = 0;
  static int  pressCount = 0;
  static bool pressed    = false;

  bool buttonState  = (digitalRead(BUTTON_PIN) == LOW);
  unsigned long now = millis();

  if (buttonState && !pressed) {
    pressed = true;
    if (now - lastPressTime < 500) pressCount++;
    else { pressCount = 1; firstPressTime = now; }
    lastPressTime = now;
  }
  if (!buttonState && pressed) pressed = false;

  if (pressed && pressCount == 1 && (now - firstPressTime > 3000)) {
    togglePower();
    pressCount = 0;
    while (digitalRead(BUTTON_PIN) == LOW);
    return;
  }
  if (pressCount > 0 && !pressed && (now - lastPressTime > 500)) {
    if      (pressCount == 1) changeMode();
    else if (pressCount == 2) changeColor();
    else if (pressCount >= 3) changeBrightness();
    pressCount = 0;
  }
}

void changeMode() {
  if (!lightsOn) return;
  currentMode = (currentMode + 1) % numModes;
  lastUpdate  = 0;
  hue = 0; breatheVal = 5; breatheDir = 1;
  wavePos = 0; cylonPos = 0; cylonDir = 1;
  zigzagPos = 0; zigzagDir = 1; strobeIndex = 0;
  savePrefs();
}

void changeColor() {
  if (!lightsOn) return;
  currentColor = (currentColor + 1) % 8;
  savePrefs();
}

void changeBrightness() {
  if (!lightsOn) return;
  currentBrightnessIndex = (currentBrightnessIndex + 1) % 3;
  FastLED.setBrightness(brightnessLevels[currentBrightnessIndex]);
  savePrefs();
}

void togglePower() {
  lightsOn = !lightsOn;
  if (lightsOn) {
    FastLED.setBrightness(0);
    renderCurrentMode();
    FastLED.show();
    int b = brightnessLevels[currentBrightnessIndex];
    for (int i = 0; i <= b; i += 2) {
      FastLED.setBrightness(i);
      FastLED.show();
      delay(20);
    }
    FastLED.setBrightness(b);
  } else {
    sendShutdownToSlave();
    delay(100);
    fadeOut();
    goToSleep();
  }
}

// ============================================================================
// ADVANCE STATE (master only)
// ============================================================================
void advanceState() {
  switch (currentMode) {
    case 1:
      hue++;
      break;
    case 2:
      zigzagPos += zigzagDir;
      if (zigzagPos >= 4 || zigzagPos <= 0) zigzagDir *= -1;
      break;
    case 3:
      hue += 2;
      break;
    case 4:
      hue += 5;
      break;
    case 5:
      {
        int newVal = (int)breatheVal + breatheDir * 5;
        if (newVal >= 250 || newVal <= 5) {
          breatheDir *= -1;
          hue += 10;
          newVal = constrain(newVal, 5, 250);
        }
        breatheVal = (uint8_t)newVal;
      }
      break;
    case 6:
      wavePos += 3;
      hue++;
      break;
    case 7:
      hue++;
      break;
    case 8:
      break;
    case 9:
      fadeToBlackBy(leds, NUM_LEDS, 10);
      cylonPos += cylonDir;
      if (cylonPos == 0 || cylonPos == NUM_LEDS - 1) { cylonDir *= -1; hue += 20; }
      break;
    case 10:
      hue++;
      break;
    case 11:
      strobeIndex = (strobeIndex + 1) % 3;
      break;
  }
}

// ============================================================================
// RENDER (both master and slave)
// ============================================================================
void renderCurrentMode() {
  switch (currentMode) {
    case 0:  mode_solidColor();   break;
    case 1:  mode_colorCycle();   break;
    case 2:  mode_zigzag();       break;
    case 3:  mode_rainbow();      break;
    case 4:  mode_rainbowChase(); break;
    case 5:  mode_breathing();    break;
    case 6:  mode_colorWaves();   break;
    case 7:  mode_sparkle();      break;
    case 8:  mode_fire();         break;
    case 9:  mode_cylon();        break;
    case 10: mode_twinkle();      break;
    case 11: mode_strobe();       break;
  }
}

void mode_solidColor() {
  fill_solid(leds, NUM_LEDS, CHSV(currentColor * 32, 255, 255));
}

void mode_colorCycle() {
  fill_solid(leds, NUM_LEDS, CHSV(hue, 255, 255));
}

void mode_rainbow() {
  for (int i = 0; i < NUM_LEDS; i++)
    leds[i] = CHSV(hue + (i * 255 / NUM_LEDS), 255, 255);
}

void mode_rainbowChase() {
  for (int i = 0; i < NUM_LEDS; i++)
    leds[i] = CHSV(hue + (i * 20), 255, 255);
}

void mode_breathing() {
  fill_solid(leds, NUM_LEDS, CHSV(hue, 255, breatheVal));
}

void mode_colorWaves() {
  for (int i = 0; i < NUM_LEDS; i++)
    leds[i] = CHSV(hue, 255, sin8(wavePos + i * 20));
}

void mode_sparkle() {
  fadeToBlackBy(leds, NUM_LEDS, 30);
  if (random8() < 80) leds[random16(NUM_LEDS)] = CHSV(hue + random8(64), 255, 255);
}

void mode_fire() {
  for (int i = 0; i < NUM_LEDS; i++)
    leds[i] = CHSV(random8(0, 30), 255, random8(50, 255));
}

void mode_cylon() {
  leds[cylonPos] = CHSV(hue, 255, 255);
}

void mode_twinkle() {
  fadeToBlackBy(leds, NUM_LEDS, 10);
  if (random8() < 50) leds[random16(NUM_LEDS)] = CHSV(hue + random8(), 255, 255);
}

void mode_strobe() {
  CRGB colors[] = {COLOR_GOLD, COLOR_PURPLE, COLOR_BLUE};
  fill_solid(leds, NUM_LEDS, colors[strobeIndex]);
}

void mode_zigzag() {
  CRGB brightPurple = COLOR_PURPLE;
  fill_solid(leds, NUM_LEDS, CRGB::Black);

  int purpleTop    = zigzagPos;
  int purpleBottom = 6 + zigzagPos;
  int goldTop      = 4 - zigzagPos;
  int goldBottom   = 10 - zigzagPos;

  leds[goldTop]        = COLOR_GOLD;
  leds[goldTop + 1]    = COLOR_GOLD;
  leds[goldBottom]     = COLOR_GOLD;
  leds[goldBottom + 1] = COLOR_GOLD;

  leds[purpleTop]        = brightPurple;
  leds[purpleTop + 1]    = brightPurple;
  leds[purpleBottom]     = brightPurple;
  leds[purpleBottom + 1] = brightPurple;

  int blueTopPos    = goldTop - 1;
  int blueBottomPos = goldBottom - 1;
  if (zigzagPos > 0 && zigzagPos < 4) {
    if (blueTopPos >= 2    && blueTopPos <= 3)    leds[blueTopPos]    = COLOR_BLUE;
    if (blueBottomPos >= 8 && blueBottomPos <= 9) leds[blueBottomPos] = COLOR_BLUE;
  }
}
