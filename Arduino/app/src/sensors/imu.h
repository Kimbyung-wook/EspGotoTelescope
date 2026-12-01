#pragma once
#ifndef _IMU_H_
#define _IMU_H_
#include <Adafruit_ICM20X.h>
#include <Adafruit_ICM20948.h>
#include <Adafruit_Sensor.h>
#include "imu_data.h"

/************************************/
// ICM20948 (accel / gyro / AK09916 mag) on I2C
/************************************/
class Imu {
public:
  bool begin();              // returns false when the sensor is not found
  // Adds one sample to this frame's mean when IMU_SAMPLE_PERIOD_MS has passed
  // (called while the loop waits, so the mean covers the whole frame)
  void sampleIfDue(unsigned long now_us);
  // Takes one more sample, then data() = mean of this frame's samples
  void read(unsigned long now_us);
  const ImuData& data() const { return data_; }
  int samples() const { return samples_; }   // in the last read()

  // Text for the boot screen
  const char* accelRangeText();
  const char* gyroRangeText();
  const char* magRateText();

private:
  void sample(unsigned long now_us);
  Adafruit_ICM20948 device_;
  ImuData data_;
  ImuSensorMean mean_;
  float mag_[3] = {0, 0, 0};           // last read
  unsigned long last_sample_us_ = 0;
  int samples_ = 0;
};

#endif // _IMU_H_
