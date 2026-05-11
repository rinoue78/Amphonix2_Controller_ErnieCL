#ifndef ENCODERS_H
#define ENCODERS_H

#include <Arduino.h>
#include "config.h"
#include "types.h"
#include "BLE_Bridge.h"   // full include so BLEBridge is complete, not just forward-declared
#include "SysexCodec.h"

enum EncoderState {
  ENC_IDLE,
  ENC_ROTATING,
  ENC_BUTTON_PRESSED,
  ENC_BUTTON_LONG_PRESS
};

enum EncoderButtonAction {
  ENC_BTN_NONE,
  ENC_BTN_SHORT_PRESS,
  ENC_BTN_LONG_PRESS
};

struct EncoderStateData {
  int32_t  position;
  int32_t  lastPosition;
  uint32_t lastDetentTime;
  uint32_t lastMoveTime;
  uint32_t buttonPressTime;
  bool     buttonPressed;
  bool     buttonLongPressed;
  EncoderState       state;
  EncoderButtonAction btnAction;
  int32_t  accumulator;
  uint8_t  detentCount;
  uint32_t lastStableTime;
  uint8_t  stableCount;
  uint8_t  currentParamIdx;
  uint8_t  currentModuleId;
  uint8_t  paramCycleIndex;
};

class Encoders {
public:
  struct EncoderParamDef {
    uint8_t     moduleId;
    uint8_t     baseOffset;
    uint8_t     numParams;
    const char* labels[8];
  };

  static const uint8_t NUM_ENCODERS = 4;
  static const EncoderParamDef ENC_PARAM_DEFS[NUM_ENCODERS];

  Encoders();
  void begin();
  void loop();

  EncoderStateData& getEncoder(uint8_t id);
  void setCurrentParameter(uint8_t encId, uint8_t moduleId, uint8_t paramIdx);
  bool getCurrentParameter(uint8_t encId, uint8_t& moduleId, uint8_t& paramIdx);
  void cycleParameter(uint8_t encId);
  int32_t getCurrentValue(uint8_t encId);
  void getParameterRange(uint8_t encId, int32_t& minVal, int32_t& maxVal);
  void doSavePreset();
  void applyAcceleration(EncoderStateData& enc);
  void setParamValue(uint8_t encId, int32_t value);

private:
  void processEncoder(uint8_t id, int8_t pinA, int8_t pinB, int8_t pinBtn);
  int8_t  readPin(int8_t pin);
  int32_t getParamValue(uint8_t encId);

  EncoderStateData encoders[NUM_ENCODERS];

  struct EncoderPins { int8_t a, b, btn; };
  EncoderPins encoderPins[NUM_ENCODERS];
};

// Global pointer — defined in the .ino
extern Encoders* g_encoders;

#endif // ENCODERS_H
