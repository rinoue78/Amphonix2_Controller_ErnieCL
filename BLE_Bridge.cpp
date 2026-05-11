#include "BLE_Bridge.h"
#include "PresetManager.h"
#include <string.h>

// Target MAC from config
static const uint8_t DEFAULT_TARGET_MAC[6] = {0xcb, 0xa6, 0x81, 0x13, 0x72, 0xd7};

BLEBridge::BLEBridge() 
  : pClient(nullptr)
  , pRemoteCharacteristic(nullptr)
  , isNotifying(false)
  , state(BLE_DISCONNECTED)
  , lastReconnectAttempt(0)
  , sysexCallback(nullptr)
  , connectionStateCallback(nullptr)
  , queueHead(0)
  , queueTail(0)
  , syncStep(SYNC_IDLE)
  , syncPresetIdx(0)
  , nameRequestIdx(0)
  , lastSyncStepTime(0)
  , cachedPreset(0)
{
  // Start with zeroed address - scan will populate it
  // If scan fails to find device, connectToDevice() falls back to DEFAULT_TARGET_MAC
  memset(targetAddress, 0, 6);
  memset(targetMacStr, 0, sizeof(targetMacStr));
  
  memset(&reassembly, 0, sizeof(reassembly));
  memset(moduleStates, 0, sizeof(moduleStates));
  memset(effectTypes, 0, sizeof(effectTypes));
  memset(paramValues, 0, sizeof(paramValues));
  memset(cmdQueue, 0, sizeof(cmdQueue));
}

BLEBridge::~BLEBridge() {
  if (reassembly.buffer) {
    free(reassembly.buffer);
  }
  if (pClient) {
    pClient->disconnect();
    delete pClient;
  }
}

// ---- Scan callback ----
class AmphonixScanCallback : public BLEAdvertisedDeviceCallbacks {
public:
  void onResult(BLEAdvertisedDevice advertisedDevice) override {
    if (advertisedDevice.haveName() &&
        strcmp(advertisedDevice.getName().c_str(), "Amphonix 2 BLE") == 0) {
      BLEDevice::getScan()->stop();
      if (g_bleBridge) {
        const uint8_t* addr = advertisedDevice.getAddress().getNative();
        memcpy(g_bleBridge->targetAddress, addr, 6);
        snprintf(g_bleBridge->targetMacStr, sizeof(g_bleBridge->targetMacStr),
                 "%02x:%02x:%02x:%02x:%02x:%02x",
                 addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
      }
    }
  }
};

// ---- Client callback ----
class AmphonixClientCallback : public BLEClientCallbacks {
  BLEBridge* bridge;
public:
  AmphonixClientCallback(BLEBridge* b) : bridge(b) {}
  void onConnect(BLEClient* pclient) override {
    Serial.println("[BLE] Connected to Amphonix2");
  }
  void onDisconnect(BLEClient* pclient) override {
    Serial.println("[BLE] Disconnected from Amphonix2");
    if (bridge) bridge->reconnect();
  }
};

void BLEBridge::begin() {
  BLEDevice::init(BLE_DEVICE_NAME);
  Serial.println("[BLE] Bridge started, scanning for Amphonix2...");

  state = BLE_SCANNING;
  lastReconnectAttempt = 0;
  if (connectionStateCallback) connectionStateCallback(state);
}

void BLEBridge::loop() {
  switch (state) {
    case BLE_SCANNING:
      scanForDevice();
      break;
    case BLE_CONNECTING:
      if (millis() - lastReconnectAttempt > 2000) {
        if (connectToDevice()) {
          state = BLE_SYNCING;
          lastSyncStepTime = millis();
          syncStep = SYNC_REQUEST_NAMES;
          nameRequestIdx = 0;
          if (connectionStateCallback) connectionStateCallback(state);
        } else {
          lastReconnectAttempt = millis();
        }
      }
      break;
    case BLE_CONNECTED:
    case BLE_SYNCING:
      // BLE events handled by callbacks
      sendQueuedCommands();
      break;
    case BLE_READY:
      sendQueuedCommands();
      break;
    case BLE_DISCONNECTED:
      if (millis() - lastReconnectAttempt > BLE_RECONNECT_DELAY_MS) {
        state = BLE_SCANNING;
        if (connectionStateCallback) connectionStateCallback(state);
      }
      break;
  }
  
  // Handle sync state machine
  if (state == BLE_SYNCING) {
    if (millis() - lastSyncStepTime > SYNC_RETRY_DELAY_MS) {
      switch (syncStep) {
        case SYNC_REQUEST_NAMES:
          if (nameRequestIdx < 32) {
            buildAndSendPresetSelect(nameRequestIdx);
            nameRequestIdx++;
            lastSyncStepTime = millis();
          } else {
            syncStep = SYNC_REQUEST_PRESET_NUM;
            buildAndSendPresetSelect(0xFF); // special: request current preset
            lastSyncStepTime = millis();
          }
          break;
        case SYNC_REQUEST_PRESET_NUM:
          syncStep = SYNC_REQUEST_STATE;
          lastSyncStepTime = millis();
          break;
        case SYNC_REQUEST_STATE:
          // Request full state dump - send module state query for all modules
          for (uint8_t m = 1; m <= 9; m++) {
            buildAndSendModuleToggle(m, true); // query state
            delay(20);
          }
          syncStep = SYNC_DONE;
          lastSyncStepTime = millis();
          break;
        case SYNC_DONE:
          state = BLE_READY;
          if (connectionStateCallback) connectionStateCallback(state);
          Serial.println("[BLE] Sync complete, bridge ready");
          break;
      }
    }
  }
}

bool BLEBridge::isConnected() {
  return (state == BLE_CONNECTED || state == BLE_SYNCING || state == BLE_READY);
}

bool BLEBridge::isReady() {
  return (state == BLE_READY);
}

void BLEBridge::reconnect() {
  if (pClient) {
    disconnectDevice();
  }
  state = BLE_SCANNING;
  lastReconnectAttempt = millis();
  if (connectionStateCallback) connectionStateCallback(state);
}

void BLEBridge::disconnect() {
  disconnectDevice();
  state = BLE_DISCONNECTED;
  lastReconnectAttempt = millis();
  if (connectionStateCallback) connectionStateCallback(state);
}

void BLEBridge::onSysexReceived(SysexCallback cb) {
  sysexCallback = cb;
}

void BLEBridge::onConnectionStateChanged(void (*cb)(BLEState)) {
  connectionStateCallback = cb;
}

void BLEBridge::forwardToBLE(const uint8_t* data, size_t len) {
  if (!isConnected() || !pRemoteCharacteristic) return;
  
  // Wrap in BLE packet if needed, or send raw
  uint8_t blePacket[256];
  size_t bleLen = SysexCodec::wrapBLEPacket(data, len, 1, 1, blePacket);
  pRemoteCharacteristic->writeValue(blePacket, bleLen, true);
}

void BLEBridge::forwardToUSB(const uint8_t* data, size_t len) {
  // Send via USB Serial MIDI
  if (Serial) {
    Serial.write(data, len);
  }
}

// ===================== PRIVATE METHODS =====================

void BLEBridge::scanForDevice() {
  static bool scanStarted = false;
  static uint32_t scanStartTime = 0;

  if (!scanStarted) {
    Serial.println("[BLE] Starting scan for 'Amphonix 2 BLE'...");
    BLEScan* pBLEScan = BLEDevice::getScan();
    pBLEScan->setAdvertisedDeviceCallbacks(new AmphonixScanCallback(), true);
    pBLEScan->setActiveScan(true);
    pBLEScan->setInterval(100);
    pBLEScan->setWindow(99);
    // Scan for BLE_SCAN_TIMEOUT_S seconds then check results
    pBLEScan->start(BLE_SCAN_TIMEOUT_S, false);
    scanStarted = true;
    scanStartTime = millis();
    return;
  }

  // Check if scan completed
  if (millis() - scanStartTime >= (uint32_t)(BLE_SCAN_TIMEOUT_S * 1000 + 500)) {
    scanStarted = false; // allow restart next iteration

    if (targetAddress[0] != 0) {
      // Device found by name match
      Serial.printf("[BLE] Device found: %s -> connecting\n", targetMacStr);
    } else {
      // Not found by name, try known MAC directly
      memcpy(targetAddress, DEFAULT_TARGET_MAC, 6);
      snprintf(targetMacStr, sizeof(targetMacStr),
               "%02x:%02x:%02x:%02x:%02x:%02x",
               targetAddress[0], targetAddress[1], targetAddress[2],
               targetAddress[3], targetAddress[4], targetAddress[5]);
      Serial.printf("[BLE] Device not found by name, trying MAC: %s\n", targetMacStr);
    }
    state = BLE_CONNECTING;
    lastReconnectAttempt = millis() - 2001; // allow connect immediately
    if (connectionStateCallback) connectionStateCallback(state);
  }
}

bool BLEBridge::connectToDevice() {
  BLEClient* pNewClient = BLEDevice::createClient();
  if (!pNewClient) return false;
  
  pNewClient->setClientCallbacks(new AmphonixClientCallback(this));
  
  BLEAddress bleAddr(targetAddress);
  Serial.printf("[BLE] Connecting to %s ...\n", bleAddr.toString().c_str());
  if (!pNewClient->connect(bleAddr)) {
    Serial.println("[BLE] Connection failed");
    delete pNewClient;
    return false;
  }
  Serial.println("[BLE] TCP-level connected, discovering services...");
  
  if (pClient) {
    pClient->disconnect();
    delete pClient;
  }
  pClient = pNewClient;
  
  // Discover services
  BLERemoteService* pRemoteService = pClient->getService(MIDI_SERVICE_UUID);
  if (!pRemoteService) {
    Serial.println("[BLE] MIDI service not found");
    return false;
  }
  
  pRemoteCharacteristic = pRemoteService->getCharacteristic(MIDI_CHAR_UUID);
  if (!pRemoteCharacteristic) {
    Serial.println("[BLE] MIDI characteristic not found");
    return false;
  }
  Serial.println("[BLE] MIDI characteristic found - subscribing...");
  pRemoteCharacteristic->registerForNotify(dummyNotifyCallback, true);
  
  // Descriptor for CCC
  BLERemoteDescriptor* pDescriptor = pRemoteCharacteristic->getDescriptor(BLEUUID((uint16_t)0x2902));
  if (pDescriptor) {
    pDescriptor->writeValue((uint8_t*)"\x01\x00", 2);
  }
  
  state = BLE_CONNECTED;
  if (connectionStateCallback) connectionStateCallback(state);
  
  // Start sync
  state = BLE_SYNCING;
  lastSyncStepTime = millis();
  syncStep = SYNC_REQUEST_NAMES;
  nameRequestIdx = 0;
  
  return true;
}

void BLEBridge::disconnectDevice() {
  if (pRemoteCharacteristic) {
    pRemoteCharacteristic->registerForNotify(nullptr);
    pRemoteCharacteristic = nullptr;
  }
  if (pClient) {
    pClient->disconnect();
    delete pClient;
    pClient = nullptr;
  }
  isNotifying = false;
}

void BLEBridge::notifyCallback(BLERemoteCharacteristic* pChar) {
  // Handled by dummyNotifyCallback
}

void BLEBridge::dummyConnectCallback(BLERemoteCharacteristic* pChar) {
}

void BLEBridge::dummyNotifyCallback(BLERemoteCharacteristic* pChar, uint8_t* pData, size_t length, bool isNotify) {
  // Forward to our processor - we need access to the BLEBridge instance
  // We'll use a static instance pointer for this callback
  if (g_bleBridge) {
    g_bleBridge->processIncomingData(pData, length);
  }
}

// Static instance pointer for callback access

void BLEBridge::processIncomingData(const uint8_t* data, size_t len) {
  if (!reassemblePacket(data, len)) {
    // Try direct processing for single-packet messages
    uint8_t payload[64];
    size_t payloadLen;
    uint8_t totalPkts, curPkt;
    
    if (SysexCodec::unwrapBLEPacket(data, len, payload, payloadLen, totalPkts, curPkt)) {
      if (totalPkts == 1) {
        processCompletePacket(payload, payloadLen);
      }
    }
  }
}

bool BLEBridge::reassemblePacket(const uint8_t* data, size_t len) {
  // Parse BLE packet header
  if (len < 10) return false;
  if (data[0] != 0x80 || data[1] != 0x80 || data[2] != 0xF0) return false;
  
  uint8_t totalPkts = data[3];
  uint8_t curPkt = data[4];
  
  // Parse payload length (nibble-expanded, 2 bytes at pos 5-6)
  uint8_t lenHi = data[5] & 0x0F;
  uint8_t lenLo = (data[6] >> 4) & 0x0F;
  uint16_t expLen = (lenHi << 4) | lenLo;
  
  uint16_t payloadStart = 7;
  uint16_t chunkSize = expLen - (totalPkts - 1) * 32; // rough estimate
  if (chunkSize < 1) chunkSize = 1;
  
  // Initialize reassembly buffer if needed
  if (!reassembly.buffer) {
    reassembly.bufferSize = expLen + 10;
    reassembly.buffer = (uint8_t*)malloc(reassembly.bufferSize);
    if (!reassembly.buffer) return false;
  }
  
  if (totalPkts != reassembly.totalPackets || curPkt == 1) {
    // New packet sequence
    reassembly.totalPackets = totalPkts;
    reassembly.currentPacket = curPkt;
    reassembly.payloadLength = expLen;
    reassembly.receivedBytes = 0;
  }
  
  // Copy payload chunk (skip BLE header, skip per-packet header if multi-packet)
  uint16_t dataOffset = payloadStart;
  if (totalPkts > 1) {
    dataOffset += 4; // skip per-packet seq header in multi-packet
  }
  
  uint16_t copyLen = len - dataOffset;
  if (copyLen > reassembly.bufferSize - reassembly.receivedBytes) {
    copyLen = reassembly.bufferSize - reassembly.receivedBytes;
  }
  
  memcpy(reassembly.buffer + reassembly.receivedBytes, data + dataOffset, copyLen);
  reassembly.receivedBytes += copyLen;
  
  // Check if we have all packets
  if (curPkt == totalPkts && reassembly.receivedBytes >= reassembly.payloadLength) {
    // De-nibble and process
    uint8_t deNibbled[64];
    size_t deNibbledLen = SysexCodec::deNibble(reassembly.buffer, reassembly.payloadLength, deNibbled, 64);
    
    if (deNibbledLen > 0) {
      processCompletePacket(deNibbled, deNibbledLen);
    }
    
    // Reset for next packet
    free(reassembly.buffer);
    reassembly.buffer = nullptr;
  }
  
  return true;
}

bool BLEBridge::processCompletePacket(const uint8_t* payload, size_t len) {
  if (len < 4) return false;
  
  uint16_t cmdType = (payload[0] << 8) | payload[1];
  
  // Verify CRC
  if (!SysexCodec::verifyCRC(payload, len)) {
    Serial.printf("[BLE] CRC error on cmd 0x%04X\n", cmdType);
    return false;
  }
  
  // Route to response processor
  processResponse(payload, len);
  return true;
}

void BLEBridge::processResponse(const uint8_t* payload, size_t len) {
  uint16_t cmdType = (payload[0] << 8) | payload[1];
  
  // Check if it's a response (0102) or command (0101)
  bool isResponse = (cmdType == CMD_GLOBAL_RESPONSE || 
                     cmdType == CMD_MODULE_STATE || 
                     cmdType == CMD_PARAMETER ||
                     cmdType == CMD_PRESET_SELECT ||
                     cmdType == CMD_SAVE_PRESET);
  
  if (isResponse) {
    uint8_t moduleId = payload[8];
    
    switch (cmdType) {
      case CMD_MODULE_STATE:
      case CMD_GLOBAL_RESPONSE: {
        // Module state response: payload[24] = state (0=off, 1=on)
        if (len >= 26) {
          bool state = (payload[24] != 0);
          moduleStates[moduleId] = state;
          
          // Also parse effect type if present
          if (len >= 40) {
            effectTypes[moduleId] = payload[40];
          }
          
          // Parse parameters if present
          if (len >= 50) {
            for (int i = 0; i < 16 && (44 + i * 6) < len; i++) {
              uint32_t val = 0;
              for (int j = 0; j < 4; j++) {
                val |= ((uint32_t)payload[44 + i * 6 + j]) << (j * 8);
              }
              paramValues[moduleId][i] = val;
            }
          }
        }
        break;
      }
      
      case CMD_PRESET_SELECT: {
        // Preset name response - payload[20] contains 40-char name
        if (len >= 60) {
          char name[41];
          parsePresetName(payload, len, name);
          // Store in preset manager
          PresetManager::getInstance().setPresetName(moduleId, name);
        }
        break;
      }
      
      case CMD_SAVE_PRESET: {
        // Save confirmation
        Serial.printf("[BLE] Preset %d saved\n", moduleId);
        break;
      }
      
      default:
        break;
    }
    
    // Call user callback
    if (sysexCallback) {
      sysexCallback(payload, len);
    }
  }
}

void BLEBridge::handleNameResponse(const uint8_t* payload, size_t len) {
  char name[41];
  if (parsePresetName(payload, len, name)) {
    PresetManager::getInstance().setPresetName(syncPresetIdx, name);
    Serial.printf("[BLE] Preset %d: %s\n", syncPresetIdx, name);
  }
}

void BLEBridge::handlePresetNumResponse(const uint8_t* payload, size_t len) {
  if (len >= 12) {
    cachedPreset = payload[8];
    PresetManager::getInstance().setActivePreset(cachedPreset);
    Serial.printf("[BLE] Active preset: %d\n", cachedPreset);
  }
}

void BLEBridge::handleStateResponse(const uint8_t* payload, size_t len) {
  cacheState(payload, len);
}

void BLEBridge::cacheState(const uint8_t* payload, size_t len) {
  if (len < 26) return;
  
  uint8_t moduleId = payload[8];
  if (moduleId < 1 || moduleId > 9) return;
  
  bool state = (payload[24] != 0);
  moduleStates[moduleId] = state;
  
  if (len >= 40) {
    effectTypes[moduleId] = payload[40];
  }
  
  // Cache common parameters
  if (moduleId == MOD_DRV) {
    if (len >= 50) {
      paramValues[MOD_DRV][0] = payload[44] | (payload[45] << 8); // volume
      paramValues[MOD_DRV][1] = payload[50] | (payload[51] << 8); // gain
      paramValues[MOD_DRV][2] = payload[56] | (payload[57] << 8); // tone
    }
  } else if (moduleId == MOD_AMP) {
    if (len >= 50) {
      paramValues[MOD_AMP][0] = payload[44] | (payload[45] << 8); // volume
      paramValues[MOD_AMP][1] = payload[50] | (payload[51] << 8); // gain
      paramValues[MOD_AMP][2] = payload[56] | (payload[57] << 8); // bass
      paramValues[MOD_AMP][3] = payload[62] | (payload[63] << 8); // mid
      paramValues[MOD_AMP][4] = payload[68] | (payload[69] << 8); // treble
    }
  }
  
  PresetManager::getInstance().cacheModuleState(moduleId, state, effectTypes[moduleId], paramValues[moduleId]);
}

bool BLEBridge::parsePresetName(const uint8_t* payload, size_t payloadLen, char* nameOut) {
  if (payloadLen < 60) return false;
  // Name starts at offset 20, 40 characters
  for (int i = 0; i < 40; i++) {
    char c = payload[20 + i];
    if (c == 0 || c == 0xFF) break;
    nameOut[i] = (c >= 32 && c < 127) ? c : '?';
  }
  nameOut[40] = '\0';
  // Trim trailing spaces
  int len = strlen(nameOut);
  while (len > 0 && nameOut[len-1] == ' ') nameOut[--len] = '\0';
  return true;
}

// ===================== COMMAND BUILDERS =====================

void BLEBridge::buildAndSendPresetSelect(uint8_t presetIdx) {
  uint8_t payload[64];
  memset(payload, 0, sizeof(payload));
  
  payload[0] = 0x04; payload[1] = 0x03; // CMD_PRESET_SELECT
  payload[8] = presetIdx;
  
  size_t len = SysexCodec::buildCommandHeader(CMD_PRESET_SELECT, payload);
  // Pad to minimum length
  if (len < 12) len = 12;
  
  sendCommand(payload, len, CMD_PRESET_SELECT);
}

void BLEBridge::buildAndSendModuleToggle(uint8_t moduleId, bool on) {
  uint8_t payload[64];
  memset(payload, 0, sizeof(payload));
  
  payload[0] = 0x04; payload[1] = 0x09; // CMD_MODULE_STATE
  payload[8] = moduleId;
  payload[24] = on ? 1 : 0;
  
  size_t len = SysexCodec::buildCommandHeader(CMD_MODULE_STATE, payload);
  if (len < 26) len = 26;
  
  sendCommand(payload, len, CMD_MODULE_STATE);
}

void BLEBridge::buildAndSendParameterSet(uint8_t moduleId, uint8_t paramOffset, uint32_t value) {
  uint8_t payload[64];
  memset(payload, 0, sizeof(payload));
  
  payload[0] = 0x04; payload[1] = 0x08; // CMD_PARAMETER
  payload[8] = moduleId;
  payload[24] = 0; // alg ID
  
  // Value as little-endian at paramOffset
  for (int i = 0; i < 4; i++) {
    if (paramOffset + i < 64) {
      payload[paramOffset + i] = (value >> (i * 8)) & 0xFF;
    }
  }
  
  size_t len = SysexCodec::buildCommandHeader(CMD_PARAMETER, payload);
  if (len < paramOffset + 4) len = paramOffset + 4;
  
  sendCommand(payload, len, CMD_PARAMETER);
}

void BLEBridge::buildAndSendSavePreset(uint8_t presetIdx) {
  uint8_t payload[64];
  memset(payload, 0, sizeof(payload));
  
  payload[0] = 0x04; payload[1] = 0x0A; // CMD_SAVE_PRESET
  payload[8] = presetIdx;
  
  // Name at offset 20
  const char* name = PresetManager::getInstance().getPresetName(presetIdx);
  if (name) {
    strncpy((char*)&payload[20], name, 40);
  }
  
  size_t len = SysexCodec::buildCommandHeader(CMD_SAVE_PRESET, payload);
  if (len < 60) len = 60;
  
  sendCommand(payload, len, CMD_SAVE_PRESET);
}

// ===================== SEND COMMAND =====================

bool BLEBridge::sendCommand(const uint8_t* payload, size_t payloadLen, uint16_t cmdType) {
  if (!isConnected()) {
    Serial.println("[BLE] Not connected, command queued");
    // Add to queue
    if ((queueTail + 1) % 16 == queueHead) return false; // queue full
    
    memcpy(cmdQueue[queueTail].payload, payload, payloadLen);
    cmdQueue[queueTail].len = payloadLen;
    cmdQueue[queueTail].cmdType = cmdType;
    cmdQueue[queueTail].timestamp = millis();
    queueTail = (queueTail + 1) % 16;
    return true;
  }
  
  uint8_t blePacket[256];
  size_t bleLen = SysexCodec::wrapBLEPacket(payload, payloadLen, 1, 1, blePacket);
  
  if (!pRemoteCharacteristic) {
    Serial.println("[BLE] No characteristic, queuing");
    return false;
  }
  
  bool success = pRemoteCharacteristic->writeValue(blePacket, bleLen, true);
  if (success) {
    Serial.printf("[BLE] Sent cmd 0x%04X, %d bytes\n", cmdType, bleLen);
  } else {
    Serial.printf("[BLE] Failed to send cmd 0x%04X\n", cmdType);
  }
  
  delay(BLE_COMMAND_DELAY_MS);
  return success;
}

bool BLEBridge::sendCommandQueue(const uint8_t* payload, size_t payloadLen, uint16_t cmdType) {
  if ((queueTail + 1) % 16 == queueHead) return false;
  
  memcpy(cmdQueue[queueTail].payload, payload, payloadLen);
  cmdQueue[queueTail].len = payloadLen;
  cmdQueue[queueTail].cmdType = cmdType;
  cmdQueue[queueTail].timestamp = millis();
  queueTail = (queueTail + 1) % 16;
  return true;
}

void BLEBridge::sendQueuedCommands() {
  while (queueHead != queueTail && isConnected()) {
    CommandQueueEntry* entry = &cmdQueue[queueHead];
    if (millis() - entry->timestamp < BLE_COMMAND_DELAY_MS) break;
    
    sendCommand(entry->payload, entry->len, entry->cmdType);
    queueHead = (queueHead + 1) % 16;
  }
}

// ===================== STATE QUERIES =====================

uint8_t BLEBridge::getActivePreset() {
  return cachedPreset;
}

bool BLEBridge::getModuleState(uint8_t moduleId, bool& state) {
  if (moduleId < 1 || moduleId > 9) return false;
  state = moduleStates[moduleId];
  return true;
}

bool BLEBridge::getParameter(uint8_t moduleId, uint8_t paramOffset, uint32_t& value) {
  if (moduleId < 1 || moduleId > 9) return false;
  value = paramValues[moduleId][paramOffset / 6];
  return true;
}

bool BLEBridge::isSyncing() {
  return (state == BLE_SYNCING);
}

bool BLEBridge::syncComplete() {
  return (state == BLE_READY);
}

uint8_t BLEBridge::calculateChecksum(const uint8_t* data, size_t len) {
  uint8_t crc = 0x00;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int j = 0; j < 8; j++) {
      if (crc & 0x80) {
        crc = (crc << 1) ^ 0x07;
      } else {
        crc = (crc << 1);
      }
    }
  }
  return crc;
}
