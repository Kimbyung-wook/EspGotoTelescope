#include "test_main.h"
#include "../app/src/estimation/calibration.h"
#include "../app/src/estimation/attitude_estimator.h"
#include "../app/src/estimation/attitude_ekf.h"
#include "../app/src/estimation/still_detector.h"
#include "../app/src/estimation/moving_std.h"
#include "../app/src/estimation/heading.h"
#include "../app/src/util/rate_meter.h"
#include "../app/src/app/loop_logic.h"
#include "../app/src/app/core.h"

using namespace cal;

namespace {
ImuData still(float wx = 0.3f, float wy = -0.2f, float wz = 0.1f) {
  ImuData d; d.az = GRAVITY; d.wx = wx; d.wy = wy; d.wz = wz;
  return d;
}
// Pose with axis (0 x, 1 y, 2 z) pointing up (sign +1) or down (-1), reading
// v = s * g * sign + b on that axis
ImuData pose(int axis, float sign, const float b[3], const float s[3]) {
  ImuData d;
  float v[3] = {b[0], b[1], b[2]};
  v[axis] += s[axis] * GRAVITY * sign;
  d.ax = v[0]; d.ay = v[1]; d.az = v[2];
  return d;
}
void feedAccel(AccelCalibration& c, unsigned long& ms, unsigned long dur, const ImuData& d) {
  for (unsigned long end = ms + dur; ms < end; ms += 100) c.update(ms, d);
}
}

TEST(cal_shock_detector_flags_a_jump) {
  ShockDetector s(2.0f, 0.5f);
  CHECK(!s.update(still()));
  CHECK(!s.update(still(0.4f, -0.2f, 0.1f)));        // small noise
  CHECK(s.update(still(5.0f, 0.0f, 0.0f)));          // |w| jumps by more than 2 dps
  ImuData bump = still(); bump.az = GRAVITY + 1.0f;  // |a| by more than 0.5
  CHECK(s.update(bump));
}

TEST(cal_gyro_settle_measure_result) {
  GyroCalibration c;
  CHECK(c.state() == GyroCalibration::IDLE);
  c.start(1000);
  c.update(1500, still(9.0f, 9.0f, 9.0f));           // inside the 1 s settle : ignored
  CHECK(c.state() == GyroCalibration::SETTLE);
  int k = 0;
  for (unsigned long ms = 2000; ms <= 32000; ms += 100, k++) {
    const float n = (k & 1) ? 0.01f : -0.01f;         // noise +-0.01
    c.update(ms, still(0.3f + n, -0.2f, 0.1f));
    if (ms == 14000) CHECK(c.elapsedS() == 12);
  }
  CHECK(c.state() == GyroCalibration::RESULT);
  CHECK(c.samples() == 301);
  CHECK_NEAR(c.bias(0), 0.3, 1e-4);
  CHECK_NEAR(c.bias(1), -0.2, 1e-5);
  CHECK_NEAR(c.stddev(0), 0.01, 1e-3);
  CHECK_NEAR(c.stddev(1), 0.0, 1e-6);
}

TEST(cal_gyro_shock_fails_and_retry_starts_over) {
  GyroCalibration c;
  c.start(0);
  for (unsigned long ms = 1000; ms < 5000; ms += 100) c.update(ms, still());
  CHECK(c.state() == GyroCalibration::MEASURE);
  c.update(5000, still(10.0f, 0.0f, 0.0f));           // someone touched the mount
  CHECK(c.state() == GyroCalibration::FAILED);
  c.update(5100, still());                            // stays failed
  CHECK(c.state() == GyroCalibration::FAILED);
  c.start(6000);
  CHECK(c.state() == GyroCalibration::SETTLE);
  CHECK(c.samples() == 0);
}

TEST(cal_accel_solve_bias_and_scale) {
  const float up[3] = {9.90f, 9.70f, 9.80665f + 0.2f}, down[3] = {-9.70f, -9.90f, -9.80665f + 0.2f};
  float b[3], s[3];
  CHECK(AccelCalibration::solve(up, down, b, s));
  CHECK_NEAR(b[0], 0.1, 1e-5);
  CHECK_NEAR(b[1], -0.1, 1e-5);
  CHECK_NEAR(b[2], 0.2, 1e-5);
  CHECK_NEAR(s[0], 19.6 / (2 * 9.80665), 1e-5);
  CHECK_NEAR(s[2], 1.0, 1e-5);
  const float bad_up[3] = {12.0f, 9.8f, 9.8f};       // scale 1.12
  CHECK(!AccelCalibration::solve(bad_up, down, b, s));
}

TEST(cal_accel_pose_check) {
  const float b[3] = {0, 0, 0}, s[3] = {1, 1, 1};
  CHECK(AccelCalibration::poseOk(0, pose(0, +1, b, s)));
  CHECK(!AccelCalibration::poseOk(1, pose(0, +1, b, s)));   // X- wanted
  CHECK(AccelCalibration::poseOk(5, pose(2, -1, b, s)));
  ImuData tilted = pose(2, +1, b, s); tilted.ax = 5.0f;     // half way
  CHECK(!AccelCalibration::poseOk(4, tilted));
}

TEST(cal_accel_six_positions_and_correction) {
  const float b[3] = {0.12f, -0.08f, 0.25f}, s[3] = {1.01f, 0.99f, 1.02f};
  AccelCalibration c;
  unsigned long ms = 0;
  c.start(ms);
  CHECK(c.state() == AccelCalibration::ORIENT && c.step() == 0);
  feedAccel(c, ms, 2000, pose(2, +1, b, s));          // wrong pose: waits
  CHECK(c.state() == AccelCalibration::ORIENT && c.step() == 0);
  for (int step = 0; step < AccelCalibration::STEPS; step++) {
    const ImuData d = pose(step / 2, step % 2 == 0 ? 1.0f : -1.0f, b, s);
    feedAccel(c, ms, 600, d);
    CHECK(c.state() == AccelCalibration::SETTLE);
    feedAccel(c, ms, 6000, d);
    CHECK(c.step() == step + 1);
  }
  CHECK(c.state() == AccelCalibration::RESULT);
  for (int i = 0; i < 3; i++) {
    CHECK_NEAR(c.bias(i), b[i], 1e-4);
    CHECK_NEAR(c.scale(i), s[i], 1e-5);
  }
  float cb[3], cs[3];
  for (int i = 0; i < 3; i++) { cb[i] = c.bias(i); cs[i] = c.scale(i); }
  const ImuData level = withAccelCalibration(pose(2, +1, b, s), cb, cs);
  CHECK_NEAR(level.ax, 0.0, 1e-4);
  CHECK_NEAR(level.az, GRAVITY, 1e-4);
}

TEST(cal_accel_shock_redoes_only_that_step) {
  const float b[3] = {0, 0, 0}, s[3] = {1, 1, 1};
  AccelCalibration c;
  unsigned long ms = 0;
  c.start(ms);
  feedAccel(c, ms, 7000, pose(0, +1, b, s));          // X+ done
  CHECK(c.step() == 1);
  const ImuData xm = pose(0, -1, b, s);
  feedAccel(c, ms, 3000, xm);                         // X- measuring
  CHECK(c.state() == AccelCalibration::MEASURE);
  ImuData knock = xm; knock.wx = 20.0f;
  c.update(ms, knock); ms += 100;
  CHECK(c.state() == AccelCalibration::ORIENT);
  CHECK(c.step() == 1);                               // same step, not from the start
  CHECK(c.shockInStep());
  feedAccel(c, ms, 7000, xm);
  CHECK(c.step() == 2);
  CHECK(!c.shockInStep());
}

TEST(cal_accel_bad_result_fails) {
  const float b[3] = {1.5f, 0, 0}, s[3] = {1, 1, 1};  // bias 1.5 m/s^2 > 1
  AccelCalibration c;
  unsigned long ms = 0;
  c.start(ms);
  for (int step = 0; step < AccelCalibration::STEPS; step++)
    feedAccel(c, ms, 7000, pose(step / 2, step % 2 == 0 ? 1.0f : -1.0f, b, s));
  CHECK(c.state() == AccelCalibration::FAILED);
}

// The library loses the sign of TEMP_OUT: below 21 degC it reads 196.3 too high
TEST(imu_temperature_sign_fix) {
  auto lib = [](int raw) {                         // what Adafruit_ICM20X gives
    const float u = (float)(unsigned)(uint16_t)raw;
    return u / 333.87f + 21.0f;
  };
  CHECK_NEAR(icmTemperatureFix(lib(0)), 21.0, 1e-4);
  CHECK_NEAR(icmTemperatureFix(lib(1336)), 25.0, 0.01);       // warm: unchanged
  CHECK_NEAR(icmTemperatureFix(lib(-3673)), 10.0, 0.01);      // read as 206.3
  CHECK_NEAR(icmTemperatureFix(lib(-10017)), -9.0, 0.01);
  CHECK_NEAR(icmTemperatureFix(lib(-1)), 21.0, 0.01);
  CHECK_NEAR(icmTemperatureFix(lib(32767)), 119.14, 0.01);    // top of the range
}

TEST(bias_removed_from_gyro_only) {
  ImuData d; d.ax = 1; d.wx = 2; d.wy = 3; d.wz = 4;
  const float b[3] = {0.5f, 1.0f, 1.5f};
  ImuData c = withoutGyroBias(d, b);
  CHECK_NEAR(c.ax, 1.0, 1e-6);
  CHECK_NEAR(c.wx, 1.5, 1e-6);
  CHECK_NEAR(c.wy, 2.0, 1e-6);
  CHECK_NEAR(c.wz, 2.5, 1e-6);
}

// Tilted still mount : estimate settles on the accelerometer tilt
TEST(attitude_estimator_settles_on_gravity_tilt) {
  const float g = 9.80665f, r = 10.0f * 3.14159265f / 180.0f;
  ImuData d; d.ay = g * std::sin(r); d.az = g * std::cos(r);
  AttitudeEstimator est; est.begin(1.0f, 0.1f);
  for (int k = 0; k < 200; k++) est.update(d);
  CHECK_NEAR(est.rollDeg(), 10.0, 1e-2);
  CHECK_NEAR(est.pitchDeg(), 0.0, 1e-2);
}

// Fast rotation : the gyro carries the angle before the accelerometer catches up
TEST(attitude_estimator_follows_gyro_short_term) {
  ImuData d; d.az = 9.80665f;          // accelerometer still says level
  AttitudeEstimator est; est.begin(10.0f, 0.1f);
  est.update(d);
  d.wy = 10.0f;                         // 10 dps for 1 s
  for (int k = 0; k < 10; k++) est.update(d);
  CHECK(est.pitchDeg() > 8.0f);
  CHECK(est.pitchDeg() < 10.5f);
}

/************************************/
// Attitude EKF
/************************************/
namespace {
ImuData tilt(double roll_deg, double pitch_deg) {
  const double r = roll_deg * 3.14159265358979 / 180.0, p = pitch_deg * 3.14159265358979 / 180.0;
  ImuData d;
  d.ax = (float)(-GRAVITY * std::sin(p));
  d.ay = (float)(GRAVITY * std::cos(p) * std::sin(r));
  d.az = (float)(GRAVITY * std::cos(p) * std::cos(r));
  return d;
}
}

// Starts on the first accelerometer tilt and stays there while still
TEST(ekf_starts_on_gravity_tilt) {
  AttitudeEkf e; e.begin(0.1f);
  CHECK(!e.started());
  const ImuData d = tilt(10.0, -20.0);
  for (int k = 0; k < 50; k++) e.update(d);
  CHECK(e.started());
  CHECK_NEAR(e.rollDeg(), 10.0, 1e-3);
  CHECK_NEAR(e.pitchDeg(), -20.0, 1e-3);
  CHECK(e.rollSdDeg() > 0.0f && e.rollSdDeg() < 1.0f);
}

// Bias left after the calibration: the EKF learns it and the angle stays
// level (a complementary filter with tau 1 s would sit 0.3 deg off)
TEST(ekf_learns_the_gyro_bias_left) {
  AttitudeEkf e; e.begin(0.1f);
  ImuData d = tilt(0.0, 0.0);
  d.wx = 0.3f;
  for (int k = 0; k < 300; k++) e.update(d);       // 30 s
  CHECK_NEAR(e.biasDps(0), 0.3, 0.01);
  CHECK_NEAR(e.rollDeg(), 0.0, 0.01);
  AttitudeEstimator cf; cf.begin(1.0f, 0.1f);
  for (int k = 0; k < 300; k++) cf.update(d);
  CHECK_NEAR(cf.rollDeg(), 0.3, 0.01);
}

// Turning: the gyro carries the angle and the accelerometer agrees
TEST(ekf_follows_a_rotation) {
  AttitudeEkf e; e.begin(0.1f);
  e.update(tilt(0.0, 0.0));
  for (int k = 1; k <= 30; k++) {                 // 10 deg/s for 3 s
    ImuData d = tilt(0.0, k * 1.0);
    d.wy = 10.0f;
    e.update(d);
    CHECK_NEAR(e.pitchDeg(), k * 1.0, 0.01);
  }
}

// A tilt the gyro did not show (innovation far beyond the noise) goes into
// the angle, not into the gyro bias
TEST(ekf_tilt_jump_moves_the_angle_not_the_bias) {
  AttitudeEkf e; e.begin(0.1f);
  for (int k = 0; k < 20; k++) e.update(tilt(0.0, 0.0));
  e.update(tilt(0.0, 30.0));
  CHECK_NEAR(e.pitchDeg(), 30.0, 2.0);
  for (int k = 0; k < 50; k++) e.update(tilt(0.0, 30.0));
  CHECK_NEAR(e.pitchDeg(), 30.0, 0.1);
  CHECK(std::fabs(e.biasDps(1)) < 0.1f);
}

// The measured noise sets how much each sensor is trusted: a noisier
// accelerometer gives a larger angle sigma
TEST(ekf_noise_from_the_calibrations) {
  const float gyro[3] = {0.02f, 0.02f, 0.02f};
  const float quiet[3] = {0.02f, 0.02f, 0.02f}, noisy[3] = {0.5f, 0.5f, 0.5f};
  AttitudeEkf a, b;
  a.begin(0.1f); a.setNoise(gyro, quiet);
  b.begin(0.1f); b.setNoise(gyro, noisy);
  for (int k = 0; k < 100; k++) { a.update(tilt(0, 0)); b.update(tilt(0, 0)); }
  CHECK(b.rollSdDeg() > 2.0f * a.rollSdDeg());
  const float zero[3] = {0, 0, 0};                 // not measured -> defaults
  AttitudeEkf c; c.begin(0.1f); c.setNoise(zero, zero);
  for (int k = 0; k < 100; k++) c.update(tilt(0, 0));
  CHECK(c.rollSdDeg() > 0.0f);
}

// Accel 6-pos also gives the accelerometer noise (mean sd of the six poses)
TEST(cal_accel_noise_sd) {
  AccelCalibration c;
  unsigned long ms = 0;
  c.start(ms);
  const float b[3] = {0, 0, 0}, s[3] = {1, 1, 1};
  for (int step = 0; step < AccelCalibration::STEPS; step++) {
    ImuData d = pose(step / 2, step % 2 ? -1.0f : 1.0f, b, s);
    for (unsigned long end = ms + 7000; ms < end; ms += 100) {
      ImuData n = d;
      const float wiggle = ((ms / 100) % 2) ? 0.01f : -0.01f;   // +-0.01 on every axis
      n.ax += wiggle; n.ay += wiggle; n.az += wiggle;
      c.update(ms, n);
    }
  }
  CHECK(c.state() == AccelCalibration::RESULT);
  for (int i = 0; i < 3; i++) CHECK_NEAR(c.noiseSd(i), 0.01, 0.001);
}

// Settings > Att filter picks which estimate the rest of the program uses
TEST(attitude_in_use_follows_the_setting) {
  AttitudeEstimator cf; cf.begin(1.0f, 0.1f);
  AttitudeEkf ekf; ekf.begin(0.1f);
  ImuData d = tilt(5.0, -10.0);
  ekf.update(d);                                   // EKF starts on the tilt
  cf.update(tilt(0.0, 0.0));                       // CF still level
  Telemetry t;
  UiState st;
  st.cfg.att_filter = config::ATT_FILTER_CF;
  app::publishAttitude(t, st, cf, ekf);
  CHECK_NEAR(t.imu.roll_est_deg, 0.0, 1e-4);
  CHECK_NEAR(t.imu.roll_ekf_deg, 5.0, 1e-3);
  st.cfg.att_filter = config::ATT_FILTER_EKF;
  app::publishAttitude(t, st, cf, ekf);
  CHECK_NEAR(t.imu.roll_est_deg, 5.0, 1e-3);
  CHECK_NEAR(t.imu.pitch_est_deg, -10.0, 1e-3);
  CHECK_NEAR(t.imu.roll_cf_deg, 0.0, 1e-4);
}

// Acc: the tilt from gravity alone, no filtering
TEST(attitude_in_use_can_be_gravity_only) {
  AttitudeEstimator cf; cf.begin(1.0f, 0.1f);
  AttitudeEkf ekf; ekf.begin(0.1f);
  Telemetry t;
  UiState st;
  t.imu.roll_acc_deg = 2.5f; t.imu.pitch_acc_deg = -7.0f;
  st.cfg.att_filter = config::ATT_FILTER_ACC;
  app::publishAttitude(t, st, cf, ekf);
  CHECK_NEAR(t.imu.roll_est_deg, 2.5, 1e-6);
  CHECK_NEAR(t.imu.pitch_est_deg, -7.0, 1e-6);
  CHECK_STR(config::attFilterName(config::ATT_FILTER_ACC), "Acc");
}

// Moving sd over the last N samples; older ones fall out of the window
TEST(moving_std_window) {
  MovingStd<4> m;
  CHECK(m.stddev() == 0.0f);
  m.add(10.0f);
  CHECK(m.stddev() == 0.0f);
  m.add(12.0f);
  CHECK_NEAR(m.stddev(), 1.41421356, 1e-5);       // sd of {10, 12}
  m.add(10.0f); m.add(12.0f);
  CHECK_NEAR(m.stddev(), 1.15470054, 1e-5);       // {10, 12, 10, 12}
  for (int i = 0; i < 4; i++) m.add(100.0f);      // window full of the same value
  CHECK_NEAR(m.stddev(), 0.0, 1e-6);
  CHECK_NEAR(m.mean(), 100.0, 1e-6);
  m.reset();
  CHECK(m.count() == 0);
}

/******************************************************************/
// Still detection and the still mode of both filters
namespace {
// Repeatable accelerometer noise (sd ~0.03 m/s^2, uniform) on a level pose
struct Noise {
  unsigned s = 12345u;
  float next() { s = s * 1103515245u + 12345u; return ((s >> 8) & 0xFFFF) / 65535.0f - 0.5f; }
};
ImuData noisyLevel(Noise& n) {
  ImuData d = tilt(0.0, 0.0);
  d.ax += 0.1f * n.next(); d.ay += 0.1f * n.next(); d.az += 0.1f * n.next();
  return d;
}
double spread(const float* v, int n) {
  float lo = v[0], hi = v[0];
  for (int i = 1; i < n; i++) { if (v[i] < lo) lo = v[i]; if (v[i] > hi) hi = v[i]; }
  return hi - lo;
}
}

// Still needs the motor stopped, a quiet gyro and |a| = g, held for 1 s;
// any frame that fails ends it at once
TEST(still_needs_motor_stopped_and_rest) {
  StillDetector sd; sd.begin(0.1f);
  ImuData d = tilt(0.0, 30.0);
  for (int k = 0; k < 9; k++) CHECK(!sd.update(d, false));
  CHECK(sd.update(d, false));                     // 10th frame = 1 s
  CHECK(!sd.update(d, true));                     // motor on: at once
  for (int k = 0; k < 9; k++) sd.update(d, false);
  CHECK(sd.update(d, false));
  ImuData turn = d; turn.wz = 0.3f;               // tube turned by hand
  CHECK(!sd.update(turn, false));
  for (int k = 0; k < 10; k++) sd.update(d, false);
  ImuData knock = d; knock.az += 0.5f;            // |a| off g
  CHECK(!sd.update(knock, false));
  for (int k = 0; k < 11; k++) sd.update(d, false);   // the knock moved the mean: +1 frame
  CHECK(sd.still());
  CHECK(!sd.update(tilt(0.0, 32.0), false));      // tilted, gyro saw nothing
  for (int k = 0; k < 9; k++) CHECK(!sd.update(tilt(0.0, 32.0), false));
  CHECK(sd.update(tilt(0.0, 32.0), false));       // settled on the new tilt
}

// Tracking turns the tube by ~0.004 deg/s: the gyro cannot tell that from
// rest, so with the motor running it is never still
TEST(still_never_while_tracking) {
  StillDetector sd; sd.begin(0.1f);
  ImuData d = tilt(0.0, 30.0);
  d.wz = 0.0042f;                                  // sidereal rate
  for (int k = 0; k < 100; k++) CHECK(!sd.update(d, true));
  CHECK(sd.update(d, false) == false);             // stopping starts the count
}

// Held still, both filters spread far less with the same accelerometer noise
TEST(still_mode_steadies_both_filters) {
  const int K = 600, LAST = 300;                   // 60 s, compare the last 30 s
  float cf_move[K], cf_still[K], ekf_move[K], ekf_still[K];
  for (int mode = 0; mode < 2; mode++) {
    Noise n;
    AttitudeEstimator cf; cf.begin(1.0f, 0.1f);
    AttitudeEkf e; e.begin(0.1f);
    for (int k = 0; k < K; k++) {
      const ImuData d = noisyLevel(n);
      cf.update(d, mode == 1);
      e.update(d, mode == 1);
      (mode ? cf_still : cf_move)[k] = cf.pitchDeg();
      (mode ? ekf_still : ekf_move)[k] = e.pitchDeg();
    }
  }
  const double cm = spread(cf_move + K - LAST, LAST), cs = spread(cf_still + K - LAST, LAST);
  const double em = spread(ekf_move + K - LAST, LAST), es = spread(ekf_still + K - LAST, LAST);
  CHECK(cs < 0.4 * cm);
  CHECK(es < 0.4 * em);
  // raw tilt noise ~0.17 deg sd here; peak-to-peak over 30 s was
  // CF 0.19 -> 0.045 deg, EKF 0.076 -> 0.013 deg
  CHECK(cs < 0.06 && es < 0.02);
  CHECK(std::fabs(cf_still[K - 1]) < 0.02 && std::fabs(ekf_still[K - 1]) < 0.02);
}

// Held still, the EKF reads the gyro bias straight from the gyro and the
// angle does not move; the complementary filter ignores the rate
TEST(still_mode_learns_the_bias_without_moving) {
  AttitudeEkf e; e.begin(0.1f);
  AttitudeEstimator cf; cf.begin(1.0f, 0.1f);
  ImuData d = tilt(0.0, 0.0);
  d.wx = 0.15f;
  for (int k = 0; k < 50; k++) { e.update(d, true); cf.update(d, true); }   // 5 s
  CHECK_NEAR(e.biasDps(0), 0.15, 0.01);
  CHECK_NEAR(e.rollDeg(), 0.0, 0.005);
  CHECK_NEAR(cf.rollDeg(), 0.0, 0.005);
}

// Leaving still keeps the output continuous (no jump on the switch)
TEST(still_switch_is_continuous) {
  AttitudeEstimator cf; cf.begin(1.0f, 0.1f);
  AttitudeEkf e; e.begin(0.1f);
  ImuData d = tilt(0.0, 10.0);
  for (int k = 0; k < 50; k++) { cf.update(d, true); e.update(d, true); }
  const float c0 = cf.pitchDeg(), e0 = e.pitchDeg();
  cf.update(d, false); e.update(d, false);
  CHECK_NEAR(cf.pitchDeg(), c0, 0.01);
  CHECK_NEAR(e.pitchDeg(), e0, 0.01);
}

// Sphere fit (DES-MAG-01): offset and field from points on a sphere, noise in the rms
TEST(mag_sphere_fit_offset_and_field) {
  MagCalibration m;
  m.start(0);
  ImuData d;
  unsigned seed = 1;
  for (int k = 0; k < 300; k++) {
    const double th = acos(1.0 - 2.0 * (k + 0.5) / 300.0), ph = k * 2.399963;
    seed = seed * 1103515245u + 12345u;
    const double n = ((seed >> 16) % 1000 / 1000.0 - 0.5) * 2.0;   // +-1 uT
    d.mx = (float)(-20.0 + (50.0 + n) * sin(th) * cos(ph));
    d.my = (float)(40.0 + (50.0 + n) * sin(th) * sin(ph));
    d.mz = (float)(-8.0 + (50.0 + n) * cos(th));
    m.update(k * 100, d);
  }
  CHECK(m.enough());
  CHECK(m.finish());
  CHECK(m.state() == MagCalibration::RESULT);
  CHECK_NEAR(m.offset(0), -20.0, 0.2);
  CHECK_NEAR(m.offset(1), 40.0, 0.2);
  CHECK_NEAR(m.offset(2), -8.0, 0.2);
  CHECK_NEAR(m.field(), 50.0, 0.2);
  CHECK(m.rms() > 0.2f && m.rms() < 1.0f);       // ~0.58 for uniform +-1
}

// Turned about one axis only: the points lie on a circle, the fit is refused
TEST(mag_sphere_fit_needs_turning_on_every_axis) {
  MagCalibration m;
  m.start(0);
  ImuData d;
  for (int k = 0; k < 200; k++) {
    d.mx = (float)(50.0 * cos(k * 0.1));
    d.my = (float)(50.0 * sin(k * 0.1));
    d.mz = 10.0f;
    m.update(k * 100, d);
  }
  CHECK(!m.spanOk(2));
  CHECK(!m.finish());                            // keeps measuring
  CHECK(m.state() == MagCalibration::MEASURE);
  // a field outside the Earth's range fails
  MagCalibration big;
  big.start(0);
  for (int k = 0; k < 300; k++) {
    const double th = acos(1.0 - 2.0 * (k + 0.5) / 300.0), ph = k * 2.399963;
    d.mx = (float)(300.0 * sin(th) * cos(ph));
    d.my = (float)(300.0 * sin(th) * sin(ph));
    d.mz = (float)(300.0 * cos(th));
    big.update(k * 100, d);
  }
  CHECK(big.finish());
  CHECK(big.state() == MagCalibration::FAILED && big.fail() == MagCalibration::FAIL_FIELD);
}

// Calibration applied to the magnetometer in the main loop
TEST(mag_calibration_applied_in_correct_imu) {
  Telemetry t;
  UiState st;
  t.imu.raw.mx = 30.0f; t.imu.raw.my = -10.0f; t.imu.raw.mz = 4.0f;
  st.cfg.mag_offset[0] = 10.0f; st.cfg.mag_scale[2] = 2.0f;
  app::correctImu(t, st);
  CHECK_NEAR(t.imu.corr.mx, 20.0, 1e-6);
  CHECK_NEAR(t.imu.corr.my, -10.0, 1e-6);
  CHECK_NEAR(t.imu.corr.mz, 2.0, 1e-6);
}

// Loop rate measured over a moving window of frame start times
TEST(rate_meter_measures_the_loop) {
  RateMeter<101> r;
  CHECK(r.hz() == 0.0f);
  unsigned long t = 4294000000UL;                  // wraps through 0 on the way
  for (int i = 0; i < 300; i++) { r.tick(t); t += 100200; }   // 100.2 ms frames
  CHECK_NEAR(r.hz(), 9.98004, 1e-4);
  RateMeter<5> s;
  s.tick(0); s.tick(50000);
  CHECK_NEAR(s.hz(), 20.0, 1e-4);                  // before the window is full
}

/************************************/
// Yaw (heading), estimation/heading.h
/************************************/
namespace {
const float AXIS_X[3] = {1.0f, 0.0f, 0.0f};
// field of 50 uT, dip 53.13 deg: 30 along 'north' (horizontal), 40 down
void field(const float north[3], const float up[3], float m[3]) {
  for (int i = 0; i < 3; i++) m[i] = 30.0f * north[i] - 40.0f * up[i];
}
}

TEST(heading_level_axis_toward_north_and_dip) {
  float up[3]; heading::upFromRollPitch(0.0f, 0.0f, up);
  float m[3]; field(AXIS_X, up, m);
  float h = -1.0f;
  CHECK(heading::magHeadingDeg(up, m, AXIS_X, -1, h) == heading::OK);
  CHECK_NEAR(h, 0.0, 1e-3);
  CHECK_NEAR(heading::dipDeg(up, m), 53.1301, 1e-3);
}

// Field turning by +a about up in the body frame: heading -a in the mirrored
// (left-handed) body frame, +a in a right-handed one. Body turning counterclockwise
// seen from above turns the field +a in the mirrored frame: heading goes down.
TEST(heading_follows_the_field_direction) {
  float up[3]; heading::upFromRollPitch(0.0f, 0.0f, up);
  for (float a = -170.0f; a < 180.0f; a += 25.0f) {
    const float r = a * util::kDegToRadF;
    const float n[3] = {cosf(r), sinf(r), 0.0f};
    float m[3]; field(n, up, m);
    float h;
    CHECK(heading::magHeadingDeg(up, m, AXIS_X, -1, h) == heading::OK);
    CHECK_NEAR(heading::wrap180f(h + a), 0.0, 1e-3);
    CHECK(heading::magHeadingDeg(up, m, AXIS_X, 1, h) == heading::OK);
    CHECK_NEAR(heading::wrap180f(h - a), 0.0, 1e-3);
  }
}

// Tilt compensation: rolled 20 deg, pitched -15 deg, same heading and dip
TEST(heading_tilt_compensated) {
  float up[3]; heading::upFromRollPitch(20.0f, -15.0f, up);
  // horizontal unit vector closest to the axis = north
  const float au = up[0];
  float n[3] = {1.0f - au * up[0], -au * up[1], -au * up[2]};
  const float nn = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  for (float& v : n) v /= nn;
  float m[3]; field(n, up, m);
  float h;
  CHECK(heading::magHeadingDeg(up, m, AXIS_X, -1, h) == heading::OK);
  CHECK_NEAR(heading::wrap180f(h), 0.0, 1e-3);
  CHECK_NEAR(heading::dipDeg(up, m), 53.1301, 1e-3);
}

TEST(heading_axis_vertical_has_no_heading) {
  float up[3]; heading::upFromRollPitch(0.0f, -85.0f, up);   // x nearly straight up
  float m[3]; field(AXIS_X, up, m);
  m[1] += 30.0f;
  float h;
  CHECK(heading::magHeadingDeg(up, m, AXIS_X, -1, h) == heading::VERTICAL);
  const float none[3] = {0.0f, 0.0f, 0.0f};
  CHECK(heading::magHeadingDeg(up, none, AXIS_X, -1, h) == heading::NO_MAG);
  CHECK_STR(heading::statusText(heading::NO_CAL), "no mag cal");
}

// Gyro about up: the heading rate has the same sign convention as the field test
TEST(heading_rate_matches_the_magnetic_heading) {
  float up[3]; heading::upFromRollPitch(10.0f, 5.0f, up);
  const float w[3] = {10.0f * up[0], 10.0f * up[1], 10.0f * up[2]};   // 10 deg/s about up
  CHECK_NEAR(heading::headingRateDps(w, up, -1), 10.0, 1e-4);
  CHECK_NEAR(heading::headingRateDps(w, up, 1), -10.0, 1e-4);
  const float side[3] = {0.0f, up[2], -up[1]};                        // perpendicular: no change
  CHECK_NEAR(heading::headingRateDps(side, up, -1), 0.0, 1e-4);
}

TEST(yaw_filter_starts_on_the_magnetic_heading_and_wraps) {
  heading::YawFilter y;
  y.update(false, 0.0f, 5.0f, 0.1f, 2.0f, true);
  CHECK(!y.valid());                               // gyro alone: no start
  y.update(true, 359.0f, 0.0f, 0.1f, 2.0f, true);
  CHECK(y.valid());
  CHECK_NEAR(y.yawDeg(), 359.0, 1e-4);
  for (int i = 0; i < 20; i++) y.update(false, 0.0f, 10.0f, 0.1f, 2.0f, true);   // +20 deg
  CHECK_NEAR(y.yawDeg(), 19.0, 1e-3);
  CHECK_NEAR(y.unwrappedDeg(), 379.0, 1e-3);
}

TEST(yaw_filter_pulls_toward_the_magnet_across_north) {
  heading::YawFilter y;
  y.update(true, 350.0f, 0.0f, 0.1f, 2.0f, true);
  for (int i = 0; i < 300; i++) y.update(true, 10.0f, 0.0f, 0.1f, 2.0f, true);   // 30 s = 15 tau
  CHECK_NEAR(heading::wrap180f(y.yawDeg() - 10.0f), 0.0, 1e-3);
  CHECK_NEAR(y.unwrappedDeg(), 370.0, 1e-3);       // the short way, through north
  // Acc: no gyro, the magnetic heading as it is
  y.update(true, 200.0f, 50.0f, 0.1f, 2.0f, false);
  CHECK_NEAR(y.yawDeg(), 200.0, 1e-4);
  y.reset();
  CHECK(!y.valid());
}

// Core: no calibration -> the reason, calibrated -> heading east of true north
TEST(core_yaw_reason_then_heading_with_declination) {
  app::Core core(10.0f, nullptr);
  config::RamSettingsStore store;
  core.begin(store);
  app::FrameInput in;
  in.imu.az = GRAVITY; in.imu.mx = 30.0f; in.imu.mz = -40.0f;   // axis toward magnetic north
  Frame f;
  core.step(in, f);
  const ImuState& m = core.context().tel.imu;
  CHECK(!m.yaw_valid);
  CHECK(m.yaw_status == heading::NO_CAL);
  CHECK_NEAR(m.dip_deg, 53.1301, 0.05);
  config::Settings& cfg = core.context().state.cfg;
  cfg.mag_scale[0] = 1.0001f;                       // "calibrated"
  cfg.declination_deg = -8.5f;                       // Korea: west
  for (int i = 0; i < 5; i++) core.step(in, f);
  CHECK(m.yaw_valid);
  CHECK(m.yaw_status == heading::OK);
  CHECK_NEAR(m.yaw_deg, 351.5, 0.05);
  in.imu.mx = in.imu.my = in.imu.mz = 0.0f;
  core.step(in, f);
  CHECK(!m.yaw_valid);
  CHECK(m.yaw_status == heading::NO_MAG);
}
