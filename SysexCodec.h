#ifndef SYSEX_CODEC_H
#define SYSEX_CODEC_H

#include <Arduino.h>
#include "config.h"
#include "types.h"

class SysexCodec {
public:
  // ---- Constants ----
  static const size_t PAYLOAD_LEN    = 48;
  static const size_t MAX_PACKET_LEN = 256;

  // ---- Nibble conversion ----
  static size_t deNibble(const uint8_t* in, size_t inLen, uint8_t* out, size_t outMaxLen);
  static size_t nibble(const uint8_t* in, size_t inLen, uint8_t* out, size_t outMaxLen);

  // ---- CRC-8 (SMBus, poly 0x07, seed 0x00) ----
  static uint8_t crc8(const uint8_t* data, size_t len);
  static bool verifyCRC(const uint8_t* data, size_t len);

  // ---- Low-level header builder (public so callers can build raw payloads) ----
  static size_t buildCommandHeader(uint16_t cmdType, uint8_t* out);

  // ---- High-level command builders ----
  static size_t buildModuleState(uint8_t moduleId, bool on, uint8_t* out);
  static size_t buildParameterSet(uint8_t moduleId, uint8_t paramOffset, uint32_t value, uint8_t* out);
  static size_t buildPresetSelect(uint8_t presetIdx, uint8_t* out);
  static size_t buildSavePreset(uint8_t presetIdx, const char* name, uint8_t* out);
  static size_t buildChainOrder(const uint8_t* chain, size_t chainLen, uint8_t* out);
  static size_t buildGlobalSet(uint8_t group, uint8_t sub, uint32_t value, uint8_t* out);

  // ---- BLE packet wrapping ----
  static size_t wrapBLEPacket(const uint8_t* payload, size_t payloadLen,
                               uint8_t totalPkts, uint8_t curPkt, uint8_t* out);
  static bool unwrapBLEPacket(const uint8_t* in, size_t inLen,
                               uint8_t* payload, size_t& payloadLen,
                               uint8_t& totalPkts, uint8_t& curPkt);

  // ---- USB packet wrapping ----
  static size_t wrapUSBPacket(const uint8_t* payload, size_t payloadLen, uint8_t* out);
  static bool unwrapUSBPacket(const uint8_t* in, size_t inLen,
                               uint8_t* payload, size_t& payloadLen);

  // ---- Parsing ----
  static bool parseCommand(const uint8_t* payload, size_t len,
                            uint16_t& cmdType, uint8_t& moduleId, uint32_t& value);
  static const char* getModuleName(uint8_t moduleId);
};

#endif // SYSEX_CODEC_H
