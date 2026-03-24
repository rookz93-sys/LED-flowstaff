#pragma once

#include "config.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLEClient.h>
#include <BLE2902.h>

extern BLECharacteristic       *pStateChar;
extern BLECharacteristic       *pCmdChar;
extern BLERemoteCharacteristic *pRemoteStateChar;
extern BLERemoteCharacteristic *pRemoteCmdChar;

void determineRole();
void sendState();
void sendShutdownToSlave();
void sendCommand(uint8_t cmd);
