// Per-frame steps of the main loop that do not touch hardware. app::Core (core.h)
// calls them in order, on the board and in the UI simulator:
//   correctImu -> attitude estimator -> setPhoneClock -> updateLocationTime
//   -> updateAstro -> SimpleGoToUi::step -> app::serviceRequests -> motorCommand
#pragma once
#include "app_state.h"
#include "sky.h"
#include "tracking.h"
#include "../estimation/attitude_estimator.h"
#include "../estimation/attitude_ekf.h"
#include "../estimation/calibration.h"
#include "../location/location.h"
#include "../gps/gps_link.h"

namespace app {

// Calibration applied to the raw IMU sample (DES-ATT-01): gyro bias, accelerometer
// bias and scale; tilt from gravity uses the corrected accelerometer.
inline void correctImu(Telemetry& t, const UiState& st) {
  t.imu.corr = cal::withMagCalibration(
      cal::withAccelCalibration(withoutGyroBias(t.imu.raw, st.cfg.gyro_bias),
                                st.cfg.accel_bias, st.cfg.accel_scale),
      st.cfg.mag_offset, st.cfg.mag_scale);
  t.imu.roll_acc_deg = rollFromAccelDeg(t.imu.corr);
  t.imu.pitch_acc_deg = pitchFromAccelDeg(t.imu.corr);
}

// Both filters' roll/pitch into the telemetry; the one chosen in Settings
// (Att filter) is the estimate the rest of the program uses.
inline void publishAttitude(Telemetry& t, const UiState& st,
                            const AttitudeEstimator& cf, const AttitudeEkf& ekf) {
  t.imu.roll_cf_deg = cf.rollDeg();
  t.imu.pitch_cf_deg = cf.pitchDeg();
  t.imu.roll_ekf_deg = ekf.rollDeg();
  t.imu.pitch_ekf_deg = ekf.pitchDeg();
  t.imu.roll_ekf_sd_deg = ekf.rollSdDeg();
  t.imu.pitch_ekf_sd_deg = ekf.pitchSdDeg();
  for (int i = 0; i < 3; i++) t.imu.ekf_bias_dps[i] = ekf.biasDps(i);
  switch (st.cfg.att_filter) {
    case config::ATT_FILTER_EKF:
      t.imu.roll_est_deg = t.imu.roll_ekf_deg; t.imu.pitch_est_deg = t.imu.pitch_ekf_deg; break;
    case config::ATT_FILTER_ACC:            // gravity only, no filtering (for comparison)
      t.imu.roll_est_deg = t.imu.roll_acc_deg; t.imu.pitch_est_deg = t.imu.pitch_acc_deg; break;
    default:
      t.imu.roll_est_deg = t.imu.roll_cf_deg; t.imu.pitch_est_deg = t.imu.pitch_cf_deg; break;
  }
}

// A clock set to 'jd' at millis() 'set_ms', running with millis(): jd_ut and the
// status bar fields
inline void runClock(Telemetry& t, double jd, unsigned long set_ms) {
  t.obs.jd_ut = jd + (double)(unsigned long)(t.now_ms - set_ms) / 86400000.0;
  astro::UtcTime m;
  astro::utcFromJd(t.obs.jd_ut + 0.0005 / 86400.0, m);   // round to the millisecond (jd keeps ~10 us)
  t.obs.clock_hour = m.hour; t.obs.clock_minute = m.minute;
  t.obs.clock_second = (int)m.second;
  t.obs.clock_ms = (int)((m.second - (int)m.second) * 1000.0);
}

// Phone time from the remote UI page (DES-LOC-05): Unix seconds and milliseconds.
// Times before 2020 are ignored (a phone with no clock set).
inline void setPhoneClock(UiState& st, unsigned long now_ms, unsigned long unix_s, int ms) {
  if (unix_s < 1577836800UL || ms < 0 || ms > 999) return;   // 2020-01-01
  st.phone_clock_valid = true;
  st.phone_clock_jd = 2440587.5 + ((double)unix_s + ms / 1000.0) / 86400.0;
  st.phone_clock_ms = now_ms;
}

// Position and time in use (DES-LOC-01, DES-LOC-04, DES-LOC-05) from the raw GPS fields of
// Telemetry and the settings in UiState; keeps the last good fix (DES-LOC-02,
// asks the main loop to save it).
inline void updateLocationTime(Telemetry& t, UiState& st, loc::LastGpsRecorder& last_rec) {
  astro::UtcTime u;
  const bool fix = gpsFixUsable(t.gps);   // link lost: the GPS fields are stale
  const bool gps_date = utcFromGps(t.gps.year, t.gps.month, t.gps.day, t.gps.hour, t.gps.minute, t.gps.seconds,
                                   t.gps.milliseconds, u);
  loc::Position gps, last, manual, used;
  gps.lat_deg = t.gps.latitude;          gps.lon_deg = t.gps.longitude;          gps.alt_m = t.gps.altitude_m;
  last.lat_deg = st.cfg.last_lat_deg;    last.lon_deg = st.cfg.last_lon_deg;    last.alt_m = st.cfg.last_alt_m;
  manual.lat_deg = st.cfg.manual_lat_deg; manual.lon_deg = st.cfg.manual_lon_deg; manual.alt_m = st.cfg.manual_alt_m;

  if (last_rec.update(t.now_ms, fix ? t.gps.fixquality : 0, t.gps.satellites, t.gps.hdop, gps, st.cfg.last_gps_valid, last)) {
    st.cfg.last_gps_valid = true;
    st.cfg.last_lat_deg = gps.lat_deg;
    st.cfg.last_lon_deg = gps.lon_deg;
    st.cfg.last_alt_m = gps.alt_m;
    st.cfg.last_year = gps_date ? u.year : 0;
    st.cfg.last_month = gps_date ? u.month : 0;
    st.cfg.last_day = gps_date ? u.day : 0;
    st.settings_save_request = true;
    last = gps;
  }

  t.obs.loc_source = loc::resolvePosition(st.cfg.location_mode, fix, gps, st.cfg.last_gps_valid, last,
                                      st.cfg.manual_set, manual, used);
  if (t.obs.loc_source != loc::SRC_NONE) {
    t.obs.lat_deg = used.lat_deg;
    t.obs.lon_deg = used.lon_deg;
    t.obs.alt_m = used.alt_m;
  }

  if (fix && gps_date) {
    t.obs.time_source = loc::TIME_GPS;
    t.obs.jd_ut = astro::julianDate(u);
    t.obs.clock_hour = t.gps.hour; t.obs.clock_minute = t.gps.minute;
    t.obs.clock_second = t.gps.seconds; t.obs.clock_ms = t.gps.milliseconds;
  } else if (st.phone_clock_valid) {      // network time of the phone: before a hand-set clock
    t.obs.time_source = loc::TIME_PHONE;
    runClock(t, st.phone_clock_jd, st.phone_clock_ms);
  } else if (st.manual_clock_valid) {
    t.obs.time_source = loc::TIME_MANUAL;
    runClock(t, st.manual_clock_jd, st.manual_clock_ms);
  } else {
    t.obs.time_source = loc::TIME_NONE;   // status bar keeps the GPS clock fields
    t.obs.clock_hour = t.gps.hour; t.obs.clock_minute = t.gps.minute;
    t.obs.clock_second = t.gps.seconds; t.obs.clock_ms = t.gps.milliseconds;
  }
}

// Moon, target and tube. Returns true when a 1 s astro update ran this frame.
inline bool updateAstro(astro::TargetTracker& moon, astro::TargetTracker& target, Telemetry& t,
                        const UiState& st, int optical_axis, int dec_axis) {
  bool ran = updateMoonTelemetry(moon, t);
  ran |= updateTargetTelemetry(target, st.cfg.track_target, t);
  t.ra_calibrated = st.cfg.ra_duty_at_sidereal != 0.0f;
  ScopeSync sync;
  if (st.synced) { sync.dha_deg = st.sync_dha_deg; sync.ddec_deg = st.sync_ddec_deg; }
  sync.count = st.sync_count;
  updateScopeTelemetry(t, optical_axis, dec_axis, sync);
  return ran;
}

// RA motor command after the UI step: tracking overrides RRcmd while it is on;
// a calibration or Polar Align screen stops the motor (DES-SYS-02) without
// changing RRcmd or the tracking state.
inline float motorCommand(const Telemetry& t, UiState& st) {
  applyTracking(t, st, st.cfg.ra_duty_at_sidereal);
  return st.motor_inhibit ? 0.0f : st.ra_speed_cmd;
}

}  // namespace app
