#pragma once
#ifndef _I2C_DEVICES_H_
#define _I2C_DEVICES_H_
#include <stdint.h>

/************************************/
// I2C bus scan (3Status > I2C Scan)
//   I2cScanResult : the 7-bit addresses that answered, lowest first
//   i2cDeviceName : the part we know at that address, nullptr if unknown
// The scan itself (Wire) is in i2c_scan.cpp on the board; this file is pure C++.
/************************************/
struct I2cScanResult {
  static const int MAX = 16;          // a stuck bus can "answer" everywhere
  bool valid = false;                 // false: not scanned yet (screen shows Scanning)
  int  count = 0;                     // addresses kept in addr (up to MAX)
  bool more = false;                  // more than MAX answered
  uint8_t addr[MAX] = {};
};

// Devices of this build (board_config.h). Add new ones here once they are known.
inline const char* i2cDeviceName(uint8_t a) {
  switch (a) {
    case 0x0C: return "AK09916 Mag";       // ICM20948 magnetometer, only in bypass mode
    case 0x3C: return "SSD1306 OLED";      // OLED_I2C_ADDRESS
    case 0x68: return "ICM20948 AD0=0";
    case 0x69: return "ICM20948 IMU";      // AD0 high (Adafruit board default)
    default:   return nullptr;
  }
}

#endif // _I2C_DEVICES_H_
