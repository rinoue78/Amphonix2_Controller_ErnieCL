#ifndef GLOBALS_H
#define GLOBALS_H

#include <Arduino.h>

// ---- Module Definitions ----
struct ModuleDefinition {
    int moduleId;
    const char* moduleName;
    const char* moduleType;
    bool hasEffectSlots;
    int effectSlotCount;
    const char* effects[10];  // Max 10 effects per module
};

// ---- Effect Library Definitions ----
struct EffectDefinition {
    int fxId;
    const char* name;
    const char* descriptionEn;
    struct ParameterDefinition {
        int algId;
        const char* name;
        int defaultValue;
        int min;
        int max;
        int step;
        const char* widgetType;
    } parameters[10];
    int paramCount;
};

// ---- Global State Variables ----
extern bool isConnected;
extern bool isInitialSyncing;
extern bool isPresetModified;
extern bool isApplyingState;
extern bool isSyncing;
extern bool isWaitingForPresetDump;
extern bool isWaitingForPresetNumber;
extern bool isWaitingForGlobals;
extern int syncDelayMs;
extern int syncTimeoutId;
extern int nameSyncTimeoutId;
extern int currentPatchNumber;
extern String currentPatchName;

// ---- Command Library ----
extern const char* MODULE_LIBRARY_DATA;
extern const char* COMMAND_LIBRARY_DATA;
extern const int MODULE_LIBRARY_SIZE;
extern const int COMMAND_LIBRARY_SIZE;

// ---- Effect Fingerprint Maps ----
extern const char* EFFECT_SIGNATURE_TO_NAME_MAP[9][3];  // [moduleId][offset,length,tail]
extern std::map<String, String> effectFingerprintToName;
extern std::map<String, int> effectFingerprintToFxId;

// ---- Constants ----
#define MODULE_COUNT 9
#define EFFECT_COUNT 500
#define SYSEX_START 0xF0
#define SYSEX_END 0xF7
#define BLE_HEADER 0x8080
#define CMD_SAVE_PRESET 0x01
#define CMD_GLOBAL_SETTING 0x02
#define CMD_PARAMETER 0x03
#define CMD_CHAIN_ORDER 0x04
#define CMD_PRESET_SELECT 0x05

#endif // GLOBALS_H
