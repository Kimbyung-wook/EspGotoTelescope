#include "calibration.h"

namespace {
// "Xx <new> <old>" : the value just measured left, the one in use right
void newOld(Frame& f, int line, const char* name, float now, float old) {
  char a[12], b[12];
  f.set(line, "%s %s %s", name, fit8(a, now), fit8(b, old));
}
}  // namespace

/************************************/
// Gyro calibration (DES-CAL-03)
/************************************/
void GyroCalibScreen::apply(config::Settings& cfg) const {
  for (int i = 0; i < 3; i++) {
    cfg.gyro_bias[i] = calib_.bias(i);
    cfg.gyro_sd[i] = calib_.stddev(i);           // gyro noise for the EKF
  }
}

void GyroCalibScreen::render(Frame& f, const UiContext& ctx, char blink) {
  using G = cal::GyroCalibration;
  const ImuData& d = ctx.tel.imu.raw;
  f.set(1, "*Gyro Calib");
  switch (calib_.state()) {
    case G::FAILED:
      f.set(2, "Shock detected.");
      f.set(3, "Keep the mount still");
      f.set(4, "and retry.");
      f.blank(5, 6);
      choice_.render(f, 7, "Retry", "Quit", blink);
      return;
    case G::RESULT: {
      // new value (left) against the one in use (right), before Apply
      const float* old_bias = ctx.state.cfg.gyro_bias;
      f.set(2, "Apply?  new      old");
      newOld(f, 3, "Wx", calib_.bias(0), old_bias[0]);
      newOld(f, 4, "Wy", calib_.bias(1), old_bias[1]);
      newOld(f, 5, "Wz", calib_.bias(2), old_bias[2]);
      f.set(6, "sd %5.3f %5.3f %5.3f", calib_.stddev(0), calib_.stddev(1), calib_.stddev(2));
      choice_.render(f, 7, "Apply", "Discard", blink);
      return;
    }
    case G::MEASURE:
      f.set(2, "Measuring %2d/%2d s", calib_.elapsedS(), calib_.totalS());
      break;
    default:
      f.set(2, "Keep still  0/%2d s", calib_.totalS());
      f.set(3, "Wx  %+10.5f dps", d.wx);
      f.set(4, "Wy  %+10.5f dps", d.wy);
      f.set(5, "Wz  %+10.5f dps", d.wz);
      f.blank(6);
      f.set(7, "%cCancel", blink);
      return;
  }
  f.set(3, "bWx %+10.5f dps", calib_.bias(0));
  f.set(4, "bWy %+10.5f dps", calib_.bias(1));
  f.set(5, "bWz %+10.5f dps", calib_.bias(2));
  f.set(6, "sd %5.3f %5.3f %5.3f", calib_.stddev(0), calib_.stddev(1), calib_.stddev(2));
  f.set(7, "%cCancel", blink);
}

/************************************/
// Accelerometer six-position calibration (DES-CAL-04..06)
/************************************/
void AccelCalibScreen::apply(config::Settings& cfg) const {
  for (int i = 0; i < 3; i++) {
    cfg.accel_bias[i] = calib_.bias(i);
    cfg.accel_scale[i] = calib_.scale(i);
    cfg.accel_sd[i] = calib_.noiseSd(i);         // accelerometer noise for the EKF
  }
}

// Same layout as the gyro screen: line 2 state, lines 3..5 one axis each
// (result: new bias left, bias in use right), line 6 extra (step state /
// new scales), line 7 the choice.
void AccelCalibScreen::render(Frame& f, const UiContext& ctx, char blink) {
  using A = cal::AccelCalibration;
  const ImuData& d = ctx.tel.imu.raw;
  f.set(1, "*Accel Calib");
  if (calib_.state() == A::RESULT || calib_.state() == A::FAILED) {
    const bool ok = calib_.state() == A::RESULT;
    // new bias (left) against the one in use (right), before Apply
    const float* old_bias = ctx.state.cfg.accel_bias;
    f.set(2, ok ? "Apply?  new      old" : "Bad result. Retry");
    newOld(f, 3, "Ax", calib_.bias(0), old_bias[0]);
    newOld(f, 4, "Ay", calib_.bias(1), old_bias[1]);
    newOld(f, 5, "Az", calib_.bias(2), old_bias[2]);
    f.set(6, "s%6.4f%7.4f%7.4f", calib_.scale(0), calib_.scale(1), calib_.scale(2));
    if (ok) choice_.render(f, 7, "Apply", "Discard", blink);
    else    choice_.render(f, 7, "Retry", "Quit", blink);
    return;
  }
  // Target on the screen values, not the chip arrows (the body X axis is the
  // chip X reversed): step 0 -> "Ax +9.8", step 1 -> "Ax -9.8", ...
  char target[8];
  snprintf(target, sizeof(target), "A%c %c9.8", "xyz"[calib_.step() / 2 % 3],
           calib_.step() % 2 ? '-' : '+');
  f.set(2, "Step %d/%d %s", calib_.step() + 1, A::STEPS, target);
  f.set(3, "Ax  %+10.5f mpss", d.ax);
  f.set(4, "Ay  %+10.5f mpss", d.ay);
  f.set(5, "Az  %+10.5f mpss", d.az);
  switch (calib_.state()) {
    case A::SETTLE:  f.set(6, "Hold still..."); break;
    case A::MEASURE: f.set(6, "Measuring %d/%d s", calib_.measuredS(), (int)(A::MEASURE_MS / 1000)); break;
    default:
      if (calib_.shockInStep()) f.set(6, "Moved! Redo %s", target);
      else                      f.set(6, "Turn to %s, hold", target);
      break;
  }
  f.set(7, "%cCancel", blink);
}

/************************************/
// Magnetometer sphere fit (DES-MAG-01)
/************************************/
void MagCalibScreen::apply(config::Settings& cfg) const {
  for (int i = 0; i < 3; i++) {
    cfg.mag_offset[i] = calib_.offset(i);
    cfg.mag_scale[i] = 1.0f;                     // the sphere fit has no per-axis scale
  }
}

void MagCalibScreen::onClick(ScreenManager& mgr, UiContext& ctx) {
  using M = cal::MagCalibration;
  if (calib_.state() == M::MEASURE) {
    if (!choice_.first()) { mgr.pop(); return; }        // Cancel : old values stay
    refused_ = !calib_.finish();                         // Done
    return;
  }
  CalibScreen::onClick(mgr, ctx);
}

void MagCalibScreen::render(Frame& f, const UiContext& ctx, char blink) {
  using M = cal::MagCalibration;
  const ImuData& d = ctx.tel.imu.raw;
  f.set(1, "*Mag Calib");
  if (calib_.state() == M::RESULT || calib_.state() == M::FAILED) {
    const bool ok = calib_.state() == M::RESULT;
    const float* old = ctx.state.cfg.mag_offset;
    switch (calib_.fail()) {
      case M::FAIL_FIT:   f.set(2, "Bad fit. Turn more"); break;
      case M::FAIL_FIELD: f.set(2, "Field odd. Retry"); break;
      case M::FAIL_RMS:   f.set(2, "Noisy fit. Retry"); break;
      default:            f.set(2, "Apply?  new      old"); break;
    }
    newOld(f, 3, "Ox", calib_.offset(0), old[0]);
    newOld(f, 4, "Oy", calib_.offset(1), old[1]);
    newOld(f, 5, "Oz", calib_.offset(2), old[2]);
    f.set(6, "R %5.1f uT rms %4.1f", calib_.field(), calib_.rms());
    if (ok) choice_.render(f, 7, "Apply", "Discard", blink);
    else    choice_.render(f, 7, "Retry", "Quit", blink);
    return;
  }
  f.set(2, "Turn all ways %4d s", calib_.elapsedS());
  const float m[3] = {d.mx, d.my, d.mz};
  for (int i = 0; i < 3; i++)
    f.set(3 + i, "M%c %+6.1f span%5.1f%c", "xyz"[i], m[i], calib_.span(i), calib_.spanOk(i) ? ' ' : '<');
  if (refused_ && !calib_.enough()) {
    if (calib_.samples() < M::MIN_SAMPLES) f.set(6, "Keep turning (%lus)", (unsigned long)(M::MIN_SAMPLES / 10));
    else                                   f.set(6, "Turn more: span < %d", (int)M::SPAN_MIN_UT);
  } else {
    f.set(6, "n %4lu %s", calib_.samples(), calib_.enough() ? "ready, Done" : "");
  }
  choice_.render(f, 7, "Done", "Cancel", blink);
}

