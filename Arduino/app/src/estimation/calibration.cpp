#include "calibration.h"
#include <math.h>
#include "../board_config.h"

namespace cal {

/************************************/
// Shock and statistics
/************************************/
bool ShockDetector::update(const ImuData& d) {
  const float w = sqrtf(d.wx * d.wx + d.wy * d.wy + d.wz * d.wz);
  const float a = accelNorm(d);
  if (n_ > 0 && (fabsf(w - w_mean_) > gyro_lim_ || fabsf(a - a_mean_) > accel_lim_)) return true;
  n_++;
  w_mean_ += (w - w_mean_) / (float)n_;
  a_mean_ += (a - a_mean_) / (float)n_;
  return false;
}

void Stats3::add(const float v[3]) {
  n_++;
  for (int i = 0; i < 3; i++) {
    const double d = v[i] - mean_[i];
    mean_[i] += d / (double)n_;
    m2_[i] += d * (v[i] - mean_[i]);
  }
}

float Stats3::stddev(int i) const {
  return n_ > 1 ? (float)sqrt(m2_[i] / (double)(n_ - 1)) : 0.0f;
}

/************************************/
// Gyro
/************************************/
GyroCalibration::GyroCalibration() : shock_(CAL_SHOCK_GYRO_DPS, CAL_SHOCK_ACCEL_MPS2) {}

void GyroCalibration::start(unsigned long now_ms) {
  state_ = SETTLE;
  start_ms_ = now_ms;
  measured_ms_ = 0;
  shock_.reset();
  stats_.reset();
}

void GyroCalibration::update(unsigned long now_ms, const ImuData& raw) {
  if (state_ != SETTLE && state_ != MEASURE) return;
  const unsigned long elapsed = now_ms - start_ms_;
  if (elapsed < SETTLE_MS) return;                 // not judged, not averaged
  state_ = MEASURE;
  if (shock_.update(raw)) { state_ = FAILED; return; }
  const float w[3] = {raw.wx, raw.wy, raw.wz};
  stats_.add(w);
  measured_ms_ = elapsed - SETTLE_MS;
  if (measured_ms_ >= MEASURE_MS) state_ = RESULT;
}

/************************************/
// Accelerometer
/************************************/
AccelCalibration::AccelCalibration() : shock_(CAL_SHOCK_GYRO_DPS, CAL_SHOCK_ACCEL_MPS2) {}

const char* AccelCalibration::stepName(int step) {
  static const char* const names[STEPS] = {"X+", "X-", "Y+", "Y-", "Z+", "Z-"};
  return (step >= 0 && step < STEPS) ? names[step] : "--";
}

bool AccelCalibration::poseOk(int step, const ImuData& d) {
  if (step < 0 || step >= STEPS) return false;
  const float v[3] = {d.ax, d.ay, d.az};
  const int axis = step / 2;
  const float sign = (step % 2 == 0) ? 1.0f : -1.0f;
  if (sign * v[axis] < POSE_UP_G * GRAVITY) return false;
  for (int i = 0; i < 3; i++)
    if (i != axis && fabsf(v[i]) > POSE_OTHER_G * GRAVITY) return false;
  return true;
}

bool AccelCalibration::solve(const float up[3], const float down[3], float bias[3], float scale[3]) {
  bool ok = true;
  for (int i = 0; i < 3; i++) {
    bias[i] = (up[i] + down[i]) * 0.5f;
    scale[i] = (up[i] - down[i]) / (2.0f * GRAVITY);
    if (!(scale[i] >= SCALE_MIN && scale[i] <= SCALE_MAX)) ok = false;
    if (!(fabsf(bias[i]) <= BIAS_MAX)) ok = false;
  }
  return ok;
}

void AccelCalibration::start(unsigned long now_ms) {
  state_ = ORIENT;
  step_ = 0;
  phase_ms_ = now_ms;
  shock_seen_ = false;
  measured_ms_ = 0;
  for (int i = 0; i < 3; i++) {
    up_[i] = down_[i] = 0.0f; bias_[i] = 0.0f; scale_[i] = 1.0f; noise_sum_[i] = 0.0f;
  }
}

void AccelCalibration::restartStep(bool shock) {
  state_ = ORIENT;
  measured_ms_ = 0;
  if (shock) shock_seen_ = true;
}

void AccelCalibration::update(unsigned long now_ms, const ImuData& raw) {
  switch (state_) {
    case ORIENT:
      if (poseOk(step_, raw)) {
        state_ = SETTLE;
        phase_ms_ = now_ms;
        shock_.reset();
        shock_.update(raw);
      }
      return;
    case SETTLE:
    case MEASURE: {
      if (!poseOk(step_, raw) || shock_.update(raw)) { restartStep(true); return; }
      const unsigned long elapsed = now_ms - phase_ms_;
      if (state_ == SETTLE) {
        if (elapsed < SETTLE_MS) return;
        state_ = MEASURE;
        phase_ms_ = now_ms;
        stats_.reset();
      }
      const float v[3] = {raw.ax, raw.ay, raw.az};
      stats_.add(v);
      measured_ms_ = now_ms - phase_ms_;
      if (measured_ms_ < MEASURE_MS) return;
      const int axis = step_ / 2;
      if (step_ % 2 == 0) up_[axis] = stats_.mean(axis);
      else                down_[axis] = stats_.mean(axis);
      for (int i = 0; i < 3; i++) noise_sum_[i] += stats_.stddev(i);
      step_++;
      shock_seen_ = false;
      measured_ms_ = 0;
      if (step_ < STEPS) { state_ = ORIENT; return; }
      state_ = solve(up_, down_, bias_, scale_) ? RESULT : FAILED;
      return;
    }
    default:
      return;
  }
}

/************************************/
// Magnetometer sphere fit (DES-MAG-01)
/************************************/
void MagCalibration::reset() {
  n_ = 0;
  for (int r = 0; r < 4; r++) { atb_[r] = 0.0; for (int c = 0; c < 4; c++) ata_[r][c] = 0.0; }
  sum_bb_ = 0.0;
  for (int i = 0; i < 3; i++) { min_[i] = max_[i] = 0.0f; offset_[i] = 0.0f; }
  field_ = rms_ = 0.0f;
  fail_ = FAIL_NONE;
}

void MagCalibration::start(unsigned long now_ms) {
  reset();
  start_ms_ = last_ms_ = now_ms;
  state_ = MEASURE;
}

void MagCalibration::update(unsigned long now_ms, const ImuData& raw) {
  if (state_ != MEASURE) return;
  last_ms_ = now_ms;
  const float m[3] = {raw.mx, raw.my, raw.mz};
  if (m[0] == 0.0f && m[1] == 0.0f && m[2] == 0.0f) return;   // no reading
  const double row[4] = {2.0 * m[0], 2.0 * m[1], 2.0 * m[2], 1.0};
  const double b = (double)m[0] * m[0] + (double)m[1] * m[1] + (double)m[2] * m[2];
  for (int r = 0; r < 4; r++) {
    atb_[r] += row[r] * b;
    for (int c = 0; c < 4; c++) ata_[r][c] += row[r] * row[c];
  }
  sum_bb_ += b * b;
  for (int i = 0; i < 3; i++) {
    if (n_ == 0 || m[i] < min_[i]) min_[i] = m[i];
    if (n_ == 0 || m[i] > max_[i]) max_[i] = m[i];
  }
  n_++;
}

bool MagCalibration::enough() const {
  return n_ >= MIN_SAMPLES && spanOk(0) && spanOk(1) && spanOk(2);
}

bool MagCalibration::solve(float offset[3], float& field, float& rms) const {
  if (n_ < 4) return false;
  // Gaussian elimination with partial pivoting on [ATA | ATb]
  double a[4][5];
  double scale = 0.0;
  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) { a[r][c] = ata_[r][c]; if (fabs(a[r][c]) > scale) scale = fabs(a[r][c]); }
    a[r][4] = atb_[r];
  }
  for (int k = 0; k < 4; k++) {
    int p = k;
    for (int r = k + 1; r < 4; r++) if (fabs(a[r][k]) > fabs(a[p][k])) p = r;
    if (fabs(a[p][k]) <= scale * 1e-9) return false;     // singular: not turned enough
    if (p != k) for (int c = 0; c < 5; c++) { const double t = a[k][c]; a[k][c] = a[p][c]; a[p][c] = t; }
    for (int r = k + 1; r < 4; r++) {
      const double f = a[r][k] / a[k][k];
      for (int c = k; c < 5; c++) a[r][c] -= f * a[k][c];
    }
  }
  double x[4];
  for (int k = 3; k >= 0; k--) {
    double v = a[k][4];
    for (int c = k + 1; c < 4; c++) v -= a[k][c] * x[c];
    x[k] = v / a[k][k];
  }
  const double r2 = x[3] + x[0] * x[0] + x[1] * x[1] + x[2] * x[2];
  if (!(r2 > 0.0)) return false;
  // Algebraic residual e = |m|^2 - 2 c.m - k ~ 2 R (|m - c| - R):
  // sum e^2 = b.b - 2 x.ATb + x.ATA.x
  double sse = sum_bb_;
  for (int r = 0; r < 4; r++) {
    sse -= 2.0 * x[r] * atb_[r];
    for (int c = 0; c < 4; c++) sse += x[r] * ata_[r][c] * x[c];
  }
  if (sse < 0.0) sse = 0.0;
  const double R = sqrt(r2);
  for (int i = 0; i < 3; i++) offset[i] = (float)x[i];
  field = (float)R;
  rms = (float)(sqrt(sse / (double)n_) / (2.0 * R));
  return true;
}

bool MagCalibration::finish() {
  if (state_ != MEASURE || !enough()) return false;
  float o[3], f, r;
  if (!solve(o, f, r)) { fail_ = FAIL_FIT; state_ = FAILED; return true; }
  for (int i = 0; i < 3; i++) offset_[i] = o[i];
  field_ = f;
  rms_ = r;
  bool off_ok = true;
  for (int i = 0; i < 3; i++) if (fabs(o[i]) > OFFSET_MAX_UT) off_ok = false;
  if (!off_ok)                                          fail_ = FAIL_FIT;
  else if (f < FIELD_MIN_UT || f > FIELD_MAX_UT)        fail_ = FAIL_FIELD;
  else if (r > RMS_MAX * f)                             fail_ = FAIL_RMS;
  state_ = fail_ == FAIL_NONE ? RESULT : FAILED;
  return true;
}

} // namespace cal
