#include "Switches.h"
#include "PresetManager.h"
#include "BLE_Bridge.h"
#include "SysexCodec.h"
#include <string.h>

Switches::Switches() {
  // Pin mappings from config.h
  switchPins[0] = {SW1_PIN, SW_ACTION_PRESET_4, SW_ACTION_FX1_TOGGLE};
  switchPins[1] = {SW2_PIN, SW_ACTION_PRESET_5, SW_ACTION_FX2_TOGGLE};
  switchPins[2] = {SW3_PIN, SW_ACTION_PRESET_6, SW_ACTION_DLY_TOGGLE};
  switchPins[3] = {SW4_PIN, SW_ACTION_PRESET_7, SW_ACTION_CC58_TOGGLE};
  
  memset(switches, 0, sizeof(switches));
  cachedDRVState = false;
  cachedFX1State = false;
  cachedFX2State = false;
  cachedDLYState = false;
}

void Switches::begin() {
  for (int i = 0; i < NUM_SWITCHES; i++) {
    pinMode(switchPins[i].pin, INPUT_PULLUP);
  }
}

void Switches::loop() {
  for (int i = 0; i < NUM_SWITCHES; i++) {
    processSwitch((SwitchID)i, switchPins[i].pin);
  }
  updateCachedStates();
}

SwitchAction Switches::checkAction(SwitchID swId) {
  if (swId >= NUM_SWITCHES) return SW_ACTION_NONE;
  
  SwitchState& sw = switches[swId];
  uint32_t now = millis();
  
  // Check for long press completion
  if (sw.isPressed && !sw.longPressFired && (now - sw.pressStartTime >= LONG_PRESS_MS)) {
    sw.longPressFired = true;
    return sw.longPressAction;
  }
  
  // Check for short press (release after short press)
  if (!sw.isPressed && sw.pressCount > 0 && !sw.longPressFired) {
    if (sw.pressCount == 1) {
      // First press - this is the preset select (handled immediately)
      // But we return it so main loop can act on it
      if (now - sw.lastPressTime < 500) {  // within 500ms window
        return (SwitchAction)switchPins[swId].presetAction;
      }
    } else if (sw.pressCount == 2) {
      // Second press - DRV toggle
      return SW_ACTION_DRV_TOGGLE;
    } else if (sw.pressCount == 3) {
      // Third press - DRV toggle off
      return SW_ACTION_DRV_TOGGLE_OFF;
    }
    
    // Reset after action taken
    resetSwitch((SwitchID)swId);
  }
  
  return SW_ACTION_NONE;
}

bool Switches::isSwitchPressed(SwitchID swId) {
  if (swId >= NUM_SWITCHES) return false;
  return switches[swId].isPressed;
}

uint8_t Switches::getPressCount(SwitchID swId) {
  if (swId >= NUM_SWITCHES) return SW_ACTION_NONE;
  return switches[swId].pressCount;
}

void Switches::resetAll() {
  for (int i = 0; i < NUM_SWITCHES; i++) {
    resetSwitch((SwitchID)i);
  }
}

bool Switches::getDRVState() {
  return cachedDRVState;
}

bool Switches::getFX1State() {
  return cachedFX1State;
}

bool Switches::getFX2State() {
  return cachedFX2State;
}

bool Switches::getDLYState() {
  return cachedDLYState;
}

uint8_t Switches::getCC58State() {
  return switches[3].cc58State;
}

void Switches::updateCachedStates() {
  // Read from preset manager cache
  bool drv, fx1, fx2, dly;
  PresetManager::getInstance().getModuleState(MOD_DRV, drv);
  PresetManager::getInstance().getModuleState(MOD_FX1, fx1);
  PresetManager::getInstance().getModuleState(MOD_FX2, fx2);
  PresetManager::getInstance().getModuleState(MOD_DLY, dly);
  
  cachedDRVState = drv;
  cachedFX1State = fx1;
  cachedFX2State = fx2;
  cachedDLYState = dly;
}

void Switches::processSwitch(SwitchID id, uint8_t pin) {
  if (id >= NUM_SWITCHES) return;
  
  SwitchState& sw = switches[id];
  uint32_t now = millis();
  
  uint8_t pinState = digitalRead(pin);
  
  // Debounce logic
  if (pinState != sw.lastPinState) {
    if (now - sw.lastStableTime > SWITCH_DEBOUNCE_MS) {
      sw.stableCount++;
      if (sw.stableCount >= 3) {
        sw.lastStableTime = now;
        sw.lastPinState = pinState;
        
        if (pinState == LOW && !sw.isPressed) {
          // Button pressed
          sw.isPressed = true;
          sw.pressStartTime = now;
          sw.longPressFired = false;
          sw.pressCount++;
          sw.lastPressTime = now;
          
          // Handle based on press count
          if (sw.pressCount == 1) {
            // First press - select preset
            handleShortPress(id);
          } else if (sw.pressCount == 2) {
            // Second press - toggle DRV
            handleShortPress(id);
          } else if (sw.pressCount == 3) {
            // Third press - toggle DRV off
            handleShortPress(id);
          }
        } else if (pinState == HIGH && sw.isPressed) {
          // Button released - if not long press fired, count it
          if (!sw.longPressFired) {
            // Short press completed - action already handled in checkAction
          }
          sw.isPressed = false;
        }
      }
    }
  } else {
    // Pin stable - reset stable count
    if (sw.stableCount > 0) {
      sw.stableCount = 0;
    }
  }
}

void Switches::handleShortPress(SwitchID id) {
  // This is called when button is pressed (not released)
  // The actual action is returned by checkAction() when button is released
  
  SwitchState& sw = switches[id];
  
  if (sw.pressCount == 1) {
    // Select preset
    uint8_t preset = (uint8_t)switchPins[id].presetAction;
    
    // Only act if different from current preset
    uint8_t currentPreset = PresetManager::getInstance().getActivePreset();
    if (preset != currentPreset) {
      // Send preset select command
      uint8_t payload[64];
      memset(payload, 0, sizeof(payload));
      
      // CMD_PRESET_SELECT: 0403
      payload[0] = 0x04;
      payload[1] = 0x03;
      payload[8] = preset;
      
      size_t len = SysexCodec::buildCommandHeader(CMD_PRESET_SELECT, payload);
      if (len < 12) len = 12;
      
      extern BLEBridge* g_bleBridge;
      if (g_bleBridge) {
        g_bleBridge->sendCommand(payload, len, CMD_PRESET_SELECT);
      }
      
      // Update cached preset
      PresetManager::getInstance().setActivePreset(preset);
      
      // Reset other switches (preset change resets their counters)
      resetAll();
      
      // Load encoder parameter memory for this preset
      extern Encoders* g_encoders;
      if (g_encoders) {
        for (int e = 0; e < 4; e++) {
          uint8_t paramIdx;
          if (PresetManager::getInstance().getEncoderParam(preset, e, paramIdx)) {
            g_encoders->setCurrentParameter(e, 
              (e == 0) ? 0 : ((e == 1) ? MOD_DRV : (e == 2) ? MOD_AMP : MOD_EQ),
              paramIdx);
          }
        }
      }
    }
  } else if (sw.pressCount == 2) {
    // Toggle DRV
    extern BLEBridge* g_bleBridge;
    if (g_bleBridge) {
      uint8_t payload[64];
      memset(payload, 0, sizeof(payload));
      
      // CMD_MODULE_STATE: 0409
      payload[0] = 0x04;
      payload[1] = 0x09;
      payload[8] = MOD_DRV;
      
      // Toggle: if currently on, turn off; if off, turn on
      bool currentState;
      PresetManager::getInstance().getModuleState(MOD_DRV, currentState);
      payload[24] = currentState ? 0 : 1;
      
      size_t len = SysexCodec::buildCommandHeader(CMD_MODULE_STATE, payload);
      if (len < 26) len = 26;
      
      g_bleBridge->sendCommand(payload, len, CMD_MODULE_STATE);
    }
  } else if (sw.pressCount == 3) {
    // Toggle DRV off (force off)
    extern BLEBridge* g_bleBridge;
    if (g_bleBridge) {
      uint8_t payload[64];
      memset(payload, 0, sizeof(payload));
      
      payload[0] = 0x04;
      payload[1] = 0x09;
      payload[8] = MOD_DRV;
      payload[24] = 0;  // force off
      
      size_t len = SysexCodec::buildCommandHeader(CMD_MODULE_STATE, payload);
      if (len < 26) len = 26;
      
      g_bleBridge->sendCommand(payload, len, CMD_MODULE_STATE);
    }
  }
}

void Switches::handleLongPress(SwitchID id) {
  SwitchState& sw = switches[id];
  
  if (id == SW_1) {
    // FX1 toggle
    extern BLEBridge* g_bleBridge;
    if (g_bleBridge) {
      uint8_t payload[64];
      memset(payload, 0, sizeof(payload));
      
      payload[0] = 0x04;
      payload[1] = 0x09;
      payload[8] = MOD_FX1;
      
      bool currentState;
      PresetManager::getInstance().getModuleState(MOD_FX1, currentState);
      payload[24] = currentState ? 0 : 1;
      
      size_t len = SysexCodec::buildCommandHeader(CMD_MODULE_STATE, payload);
      if (len < 26) len = 26;
      
      g_bleBridge->sendCommand(payload, len, CMD_MODULE_STATE);
    }
  } else if (id == SW_2) {
    // FX2 toggle
    extern BLEBridge* g_bleBridge;
    if (g_bleBridge) {
      uint8_t payload[64];
      memset(payload, 0, sizeof(payload));
      
      payload[0] = 0x04;
      payload[1] = 0x09;
      payload[8] = MOD_FX2;
      
      bool currentState;
      PresetManager::getInstance().getModuleState(MOD_FX2, currentState);
      payload[24] = currentState ? 0 : 1;
      
      size_t len = SysexCodec::buildCommandHeader(CMD_MODULE_STATE, payload);
      if (len < 26) len = 26;
      
      g_bleBridge->sendCommand(payload, len, CMD_MODULE_STATE);
    }
  } else if (id == SW_3) {
    // DLY toggle
    extern BLEBridge* g_bleBridge;
    if (g_bleBridge) {
      uint8_t payload[64];
      memset(payload, 0, sizeof(payload));
      
      payload[0] = 0x04;
      payload[1] = 0x09;
      payload[8] = MOD_DLY;
      
      bool currentState;
      PresetManager::getInstance().getModuleState(MOD_DLY, currentState);
      payload[24] = currentState ? 0 : 1;
      
      size_t len = SysexCodec::buildCommandHeader(CMD_MODULE_STATE, payload);
      if (len < 26) len = 26;
      
      g_bleBridge->sendCommand(payload, len, CMD_MODULE_STATE);
    }
  } else if (id == SW_4) {
    // CC58 toggle
    sw.cc58State = (sw.cc58State == 127) ? 0 : 127;
    
    // Build MIDI CC message (not SysEx, just 3-byte CC)
    uint8_t ccMsg[3];
    ccMsg[0] = 0xB0 | 0;  // CC message, channel 1
    ccMsg[1] = 58;         // CC number 58
    ccMsg[2] = sw.cc58State;
    
    extern BLEBridge* g_bleBridge;
    if (g_bleBridge) {
      g_bleBridge->forwardToBLE(ccMsg, 3);
    }
  }
}

void Switches::resetSwitch(SwitchID id) {
  if (id >= NUM_SWITCHES) return;
  switches[id].pressCount = 0;
  switches[id].isPressed = false;
  switches[id].longPressFired = false;
  switches[id].stableCount = 0;
}
