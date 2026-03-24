#include "config.h"
#include "ble.h"
#include "modes.h"
#include "power.h"

// ============================================================================
// GLOBAL DEFINITIONS (declared extern in config.h)
// ============================================================================
CRGB leds[NUM_LEDS];
Preferences prefs;

int currentMode  = 0;
int numModes     = 12;
int currentColor = 0;
int brightnessLevels[]     = {38, 127, 191};
int currentBrightnessIndex = 0;
bool lightsOn = true;
uint8_t hue   = 0;

uint8_t breatheVal  = 5;
int8_t  breatheDir  = 1;
uint8_t wavePos     = 0;
uint8_t cylonPos    = 0;
int8_t  cylonDir    = 1;
int8_t  zigzagPos   = 0;
int8_t  zigzagDir   = 1;
uint8_t strobeIndex = 0;

unsigned long lastUpdate = 0;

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

bool isMaster     = false;
bool bleConnected = false;
volatile uint8_t pendingCmd  = CMD_NONE;
volatile bool shutdownPending = false;
SlaveState rx;

// ============================================================================
// BUTTON HANDLERS
// ============================================================================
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

void handleSlaveButton() {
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

// ============================================================================
// SETUP
// ============================================================================
void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  rtc_gpio_deinit(WAKEUP_PIN);

  // Require long press to boot from deep sleep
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
    // Process commands from slave button
    if (pendingCmd != CMD_NONE) {
      switch (pendingCmd) {
        case CMD_MODE:       changeMode();       break;
        case CMD_COLOR:      changeColor();      break;
        case CMD_BRIGHTNESS: changeBrightness(); break;
        case CMD_POWER:      togglePower();      break;
        case CMD_SHUTDOWN:   fadeOut(); goToSleep(); break;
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
    // Check for shutdown signal from master
    if (shutdownPending) {
      shutdownPending = false;
      fadeOut();
      goToSleep();
    }

    // Apply received state from master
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

    // Slave advances strobeIndex independently (BLE too slow for 8ms sync)
    if (currentMode == 11 && lightsOn) {
      static unsigned long lastStrobe = 0;
      unsigned long now = millis();
      if (now - lastStrobe >= 8) {
        strobeIndex = (strobeIndex + 1) % 3;
        lastStrobe = now;
      }
    }

    // Reset strobeIndex on mode change
    static int lastMode = -1;
    if (currentMode != lastMode) {
      strobeIndex = 0;
      lastMode = currentMode;
    }

    if (lightsOn) renderCurrentMode();
    else fill_solid(leds, NUM_LEDS, CRGB::Black);

    FastLED.show();
    handleSlaveButton();
  }
}
