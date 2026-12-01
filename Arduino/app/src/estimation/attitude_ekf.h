#pragma once
#ifndef _ATTITUDE_EKF_H_
#define _ATTITUDE_EKF_H_
#include "../sensors/imu_data.h"

/************************************/
// Roll/pitch from an extended Kalman filter (gyro + accelerometer)
//   state x = [roll, pitch, bx, by, bz]  (rad, rad/s; b = gyro bias left
//             after the calibration)
//   predict : Euler angle rates from the gyro (w - b), one step of dt
//               roll'  = wx + sin(roll) tan(pitch) wy + cos(roll) tan(pitch) wz
//               pitch' = cos(roll) wy - sin(roll) wz
//             Q from the gyro noise (sd per axis) and a slow bias random walk
//   correct : accelerometer at rest = gravity seen in the body frame
//               h(x) = g [-sin(pitch), cos(pitch) sin(roll), cos(pitch) cos(roll)]
//             R from the accelerometer noise (sd per axis), raised by how far
//             |a| is from g (the tube is being moved), one axis at a time
// Held still (StillDetector): the true rate is 0, so the angles only walk by
// EKF_STILL_ANGLE_WALK_DEG and each gyro reading measures its bias (z = w,
// h = b, R = gyro sd^2); the accelerometer correction is the same.
// The noise comes from the calibrations (Gyro Bias sd, Accel 6-pos sd); zero
// means not measured and uses the defaults in board_config.h.
// Pure C++ (no Arduino calls): host tests and the UI simulator use it as-is.
/************************************/
class AttitudeEkf {
public:
  static const int N = 5;

  void begin(float dt_s);
  // gyro_sd [deg/s], accel_sd [m/s^2] per axis of the corrected IMU data
  void setNoise(const float gyro_sd_dps[3], const float accel_sd_mps2[3]);
  // d : body-frame IMU data with the calibration applied (one step of dt_s)
  void update(const ImuData& d, bool still = false);

  bool  started()    const { return started_; }
  float rollDeg()    const;
  float pitchDeg()   const;
  float rollSdDeg()  const;   // 1 sigma from the covariance
  float pitchSdDeg() const;
  float biasDps(int i) const;  // gyro bias left after the calibration

private:
  void start(const ImuData& d);
  void predict(const float w_radps[3]);
  void predictStill();
  void correctBias(int axis, float w_radps);
  void correct(int axis, float z, float g);

  float dt_ = 0.1f;
  bool  started_ = false;
  float x_[N] = {0, 0, 0, 0, 0};
  float P_[N][N] = {};
  float gyro_var_[3] = {0, 0, 0};    // [(rad/s)^2]
  float accel_var_[3] = {0, 0, 0};   // [(m/s^2)^2]
};

#endif // _ATTITUDE_EKF_H_
