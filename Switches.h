#ifndef SWITCHES_H
#define SWITCHES_H

#include <Arduino.h>
#include "config.h"
#include "types.h"
#include "BLE_Bridge.h"
#include "Encoders.h"
#include "SysexCodec.h"
#include "PresetManager.h"

enum SwitchID {
  SW_1 = 0,
  SW_2 = 1,
  SW_3 = 2,
  SW_4 = 3,
  NUM_SWITCHES = 4
};

enum SwitchAction {
  SW_ACTION_NONE         = 0,
  SW_ACTION_PRESET_4     = 4,
  SW_ACTION_PRESET_5     = 5,
  SW_ACTION_PRESET_6     = 6,
  SW_ACTION_PRESET_7     = 7,
  SW_ACTION_DRV_TOGGLE   = 100,
  SW_ACTION_DRV_TOGGLE_OFF = 101,
  SW_ACTION_FX1_TOGGLE   = 201,
  SW_ACTION_FX2_TOGGLE   = 202,
  SW_ACTION_DLY_TOGGLE   = 203,
  SW_ACTION_CC58_TOGGLE  = 204
};

struct SwitchState {
  bool     isPressed;
  bool     longPressFired;
  uint32_t pressStartTime;
  uint32_t lastPressTime;
  uint8_t  pressCount;
  uint8_t  cc58State;
  uint32_t lastStableTime;
  uint8_t  stableCount;
  uint8_t  lastPinState;
  SwitchAction longPressAction;
};

class Switches {
public:
  Switches();
  void begin();
  void loop();

  SwitchAction checkAction(SwitchID swId);
  bool isSwitchPressed(SwitchID swId);
  uint8_t getPressCount(SwitchID swId);
  void resetAll();

  bool getDRVState();
  bool getFX1State();
  bool getFX2State();
  bool getDLYState();
  uint8_t getCC58State();

private:
  struct SwitchPins {
    uint8_t      pin;
    SwitchAction presetAction;
    SwitchAction longPressAction;
  };

  SwitchPins  switchPins[NUM_SWITCHES];
  SwitchState switches[NUM_SWITCHES];

  bool cachedDRVState;
  bool cachedFX1State;
  bool cachedFX2State;
  bool cachedDLYState;

  void processSwitch(SwitchID id, uint8_t pin);
  void handleShortPress(SwitchID id);
  void handleLongPress(SwitchID id);
  void resetSwitch(SwitchID id);
  void updateCachedStates();
};

#endif // SWITCHES_H
