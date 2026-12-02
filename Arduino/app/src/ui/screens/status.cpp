#include "status.h"
#include <math.h>
#include "../../gps/gps_link.h"
#include "../../location/location.h"

void GpsStatusScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const Telemetry& t = ctx.tel;
  char fix[6];
  gpsFixText(t.gps.fixquality, fix, sizeof(fix));
  renderTitle(f);
  f.set(2, "Date: 20%02d/%02d/%02d", t.gps.year % 100, t.gps.month % 100, t.gps.day % 100);
  f.set(3, "Time:   %02d:%02d:%02d.%03d", t.gps.hour % 100, t.gps.minute % 100, t.gps.seconds % 100, t.gps.milliseconds % 1000);
  f.set(4, "%5s Sat %2d%s", fix, t.gps.satellites, t.gps.link ? "" : " NoLink");   // values above: last received
  f.set(5, "Pos %-4s Time %s", loc::sourceText(t.obs.loc_source), loc::timeSourceText(t.obs.time_source));
  f.set(6, " %c %12.8f DEG", t.gps.lat_hemi, t.gps.latitude);
  f.set(7, " %c %12.8f DEG", t.gps.lon_hemi, t.gps.longitude);
}

void AccGyroScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const ImuData& d = calibrated_ ? ctx.tel.imu.corr : ctx.tel.imu.raw;
  renderTitle(f);
  f.set(2, "Ax    %10.5f mpss", d.ax);
  f.set(3, "Ay    %10.5f mpss", d.ay);
  f.set(4, "Az    %10.5f mpss", d.az);
  f.set(5, "Wx    %10.5f dps",  d.wx);
  f.set(6, "Wy    %10.5f dps",  d.wy);
  f.set(7, "Wz    %10.5f dps",  d.wz);
}

void MagTempScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const ImuData& d = ctx.tel.imu.raw;
  renderTitle(f);
  f.set(2, "Mx   %10.5f uT", d.mx);
  f.set(3, "My   %10.5f uT", d.my);
  f.set(4, "Mz   %10.5f uT", d.mz);
  f.set(5, "Temp %10.5f 'c ", d.temperature);
  // calibrated field strength: stays the same while the tube turns when the
  // hard iron offset is right (4Calibration > Mag)
  const ImuData& c = ctx.tel.imu.corr;
  f.set(6, "|M|  %10.5f uT", sqrt(c.mx * c.mx + c.my * c.my + c.mz * c.mz));
  f.blank(7);
}

void ImuCalibStatusScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const UiState& s = ctx.state;
  renderTitle(f);
  f.set(2, "Ax b%+8.4f s%6.4f", s.cfg.accel_bias[0], s.cfg.accel_scale[0]);
  f.set(3, "Ay b%+8.4f s%6.4f", s.cfg.accel_bias[1], s.cfg.accel_scale[1]);
  f.set(4, "Az b%+8.4f s%6.4f", s.cfg.accel_bias[2], s.cfg.accel_scale[2]);
  f.set(5, "bWx  %10.5f dps",  s.cfg.gyro_bias[0]);
  f.set(6, "bWy  %10.5f dps",  s.cfg.gyro_bias[1]);
  f.set(7, "bWz  %10.5f dps",  s.cfg.gyro_bias[2]);
}

void AttEstScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  // Roll and pitch [deg] of both filters side by side ('*' = the one in use,
  // Settings > Att filter), tilt from gravity only, the EKF 1 sigma, gyro rates;
  // header "still" while StillDetector holds (motor stopped, tube at rest)
  const ImuState& m = ctx.tel.imu;
  const bool ekf = ctx.state.cfg.att_filter == config::ATT_FILTER_EKF;
  char r[12], p[12];
  renderTitle(f);
  f.set(2, m.still ? "still   roll    pitch" : "moving  roll    pitch");
  f.set(3, "%cCF %s %s", ekf ? ' ' : '*', fit8(r, m.roll_cf_deg), fit8(p, m.pitch_cf_deg));
  f.set(4, "%cEKF%s %s", ekf ? '*' : ' ', fit8(r, m.roll_ekf_deg), fit8(p, m.pitch_ekf_deg));
  f.set(5, " Acc%s %s", fit8(r, m.roll_acc_deg), fit8(p, m.pitch_acc_deg));
  f.set(6, " sd %s %s", fit8(r, m.roll_ekf_sd_deg), fit8(p, m.pitch_ekf_sd_deg));
  f.set(7, "W%+6.2f%+6.2f%+6.2f", clampAbs(m.corr.wx, 99.99f), clampAbs(m.corr.wy, 99.99f), clampAbs(m.corr.wz, 99.99f));
}

void I2cScanScreen::onRotate(int delta, UiContext& ctx) {
  const int rows = ctx.tel.i2c.count + (ctx.tel.i2c.more ? 1 : 0);
  const int last = rows > ROWS ? rows - ROWS : 0;
  top_ += delta;
  if (top_ > last) top_ = last;
  if (top_ < 0) top_ = 0;
}

void I2cScanScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const I2cScanResult& r = ctx.tel.i2c;
  if (!r.valid) {
    renderTitle(f);
    f.set(2, "Scanning...");
    return;
  }
  f.set(1, "*%-11s%2d found", title_, r.count);
  if (r.count == 0) { f.set(2, "No device"); return; }
  const int rows = r.count + (r.more ? 1 : 0);
  int top = top_ > rows - ROWS ? rows - ROWS : top_;
  if (top < 0) top = 0;
  for (int i = 0; i < ROWS && top + i < rows; i++) {
    const int k = top + i;
    if (k >= r.count) { f.set(2 + i, "more..."); break; }
    const char* name = i2cDeviceName(r.addr[k]);
    f.set(2 + i, "0x%02X %s", r.addr[k], name ? name : "unknown");
  }
}

void HealthScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const Telemetry& t = ctx.tel;
  renderTitle(f);
  f.set(2, "Loop %6lu/%5.1fHz", t.health.loop_us, t.health.loop_hz);
  f.set(3, "MAIN %6lu", t.health.main_us);
  f.set(4, "DISP %6lu", t.health.disp_us);
  f.set(5, "GPS  %6lu", t.health.gps_us);
  f.set(6, "IMU  %6lu", t.health.imu_us);
  f.set(7, "EST  %6lu AST %5lu", t.health.est_us, t.health.astro_us);
}

void SleepScreen::render(Frame& f, const UiContext& /*ctx*/, char /*blink*/) {
  f.blank(1);
}
