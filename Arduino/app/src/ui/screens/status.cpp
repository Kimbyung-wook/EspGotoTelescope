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

void SensorScreen::onRotate(int delta, UiContext& /*ctx*/) {
  const int last = lines() - ROWS;
  top_ += delta;
  if (top_ > last) top_ = last;
  if (top_ < 0) top_ = 0;
}

void SensorScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const ImuData& r = ctx.tel.imu.raw;
  const ImuData& c = ctx.tel.imu.corr;   // calibration applied (4Calibration)
  const config::Settings& cfg = ctx.state.cfg;
  // groups of three axes: values, prefix, format of the number
  struct Group { float v[3]; const char* tag; bool sign; };
  Group g[5];
  int groups = 0;
  char name;
  const char* unit;
  auto add = [&](const char* tag, bool sign, float x, float y, float z) {
    g[groups].v[0] = x; g[groups].v[1] = y; g[groups].v[2] = z;
    g[groups].tag = tag; g[groups].sign = sign; groups++;
  };
  switch (kind_) {
    case ACCEL:
      name = 'A'; unit = "mpss";
      add("r", true, r.ax, r.ay, r.az);
      add("c", true, c.ax, c.ay, c.az);
      add("b", true, cfg.accel_bias[0], cfg.accel_bias[1], cfg.accel_bias[2]);
      add("s", false, cfg.accel_scale[0], cfg.accel_scale[1], cfg.accel_scale[2]);
      add("sd", false, cfg.accel_sd[0], cfg.accel_sd[1], cfg.accel_sd[2]);
      break;
    case GYRO:
      name = 'W'; unit = "dps";
      add("r", true, r.wx, r.wy, r.wz);
      add("c", true, c.wx, c.wy, c.wz);
      add("b", true, cfg.gyro_bias[0], cfg.gyro_bias[1], cfg.gyro_bias[2]);
      add("sd", false, cfg.gyro_sd[0], cfg.gyro_sd[1], cfg.gyro_sd[2]);
      break;
    default:
      name = 'M'; unit = "uT";
      add("r", true, r.mx, r.my, r.mz);
      add("c", true, c.mx, c.my, c.mz);
      add("o", true, cfg.mag_offset[0], cfg.mag_offset[1], cfg.mag_offset[2]);
      add("s", false, cfg.mag_scale[0], cfg.mag_scale[1], cfg.mag_scale[2]);
      break;
  }
  if (kind_ == MAG)   // calibrated field strength: the same every way when the offset is right
    f.set(1, "*%-8s|M|%8.3f", title_, sqrt(c.mx * c.mx + c.my * c.my + c.mz * c.mz));
  else
    renderTitle(f);
  for (int row = 0; row < ROWS; row++) {
    const int n = top_ + row;
    if (n >= groups * 3) { f.blank(2 + row, 2 + row); continue; }
    const Group& k = g[n / 3];
    const int i = n % 3;
    const bool scale = k.tag[0] == 's' && k.tag[1] == 0;    // a ratio, no unit
    char tag[6];
    snprintf(tag, sizeof(tag), "%s%c%c", k.tag, name, "xyz"[i]);
    if (scale)       f.set(2 + row, "%-4s %9.5f", tag, k.v[i]);
    else if (k.sign) f.set(2 + row, "%-3s %+10.5f %s", tag, k.v[i], unit);
    else             f.set(2 + row, "%-4s %9.5f %s", tag, k.v[i], unit);
  }
}

void TempScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  renderTitle(f);
  f.set(2, "Temp %10.5f 'c ", ctx.tel.imu.raw.temperature);
  f.blank(3, 7);
}

void AttEstScreen::onRotate(int delta, UiContext& ctx) {
  int f = ctx.state.cfg.att_filter + delta;     // stops at the first and the last
  if (f < 0) f = 0;
  if (f >= config::ATT_FILTER_COUNT) f = config::ATT_FILTER_COUNT - 1;
  ctx.state.cfg.att_filter = (uint8_t)f;
}

void AttEstScreen::onClick(ScreenManager& mgr, UiContext& ctx) {
  if (ctx.state.cfg.att_filter != entered_with_) ctx.state.settings_save_request = true;
  mgr.pop();
}

void AttEstScreen::render(Frame& f, const UiContext& ctx, char blink) {
  const ImuState& m = ctx.tel.imu;
  const int sel = ctx.state.cfg.att_filter;
  static const char* const NAMES[config::ATT_FILTER_COUNT] = {"CF", "EKF", "Acc"};
  renderTitle(f);
  for (int i = 0; i < config::ATT_FILTER_COUNT; i++) {
    const char mark = i == sel ? blink : ' ';
    if (i == 0) f.set(2 + i, "%c%-13s%7s", mark, NAMES[i], m.still ? "static" : "moving");
    else        f.set(2 + i, "%c%s", mark, NAMES[i]);
  }
  // value of the estimator in use, moving sd on the left (ATT_STD_FRAMES frames)
  char v[12];
  f.set(5, "R sd%6.4f %s", clampAbs(m.roll_std_deg, 9.9999f), fit8(v, m.roll_est_deg));
  f.set(6, "P sd%6.4f %s", clampAbs(m.pitch_std_deg, 9.9999f), fit8(v, m.pitch_est_deg));
  f.set(7, "Y sd   ---      ---");   // yaw: not estimated yet (DES-ATT-02, magnetometer)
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
  // set rate, and the rate measured over the last 10 s
  f.set(2, "Hz%5.1f avg10s%6.2f", clampAbs(t.health.loop_hz, 999.9f), clampAbs(t.health.loop_hz_avg, 999.99f));
  f.set(3, "MAIN %6lu LP %6lu", t.health.main_us, t.health.loop_us);
  f.set(4, "DISP %6lu", t.health.disp_us);
  f.set(5, "GPS  %6lu", t.health.gps_us);
  f.set(6, "IMU  %6lu NET %5lu", t.health.imu_us, t.health.net_us > 99999UL ? 99999UL : t.health.net_us);
  f.set(7, "EST  %6lu AST %5lu", t.health.est_us, t.health.astro_us);
}

void SleepScreen::render(Frame& f, const UiContext& /*ctx*/, char /*blink*/) {
  f.blank(1);
}
