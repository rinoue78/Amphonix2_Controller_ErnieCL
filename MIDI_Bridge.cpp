#include "MIDI_Bridge.h"
#include "config.h" 
#include "BLE_Bridge.h"
#include <string.h>

MIDIBridge::MIDIBridge() 
  : sysExCallback(nullptr)
  , usbBufferLen(0)
  , bleBufferLen(0)
{
  memset(&pending, 0, sizeof(pending));
}

void MIDIBridge::begin() {
  Serial.begin(31250);  // USB MIDI baud rate
  Serial.setRxBufferSize(1024);
}

void MIDIBridge::loop() {
  processUSBMidi();
  
  // Check pending messages
  if (pending.len > 0 && millis() - pending.timestamp > PENDING_TIMEOUT_MS) {
    if (sysExCallback) {
      sysExCallback(pending.data, pending.len);
    }
    clearPending();
  }
}

void MIDIBridge::onSysExReceived(void (*cb)(const uint8_t*, size_t)) {
  sysExCallback = cb;
}

bool MIDIBridge::sendSysEx(const uint8_t* data, size_t len) {
  if (len > 256) return false;
  
  // Check if this is a complete SysEx message
  if (len >= 2 && data[len-1] == 0xF7) {
    // Complete message - forward immediately
    extern BLEBridge* g_bleBridge;
    if (g_bleBridge) {
      g_bleBridge->forwardToBLE(data, len);
    }
    return true;
  }
  
  // Incomplete message - buffer it
  if (len > 0) {
    memcpy(pending.data, data, len);
    pending.len = len;
    pending.timestamp = millis();
  }
  
  return true;
}

bool MIDIBridge::hasPendingData() {
  return (pending.len > 0);
}

uint8_t* MIDIBridge::getPendingData(size_t& len) {
  len = pending.len;
  return pending.data;
}

void MIDIBridge::clearPending() {
  memset(&pending, 0, sizeof(pending));
}

void MIDIBridge::processUSBMidi() {
  while (Serial.available()) {
    uint8_t b = Serial.read();
    
    // USB MIDI parsing
    if (usbBufferLen == 0) {
      if (b == 0x04) {  // SysEx start
        usbBuffer[usbBufferLen++] = b;
      }
    } else {
      usbBuffer[usbBufferLen++] = b;
      
      if (b == 0xF7) {  // SysEx end
        if (usbBufferLen >= 4) {
          // Parse the SysEx
          uint8_t payload[256];
          size_t payloadLen;
          
          if (parseSysExMessage(usbBuffer, usbBufferLen, payload, payloadLen)) {
            if (sysExCallback) {
              sysExCallback(payload, payloadLen);
            }
          }
        }
        usbBufferLen = 0;
      } else if (usbBufferLen >= 512) {
        // Buffer overflow - reset
        usbBufferLen = 0;
      }
    }
  }
}

void MIDIBridge::processBLEMidi(const uint8_t* data, size_t len) {
  // BLE MIDI from Android app comes as raw MIDI packets
  // We need to extract SysEx messages
  
  for (size_t i = 0; i < len; i++) {
    if (data[i] == 0xF0) {  // SysEx start
      // Find end
      size_t j = i + 1;
      while (j < len && data[j] != 0xF7) {
        j++;
      }
      
      if (j < len) {  // Found end
        size_t msgLen = j - i + 1;
        if (msgLen <= 256) {
          uint8_t payload[256];
          size_t payloadLen;
          
          if (parseSysExMessage(data + i, msgLen, payload, payloadLen)) {
            if (sysExCallback) {
              sysExCallback(payload, payloadLen);
            }
          }
        }
        i = j;
      }
    }
  }
}

bool MIDIBridge::parseSysExMessage(const uint8_t* data, size_t len, uint8_t* payload, size_t& payloadLen) {
  if (len < 4 || data[0] != 0xF0 || data[len-1] != 0xF7) {
    return false;
  }
  
  // Skip F0 and F7
  size_t dataLen = len - 2;
  
  // Try de-nibble
  payloadLen = SysexCodec::deNibble(data + 1, dataLen, payload, 256);
  
  if (payloadLen < 4) {
    return false;
  }
  
  // Verify CRC
  if (!SysexCodec::verifyCRC(payload, payloadLen)) {
    Serial.printf("[MIDI] CRC error on %d bytes\n", payloadLen);
    return false;
  }
  
  return true;
}
