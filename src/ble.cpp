#include "ble.h"

BLECharacteristic       *pStateChar      = nullptr;
BLECharacteristic       *pCmdChar        = nullptr;
BLERemoteCharacteristic *pRemoteStateChar = nullptr;
BLERemoteCharacteristic *pRemoteCmdChar  = nullptr;

// ============================================================================
// BLE CALLBACKS
// ============================================================================
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* s)    { bleConnected = true; }
  void onDisconnect(BLEServer* s) {
    bleConnected = false;
    BLEDevice::startAdvertising(); // keep advertising for late join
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
    if (data[12] == 255) { shutdownPending = true; return; }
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
// ROLE NEGOTIATION
// ============================================================================
static bool tryConnectToExisting() {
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

static void setupBLEMaster() {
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
