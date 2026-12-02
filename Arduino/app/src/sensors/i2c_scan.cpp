#include "i2c_scan.h"
#include <Wire.h>

void i2cScan(I2cScanResult& out) {
  out = I2cScanResult();
  for (uint8_t a = 0x08; a <= 0x77; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() != 0) continue;
    if (out.count < I2cScanResult::MAX) out.addr[out.count++] = a;
    else out.more = true;
  }
  out.valid = true;
}
