#include "simplegoto_ui.h"
#include "../location/location.h"

static const char* const MAIN_LABELS[SimpleGoToUi::MAIN_ITEMS] = {
  "1Target",
  "2Polar Align",
  "3Status",
  "4Calibration",
  "5Settings",
  "6RA Speed",
  "Sleep",
};

static const char* const STATUS_LABELS[SimpleGoToUi::STATUS_ITEMS] = {
  "GPS", "RawAcc/Gyro", "Calib.Acc/Gyro", "Mag/Temp", "IMU Calib", "Att.Estimator", "Health", "I2C Scan", "Back",
};

static const char* const CALIB_LABELS[SimpleGoToUi::CALIB_ITEMS] = {
  "Gyro Bias", "Accel 6-pos", "Mag", "Back",
};

SimpleGoToUi::SimpleGoToUi()
  : target_menu_(MAIN_LABELS[0]),
    polar_align_(MAIN_LABELS[1]),
    gps_(STATUS_LABELS[0]),
    acc_gyro_raw_(STATUS_LABELS[1], false),
    acc_gyro_corr_(STATUS_LABELS[2], true),
    mag_temp_(STATUS_LABELS[3]),
    imu_calib_status_(STATUS_LABELS[4]),
    att_est_(STATUS_LABELS[5]),
    health_(STATUS_LABELS[6]),
    i2c_scan_(STATUS_LABELS[7]),
    status_targets_{&gps_, &acc_gyro_raw_, &acc_gyro_corr_, &mag_temp_, &imu_calib_status_, &att_est_, &health_, &i2c_scan_, nullptr},
    status_(MAIN_LABELS[2], STATUS_LABELS, status_targets_, STATUS_ITEMS),
    calib_targets_{&gyro_calib_, &accel_calib_, &mag_calib_, nullptr},
    calib_(MAIN_LABELS[3], CALIB_LABELS, calib_targets_, CALIB_ITEMS),
    settings_(MAIN_LABELS[4]),
    ra_speed_(MAIN_LABELS[5]),
    main_targets_{&target_menu_, &polar_align_, &status_, &calib_, &settings_, &ra_speed_, &sleep_},
    main_("Main Menu", MAIN_LABELS, main_targets_, MAIN_ITEMS, true),
    mgr_(&main_) {}

void SimpleGoToUi::step(int rotate_delta, bool click, UiContext& ctx, Frame& f) {
  const Telemetry& t = ctx.tel;
  // 'T' GPS time, 'M' manual clock (DES-LOC-04), 'P' phone clock (DES-LOC-05)
  const char src = t.obs.time_source == loc::TIME_MANUAL ? 'M' : t.obs.time_source == loc::TIME_PHONE ? 'P' : 'T';
  char volts[8] = "--.--";
  if (t.power.valid) snprintf(volts, sizeof(volts), "%5.2f", t.power.volts < 0.0f ? 0.0f : t.power.volts > 99.99f ? 99.99f : t.power.volts);
  // UTC, or local time (UTC + offset) when Settings > Time > Bar clock is Local
  int hm = (t.obs.clock_hour % 24) * 60 + t.obs.clock_minute % 60;
  if (ctx.state.cfg.bar_clock_local) hm = ((hm + ctx.state.cfg.utc_offset_min) % 1440 + 1440) % 1440;
  f.set(0, "%c %2d:%2d:%2d.%1d V %s", src,
        hm / 60, hm % 60, t.obs.clock_second % 100, (t.obs.clock_ms / 100) % 10, volts);
  // Wi-Fi mark in column 20 (the time/voltage text above is 20 characters)
  if (t.remote != Telemetry::REMOTE_OFF && strlen(f.lines[0]) == Frame::COLS - 2)
    f.lines[0][Frame::COLS - 2] = t.remote == Telemetry::REMOTE_CONNECTED ? 'W' : 'w';
  mgr_.step(rotate_delta, click, ctx, f);
}
