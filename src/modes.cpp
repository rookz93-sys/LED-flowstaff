#include "modes.h"

// ============================================================================
// ADVANCE STATE (master only, called on millis interval)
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
    case 5: {
      int newVal = (int)breatheVal + breatheDir * 5;
      if (newVal >= 250 || newVal <= 5) {
        breatheDir *= -1;
        hue += 10;
        newVal = constrain(newVal, 5, 250);
      }
      breatheVal = (uint8_t)newVal;
      break;
    }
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
// RENDER (both master and slave — pure drawing, no state changes)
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
