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
    roll_std_.reset(); pitch_std_.reset();
    att_std_filter_ = st.cfg.att_filter;
  }
  roll_std_.add(t.imu.roll_est_deg);
  pitch_std_.add(t.imu.pitch_est_deg);
  t.imu.roll_std_deg = roll_std_.stddev();
  t.imu.pitch_std_deg = pitch_std_.stddev();
  t.imu.still = still;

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

float Core::finish(config::SettingsStore& store) {
  serviceRequests(store, ctx_);                  // Save / Reset from the UI
  // Tracking overrides the manual RRcmd; calibration / Polar Align stop the motor
  const float cmd = motorCommand(ctx_.tel, ctx_.state);
  motor_on_ = cmd != 0.0f;                       // still detection, next frame
  return cmd;
}

}  // namespace app
