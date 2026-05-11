#ifndef BLE_BRIDGE_H
#define BLE_BRIDGE_H

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include "config.h"
#include "types.h"
#include "SysexCodec.h"

typedef void (*SysexCallback)(const uint8_t* payload, size_t len);

class BLEBridge {
public:
  enum BLEState {
    BLE_DISCONNECTED,
    BLE_SCANNING,
    BLE_CONNECTING,
    BLE_CONNECTED,
    BLE_SYNCING,
    BLE_READY
  };

  // Public so AmphonixScanCallback can write to them
  uint8_t targetAddress[6];
  char    targetMacStr[18];

  BLEBridge();
  ~BLEBridge();

  void begin();
  void loop();

  bool isConnected();
  bool isReady();
  bool syncComplete();
  void reconnect();
  void disconnect();

  bool sendCommand(const uint8_t* payload, size_t payloadLen, uint16_t cmdType);
  bool sendCommandQueue(const uint8_t* payload, size_t payloadLen, uint16_t cmdType);

  void startSync();
  bool isSyncing();

  uint8_t getActivePreset();
  bool getModuleState(uint8_t moduleId, bool& state);
  bool getParameter(uint8_t moduleId, uint8_t paramOffset, uint32_t& value);

  void onSysexReceived(SysexCallback cb);
  void onConnectionStateChanged(void (*cb)(BLEState));

  void forwardToBLE(const uint8_t* data, size_t len);
  void forwardToUSB(const uint8_t* data, size_t len);

  // Called by dummyNotifyCallback
  void processIncomingData(const uint8_t* data, size_t len);

private:
  BLEClient*               pClient;
  BLERemoteCharacteristic* pRemoteCharacteristic;
  bool                     isNotifying;

  BLEState  state;
  uint32_t  lastReconnectAttempt;

  SysexCallback sysexCallback;
  void (*connectionStateCallback)(BLEState);

  struct PacketReassembly {
    uint8_t  totalPackets;
    uint8_t  currentPacket;
    uint16_t payloadLength;
    uint8_t* buffer;
    uint16_t bufferSize;
    uint16_t receivedBytes;
  };
  PacketReassembly reassembly;

  struct CommandQueueEntry {
    uint8_t  payload[64];
    size_t   len;
    uint16_t cmdType;
    uint32_t timestamp;
  };
  CommandQueueEntry cmdQueue[16];
  uint8_t queueHead;
  uint8_t queueTail;

  enum SyncStep {
    SYNC_IDLE,
    SYNC_REQUEST_NAMES,
    SYNC_REQUEST_PRESET_NUM,
    SYNC_REQUEST_STATE,
    SYNC_DONE
  };
  SyncStep syncStep;
  uint8_t  syncPresetIdx;
  uint8_t  nameRequestIdx;
  uint32_t lastSyncStepTime;

  uint8_t cachedPreset;
  bool    moduleStates[10];
  uint8_t effectTypes[10];
  uint32_t paramValues[10][16];

  void scanForDevice();
  bool connectToDevice();
  void disconnectDevice();
  void notifyCallback(BLERemoteCharacteristic* pChar);
  bool reassemblePacket(const uint8_t* data, size_t len);
  bool processCompletePacket(const uint8_t* payload, size_t len);
  void processResponse(const uint8_t* payload, size_t len);
  void handleNameResponse(const uint8_t* payload, size_t len);
  void handlePresetNumResponse(const uint8_t* payload, size_t len);
  void handleStateResponse(const uint8_t* payload, size_t len);
  void cacheState(const uint8_t* payload, size_t len);
  void sendQueuedCommands();
  void buildAndSendPresetSelect(uint8_t presetIdx);
  void buildAndSendModuleToggle(uint8_t moduleId, bool on);
  void buildAndSendParameterSet(uint8_t moduleId, uint8_t paramOffset, uint32_t value);
  void buildAndSendSavePreset(uint8_t presetIdx);
  uint8_t calculateChecksum(const uint8_t* data, size_t len);
  bool parsePresetName(const uint8_t* payload, size_t payloadLen, char* nameOut);

  static void dummyConnectCallback(BLERemoteCharacteristic* pChar);
  static void dummyNotifyCallback(BLERemoteCharacteristic* pChar,
                                   uint8_t* pData, size_t length, bool isNotify);
};

// Global instance pointer — defined in BLE_Bridge.cpp
extern BLEBridge* g_bleBridge;

#endif // BLE_BRIDGE_H
