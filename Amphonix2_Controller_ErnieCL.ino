#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <SPI.h>
#include <SD.h>
#include "config.h"
#include "types.h"
#include "Globals.h"
#include "SysexCodec.h"
#include "BLE_Bridge.h"
#include "PresetManager.h"
#include "Encoders.h"
#include "Switches.h"
#include "OLED_Display.h"
#include "MIDI_Bridge.h"

// ===================== GLOBAL INSTANCES =====================

BLEBridge* g_bleBridge = nullptr;
PresetManager* g_presetManager = nullptr;
Encoders* g_encoders = nullptr;
Switches* g_switches = nullptr;
OLEDDisplay* g_display = nullptr;
MIDIBridge* g_midiBridge = nullptr;

// ===================== STATUS MESSAGES =====================

const char* STATUS_CONNECTING = "Connecting...";
const char* STATUS_SYNCING = "Syncing...";
const char* STATUS_READY = "Ready";
const char* STATUS_SAVING = "Saving...";
const char* STATUS_ERROR = "Error!";

// ===================== BLE SERVER FOR ANDROID APP =====================

class BridgeCallbacks: public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    Serial.println("[BLE] Android app connected");
    if (g_display) {
      g_display->updateStatusMessage("App Connected");
    }
  }
  
  void onDisconnect(BLEServer* pServer) {
    Serial.println("[BLE] Android app disconnected");
    if (g_display) {
      g_display->updateStatusMessage("App Disconnected");
    }
  }
};

class MidiCharacteristicCallbacks: public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pChar) {
    String val = pChar->getValue();
    if (val.length() > 0) {
      // Forward to device
      if (g_bleBridge) {
        g_bleBridge->forwardToBLE((const uint8_t*)val.c_str(), val.length());
      }
      
      // Also parse for SysEx
      if (g_midiBridge) {
        g_midiBridge->sendSysEx((const uint8_t*)val.c_str(), val.length());
      }
    }
  }
};

// ===================== FORWARD DECLARATIONS =====================

void onBLEBridgeSysEx(const uint8_t* payload, size_t len);
void onBLEBridgeConnected(BLEBridge::BLEState state);
void onMidiSysEx(const uint8_t* payload, size_t len);
void processEncoderActions();
void processSwitchActions();
void updateOLED();

// ===================== SETUP =====================

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n=== Amphonix2 Controller Starting ===");
  
  // Initialize managers
  g_presetManager = &PresetManager::getInstance();
  g_encoders = new Encoders();
  g_switches = new Switches();
  g_display = new OLEDDisplay();
  g_midiBridge = new MIDIBridge();
  
  // Initialize BLE Bridge
  g_bleBridge = new BLEBridge();
  g_bleBridge->onSysexReceived(onBLEBridgeSysEx);
  g_bleBridge->onConnectionStateChanged(onBLEBridgeConnected);
  
  // Initialize OLED
  if (!g_display->begin()) {
    Serial.println("[ERR] OLED init failed - continuing without display");
  }
  
  // Initialize MIDI Bridge
  g_midiBridge->begin();
  g_midiBridge->onSysExReceived(onMidiSysEx);
  
  // Initialize hardware
  g_encoders->begin();
  g_switches->begin();
  
  // Start BLE Bridge
  g_bleBridge->begin();
  
  // Start BLE Server for Android app
  setupBLEServer();
  
  Serial.println("[INIT] Setup complete");
  if (g_display) {
    g_display->updateStatusMessage("Starting...");
  }
}

// ===================== BLE SERVER FOR ANDROID APP =====================

BLECharacteristic* pMidiCharacteristic = nullptr;

void setupBLEServer() {
  BLEDevice::init(BLE_DEVICE_NAME);
  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(new BridgeCallbacks());
  
  BLEService* pService = pServer->createService(MIDI_SERVICE_UUID);
  
  pMidiCharacteristic = pService->createCharacteristic(
    MIDI_CHAR_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR | BLECharacteristic::PROPERTY_NOTIFY
  );
  
  pMidiCharacteristic->addDescriptor(new BLE2902());
  pMidiCharacteristic->setCallbacks(new MidiCharacteristicCallbacks());
  
  pService->start();
  
  BLEAdvertising* pAdv = BLEDevice::getAdvertising();
  pAdv->addServiceUUID(MIDI_SERVICE_UUID);
  pAdv->setScanResponse(true);
  pAdv->setMinPreferred(0x06);
  pAdv->setMinPreferred(0x12);
  pAdv->start();
  
  Serial.println("[BLE] Bridge server started - waiting for Android app");
}

// ===================== MAIN LOOP =====================

void loop() {
  static uint32_t lastOLEDUpdate = 0;
  static uint32_t lastEncoderProcess = 0;
  static uint32_t lastSwitchProcess = 0;
  static uint32_t lastMIDIProcess = 0;
  
  uint32_t now = millis();
  
  // Process BLE Bridge
  if (g_bleBridge) {
    g_bleBridge->loop();
  }
  
  // Process encoders (every 5ms for responsiveness)
  if (now - lastEncoderProcess >= 5) {
    lastEncoderProcess = now;
    processEncoderActions();
  }
  
  // Process switches (every 10ms)
  if (now - lastSwitchProcess >= 10) {
    lastSwitchProcess = now;
    processSwitchActions();
  }
  
  // Process USB/BLE MIDI input (every 10ms)
  if (now - lastMIDIProcess >= 10) {
    lastMIDIProcess = now;
    g_midiBridge->loop();
  }
  
  // Update OLED (every 100ms)
  if (now - lastOLEDUpdate >= DISPLAY_UPDATE_MS) {
    lastOLEDUpdate = now;
    updateOLED();
  }
  
  // Handle pending SysEx from MIDI bridge
  if (g_midiBridge && g_midiBridge->hasPendingData()) {
    size_t len;
    uint8_t* data = g_midiBridge->getPendingData(len);
    if (len > 0) {
      onMidiSysEx(data, len);
      g_midiBridge->clearPending();
    }
  }
}

// ===================== ENCODER PROCESSING =====================

void processEncoderActions() {
  if (!g_encoders) return;
  
  for (int i = 0; i < 4; i++) {
    auto& enc = g_encoders->getEncoder(i);
    
    // Check for button short press
    if (enc.btnAction == ENC_BTN_SHORT_PRESS) {
      // For now, only ENC1 long press does something (save)
      // Short press on encoders is ignored per spec
      enc.btnAction = ENC_BTN_NONE;
    }
    
    // Check for button long press
    if (enc.btnAction == ENC_BTN_LONG_PRESS) {
      if (i == 0) {
        // ENC1: Save preset
        g_encoders->doSavePreset();
        if (g_display) {
          g_display->updateStatusMessage(STATUS_SAVING);
        }
      } else {
        // ENC2/3/4: Cycle parameter
        g_encoders->cycleParameter(i);
        
        // Update display with new parameter
        const Encoders::EncoderParamDef& def = Encoders::ENC_PARAM_DEFS[i];
        uint8_t newIdx = enc.paramCycleIndex;
        char label[8];
        strncpy(label, def.labels[newIdx], 7);
        label[7] = '\0';
        
        if (g_display) {
          g_display->updateEncoderStatus(i, label, newIdx);
        }
      }
      enc.btnAction = ENC_BTN_NONE;
    }
    
    // Check for rotation
    if (enc.detentCount > 0) {
      int32_t oldVal = enc.position;
      
      // Apply acceleration
      g_encoders->applyAcceleration(enc);
      
      // Calculate delta
      int32_t delta = enc.position - oldVal;
      
      if (delta != 0) {
        // Get current value and apply delta
        int32_t currentVal = g_encoders->getCurrentValue(i);
        int32_t newVal = currentVal + delta;
        
        // Clamp
        if (newVal < PARAM_MIN) newVal = PARAM_MIN;
        if (newVal > PARAM_MAX) newVal = PARAM_MAX;
        
        // Send to device
        g_encoders->setParamValue(i, newVal);
        
        // Update OLED if this encoder is active
        const Encoders::EncoderParamDef& def = Encoders::ENC_PARAM_DEFS[i];
        char label[8];
        strncpy(label, def.labels[enc.currentParamIdx], 7);
        label[7] = '\0';
        
        if (g_display) {
          g_display->updateParameter(label, newVal, PARAM_MIN, PARAM_MAX);
        }
      }
      
      enc.detentCount = 0;
    }
  }
}

// ===================== SWITCH PROCESSING =====================

void processSwitchActions() {
  if (!g_switches) return;
  
  for (int i = 0; i < 4; i++) {
    SwitchAction action = g_switches->checkAction((SwitchID)i);
    
    if (action != 0) {
      handleSwitchAction(action);
    }
  }
}

void handleSwitchAction(SwitchAction action) {
  Serial.printf("[SW] Action: %d\n", action);
  
  if (action >= SW_ACTION_PRESET_4 && action <= SW_ACTION_PRESET_7) {
    // Preset select (SW1=4, SW2=5, SW3=6, SW4=7)
    uint8_t preset = (uint8_t)action;
    
    // Send preset select
    uint8_t payload[64];
    memset(payload, 0, sizeof(payload));
    
    payload[0] = 0x04;
    payload[1] = 0x03;  // CMD_PRESET_SELECT
    payload[8] = preset;
    
    size_t len = SysexCodec::buildCommandHeader(CMD_PRESET_SELECT, payload);
    if (len < 12) len = 12;
    
    if (g_bleBridge) {
      g_bleBridge->sendCommand(payload, len, CMD_PRESET_SELECT);
    }
    
    g_presetManager->setActivePreset(preset);
    g_switches->resetAll();
    
    // Load encoder memory for this preset
    for (int e = 0; e < 4; e++) {
      uint8_t paramIdx;
      if (g_presetManager->getEncoderParam(preset, e, paramIdx)) {
        g_encoders->setCurrentParameter(e, 
          (e == 0) ? 0 : ((e == 1) ? MOD_DRV : (e == 2) ? MOD_AMP : MOD_EQ),
          paramIdx);
      }
    }
    
    if (g_display) {
      g_display->updateStatusMessage(STATUS_READY);
    }
  }
  else if (action == SW_ACTION_DRV_TOGGLE) {
    // Toggle DRV
    toggleModule(MOD_DRV);
  }
  else if (action == SW_ACTION_DRV_TOGGLE_OFF) {
    // Force DRV off
    setModuleState(MOD_DRV, false);
  }
  else if (action == SW_ACTION_FX1_TOGGLE) {
    toggleModule(MOD_FX1);
  }
  else if (action == SW_ACTION_FX2_TOGGLE) {
    toggleModule(MOD_FX2);
  }
  else if (action == SW_ACTION_DLY_TOGGLE) {
    toggleModule(MOD_DLY);
  }
  else if (action == SW_ACTION_CC58_TOGGLE) {
    // CC58 toggle handled in Switches.cpp long press
  }
}

void toggleModule(uint8_t moduleId) {
  bool currentState;
  if (g_presetManager->getModuleState(moduleId, currentState)) {
    setModuleState(moduleId, !currentState);
  } else {
    setModuleState(moduleId, true);
  }
}

void setModuleState(uint8_t moduleId, bool on) {
  uint8_t payload[64];
  memset(payload, 0, sizeof(payload));
  
  payload[0] = 0x04;
  payload[1] = 0x09;  // CMD_MODULE_STATE
  payload[8] = moduleId;
  payload[24] = on ? 1 : 0;
  
  size_t len = SysexCodec::buildCommandHeader(CMD_MODULE_STATE, payload);
  if (len < 26) len = 26;
  
  if (g_bleBridge) {
    g_bleBridge->sendCommand(payload, len, CMD_MODULE_STATE);
  }
}

// ===================== OLED UPDATE =====================

void updateOLED() {
  if (!g_display) return;
  
  uint8_t preset = g_presetManager->getActivePreset();
  const char* pName = g_presetManager->getPresetName(preset);
  
  bool drv, fx1, fx2, dly, amp, eq;
  g_presetManager->getModuleState(MOD_DRV, drv);
  g_presetManager->getModuleState(MOD_FX1, fx1);
  g_presetManager->getModuleState(MOD_FX2, fx2);
  g_presetManager->getModuleState(MOD_DLY, dly);
  g_presetManager->getModuleState(MOD_AMP, amp);
  g_presetManager->getModuleState(MOD_EQ, eq);
  
  g_display->updatePreset(preset, pName);
  g_display->updateActiveModules(drv, fx1, fx2, dly, amp, eq);
  
  // Connection status
  bool connected = false;
  bool synced = false;
  if (g_bleBridge) {
    connected = g_bleBridge->isConnected();
    synced = g_bleBridge->syncComplete();
  }
  g_display->updateConnectionStatus(connected, synced);
  
  if (!synced) {
    g_display->updateStatusMessage(STATUS_SYNCING);
  } else if (!connected) {
    g_display->updateStatusMessage(STATUS_CONNECTING);
  } else {
    g_display->updateStatusMessage(STATUS_READY);
  }
}

// ===================== CALLBACKS =====================

void onBLEBridgeSysEx(const uint8_t* payload, size_t len) {
  // Parse the response
  if (len < 4) return;
  
  uint16_t cmdType = (payload[0] << 8) | payload[1];
  
  switch (cmdType) {
    case CMD_MODULE_STATE:
    case CMD_GLOBAL_RESPONSE: {
      // Update cached module state
      if (len >= 26) {
        uint8_t moduleId = payload[8];
        bool state = (payload[24] != 0);
        g_presetManager->cacheModuleState(moduleId, state, 0, nullptr);
        
        // Update display
        if (g_display) {
          bool drv, fx1, fx2, dly, amp, eq;
          g_presetManager->getModuleState(MOD_DRV, drv);
          g_presetManager->getModuleState(MOD_FX1, fx1);
          g_presetManager->getModuleState(MOD_FX2, fx2);
          g_presetManager->getModuleState(MOD_DLY, dly);
          g_presetManager->getModuleState(MOD_AMP, amp);
          g_presetManager->getModuleState(MOD_EQ, eq);
          g_display->updateActiveModules(drv, fx1, fx2, dly, amp, eq);
        }
      }
      break;
    }
    
    case CMD_PRESET_SELECT: {
      // Update active preset from response
      if (len >= 12) {
        uint8_t newPreset = payload[8];
        g_presetManager->setActivePreset(newPreset);
        
        // Parse name if present
        if (len >= 60) {
          char name[41];
          for (int i = 0; i < 40 && i < len - 20; i++) {
            name[i] = payload[20 + i];
            if (name[i] == 0 || name[i] == 0xFF) break;
          }
          name[40] = '\0';
          g_presetManager->setPresetName(newPreset, name);
        }
        
        if (g_display) {
          const char* pName = g_presetManager->getPresetName(newPreset);
          g_display->updatePreset(newPreset, pName);
        }
      }
      break;
    }
    
    case CMD_PARAMETER: {
      // Update cached parameter
      if (len >= 30) {
        uint8_t moduleId = payload[8];
        uint32_t value = 0;
        for (int i = 0; i < 4; i++) {
          value |= ((uint32_t)payload[24 + i]) << (i * 8);
        }
        g_presetManager->setParameter(moduleId, 0, value);
      }
      break;
    }
    
    case CMD_SAVE_PRESET: {
      if (g_display) {
        g_display->updateStatusMessage(STATUS_READY);
      }
      break;
    }
    
    default:
      Serial.printf("[BLE] Unhandled response: 0x%04X\n", cmdType);
      break;
  }
}

void onBLEBridgeConnected(BLEBridge::BLEState state) {
  if (g_display) {
    switch (state) {
      case BLEBridge::BLE_CONNECTED:
        g_display->updateStatusMessage("Connected");
        break;
      case BLEBridge::BLE_READY:
        g_display->updateStatusMessage(STATUS_READY);
        break;
      case BLEBridge::BLE_DISCONNECTED:
        g_display->updateStatusMessage(STATUS_CONNECTING);
        break;
      default:
        break;
    }
  }
}

void onMidiSysEx(const uint8_t* payload, size_t len) {
  // Parse incoming SysEx from USB or Android app
  if (len < 4) return;
  
  uint16_t cmdType = (payload[0] << 8) | payload[1];
  
  // If from Android app, forward to device
  if (g_bleBridge && g_bleBridge->isConnected()) {
    g_bleBridge->forwardToBLE(payload, len);
  }
  
  // Also parse locally for state updates
  if (cmdType == CMD_MODULE_STATE || cmdType == CMD_GLOBAL_RESPONSE) {
    onBLEBridgeSysEx(payload, len);
  }
}