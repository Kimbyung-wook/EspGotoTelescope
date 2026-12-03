#pragma once
#ifndef _HEADING_H_
#define _HEADING_H_
#include <math.h>
#include "../sensors/imu_data.h"

/************************************/
// Yaw (heading) from the magnetometer, DES-MAG-03 and DES-ATT-02
//   up    : unit "up" in the body frame, from roll/pitch (estimator in use)
//   north : the calibrated field with its vertical part removed
//   axis  : the body axis whose heading is wanted (the optical axis)
// Heading = angle of the axis (projected on the horizontal) from magnetic
// north, east positive, plus the declination. 'handed' is -1 for a mirrored
// (left-handed) body frame: east = handed * (north x up).
// The roll/pitch filters do not use the magnetometer; yaw is a separate
// filter (YawFilter) so magnetometer errors never reach roll/pitch.
// Pure C++ (host tests).
/************************************/
namespace heading {

enum Status {
  OK = 0,
  NO_MAG,       // magnetometer reads nothing
  NO_CAL,       // hard iron offset never calibrated (4Calibration > Mag)
  VERTICAL,     // the axis points (nearly) straight up or down
};
inline const char* statusText(int s) {
  switch (s) {
    case NO_MAG:   return "no mag";
    case NO_CAL:   return "no mag cal";
    case VERTICAL: return "axis vertical";
    default:       return "";
  }
}

// up = [-sin p, cos p sin r, cos p cos r] (rollFromAccelDeg / pitchFromAccelDeg)
inline void upFromRollPitch(float roll_deg, float pitch_deg, float up[3]) {
  const float r = roll_deg * util::kDegToRadF, p = pitch_deg * util::kDegToRadF;
  up[0] = -sinf(p);
  up[1] = cosf(p) * sinf(r);
  up[2] = cosf(p) * cosf(r);
}

// Inclination (dip) of the field below the horizontal [deg]; +53 in Korea
inline float dipDeg(const float up[3], const float m[3]) {
  const float n = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
  if (n < 1e-6f) return 0.0f;
  float s = -(m[0] * up[0] + m[1] * up[1] + m[2] * up[2]) / n;
  if (s > 1.0f) s = 1.0f;
  if (s < -1.0f) s = -1.0f;
  return asinf(s) * util::kRadToDegF;
}

// Heading of 'axis' [deg, 0..360), east of magnetic north. Returns the status.
inline int magHeadingDeg(const float up[3], const float m[3], const float axis[3],
                         int handed, float& out_deg) {
  const float mu = m[0] * up[0] + m[1] * up[1] + m[2] * up[2];
  float north[3] = {m[0] - mu * up[0], m[1] - mu * up[1], m[2] - mu * up[2]};
  const float nn = sqrtf(north[0] * north[0] + north[1] * north[1] + north[2] * north[2]);
  if (nn < 1e-3f) return NO_MAG;
  for (int i = 0; i < 3; i++) north[i] /= nn;
  const float au = axis[0] * up[0] + axis[1] * up[1] + axis[2] * up[2];
  const float ah[3] = {axis[0] - au * up[0], axis[1] - au * up[1], axis[2] - au * up[2]};
  if (ah[0] * ah[0] + ah[1] * ah[1] + ah[2] * ah[2] < 0.03f) return VERTICAL;   // > ~80 deg
  const float east[3] = {handed * (north[1] * up[2] - north[2] * up[1]),
                         handed * (north[2] * up[0] - north[0] * up[2]),
                         handed * (north[0] * up[1] - north[1] * up[0])};
  const float x = ah[0] * north[0] + ah[1] * north[1] + ah[2] * north[2];
  const float y = ah[0] * east[0] + ah[1] * east[1] + ah[2] * east[2];
  float h = atan2f(y, x) * util::kRadToDegF;
  if (h < 0.0f) h += 360.0f;
  out_deg = h;
  return OK;
}

// Heading rate from the gyro [deg/s]: turning about "up" counterclockwise (seen
// from above) lowers the heading. For a mirrored body frame the gyro vector
// (a pseudovector, imuSensorToBody) dotted with up has the opposite sign.
inline float headingRateDps(const float w_dps[3], const float up[3], int handed) {
  return -(float)handed * (w_dps[0] * up[0] + w_dps[1] * up[1] + w_dps[2] * up[2]);
}

inline float wrap180f(float d) {
  while (d > 180.0f) d -= 360.0f;
  while (d <= -180.0f) d += 360.0f;
  return d;
}

// Gyro-integrated heading pulled toward the magnetic heading (time constant
// tau). Without a magnetic heading it keeps integrating the gyro from the
// last value, but reports invalid until a heading has been seen.
class YawFilter {
public:
  void reset() { valid_ = false; yaw_ = 0.0f; unwrapped_ = 0.0f; }
  // mag_ok: mag_deg is a heading this frame; use_gyro false = magnetic heading only
  void update(bool mag_ok, float mag_deg, float rate_dps, float dt_s, float tau_s, bool use_gyro) {
    if (!valid_) {
      if (!mag_ok) return;
      yaw_ = mag_deg; unwrapped_ = mag_deg; valid_ = true;
      return;
    }
    float d = use_gyro ? rate_dps * dt_s : 0.0f;
    if (mag_ok) {
      const float k = use_gyro ? (tau_s > dt_s ? dt_s / tau_s : 1.0f) : 1.0f;
      d += k * wrap180f(mag_deg - (yaw_ + d));
    }
    unwrapped_ += d;
    yaw_ += d;
    while (yaw_ >= 360.0f) yaw_ -= 360.0f;
    while (yaw_ < 0.0f) yaw_ += 360.0f;
  }
  bool  valid() const { return valid_; }
  float yawDeg() const { return yaw_; }             // 0..360
  float unwrappedDeg() const { return unwrapped_; } // continuous (for the moving sd)
private:
  bool valid_ = false;
  float yaw_ = 0.0f, unwrapped_ = 0.0f;
};

}  // namespace heading

#endif // _HEADING_H_
