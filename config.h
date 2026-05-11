/*
 * Amphonix2 Controller for ESP32 S3
 *
 * Hardware:
 *   - SW1: GPIO 1  -> Preset 4 / DRV toggle / FX1 toggle
 *   - SW2: GPIO 2  -> Preset 5 / DRV toggle / FX2 toggle
 *   - SW3: GPIO 42 -> Preset 6 / DRV toggle / DLY toggle
 *   - SW4: GPIO 41 -> Preset 7 / DRV toggle / CC58 toggle
 *   - ENC1: A=4 B=5 BTN=6   -> Preset Volume (long press = Save)
 *   - ENC2: A=7 B=15 BTN=16 -> DRV Vol/Gain/Tone (long press = cycle)
 *   - ENC3: A=17 B=18 BTN=3 -> AMP Vol/Gain (long press = cycle)
 *   - ENC4: A=10 B=11 BTN=12-> AMP EQ Bass/Mid/Treble (long press = cycle)
 *   - OLED: SDA=8 SCL=9 Addr=0x3C
 *
 * BLE:
 *   - Connects to "Amphonix 2 BLE" (CBA6811372D7)
 *   - Exposes "Amphonix2 BLE Bridge" service for Android app
 *   - MIDI Service UUID: 03b80e5a-ede8-4b33-a751-6ce34ec4c700
 *   - MIDI Char UUID: 7772e5db-3868-4112-a1a9-f2669d106bf3
 */

#ifndef CONFIG_H
#define CONFIG_H

// ---- Device & BLE Constants ----
#define BLE_DEVICE_NAME         "Amphonix2"
#define MIDI_SERVICE_UUID       "03B80E5A-EDE8-4B33-A751-6CE34EC4C700"
#define MIDI_CHAR_UUID          "7772E5DB-3868-4112-A1A9-F2669D106BF3"

// ---- BLE Timing ----
#define BLE_RECONNECT_DELAY_MS  5000
#define BLE_COMMAND_DELAY_MS    20
#define BLE_SCAN_TIMEOUT_S      30
#define SYNC_RETRY_DELAY_MS     200

// ---- UI Timing ----
#define DISPLAY_UPDATE_MS       100
#define LONG_PRESS_MS           1000
#define ENCODER_DEBOUNCE_MS     50
#define SWITCH_DEBOUNCE_MS      20

// ---- Parameter Range ----
#define PARAM_MIN 0
#define PARAM_MAX 127

// ---- Command IDs ----
#define CMD_SAVE_PRESET         0x010A
#define CMD_GLOBAL_SETTING      0x0101
#define CMD_PARAMETER           0x0408
#define CMD_CHAIN_ORDER         0x0404
#define CMD_PRESET_SELECT       0x0403
#define CMD_MODULE_STATE        0x0409
#define CMD_GLOBAL_RESPONSE     0x0102

// ---- Encoder pin assignments ----
#define ENC1_A   4
#define ENC1_B   5
#define ENC1_BTN 6

#define ENC2_A   7
#define ENC2_B   15
#define ENC2_BTN 16

#define ENC3_A   17
#define ENC3_B   18
#define ENC3_BTN 3

#define ENC4_A   10
#define ENC4_B   11
#define ENC4_BTN 12

// ---- Switch pin assignments ----
#define SW1_PIN 1
#define SW2_PIN 2
#define SW3_PIN 42
#define SW4_PIN 41

// ---- OLED pin assignments ----
#define OLED_SDA     8
#define OLED_SCL     9
#define OLED_ADDR    0x3C
#define OLED_WIDTH   128
#define OLED_HEIGHT  64

// ---- Encoder indices ----
#define ENC_PRESET_VOL  0
#define ENC_DRV_PARAMS  1
#define ENC_AMP_PARAMS  2
#define ENC_AMP_EQ      3

// ---- Parameter sub-indices ----
#define DRV_VOLUME  0
#define DRV_GAIN    1
#define DRV_TONE    2

#define AMP_VOLUME  0
#define AMP_GAIN    1

#define AMP_BASS    0
#define AMP_MID     1
#define AMP_TREBLE  2

#endif // CONFIG_H
