#pragma once

#include <Arduino.h>
#include <FastLED.h>
#include <Preferences.h>

// ============================================================================
// PIN ASSIGNMENTS
// ============================================================================
#define LED_PIN      5
#define BUTTON_PIN   4
#define BATT_PIN     2
#define NUM_LEDS     12
#define WAKEUP_PIN   GPIO_NUM_4

// ============================================================================
// COLORS
// ============================================================================
#define COLOR_GOLD   0xff9100
#define COLOR_PURPLE 0x4c00ff
#define COLOR_BLUE   0x0329ff

// ============================================================================
// BLE IDENTIFIERS
// ============================================================================
#define SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"
#define CMD_CHAR_UUID       "beb5483e-36e1-4688-b7f5-ea07361b26a9"
#define DEVICE_NAME         "Staff_End"

// ============================================================================
// COMMANDS
// ============================================================================
#define CMD_NONE       0
#define CMD_MODE       1
#define CMD_COLOR      2
#define CMD_BRIGHTNESS 3
#define CMD_POWER      4
#define CMD_SHUTDOWN   5

// ============================================================================
// ANIMATION STATE (shared globals)
// ============================================================================
extern CRGB leds[NUM_LEDS];
extern Preferences prefs;

extern int currentMode;
extern int numModes;
extern int currentColor;
extern int brightnessLevels[];
extern int currentBrightnessIndex;
extern bool lightsOn;
extern uint8_t hue;

extern uint8_t breatheVal;
extern int8_t  breatheDir;
extern uint8_t wavePos;
extern uint8_t cylonPos;
extern int8_t  cylonDir;
extern int8_t  zigzagPos;
extern int8_t  zigzagDir;
extern uint8_t strobeIndex;

extern unsigned long lastUpdate;
extern const uint16_t modeInterval[];

// ============================================================================
// BLE STATE
// ============================================================================
extern bool isMaster;
extern bool bleConnected;
extern volatile uint8_t pendingCmd;
extern volatile bool shutdownPending;

struct SlaveState {
  uint8_t mode, color, brightness, lightsOn, hue;
  uint8_t breatheVal, breatheDir, wavePos;
  uint8_t cylonPos, cylonDir, zigzagPos, zigzagDir, strobeIndex;
};
extern SlaveState rx;
