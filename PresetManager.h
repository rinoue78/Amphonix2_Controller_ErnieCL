#ifndef PRESET_MANAGER_H
#define PRESET_MANAGER_H

#include <Arduino.h>
#include "config.h"
#include "types.h"

class PresetManager {
public:
  static PresetManager& getInstance();
  
  void setActivePreset(uint8_t preset);
  uint8_t getActivePreset();
  
  void setPresetName(uint8_t idx, const char* name);
  const char* getPresetName(uint8_t idx);
  
  void cacheModuleState(uint8_t moduleId, bool state, uint8_t effectType, uint32_t* params);
  bool getModuleState(uint8_t moduleId, bool& state, uint8_t& effectType);
  bool getModuleState(uint8_t moduleId, bool& state);  // convenience overload
  bool getParameter(uint8_t moduleId, uint8_t paramIdx, uint32_t& value);
  bool setParameter(uint8_t moduleId, uint8_t paramIdx, uint32_t value);
  
  // For encoder memory per preset
  void setEncoderParam(uint8_t preset, uint8_t encId, uint8_t paramIdx);
  bool getEncoderParam(uint8_t preset, uint8_t encId, uint8_t& paramIdx);
  
  void markDirty(uint8_t preset);
  bool isDirty(uint8_t preset);
  
private:
  PresetManager();
  ~PresetManager();
  PresetManager(const PresetManager&) = delete;
  PresetManager& operator=(const PresetManager&) = delete;
  
  struct PresetData {
    char name[41];
    bool moduleStates[10];
    uint8_t effectTypes[10];
    uint32_t parameters[10][16];
    uint8_t encoderParams[4];  // For ENC1-4: stores param index per preset
    bool dirty;
  };
  
  PresetData presets[32];
  uint8_t activePreset;
  
  void initDefaults();
};

#endif
