#pragma once
#ifndef _STILL_DETECTOR_H_
#define _STILL_DETECTOR_H_
#include <math.h>
#include "../board_config.h"
#include "../sensors/imu_data.h"

/************************************/
// Is the tube held still? (feeds the CF / EKF still mode)
//   - the RA motor is stopped: tracking turns the tube by ~0.004 deg/s, far
//     below the gyro noise, so only the motor command can tell it apart
//   - every corrected gyro axis under STILL_GYRO_DPS
//   - |a| within STILL_ACCEL_MPS2 of g
//   - the accelerometer pointing within STILL_TILT_DEG of its mean (1 s):
//     a tilt the gyro missed (slow turn under STILL_GYRO_DPS) ends it too
// for STILL_HOLD_S in a row; any frame that fails ends it at once.
// Pure C++ (no Arduino calls).
/************************************/
class StillDetector {
public:
  void begin(float dt_s) {
    dt_ = dt_s; held_s_ = 0.0f; still_ = false; have_mean_ = false;
    gamma_ = expf(-dt_s / MEAN_TAU_S);
  }
  // d : corrected IMU data; motor_on : RA motor command of the last frame != 0
  bool update(const ImuData& d, bool motor_on) {
    const float lim = STILL_GYRO_DPS;
    const bool quiet = !motor_on &&
        fabsf(d.wx) < lim && fabsf(d.wy) < lim && fabsf(d.wz) < lim &&
        fabsf(accelNorm(d) - GRAVITY_MPS2) < STILL_ACCEL_MPS2 &&
        sameDirection(d);
    followMean(d, quiet);
    if (!quiet) held_s_ = 0.0f;
    else if (held_s_ < STILL_HOLD_S) held_s_ += dt_;
    still_ = held_s_ >= STILL_HOLD_S - 0.5f * dt_;   // whole frames, float-safe
    return still_;
  }
  bool still() const { return still_; }

private:
  static constexpr float GRAVITY_MPS2 = 9.80665f;
  static constexpr float MEAN_TAU_S = 1.0f;

  // sin of the angle between a and the mean accelerometer vector
  bool sameDirection(const ImuData& d) const {
    if (!have_mean_) return true;
    const float cx = d.ay * m_[2] - d.az * m_[1];
    const float cy = d.az * m_[0] - d.ax * m_[2];
    const float cz = d.ax * m_[1] - d.ay * m_[0];
    const float nm = sqrtf(m_[0] * m_[0] + m_[1] * m_[1] + m_[2] * m_[2]) * accelNorm(d);
    if (!(nm > 0.0f)) return false;
    return sqrtf(cx * cx + cy * cy + cz * cz) / nm < sinf(STILL_TILT_DEG * 0.0174532925f);
  }
  // Averaged while quiet; restarts on the current reading otherwise
  void followMean(const ImuData& d, bool quiet) {
    const float a[3] = {d.ax, d.ay, d.az};
    for (int i = 0; i < 3; i++)
      m_[i] = (quiet && have_mean_) ? gamma_ * m_[i] + (1.0f - gamma_) * a[i] : a[i];
    have_mean_ = true;
  }

  float gamma_ = 0.9f;
  float m_[3] = {0, 0, 0};
  bool  have_mean_ = false;
  float dt_ = 0.1f;
  float held_s_ = 0.0f;
  bool  still_ = false;
};

#endif // _STILL_DETECTOR_H_
