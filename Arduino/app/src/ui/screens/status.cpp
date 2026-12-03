#include "status.h"
#include "../../estimation/heading.h"
#include <math.h>
#include <string.h>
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

// Value in 8 columns: fewer decimals as it grows (+9.80665, +30.0000, -150.000)
static void fit8Value(char* out, size_t n, float v, bool sign) {
  const float a = fabsf(v);
  const int dec = a < 9.99999f ? 5 : (a < 99.9999f ? 4 : (a < 999.999f ? 3 : (a < 9999.99f ? 2 : 1)));
  snprintf(out, n, sign ? "%+8.*f" : "%8.*f", dec, v);
}

void SensorScreen::render(Frame& f, const UiContext& ctx, char /*blink*/) {
  const ImuData& r = ctx.tel.imu.raw;
  const ImuData& c = ctx.tel.imu.corr;   // calibration applied (4Calibration)
  const config::Settings& cfg = ctx.state.cfg;
  // groups of three axes: values, label, format of the number
  struct Group { float v[3]; const char* tag; bool sign; bool unit; };
  Group g[5];
  int groups = 0;
  char name;
  const char* unit;
  auto add = [&](const char* tag, bool sign, float x, float y, float z) {
    g[groups].v[0] = x; g[groups].v[1] = y; g[groups].v[2] = z;
    g[groups].tag = tag; g[groups].sign = sign;
    g[groups].unit = strcmp(tag, "Scale") != 0;      // a ratio, no unit
    groups++;
  };
  switch (kind_) {
    case ACCEL:
      name = 'A'; unit = "mpss";
      add("Raw", true, r.ax, r.ay, r.az);
      add("Calib", true, c.ax, c.ay, c.az);
      add("Bias", true, cfg.accel_bias[0], cfg.accel_bias[1], cfg.accel_bias[2]);
      add("Scale", false, cfg.accel_scale[0], cfg.accel_scale[1], cfg.accel_scale[2]);
      add("Std", false, cfg.accel_sd[0], cfg.accel_sd[1], cfg.accel_sd[2]);
      break;
    case GYRO:
      name = 'W'; unit = "dps";
      add("Raw", true, r.wx, r.wy, r.wz);
      add("Calib", true, c.wx, c.wy, c.wz);
      add("Bias", true, cfg.gyro_bias[0], cfg.gyro_bias[1], cfg.gyro_bias[2]);
      add("Std", false, cfg.gyro_sd[0], cfg.gyro_sd[1], cfg.gyro_sd[2]);
      break;
    default:
      name = 'M'; unit = "uT";
      add("Raw", true, r.mx, r.my, r.mz);
      add("Calib", true, c.mx, c.my, c.mz);
      add("Offs", true, cfg.mag_offset[0], cfg.mag_offset[1], cfg.mag_offset[2]);
      add("Scale", false, cfg.mag_scale[0], cfg.mag_scale[1], cfg.mag_scale[2]);
      break;
  }
  if (kind_ == MAG)   // calibrated field strength: the same every way when the offset is right
    f.set(1, "*%-8s|M|%8.3f", title_, sqrt(c.mx * c.mx + c.my * c.my + c.mz * c.mz));
  else
    renderTitle(f);
  for (int row = 0; row < ROWS; row++) {
    const int n = top_ + row;
    if (kind_ == MAG && n == groups * 3) {   // inclination: the same every way when the axes are right
      char num[16];
      fit8Value(num, sizeof(num), ctx.tel.imu.dip_deg, true);
      f.set(2 + row, "Dip     %s deg", num);
      continue;
    }
    if (n >= groups * 3) { f.blank(2 + row, 2 + row); continue; }
    const Group& k = g[n / 3];
    const int i = n % 3;
    // "Raw  Ax  +0.12000 mpss": label, axis from column 6, value, unit
    char num[16];
    fit8Value(num, sizeof(num), k.v[i], k.sign);
    f.set(2 + row, "%-5s%c%c %s%s%s", k.tag, name, "xyz"[i], num, k.unit ? " " : "", k.unit ? unit : "");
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
  // title, still detection on the right
  f.set(1, "%-15s%6s", "*Att.Est.", m.still ? "Static" : "Moving");
  // estimator list; beside it the moving sd (ATT_STD_FRAMES frames) of the one in use
  static const char AXES[3] = {'R', 'P', 'Y'};
  const float sd[3] = {m.roll_std_deg, m.pitch_std_deg, m.yaw_std_deg};
  for (int i = 0; i < config::ATT_FILTER_COUNT; i++) {
    const char mark = i == sel ? blink : ' ';
    if (i == 2 && !m.yaw_valid) f.set(2 + i, "%c%-4s    Std.%c    ---", mark, NAMES[i], AXES[i]);
    else f.set(2 + i, "%c%-4s    Std.%c %6.4f", mark, NAMES[i], AXES[i], clampAbs(fabsf(sd[i]), 9.9999f));
  }
  // value of the estimator in use, unit at the right end
  char v[12];
  f.set(5, "%-9s%s deg", "Roll", fit8(v, m.roll_est_deg));
  f.set(6, "%-9s%s deg", "Pitch", fit8(v, m.pitch_est_deg));
  // yaw: heading of the optical axis, 0..360 east of north; else why there is none
  if (m.yaw_valid)
    f.set(7, "%-9s%s deg", "Yaw", fit8(v, m.yaw_deg));
  else
    f.set(7, "%-5s%16s", "Yaw", m.yaw_status == heading::OK ? "waiting..." : heading::statusText(m.yaw_status));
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
