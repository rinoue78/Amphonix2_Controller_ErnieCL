#ifndef TYPES_H
#define TYPES_H

#include <stdint.h>

// Pin assignments
#define PIN_OLED_SDA  4
#define PIN_OLED_SCL  5
#define PIN_MIDI_TX   16
#define PIN_MIDI_RX   17

// Display config
#define OLED_ADDRESS  0x3C
#define OLED_WIDTH    128
#define OLED_HEIGHT   64

// Module IDs
enum ModuleId {
    MOD_NR = 0,
    MOD_FX1 = 1,
    MOD_FX2 = 2,
    MOD_AMP = 3,
    MOD_IR = 4,
    MOD_DLY = 5,
    MOD_RVB = 6,
    MOD_DRV = 7,
    MOD_EQ = 8,
    MOD_BT = 9
};

#endif // TYPES_H
