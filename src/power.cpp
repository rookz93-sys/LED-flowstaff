#include "power.h"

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
// FADE OUT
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

// ============================================================================
// DEEP SLEEP
// ============================================================================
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
// NOTE: ADC multiplier (3.6) may need tuning per board — see TODO below
// ============================================================================
void bootAnimation() {
  analogReadResolution(12);

  int raw = 0;
  for (int i = 0; i < 16; i++) {
    raw += analogRead(BATT_PIN);
    delay(5);
  }
  raw /= 16;

  // TODO: tune multiplier once ADC calibration is complete
  // At 3.9V battery, ADC pin measures 1.956V but reads high — adjust as needed
  float voltage = (raw / 4095.0) * 3.6 * 2.0;
  float pct = (voltage - 3.0) / (4.2 - 3.0);
  pct = constrain(pct, 0.0, 1.0);
  int bars = round(pct * 6);
  bars = constrain(bars, 0, 6);

  fill_solid(leds, NUM_LEDS, CRGB::Black);

  // Single color based on charge level
  CRGB meterColor;
  if (bars >= 5)      meterColor = CRGB::Green;
  else if (bars == 4) meterColor = CRGB(80, 255, 0);
  else if (bars == 3) meterColor = CRGB::Yellow;
  else if (bars == 2) meterColor = CRGB(255, 80, 0);
  else                meterColor = CRGB::Red;

  // Fill symmetrically from center (LEDs 5/6) outward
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
