#ifndef OLED_DISPLAY_H
#define OLED_DISPLAY_H

#include <Arduino.h>
#include "BLE_Bridge.h"
#include "Encoders.h"
#include "PresetManager.h"
#include "Switches.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "types.h"

class OLEDDisplay {
public:
  OLEDDisplay();
  ~OLEDDisplay();
  
  bool begin();
  void loop();
  
  // Update display content
  void updatePreset(uint8_t presetIdx, const char* presetName);
  void updateActiveModules(bool drv, bool fx1, bool fx2, bool dly, bool amp, bool eq);
  void updateParameter(const char* label, int32_t value, int32_t minVal, int32_t maxVal);
  void updateEncoderStatus(uint8_t encId, const char* label, uint8_t paramIdx);
  void updateConnectionStatus(bool connected, bool synced);
  void updateStatusMessage(const char* msg);
  
  // Clear display
  void clear();
  
  // Display helpers
  void setCursor(int x, int y);
  void print(const char* str);
  void print(int32_t val);
  void printHex(uint8_t val);
  
private:
  Adafruit_SSD1306* display;
  
  // Cached content (only redraw if changed)
  struct DisplayState {
    uint8_t presetIdx;
    char presetName[41];
    bool modules[6];  // DRV, FX1, FX2, DLY, AMP, EQ
    char paramLabel[17];
    int32_t paramValue;
    int32_t paramMin;
    int32_t paramMax;
    char encLabels[4][17];
    uint8_t encParamIdx[4];
    bool connected;
    bool synced;
    char statusMsg[33];
  };
  
  DisplayState current;
  DisplayState previous;
  
  uint32_t lastUpdateTime;
  
  void drawPresetLine();
  void drawModuleLine();
  void drawParamLine();
  void drawEncoderLine();
  void drawStatusLine();
  
  // Bar graph helper
  void drawBar(int x, int y, int w, int h, int32_t val, int32_t minV, int32_t maxV);
  
  static const uint8_t LINE_HEIGHT = 10;
  static const uint8_t LINE_SPACING = 2;
};

#endif
