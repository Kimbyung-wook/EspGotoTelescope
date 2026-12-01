#include "attitude_estimator.h"
#include <math.h>
#include "../board_config.h"

void AttitudeEstimator::begin(float tau_s, float dt_s) {
  roll_cf_.initialize(tau_s, dt_s);
  pitch_cf_.initialize(tau_s, dt_s);
  gamma_still_ = expf(-dt_s / CF_STILL_TAU_S);
  roll_deg_ = pitch_deg_ = 0.0f;
}

void AttitudeEstimator::update(const ImuData& d, bool still) {
  if (still) {
    roll_deg_  = roll_cf_.updateStill(rollFromAccelDeg(d), gamma_still_);
    pitch_deg_ = pitch_cf_.updateStill(pitchFromAccelDeg(d), gamma_still_);
    return;
  }
  roll_deg_  = roll_cf_.update(rollFromAccelDeg(d),  d.wx);
  pitch_deg_ = pitch_cf_.update(pitchFromAccelDeg(d), d.wy);
}
