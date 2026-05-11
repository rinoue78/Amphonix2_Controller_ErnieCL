#include "PresetManager.h"
#include <string.h>

PresetManager& PresetManager::getInstance() {
  static PresetManager instance;
  return instance;
}

PresetManager::PresetManager() : activePreset(1) {
  initDefaults();
}

PresetManager::~PresetManager() {
}

void PresetManager::initDefaults() {
  for (int i = 0; i < 32; i++) {
    snprintf(presets[i].name, 41, "Preset %02d", i + 1);
    memset(presets[i].moduleStates, 0, sizeof(presets[i].moduleStates));
    memset(presets[i].effectTypes, 0, sizeof(presets[i].effectTypes));
    memset(presets[i].parameters, 0, sizeof(presets[i].parameters));
    
    // Default encoder params per preset
    presets[i].encoderParams[ENC_PRESET_VOL] = 0;  // preset volume
    presets[i].encoderParams[ENC_DRV_PARAMS] = DRV_VOLUME;
    presets[i].encoderParams[ENC_AMP_PARAMS] = AMP_VOLUME;
    presets[i].encoderParams[ENC_AMP_EQ] = AMP_BASS;
    
    presets[i].dirty = false;
  }
  
  // Set some default module states
  presets[0].moduleStates[MOD_AMP] = true;
  presets[0].moduleStates[MOD_EQ] = true;
  presets[0].parameters[MOD_AMP][0] = 70;  // amp vol
  presets[0].parameters[MOD_AMP][1] = 50;  // amp gain
  presets[0].parameters[MOD_EQ][0] = 50;  // bass
  presets[0].parameters[MOD_EQ][1] = 50;  // mid
  presets[0].parameters[MOD_EQ][2] = 50;  // treble
}

void PresetManager::setActivePreset(uint8_t preset) {
  if (preset >= 1 && preset <= 32) {
    activePreset = preset;
  }
}

uint8_t PresetManager::getActivePreset() {
  return activePreset;
}

void PresetManager::setPresetName(uint8_t idx, const char* name) {
  if (idx >= 1 && idx <= 32 && name) {
    strncpy(presets[idx - 1].name, name, 40);
    presets[idx - 1].name[40] = '\0';
  }
}

const char* PresetManager::getPresetName(uint8_t idx) {
  if (idx >= 1 && idx <= 32) {
    return presets[idx - 1].name;
  }
  return "Invalid";
}

void PresetManager::cacheModuleState(uint8_t moduleId, bool state, uint8_t effectType, uint32_t* params) {
  if (moduleId < 1 || moduleId > 9) return;
  
  int idx = moduleId - 1;
  presets[activePreset - 1].moduleStates[moduleId] = state;
  presets[activePreset - 1].effectTypes[moduleId] = effectType;
  
  if (params) {
    memcpy(presets[activePreset - 1].parameters[moduleId], params, sizeof(uint32_t) * 16);
  }
}

bool PresetManager::getModuleState(uint8_t moduleId, bool& state, uint8_t& effectType) {
  if (moduleId < 1 || moduleId > 9) return false;
  state = presets[activePreset - 1].moduleStates[moduleId];
  effectType = presets[activePreset - 1].effectTypes[moduleId];
  return true;
}

bool PresetManager::getModuleState(uint8_t moduleId, bool& state) {
  uint8_t effectType;
  return getModuleState(moduleId, state, effectType);
}

bool PresetManager::getParameter(uint8_t moduleId, uint8_t paramIdx, uint32_t& value) {
  if (moduleId < 1 || moduleId > 9 || paramIdx >= 16) return false;
  value = presets[activePreset - 1].parameters[moduleId][paramIdx];
  return true;
}

bool PresetManager::setParameter(uint8_t moduleId, uint8_t paramIdx, uint32_t value) {
  if (moduleId < 1 || moduleId > 9 || paramIdx >= 16) return false;
  presets[activePreset - 1].parameters[moduleId][paramIdx] = value;
  presets[activePreset - 1].dirty = true;
  return true;
}

void PresetManager::setEncoderParam(uint8_t preset, uint8_t encId, uint8_t paramIdx) {
  if (preset >= 1 && preset <= 32 && encId < 4) {
    presets[preset - 1].encoderParams[encId] = paramIdx;
  }
}

bool PresetManager::getEncoderParam(uint8_t preset, uint8_t encId, uint8_t& paramIdx) {
  if (preset >= 1 && preset <= 32 && encId < 4) {
    paramIdx = presets[preset - 1].encoderParams[encId];
    return true;
  }
  return false;
}

void PresetManager::markDirty(uint8_t preset) {
  if (preset >= 1 && preset <= 32) {
    presets[preset - 1].dirty = true;
  }
}

bool PresetManager::isDirty(uint8_t preset) {
  if (preset >= 1 && preset <= 32) {
    return presets[preset - 1].dirty;
  }
  return false;
}
