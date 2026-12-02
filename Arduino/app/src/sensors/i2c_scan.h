#pragma once
#ifndef _I2C_SCAN_H_
#define _I2C_SCAN_H_
#include "i2c_devices.h"

// Probe every 7-bit address 0x08..0x77 on Wire (empty write, ACK = present).
// ~112 probes at 400 kHz: a few ms. Board only (Arduino Wire).
void i2cScan(I2cScanResult& out);

#endif // _I2C_SCAN_H_
