#ifndef MIDI_BRIDGE_H
#define MIDI_BRIDGE_H

#include <Arduino.h>
#include "SysexCodec.h"
#include "types.h"

class MIDIBridge {
public:
  MIDIBridge();
  void begin();
  void loop();
  
  // Send SysEx to device (from USB MIDI or Android app)
  bool sendSysEx(const uint8_t* data, size_t len);
  
  // Callback when SysEx received from device
  void onSysExReceived(void (*cb)(const uint8_t*, size_t));
  
  // Check if we have pending data
  bool hasPendingData();
  uint8_t* getPendingData(size_t& len);
  void clearPending();
  
private:
  void processUSBMidi();
  void processBLEMidi(const uint8_t* data, size_t len);
  bool parseSysExMessage(const uint8_t* data, size_t len, uint8_t* payload, size_t& payloadLen);
  
  struct PendingMessage {
    uint8_t data[256];
    size_t len;
    uint32_t timestamp;
  };
  
  PendingMessage pending;
  void (*sysExCallback)(const uint8_t*, size_t);
  
  // USB MIDI parsing state
  uint8_t usbBuffer[512];
  size_t usbBufferLen;
  
  // BLE MIDI parsing state
  uint8_t bleBuffer[512];
  size_t bleBufferLen;
  
  static const uint32_t PENDING_TIMEOUT_MS = 100;
};

#endif
