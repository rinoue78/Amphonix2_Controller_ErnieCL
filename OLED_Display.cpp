#include "OLED_Display.h"
#include "config.h"
#include "PresetManager.h"
#include "Switches.h"
#include "Encoders.h"
#include <string.h>

OLEDDisplay::OLEDDisplay() 
  : display(nullptr)
  , lastUpdateTime(0)
{
  memset(&current, 0, sizeof(current));
  memset(&previous, 0, sizeof(previous));
}

OLEDDisplay::~OLEDDisplay() {
  if (display) {
    delete display;
  }
}

bool OLEDDisplay::begin() {
  Wire.begin(OLED_SDA, OLED_SCL);
  
  display = new Adafruit_SSD1306(128, 64, &Wire, -1);
  
  if (!display) {
    Serial.println("[OLED] Failed to allocate SSD1306");
    return false;
  }
  
  if (!display->begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("[OLED] SSD1306 init failed");
    delete display;
    display = nullptr;
    return false;
  }
  
  display->clearDisplay();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);
  display->setCursor(0, 0);
  display->println("Amphonix2");
  display->println("Init...");
  display->display();
  delay(1000);
  
  Serial.println("[OLED] SSD1306 OLED init OK");
  return true;
}

void OLEDDisplay::loop() {
  if (!display) return;
  
  // Only update every DISPLAY_UPDATE_MS
  if (millis() - lastUpdateTime < DISPLAY_UPDATE_MS) return;
  lastUpdateTime = millis();
  
  // Gather data
  uint8_t preset = PresetManager::getInstance().getActivePreset();
  const char* pName = PresetManager::getInstance().getPresetName(preset);
  
  bool drv, fx1, fx2, dly, amp, eq;
  PresetManager::getInstance().getModuleState(MOD_DRV, drv);
  PresetManager::getInstance().getModuleState(MOD_FX1, fx1);
  PresetManager::getInstance().getModuleState(MOD_FX2, fx2);
  PresetManager::getInstance().getModuleState(MOD_DLY, dly);
  PresetManager::getInstance().getModuleState(MOD_AMP, amp);
  PresetManager::getInstance().getModuleState(MOD_EQ, eq);
  
  // Get current parameter from encoders
  extern Encoders* g_encoders;
  int32_t paramVal = 0;
  char paramLabel[17] = "---";
  int32_t paramMin = 0, paramMax = 100;
  
  if (g_encoders) {
    for (int e = 0; e < 4; e++) {
      if (g_encoders->getEncoder(e).detentCount > 0) {
        paramVal = g_encoders->getCurrentValue(e);
        
        const Encoders::EncoderParamDef& def = Encoders::ENC_PARAM_DEFS[e];
        strncpy(paramLabel, def.labels[g_encoders->getEncoder(e).currentParamIdx], 16);
        paramLabel[16] = '\0';
        paramMin = PARAM_MIN;
        paramMax = PARAM_MAX;
        break;  // Show first active encoder
      }
    }
  }
  
  // Get encoder labels
  for (int e = 0; e < 4; e++) {
    const Encoders::EncoderParamDef& def = Encoders::ENC_PARAM_DEFS[e];
    if (g_encoders) {
      uint8_t idx = g_encoders->getEncoder(e).currentParamIdx;
      strncpy(current.encLabels[e], def.labels[idx], 16);
      current.encLabels[e][16] = '\0';
      current.encParamIdx[e] = idx;
    }
  }
  
  // Connection status
  extern BLEBridge* g_bleBridge;
  if (g_bleBridge) {
    current.connected = g_bleBridge->isConnected();
    current.synced = g_bleBridge->syncComplete();
  }
  
  // Update preset
  if (current.presetIdx != preset || strcmp(current.presetName, pName) != 0) {
    current.presetIdx = preset;
    strncpy(current.presetName, pName, 40);
    current.presetName[40] = '\0';
  }
  
  // Update modules
  current.modules[0] = drv;
  current.modules[1] = fx1;
  current.modules[2] = fx2;
  current.modules[3] = dly;
  current.modules[4] = amp;
  current.modules[5] = eq;
  
  // Update parameter
  if (strcmp(current.paramLabel, paramLabel) != 0 || current.paramValue != paramVal) {
    strncpy(current.paramLabel, paramLabel, 16);
    current.paramLabel[16] = '\0';
    current.paramValue = paramVal;
    current.paramMin = paramMin;
    current.paramMax = paramMax;
  }
  
  // Check if anything changed
  bool changed = (memcmp(&current, &previous, sizeof(current)) != 0);
  
  if (changed) {
    drawPresetLine();
    drawModuleLine();
    drawParamLine();
    drawEncoderLine();
    drawStatusLine();
    
    display->display();
    memcpy(&previous, &current, sizeof(current));
  }
}

void OLEDDisplay::updatePreset(uint8_t presetIdx, const char* presetName) {
  current.presetIdx = presetIdx;
  strncpy(current.presetName, presetName, 40);
  current.presetName[40] = '\0';
}

void OLEDDisplay::updateActiveModules(bool drv, bool fx1, bool fx2, bool dly, bool amp, bool eq) {
  current.modules[0] = drv;
  current.modules[1] = fx1;
  current.modules[2] = fx2;
  current.modules[3] = dly;
  current.modules[4] = amp;
  current.modules[5] = eq;
}

void OLEDDisplay::updateParameter(const char* label, int32_t value, int32_t minVal, int32_t maxVal) {
  strncpy(current.paramLabel, label, 16);
  current.paramLabel[16] = '\0';
  current.paramValue = value;
  current.paramMin = minVal;
  current.paramMax = maxVal;
}

void OLEDDisplay::updateEncoderStatus(uint8_t encId, const char* label, uint8_t paramIdx) {
  if (encId < 4) {
    strncpy(current.encLabels[encId], label, 16);
    current.encLabels[encId][16] = '\0';
    current.encParamIdx[encId] = paramIdx;
  }
}

void OLEDDisplay::updateConnectionStatus(bool connected, bool synced) {
  current.connected = connected;
  current.synced = synced;
}

void OLEDDisplay::updateStatusMessage(const char* msg) {
  strncpy(current.statusMsg, msg, 32);
  current.statusMsg[32] = '\0';
}

void OLEDDisplay::clear() {
  if (display) {
    display->clearDisplay();
    display->display();
  }
}

void OLEDDisplay::setCursor(int x, int y) {
  if (display) display->setCursor(x, y);
}

void OLEDDisplay::print(const char* str) {
  if (display) display->print(str);
}

void OLEDDisplay::print(int32_t val) {
  if (display) display->print(val);
}

void OLEDDisplay::printHex(uint8_t val) {
  if (display) {
    if (val < 0x10) display->print("0");
    display->print(val, HEX);
  }
}

void OLEDDisplay::drawPresetLine() {
  if (!display) return;
  
  int y = 0;
  
  // Preset number and name (truncate to fit)
  setCursor(0, y);
  display->setTextSize(1);
  
  char buf[20];
  snprintf(buf, sizeof(buf), "P%02d", current.presetIdx);
  display->print(buf);
  
  // Name - truncate to fit remaining space (~80 chars on 128px wide)
  display->print(" ");
  
  int nameLen = strlen(current.presetName);
  if (nameLen > 24) nameLen = 24;
  for (int i = 0; i < nameLen; i++) {
    display->print(current.presetName[i]);
  }
  
  // Connection indicator
  if (current.connected) {
    display->print(" C");
  } else {
    display->print(" .");
  }
  
  if (current.synced) {
    display->print("S");
  } else {
    display->print("s");
  }
}

void OLEDDisplay::drawModuleLine() {
  if (!display) return;
  
  int y = LINE_HEIGHT + LINE_SPACING;
  setCursor(0, y);
  
  const char* modNames[] = {"DRV", "FX1", "FX2", "DLY", "AMP", "EQ"};
  
  for (int i = 0; i < 6; i++) {
    if (i > 0) display->print(" ");
    display->print(modNames[i]);
    display->print(":");
    display->print(current.modules[i] ? "ON" : "off");
  }
}

void OLEDDisplay::drawParamLine() {
  if (!display) return;
  
  int y = (LINE_HEIGHT + LINE_SPACING) * 2;
  setCursor(0, y);
  
  // Label and value
  display->setTextSize(1);
  display->print(current.paramLabel);
  display->print(":");
  
  // Draw bar graph
  int barX = display->getCursorX() + 2;
  int barY = y - 6;
  int barW = 60;
  int barH = 8;
  
  drawBar(barX, barY, barW, barH, current.paramValue, current.paramMin, current.paramMax);
  
  // Value text
  setCursor(barX + barW + 4, y);
  display->print(current.paramValue);
  display->print("%");
}

void OLEDDisplay::drawEncoderLine() {
  if (!display) return;
  
  int y = (LINE_HEIGHT + LINE_SPACING) * 3;
  setCursor(0, y);
  
  const char* encNames[] = {"E1:", "E2:", "E3:", "E4:"};
  
  for (int i = 0; i < 4; i++) {
    if (i > 0) display->print(" ");
    display->print(encNames[i]);
    display->print(current.encLabels[i]);
  }
}

void OLEDDisplay::drawStatusLine() {
  if (!display) return;
  
  int y = 64 - LINE_HEIGHT;
  setCursor(0, y);
  
  if (strlen(current.statusMsg) > 0) {
    display->print(current.statusMsg);
  } else {
    if (current.connected) {
      display->print("Bridge Ready");
    } else {
      display->print("Connecting...");
    }
  }
}

void OLEDDisplay::drawBar(int x, int y, int w, int h, int32_t val, int32_t minV, int32_t maxV) {
  if (!display) return;
  
  // Calculate fill
  int32_t range = maxV - minV;
  if (range <= 0) range = 1;
  int32_t pct = ((val - minV) * w) / range;
  if (pct < 0) pct = 0;
  if (pct > w) pct = w;
  
  // Draw background
  display->drawRect(x, y, w, h, SSD1306_WHITE);
  
  // Draw fill
  if (pct > 0) {
    display->fillRect(x + 1, y + 1, pct - 1, h - 2, SSD1306_WHITE);
  }
}
