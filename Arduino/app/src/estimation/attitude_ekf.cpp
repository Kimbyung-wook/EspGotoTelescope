#include "attitude_ekf.h"
#include <math.h>
#include "../board_config.h"
#include "../util/angles.h"

namespace {
const float GRAVITY = 9.80665f;           // [m/s^2]
const float COS_PITCH_MIN = 0.05f;        // keeps tan/1/cos finite near pitch +-90 deg
const float START_ANGLE_SD = 5.0f * util::kDegToRadF;
// The calibration already removed the bias: what is left is small
const float START_BIAS_SD = 0.1f * util::kDegToRadF;
// Innovation larger than this many sigma = the tube moved in a way the gyro
// did not show (or a knock): the angle takes it, not the bias
const float GATE_SIGMA = 3.0f;

float sq(float v) { return v * v; }
float atLeast(float v, float lo) { return (v > lo) ? v : lo; }
float wrapPi(float a) {
  while (a > (float)util::kPi) a -= 2.0f * (float)util::kPi;
  while (a < -(float)util::kPi) a += 2.0f * (float)util::kPi;
  return a;
}
}  // namespace

void AttitudeEkf::begin(float dt_s) {
  dt_ = dt_s;
  started_ = false;
  const float none[3] = {0, 0, 0};
  setNoise(none, none);
}

void AttitudeEkf::setNoise(const float gyro_sd_dps[3], const float accel_sd_mps2[3]) {
  for (int i = 0; i < 3; i++) {
    const float g = gyro_sd_dps[i] > 0.0f ? gyro_sd_dps[i] : EKF_GYRO_SD_DPS;
    const float a = accel_sd_mps2[i] > 0.0f ? accel_sd_mps2[i] : EKF_ACCEL_SD_MPS2;
    gyro_var_[i] = sq(atLeast(g, EKF_GYRO_SD_MIN_DPS) * util::kDegToRadF);
    accel_var_[i] = sq(atLeast(a, EKF_ACCEL_SD_MIN_MPS2));
  }
}

void AttitudeEkf::start(const ImuData& d) {
  const float g = accelNorm(d);
  x_[0] = atan2f(d.ay, d.az);
  x_[1] = g > 0.0f ? asinf(-d.ax / g) : 0.0f;
  x_[2] = x_[3] = x_[4] = 0.0f;
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++) P_[i][j] = 0.0f;
  P_[0][0] = P_[1][1] = sq(START_ANGLE_SD);
  P_[2][2] = P_[3][3] = P_[4][4] = sq(START_BIAS_SD);
  started_ = true;
}

void AttitudeEkf::update(const ImuData& d, bool still) {
  if (!started_) { start(d); return; }
  const float w[3] = {d.wx * util::kDegToRadF, d.wy * util::kDegToRadF, d.wz * util::kDegToRadF};
  if (still) {
    predictStill();
    for (int i = 0; i < 3; i++) correctBias(i, w[i]);
  } else {
    predict(w);
  }
  // A moving tube adds acceleration on top of gravity: trust the accelerometer
  // less by how far |a| is from g.
  const float extra = sq(accelNorm(d) - GRAVITY);
  const float a[3] = {d.ax, d.ay, d.az};
  for (int i = 0; i < 3; i++) correct(i, a[i], extra);
  x_[0] = wrapPi(x_[0]);
}

void AttitudeEkf::predict(const float w_radps[3]) {
  const float sr = sinf(x_[0]), cr = cosf(x_[0]);
  float cp = cosf(x_[1]);
  if (fabsf(cp) < COS_PITCH_MIN) cp = cp < 0.0f ? -COS_PITCH_MIN : COS_PITCH_MIN;
  const float tp = sinf(x_[1]) / cp;
  const float wx = w_radps[0] - x_[2], wy = w_radps[1] - x_[3], wz = w_radps[2] - x_[4];

  // State
  x_[0] += dt_ * (wx + sr * tp * wy + cr * tp * wz);
  x_[1] += dt_ * (cr * wy - sr * wz);

  // F = I + dt * df/dx
  float F[N][N] = {};
  for (int i = 0; i < N; i++) F[i][i] = 1.0f;
  F[0][0] += dt_ * (cr * tp * wy - sr * tp * wz);
  F[0][1] += dt_ * (sr * wy + cr * wz) / (cp * cp);
  F[0][2] = -dt_;
  F[0][3] = -dt_ * sr * tp;
  F[0][4] = -dt_ * cr * tp;
  F[1][0] += dt_ * (-sr * wy - cr * wz);
  F[1][3] = -dt_ * cr;
  F[1][4] = dt_ * sr;

  // P = F P F^T
  float FP[N][N];
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++) {
      float s = 0.0f;
      for (int k = 0; k < N; k++) s += F[i][k] * P_[k][j];
      FP[i][j] = s;
    }
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++) {
      float s = 0.0f;
      for (int k = 0; k < N; k++) s += FP[i][k] * F[j][k];
      P_[i][j] = s;
    }

  // + Q : gyro noise through the angle rates (G = dt * rate map), bias walk
  const float G[2][3] = {{dt_, dt_ * sr * tp, dt_ * cr * tp}, {0.0f, dt_ * cr, -dt_ * sr}};
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) {
      float s = 0.0f;
      for (int k = 0; k < 3; k++) s += G[i][k] * gyro_var_[k] * G[j][k];
      P_[i][j] += s;
    }
  const float walk = sq(EKF_BIAS_WALK_DPS * util::kDegToRadF) * dt_;
  for (int i = 2; i < N; i++) P_[i][i] += walk;
}

// Still: the angles stay (rate 0) apart from a tiny walk; the bias drifts as usual
void AttitudeEkf::predictStill() {
  const float angle_walk = sq(EKF_STILL_ANGLE_WALK_DEG * util::kDegToRadF) * dt_;
  P_[0][0] += angle_walk;
  P_[1][1] += angle_walk;
  const float walk = sq(EKF_BIAS_WALK_DPS * util::kDegToRadF) * dt_;
  for (int i = 2; i < N; i++) P_[i][i] += walk;
}

// Still: one gyro axis reads its bias, z = b_axis + noise
void AttitudeEkf::correctBias(int axis, float w_radps) {
  const int b = 2 + axis;
  const float S = P_[b][b] + gyro_var_[axis];
  if (!(S > 0.0f)) return;
  const float innovation = w_radps - x_[b];
  float PH[N], K[N];
  for (int i = 0; i < N; i++) { PH[i] = P_[i][b]; K[i] = PH[i] / S; }
  for (int i = 0; i < N; i++) x_[i] += K[i] * innovation;
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++) P_[i][j] -= K[i] * PH[j];
}

// One accelerometer axis: z = h_axis(x) + noise
void AttitudeEkf::correct(int axis, float z, float extra_var) {
  const float sr = sinf(x_[0]), cr = cosf(x_[0]);
  const float sp = sinf(x_[1]), cp = cosf(x_[1]);
  float h, H[N] = {0, 0, 0, 0, 0};
  switch (axis) {
    case 0:  h = -GRAVITY * sp;      H[1] = -GRAVITY * cp; break;
    case 1:  h = GRAVITY * cp * sr;  H[0] = GRAVITY * cp * cr; H[1] = -GRAVITY * sp * sr; break;
    default: h = GRAVITY * cp * cr;  H[0] = -GRAVITY * cp * sr; H[1] = -GRAVITY * sp * cr; break;
  }
  const float innovation = z - h;
  const float r = accel_var_[axis] + extra_var;
  float PH[N];
  float S = 0.0f;
  for (int pass = 0; pass < 2; pass++) {
    // PH = P H^T (only H[0], H[1] are non-zero), S = H P H^T + R
    for (int i = 0; i < N; i++) PH[i] = P_[i][0] * H[0] + P_[i][1] * H[1];
    S = H[0] * PH[0] + H[1] * PH[1] + r;
    if (!(S > 0.0f)) return;
    if (pass == 1 || innovation * innovation <= GATE_SIGMA * GATE_SIGMA * S) break;
    // Gate: grow the angle variance by the angle this innovation stands for
    const float angle_var = sq(innovation / GRAVITY);
    P_[0][0] += angle_var;
    P_[1][1] += angle_var;
  }
  float K[N];
  for (int i = 0; i < N; i++) K[i] = PH[i] / S;
  for (int i = 0; i < N; i++) x_[i] += K[i] * innovation;
  // P = P - K (H P) ; H P = PH^T because P is symmetric
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++) P_[i][j] -= K[i] * PH[j];
  for (int i = 0; i < N; i++)                  // keep it symmetric
    for (int j = i + 1; j < N; j++) P_[i][j] = P_[j][i] = 0.5f * (P_[i][j] + P_[j][i]);
}

float AttitudeEkf::rollDeg() const  { return x_[0] * util::kRadToDegF; }
float AttitudeEkf::pitchDeg() const { return x_[1] * util::kRadToDegF; }
float AttitudeEkf::rollSdDeg() const  { return sqrtf(P_[0][0] > 0.0f ? P_[0][0] : 0.0f) * util::kRadToDegF; }
float AttitudeEkf::pitchSdDeg() const { return sqrtf(P_[1][1] > 0.0f ? P_[1][1] : 0.0f) * util::kRadToDegF; }
float AttitudeEkf::biasDps(int i) const { return (i >= 0 && i < 3) ? x_[2 + i] * util::kRadToDegF : 0.0f; }
