#include "core.h"
#include "loop_logic.h"
#include "settings_binding.h"
#include "../board_config.h"

namespace app {

Core::Core(float loop_hz, MicrosFn micros)
    : loop_hz_(loop_hz), micros_(micros),
      moon_tracker_(astro::Target::Moon, 1000),
      target_tracker_(astro::Target::Mercury, 1000) {}

config::LoadResult Core::begin(config::SettingsStore& store) {
  const config::LoadResult r = loadSettings(store, ctx_);
  att_est_.begin(ATT_EST_TAU_S, 1.0f / loop_hz_);
  att_ekf_.begin(1.0f / loop_hz_);
  still_.begin(1.0f / loop_hz_);
  return r;
}

void Core::step(const FrameInput& in, Frame& frame) {
  Telemetry& t = ctx_.tel;
  UiState& st = ctx_.state;

  // Sensor values
  t.now_ms = in.now_ms;
  t.gps = in.gps;
  t.imu.raw = in.imu;
  t.power = in.power;
  t.remote = in.remote;
  t.health = in.health;
  t.i2c = in.i2c;
  if (micros_) {
    t.health.est_us = est_us_;
    t.health.astro_us = astro_us_;
  }
  correctImu(t, st);

  // Estimation
  const unsigned long est_start = micros_ ? micros_() : 0;
  // Still only with the RA motor stopped: tracking is too slow for the gyro to see
  const bool still = still_.update(t.imu.corr, motor_on_);
  att_est_.update(t.imu.corr, still);
  att_ekf_.setNoise(st.cfg.gyro_sd, st.cfg.accel_sd);   // from the calibrations
  att_ekf_.update(t.imu.corr, still);
  if (micros_) est_us_ = micros_() - est_start;
  publishAttitude(t, st, att_est_, att_ekf_);
  // spread of the estimate in use (Att.Estimator); a new estimator starts a new window
  if (att_std_filter_ != st.cfg.att_filter) {
    roll_std_.reset(); pitch_std_.reset(); yaw_std_.reset(); yaw_.reset();
    att_std_filter_ = st.cfg.att_filter;
  }
  roll_std_.add(t.imu.roll_est_deg);
  pitch_std_.add(t.imu.pitch_est_deg);
  t.imu.roll_std_deg = roll_std_.stddev();
  t.imu.pitch_std_deg = pitch_std_.stddev();
  t.imu.still = still;
  updateYaw(t, st, still);

  // Phone time from the remote UI page (DES-LOC-05), then position and time in use
  if (in.phone_time) setPhoneClock(st, t.now_ms, in.phone_unix_s, in.phone_ms);
  updateLocationTime(t, st, last_gps_);

  // Moon and target (each only on the frames where its 1 s period has passed),
  // then where the tube points (IMU on the tube, polar-aligned mount)
  const unsigned long astro_start = micros_ ? micros_() : 0;
  const bool astro_ran = updateAstro(moon_tracker_, target_tracker_, t, st,
                                     IMU_TUBE_OPTICAL_AXIS, IMU_TUBE_DEC_AXIS);
  if (micros_ && astro_ran) astro_us_ = micros_() - astro_start;

  frame.clear();
  ui_.step(in.delta, in.click, ctx_, frame);
}

// Yaw of the optical axis (DES-ATT-02, DES-MAG-03), separate from roll/pitch:
// tilt from the estimator in use, the calibrated magnetometer, the gyro about
// the vertical. Acc (gravity only) uses the magnetic heading as it is.
void Core::updateYaw(Telemetry& t, const UiState& st, bool still) {
  ImuState& m = t.imu;
  float up[3];
  heading::upFromRollPitch(m.roll_est_deg, m.pitch_est_deg, up);
  const float mag[3] = {m.corr.mx, m.corr.my, m.corr.mz};
  m.dip_deg = heading::dipDeg(up, mag);
  const config::Settings& c = st.cfg;
  const bool calibrated = c.mag_offset[0] != 0.0f || c.mag_offset[1] != 0.0f || c.mag_offset[2] != 0.0f ||
                          c.mag_scale[0] != 1.0f || c.mag_scale[1] != 1.0f || c.mag_scale[2] != 1.0f;
  int status;
  float mag_deg = 0.0f;
  if (m.raw.mx == 0.0f && m.raw.my == 0.0f && m.raw.mz == 0.0f) status = heading::NO_MAG;
  else if (!calibrated)                                         status = heading::NO_CAL;
  else {
    float axis[3] = {0.0f, 0.0f, 0.0f};
    const int a = IMU_TUBE_OPTICAL_AXIS;
    axis[(a < 0 ? -a : a) - 1] = a < 0 ? -1.0f : 1.0f;
    status = heading::magHeadingDeg(up, mag, axis, IMU_BODY_HANDED, mag_deg);
    mag_deg += c.declination_deg;
    if (mag_deg >= 360.0f) mag_deg -= 360.0f;
    if (mag_deg < 0.0f) mag_deg += 360.0f;
  }
  if (status == heading::NO_MAG || status == heading::NO_CAL) {
    yaw_.reset(); yaw_std_.reset();               // no heading to show: say why
  } else {
    const float w[3] = {m.corr.wx, m.corr.wy, m.corr.wz};
    const bool use_gyro = c.att_filter != config::ATT_FILTER_ACC;
    yaw_.update(status == heading::OK, mag_deg, heading::headingRateDps(w, up, IMU_BODY_HANDED),
                1.0f / loop_hz_, still ? YAW_TAU_STILL_S : YAW_TAU_S, use_gyro);
    if (yaw_.valid()) yaw_std_.add(yaw_.unwrappedDeg());
  }
  m.yaw_status = status;
  m.yaw_valid = yaw_.valid();
  m.yaw_deg = yaw_.yawDeg();
  m.yaw_std_deg = yaw_std_.stddev();
}

float Core::finish(config::SettingsStore& store) {
  serviceRequests(store, ctx_);                  // Save / Reset from the UI
  // Tracking overrides the manual RRcmd; calibration / Polar Align stop the motor
  const float cmd = motorCommand(ctx_.tel, ctx_.state);
  motor_on_ = cmd != 0.0f;                       // still detection, next frame
  return cmd;
}

}  // namespace app
