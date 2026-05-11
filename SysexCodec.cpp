#include "SysexCodec.h"
#include <string.h>

// ==================== NIBBLE CONVERSION ====================

size_t SysexCodec::deNibble(const uint8_t* in, size_t inLen, uint8_t* out, size_t outMaxLen) {
  size_t outIdx = 0;
  for (size_t i = 0; i < inLen; i += 2) {
    if (i + 1 >= inLen) break;
    uint8_t hi = in[i] & 0x0F;
    uint8_t lo = (in[i + 1] >> 4) & 0x0F;
    if (hi != 0 && outIdx < outMaxLen) out[outIdx++] = hi;
    if (lo != 0 && outIdx < outMaxLen) out[outIdx++] = lo;
  }
  return outIdx;
}

size_t SysexCodec::nibble(const uint8_t* in, size_t inLen, uint8_t* out, size_t outMaxLen) {
  size_t outIdx = 0;
  for (size_t i = 0; i < inLen; i++) {
    uint8_t val = in[i];
    uint8_t hi = (val >> 4) & 0x0F;
    uint8_t lo = val & 0x0F;
    if (outIdx + 1 < outMaxLen) {
      out[outIdx++] = hi;
      out[outIdx++] = lo;
    } else {
      break;
    }
  }
  return outIdx;
}

// ==================== CRC-8 ====================

uint8_t SysexCodec::crc8(const uint8_t* data, size_t len) {
  uint8_t crc = 0x00;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int j = 0; j < 8; j++) {
      if (crc & 0x80) {
        crc = (crc << 1) ^ 0x07;
      } else {
        crc = (crc << 1);
      }
    }
  }
  return crc;
}

bool SysexCodec::verifyCRC(const uint8_t* data, size_t len) {
  if (len < 2) return false;
  uint8_t receivedCRC = data[len - 1];
  uint8_t calculatedCRC = crc8(data, len - 1);
  return (receivedCRC == calculatedCRC);
}

// ==================== COMMAND BUILDING ====================

size_t SysexCodec::buildCommandHeader(uint16_t cmdType, uint8_t* out) {
  out[0] = (cmdType >> 8) & 0xFF;
  out[1] = cmdType & 0xFF;
  return 2;
}

size_t SysexCodec::buildModuleState(uint8_t moduleId, bool on, uint8_t* out) {
  memset(out, 0, PAYLOAD_LEN);
  buildCommandHeader(CMD_MODULE_STATE, out);
  // From SYSEX_PAYLOAD_FORMAT.md: module ID at offset 8, value at offset 24
  out[8] = moduleId;
  out[24] = on ? 1 : 0;
  return PAYLOAD_LEN;
}

size_t SysexCodec::buildParameterSet(uint8_t moduleId, uint8_t paramOffset, uint32_t value, uint8_t* out) {
  memset(out, 0, PAYLOAD_LEN);
  buildCommandHeader(CMD_PARAMETER, out);
  // From spec: module ID at offset 8, alg ID at offset 24, 6-byte value at paramOffset
  out[8] = moduleId;
  out[24] = 0; // alg ID (unused for simple params)
  // Value is little-endian 6-byte integer at paramOffset
  for (int i = 0; i < 6; i++) {
    if (paramOffset + i < PAYLOAD_LEN) {
      out[paramOffset + i] = (value >> (i * 8)) & 0xFF;
    }
  }
  return PAYLOAD_LEN;
}

size_t SysexCodec::buildPresetSelect(uint8_t presetIdx, uint8_t* out) {
  memset(out, 0, PAYLOAD_LEN);
  buildCommandHeader(CMD_PRESET_SELECT, out);
  // From spec: preset index at offset 8
  out[8] = presetIdx;
  return PAYLOAD_LEN;
}

size_t SysexCodec::buildSavePreset(uint8_t presetIdx, const char* name, uint8_t* out) {
  memset(out, 0, PAYLOAD_LEN);
  buildCommandHeader(CMD_SAVE_PRESET, out);
  // Preset index at offset 8
  out[8] = presetIdx;
  // Name at offset 20 (40 chars = 40 bytes in nibble-decoded, but we store ASCII)
  size_t nameLen = strlen(name);
  for (size_t i = 0; i < nameLen && i < 40; i++) {
    out[20 + i] = (uint8_t)name[i];
  }
  return PAYLOAD_LEN;
}

size_t SysexCodec::buildChainOrder(const uint8_t* chain, size_t chainLen, uint8_t* out) {
  memset(out, 0, PAYLOAD_LEN);
  buildCommandHeader(CMD_CHAIN_ORDER, out);
  // 9 module IDs at offsets 8, 12, 16, 20, 24, 28, 32, 36, 40
  for (size_t i = 0; i < chainLen && i < 9; i++) {
    out[8 + i * 4] = chain[i];
  }
  // Terminator: 0x00 0x09 at end (offset 44-45)
  out[44] = 0x00;
  out[45] = 0x09;
  return PAYLOAD_LEN;
}

size_t SysexCodec::buildGlobalSet(uint8_t group, uint8_t sub, uint32_t value, uint8_t* out) {
  memset(out, 0, PAYLOAD_LEN);
  buildCommandHeader(CMD_GLOBAL_SETTING, out);
  out[8] = group;
  out[12] = sub;
  // Value at offset 16 (little-endian)
  for (int i = 0; i < 4; i++) {
    out[16 + i] = (value >> (i * 8)) & 0xFF;
  }
  return PAYLOAD_LEN;
}

// ==================== BLE PACKET WRAPPING ====================
// BLE format: 80 80 F0 [Total] [Current] [LenHi] [LenLo] [Payload...] [CRC_H] [CRC_L] F7

size_t SysexCodec::wrapBLEPacket(const uint8_t* payload, size_t payloadLen, uint8_t totalPkts, uint8_t curPkt, uint8_t* out) {
  size_t idx = 0;
  out[idx++] = 0x80;
  out[idx++] = 0x80;
  out[idx++] = 0xF0;
  out[idx++] = totalPkts;
  out[idx++] = curPkt;
  
  // Payload length in nibble-expanded format (2 bytes)
  size_t nibbleLen = nibble(payload, payloadLen, out + idx, 4);
  idx += nibbleLen;
  
  // Nibble-expanded payload
  size_t payloadNibbleLen = nibble(payload, payloadLen, out + idx, MAX_PACKET_LEN - idx - 4);
  idx += payloadNibbleLen;
  
  // CRC over: payload nibble data + CRC bytes themselves (per spec: covers bytes from position after header)
  // Actually per MD file: CRC covers bytes [5] through end of payload (before CRC)
  // So we calculate CRC over the nibble-expanded payload
  uint8_t crc = crc8(out + 7, idx - 7);  // from after length fields
  out[idx++] = crc;
  out[idx++] = 0x00; // CRC high byte (CRC8 is single byte, spec shows CRC_H CRC_L but we use single byte)
  
  out[idx++] = 0xF7;
  return idx;
}

bool SysexCodec::unwrapBLEPacket(const uint8_t* in, size_t inLen, uint8_t* payload, size_t& payloadLen, uint8_t& totalPkts, uint8_t& curPkt) {
  if (inLen < 10) return false;
  if (in[0] != 0x80 || in[1] != 0x80 || in[2] != 0xF0) return false;
  
  totalPkts = in[3];
  curPkt = in[4];
  
  // Read payload length (nibble-expanded, 2 bytes at positions 5-6)
  uint8_t lenHi = in[5] & 0x0F;
  uint8_t lenLo = (in[6] >> 4) & 0x0F;
  size_t expLen = (lenHi << 4) | lenLo;
  
  // Payload starts at position 7, length = expLen * 2 (since each byte is nibble-expanded)
  // Actually the length field gives the nibble-expanded length directly
  size_t payloadStart = 7;
  size_t payloadNibbleLen = expLen;
  
  if (payloadStart + payloadNibbleLen + 3 > inLen) return false;
  
  // De-nibble the payload
  payloadLen = deNibble(in + payloadStart, payloadNibbleLen, payload, PAYLOAD_LEN);
  
  // Verify CRC (last byte before F7)
  if (!verifyCRC(in + payloadStart, payloadNibbleLen + 1)) {
    return false;
  }
  
  return true;
}

// ==================== USB PACKET WRAPPING ====================
// USB format: [LenHi] [LenLo] [Payload...] [CRC_H] [CRC_L] F7

size_t SysexCodec::wrapUSBPacket(const uint8_t* payload, size_t payloadLen, uint8_t* out) {
  size_t idx = 0;
  size_t nibbleLen = nibble(payload, payloadLen, out + idx, 4);
  idx += nibbleLen;
  
  size_t payloadNibbleLen = nibble(payload, payloadLen, out + idx, MAX_PACKET_LEN - idx - 3);
  idx += payloadNibbleLen;
  
  uint8_t crc = crc8(out, idx);
  out[idx++] = crc;
  out[idx++] = 0x00;
  out[idx++] = 0xF7;
  return idx;
}

bool SysexCodec::unwrapUSBPacket(const uint8_t* in, size_t inLen, uint8_t* payload, size_t& payloadLen) {
  if (inLen < 8) return false;
  
  uint8_t lenHi = in[0] & 0x0F;
  uint8_t lenLo = (in[1] >> 4) & 0x0F;
  size_t expLen = (lenHi << 4) | lenLo;
  
  if (2 + expLen + 3 > inLen) return false;
  
  payloadLen = deNibble(in + 2, expLen, payload, PAYLOAD_LEN);
  
  if (!verifyCRC(in, 2 + expLen + 1)) {
    return false;
  }
  
  return true;
}

// ==================== PARSING ====================

bool SysexCodec::parseCommand(const uint8_t* payload, size_t len, uint16_t& cmdType, uint8_t& moduleId, uint32_t& value) {
  if (len < 26) return false;
  
  cmdType = (payload[0] << 8) | payload[1];
  moduleId = payload[8];
  
  if (cmdType == CMD_MODULE_STATE) {
    value = payload[24];
    return true;
  } else if (cmdType == CMD_PARAMETER) {
    // Extract 6-byte little-endian value from param offset (default 44)
    uint32_t v = 0;
    for (int i = 0; i < 6; i++) {
      v |= ((uint32_t)payload[44 + i]) << (i * 8);
    }
    value = v;
    return true;
  } else if (cmdType == CMD_PRESET_SELECT) {
    value = payload[8];
    return true;
  }
  
  return false;
}

const char* SysexCodec::getModuleName(uint8_t moduleId) {
  switch (moduleId) {
    case MOD_NR:   return "NR";
    case MOD_FX2:  return "FX2";
    case MOD_RVB:  return "RVB";
    case MOD_FX1:  return "FX1";
    case MOD_DLY:  return "DLY";
    case MOD_DRV:  return "DRV";
    case MOD_AMP:  return "AMP";
    case MOD_IR:   return "IR";
    case MOD_EQ:   return "EQ";
    default:       return "?";
  }
}
