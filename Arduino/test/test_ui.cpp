// Unit tests of the UI screens: one screen at a time, Telemetry/UiState set by hand,
// checks of the frame lines and of UiState (requests, motor_inhibit, cfg).
// The whole loop (sensors -> Core -> screen -> motor, boot, protocol, flash) is
// tested by the simulator (tools/ui_simulator/tests/test_menu.cpp), not here.
#include "test_main.h"
#include "../app/src/ui/simplegoto_ui.h"
#include "../app/src/location/location.h"
#include "../app/src/astro/astro.h"
#include "../app/src/estimation/heading.h"

namespace {
struct UiFixture {
  SimpleGoToUi ui;
  UiContext ctx;
  Frame f;
  UiFixture() { ctx.tel.power.valid = true; ctx.tel.power.volts = 12.6f; }   // as measured
  void step(int delta = 0, bool click = false) {
    f.clear();
    ui.step(delta, click, ctx, f);
    CHECK(!f.overflow);                           // no line is cut at 21 characters
    if (f.overflow) for (int r = 0; r < Frame::LINES; r++) std::printf("    |%s|\n", f.lines[r]);
  }
  void click() { step(0, true); }
  void open(int main_item) { step(main_item); click(); }
  // Run the clock forward, one frame per 100 ms
  void runTo(unsigned long ms) {
    while (ctx.tel.now_ms < ms) { ctx.tel.now_ms += 100; step(); }
  }
  char cursorAt(int row) { return f.lines[row][0]; }
  bool has(int row, const char* text) { return std::strstr(f.lines[row], text) != nullptr; }
};
// Position and time known, as app::updateLocationTime() leaves them
void known(Telemetry& t, double lat = 37.5) {
  t.obs.loc_source = loc::SRC_GPS; t.obs.time_source = loc::TIME_GPS;
  t.obs.lat_deg = lat; t.obs.lon_deg = 127.0;
}
}

/************************************/
// Status bar, main menu
/************************************/
TEST(ui_status_bar_format) {
  UiFixture u;
  u.ctx.tel.obs.time_source = loc::TIME_GPS;
  u.ctx.tel.obs.clock_hour = 21; u.ctx.tel.obs.clock_minute = 3; u.ctx.tel.obs.clock_second = 7; u.ctx.tel.obs.clock_ms = 450;
  u.step();
  CHECK_STR(u.f.lines[0], "T 21: 3: 7.4 V 12.60");
  u.ctx.tel.obs.time_source = loc::TIME_MANUAL;       // manual clock (DES-LOC-04)
  u.step();
  CHECK_STR(u.f.lines[0], "M 21: 3: 7.4 V 12.60");
  u.ctx.tel.obs.time_source = loc::TIME_PHONE;        // phone clock (DES-LOC-05)
  u.step();
  CHECK_STR(u.f.lines[0], "P 21: 3: 7.4 V 12.60");
}

TEST(ui_status_bar_voltage) {
  UiFixture u;
  u.ctx.tel.power.valid = false;                // A0 not wired / not read yet
  u.ctx.tel.remote = Telemetry::REMOTE_CONNECTED;
  u.step();
  CHECK_STR(u.f.lines[0], "T  0: 0: 0.0 V --.--W");
  u.ctx.tel.power.valid = true;
  u.ctx.tel.power.volts = 9.876f;
  u.step();
  CHECK_STR(u.f.lines[0], "T  0: 0: 0.0 V  9.88W");
  u.ctx.tel.power.volts = 123.0f;                     // clamped: the line stays 20 + 1 characters
  u.step();
  CHECK_STR(u.f.lines[0], "T  0: 0: 0.0 V 99.99W");
}

TEST(ui_sleep_turns_the_display_off) {
  UiFixture u;
  u.step();
  CHECK(!u.ctx.state.display_off);
  u.open(6);                                      // Sleep
  CHECK(u.ctx.state.display_off);
  u.step(3);                                      // rotation keeps it asleep
  CHECK(u.ctx.state.display_off);
  u.click();                                      // wake
  CHECK(!u.ctx.state.display_off);
  CHECK_STR(u.f.lines[1], "Main Menu");
}

TEST(ui_status_bar_wifi_mark) {
  UiFixture u;
  u.ctx.tel.obs.clock_hour = 21; u.ctx.tel.obs.clock_minute = 3; u.ctx.tel.obs.clock_second = 7; u.ctx.tel.obs.clock_ms = 450;
  u.ctx.tel.remote = Telemetry::REMOTE_WAITING;     // AP on, no phone
  u.step();
  CHECK_STR(u.f.lines[0], "T 21: 3: 7.4 V 12.60w");
  u.ctx.tel.remote = Telemetry::REMOTE_CONNECTED;   // phone connected
  u.step();
  CHECK_STR(u.f.lines[0], "T 21: 3: 7.4 V 12.60W");
  u.ctx.tel.remote = Telemetry::REMOTE_OFF;
  u.step();
  CHECK_STR(u.f.lines[0], "T 21: 3: 7.4 V 12.60");
}

TEST(ui_main_menu_items_and_blink) {
  UiFixture u;
  u.step();
  CHECK_STR(u.f.lines[1], "Main Menu");
  CHECK_STR(u.f.lines[2], ">1Target");
  CHECK_STR(u.f.lines[3], " 2Polar Align");
  CHECK_STR(u.f.lines[4], " 3Status");
  CHECK_STR(u.f.lines[5], " 4Calibration");
  CHECK_STR(u.f.lines[6], " 5Settings");
  CHECK_STR(u.f.lines[7], " 6RA Speed");
  u.step();
  CHECK_STR(u.f.lines[2], "-1Target");           // cursor blinks
  u.step(6);                                     // Sleep : scrolled by one
  CHECK_STR(u.f.lines[2] + 1, "2Polar Align");
  CHECK_STR(u.f.lines[7] + 1, "Sleep");
  CHECK(u.cursorAt(7) != ' ');
  u.step(-1);                                    // back up one: the window returns to the top
  CHECK_STR(u.f.lines[2], " 1Target");
  CHECK(u.cursorAt(7) != ' ' && u.has(7, "6RA Speed"));
  u.step(-20);
  CHECK(u.cursorAt(2) != ' ' && u.has(2, "1Target"));
}

TEST(ui_main_menu_clamps_at_both_ends) {
  UiFixture u;
  u.step(-3);
  CHECK(u.ui.mainMenu().selected() == 0);
  u.step(50);
  CHECK(u.ui.mainMenu().selected() == SimpleGoToUi::MAIN_ITEMS - 1);
  u.step(-1);
  CHECK(u.ui.mainMenu().selected() == SimpleGoToUi::MAIN_ITEMS - 2);
}

// Rotations from the first item of each main screen to its Back/Quit
static const char* const TITLE[SimpleGoToUi::MAIN_ITEMS] = {
  "*1Target", "*2Polar Align", "*3Status", "*4Calibration", "*5Settings", "*6RA Speed", " ",
};
static const char* const ITEM[SimpleGoToUi::MAIN_ITEMS] = {
  "1Target", "2Polar Align", "3Status", "4Calibration", "5Settings", "6RA Speed", "Sleep",
};
static const int TO_BACK[SimpleGoToUi::MAIN_ITEMS] = {
  5,   // Target menu : starts on Mercury, Quit is item 6
  1,   // Polar Align : Confirm, Back
  8,   // Status : 8 screens, Back
  3,   // Calibration : Gyro, Accel, Mag, Back
  9,   // Settings : 10 items
  2,   // RA Speed : RRcmd, RRate, Quit
  0,   // Sleep : click wakes
};

TEST(ui_every_menu_item_opens_and_returns_to_same_item) {
  for (int item = 0; item < SimpleGoToUi::MAIN_ITEMS; item++) {
    UiFixture u;
    u.open(item);
    CHECK_STR(u.f.lines[1], TITLE[item]);
    CHECK(u.ui.manager().depth() == 2);
    u.step(TO_BACK[item]);
    if (item == SimpleGoToUi::MAIN_ITEMS - 1) { u.step(3); CHECK_STR(u.f.lines[1], " "); }   // Sleep ignores the dial
    u.click();                                   // back
    CHECK(u.ui.manager().depth() == 1);
    CHECK_STR(u.f.lines[1], "Main Menu");
    CHECK(u.ui.mainMenu().selected() == item);
    bool drawn = false;                          // the cursor is drawn on that item
    for (int r = 2; r < Frame::LINES; r++) if (u.cursorAt(r) != ' ' && std::strcmp(u.f.lines[r] + 1, ITEM[item]) == 0) drawn = true;
    CHECK(drawn);
  }
}

// Accel, Gyro, Magneto: raw values above (r), calibrated below (c); Temp alone
TEST(ui_raw_and_calibrated_acc_gyro) {
  UiFixture u;
  Telemetry& t = u.ctx.tel;
  t.imu.raw.ax = 0.25f; t.imu.raw.wx = 1.5f;
  t.imu.corr = t.imu.raw;
  t.imu.corr.ax = 0.05f; t.imu.corr.wx = -0.25f;
  t.imu.raw.mx = 30.0f; t.imu.raw.my = 4.0f;
  t.imu.corr.mx = 3.0f; t.imu.corr.my = 4.0f; t.imu.corr.mz = 0.0f;
  t.imu.raw.temperature = 18.5f;
  u.open(2);
  u.step(1); u.click();
  CHECK_STR(u.f.lines[1], "*Accel");
  CHECK_STR(u.f.lines[2], "Raw  Ax +0.25000 mpss");
  CHECK_STR(u.f.lines[5], "CalibAx +0.05000 mpss");
  CHECK_STR(u.f.lines[7], "CalibAz +0.00000 mpss");
  u.click();
  u.step(1); u.click();
  CHECK_STR(u.f.lines[1], "*Gyro");
  CHECK_STR(u.f.lines[2], "Raw  Wx +1.50000 dps");
  CHECK_STR(u.f.lines[5], "CalibWx -0.25000 dps");
  u.click();
  u.step(1); u.click();
  CHECK_STR(u.f.lines[1], "*Magneto |M|   5.000");   // calibrated field strength
  CHECK_STR(u.f.lines[2], "Raw  Mx +30.0000 uT");
  CHECK_STR(u.f.lines[5], "CalibMx +3.00000 uT");
  u.click();
  u.step(1); u.click();
  CHECK_STR(u.f.lines[1], "*Temp");
  CHECK_STR(u.f.lines[2], "Temp   18.50000 'c ");
}

// Att.Estimator: both filters side by side, '*' on the one Settings chose
// I2C Scan: asks the main loop to scan while open; address left, known name right
TEST(ui_i2c_scan_names_known_devices) {
  UiFixture u;
  u.open(2);
  u.step(7); u.click();
  CHECK_STR(u.f.lines[1], "*I2C Scan");
  CHECK_STR(u.f.lines[2], "Scanning...");
  CHECK(u.ctx.state.i2c_scan_open);
  I2cScanResult& r = u.ctx.tel.i2c;
  r.valid = true; r.count = 0;
  u.step();
  CHECK_STR(u.f.lines[1], "*I2C Scan    0 found");
  CHECK_STR(u.f.lines[2], "No device");
  const uint8_t found[] = {0x0C, 0x3C, 0x48, 0x68, 0x69, 0x70, 0x76};
  r.count = 7;
  for (int i = 0; i < 7; i++) r.addr[i] = found[i];
  u.step();
  CHECK_STR(u.f.lines[1], "*I2C Scan    7 found");
  CHECK_STR(u.f.lines[2], "0x0C AK09916 Mag");
  CHECK_STR(u.f.lines[3], "0x3C SSD1306 OLED");
  CHECK_STR(u.f.lines[4], "0x48 unknown");
  CHECK_STR(u.f.lines[5], "0x68 ICM20948 AD0=0");
  CHECK_STR(u.f.lines[6], "0x69 ICM20948 IMU");
  CHECK_STR(u.f.lines[7], "0x70 unknown");
  u.step(5);                                       // dial scrolls to the last one
  CHECK_STR(u.f.lines[2], "0x3C SSD1306 OLED");
  CHECK_STR(u.f.lines[7], "0x76 unknown");
  u.click();                                       // back to 3Status
  CHECK(u.ui.manager().depth() == 2);
  CHECK(!u.ctx.state.i2c_scan_open);
}

// Att.Estimator: the dial picks the estimator in use (saved on leaving if changed);
// moving sd beside the list, roll/pitch/yaw of that one below; why there is no yaw
TEST(ui_att_estimator_picks_the_estimator) {
  UiFixture u;
  ImuState& m = u.ctx.tel.imu;
  m.roll_est_deg = 1.5f; m.pitch_est_deg = -30.25f;
  m.roll_std_deg = 0.0012f; m.pitch_std_deg = 0.25f;
  u.open(2);
  u.step(5); u.click();
  CHECK_STR(u.f.lines[1], "*Att.Est.      Moving");
  CHECK_STR(u.f.lines[2] + 1, "CF      Std.R 0.0012");
  CHECK(u.cursorAt(2) != ' ');                   // CF in use (default)
  CHECK_STR(u.f.lines[3], " EKF     Std.P 0.2500");
  CHECK_STR(u.f.lines[4], " Acc     Std.Y    ---");
  CHECK_STR(u.f.lines[5], "Roll     +1.50000 deg");
  CHECK_STR(u.f.lines[6], "Pitch    -30.2500 deg");
  CHECK_STR(u.f.lines[7], "Yaw        waiting...");  // no heading seen yet
  m.yaw_status = heading::NO_MAG;
  u.step();
  CHECK_STR(u.f.lines[7], "Yaw            no mag");
  m.yaw_status = heading::NO_CAL;
  u.step();
  CHECK_STR(u.f.lines[7], "Yaw        no mag cal");
  m.yaw_status = heading::VERTICAL;
  u.step();
  CHECK_STR(u.f.lines[7], "Yaw     axis vertical");
  m.yaw_status = heading::OK; m.yaw_valid = true; m.yaw_deg = 123.25f; m.yaw_std_deg = 0.5f;
  u.step();
  CHECK_STR(u.f.lines[7], "Yaw      +123.250 deg");
  CHECK_STR(u.f.lines[4], " Acc     Std.Y 0.5000");
  m.still = true;
  u.step();
  CHECK_STR(u.f.lines[1], "*Att.Est.      Static");
  u.step(1);                                     // EKF in use
  CHECK(u.ctx.state.cfg.att_filter == config::ATT_FILTER_EKF);
  CHECK(u.cursorAt(3) != ' ' && u.cursorAt(2) == ' ');
  u.step(5);                                     // stops at the last (Acc)
  CHECK(u.ctx.state.cfg.att_filter == config::ATT_FILTER_ACC);
  CHECK(!u.ctx.state.settings_save_request);     // not yet
  u.click();                                     // leave: changed, so saved
  CHECK(u.ui.manager().depth() == 2);
  CHECK(u.ctx.state.settings_save_request);
  u.ctx.state.settings_save_request = false;
  u.click();                                     // open again, leave unchanged: no save
  u.click();
  CHECK(!u.ctx.state.settings_save_request);
}

TEST(ui_status_menu_and_info_screens) {
  UiFixture u;
  Telemetry& t = u.ctx.tel;
  t.gps.year = 26; t.gps.month = 11; t.gps.day = 21; t.gps.hour = 9; t.gps.minute = 5; t.gps.seconds = 1; t.gps.milliseconds = 200;
  t.gps.fixquality = 1; t.gps.satellites = 8; t.gps.lat_hemi = 'N'; t.gps.latitude = 37.5; t.gps.lon_hemi = 'E'; t.gps.longitude = 127.25;
  t.obs.loc_source = loc::SRC_GPS; t.obs.time_source = loc::TIME_GPS;
  u.open(2);
  CHECK_STR(u.f.lines[1], "*3Status");
  CHECK_STR(u.f.lines[2] + 1, "GPS");
  CHECK_STR(u.f.lines[3] + 1, "Accel");
  CHECK_STR(u.f.lines[4] + 1, "Gyro");
  CHECK_STR(u.f.lines[5] + 1, "Magneto");
  CHECK_STR(u.f.lines[6] + 1, "Temp");
  CHECK_STR(u.f.lines[7] + 1, "Att.Estimator");
  u.click();                                     // GPS
  CHECK_STR(u.f.lines[1], "*GPS");
  CHECK_STR(u.f.lines[2], "Date: 2026/11/21");
  CHECK_STR(u.f.lines[3], "Time:   09:05:01.200");
  CHECK_STR(u.f.lines[4], "  GPS Sat  8");
  CHECK_STR(u.f.lines[5], "Pos GPS  Time GPS");
  CHECK_STR(u.f.lines[6], " N  37.50000000 DEG");
  t.gps.link = false;                            // no NMEA for 3 s: last values + NoLink
  u.step(0);
  CHECK_STR(u.f.lines[4], "  GPS Sat  8 NoLink");
  CHECK_STR(u.f.lines[2], "Date: 2026/11/21");
  t.gps.link = true;
  u.step(0);
  CHECK_STR(u.f.lines[4], "  GPS Sat  8");
  u.step(4);                                     // info screens ignore the dial
  u.click();
  CHECK(u.ui.manager().depth() == 2);
  // Accel: the dial scrolls on to the calibration in use (bias, scale, sd)
  u.ctx.state.cfg.accel_bias[0] = 0.125f; u.ctx.state.cfg.accel_scale[0] = 1.01f;
  u.ctx.state.cfg.accel_sd[2] = 0.0125f;
  u.step(1); u.click();
  CHECK_STR(u.f.lines[1], "*Accel");
  u.step(6);
  CHECK_STR(u.f.lines[2], "Bias Ax +0.12500 mpss");
  CHECK_STR(u.f.lines[5], "ScaleAx  1.01000");
  u.step(20);                                    // stops at the last row
  CHECK_STR(u.f.lines[7], "Std  Az  0.01250 mpss");
  CHECK_STR(u.f.lines[2], "ScaleAx  1.01000");
  u.click();
  CHECK(u.ui.manager().depth() == 2);
  // Magneto: offset and scale under the values
  u.ctx.state.cfg.mag_offset[1] = -30.0f;
  u.step(2); u.click();
  u.step(6);
  CHECK_STR(u.f.lines[3], "Offs My -30.0000 uT");
  CHECK_STR(u.f.lines[7], "ScaleMz  1.00000");
  u.ctx.tel.imu.dip_deg = 53.5f;
  u.step(1);                                     // last row: inclination (axis check)
  CHECK_STR(u.f.lines[7], "Dip     +53.5000 deg");
  u.step(5);
  CHECK_STR(u.f.lines[7], "Dip     +53.5000 deg");
  u.click();
}

/************************************/
// RA Speed
/************************************/
TEST(ui_ra_speed_edit_changes_command) {
  UiFixture u;
  u.ctx.state.tracking = true;
  u.open(5);
  CHECK_STR(u.f.lines[1], "*6RA Speed");
  u.click();                                     // edit RRcmd : manual speed stops tracking
  CHECK(u.ui.raSpeed().editing());
  CHECK(!u.ctx.state.tracking);
  u.step(+5);
  CHECK_NEAR(u.ctx.state.ra_speed_cmd, 5.0, 1e-6);
  CHECK_STR(u.f.lines[1], "*Set RA Speed");
  u.step(-8);
  CHECK_NEAR(u.ctx.state.ra_speed_cmd, -3.0, 1e-6);
  CHECK(u.has(2, "-3.00000PWM"));
  CHECK_STR(u.f.lines[4], " Exit");
  u.click();                                     // finish editing
  CHECK(!u.ui.raSpeed().editing());
  u.step(+1);                                    // now moves the cursor, not the speed
  CHECK_NEAR(u.ctx.state.ra_speed_cmd, -3.0, 1e-6);
  CHECK(u.cursorAt(3) != ' ');                   // cursor on RRate
  u.click();                                     // RRate : read only
  CHECK(u.ui.manager().depth() == 2);
}

/************************************/
// Calibration (DES-CAL)
/************************************/
TEST(ui_gyro_calibration_apply_stops_motor_while_open) {
  UiFixture u;
  u.ctx.tel.imu.raw.az = 9.80665f;
  u.ctx.tel.imu.raw.wx = 0.5f; u.ctx.tel.imu.raw.wy = -0.2f; u.ctx.tel.imu.raw.wz = 0.1f;
  u.open(3);
  CHECK_STR(u.f.lines[1], "*4Calibration");
  CHECK(!u.ctx.state.motor_inhibit);
  u.click();                                     // Gyro Bias
  CHECK_STR(u.f.lines[1], "*Gyro Calib");
  CHECK_STR(u.f.lines[2], "Keep still  0/30 s");
  CHECK(u.ctx.state.motor_inhibit);              // DES-SYS-02
  u.runTo(16000);
  CHECK_STR(u.f.lines[2], "Measuring 15/30 s");
  CHECK(!u.ctx.state.settings_save_request);
  u.runTo(31100);
  CHECK_STR(u.f.lines[2], "Apply?  new      old");
  CHECK_STR(u.f.lines[3], "Wx +0.50000 +0.00000");   // new bias, bias in use
  CHECK_STR(u.f.lines[4], "Wy -0.20000 +0.00000");
  CHECK(u.has(7, "Apply") && u.has(7, "Discard"));
  CHECK(u.ctx.state.cfg.gyro_bias[0] == 0.0f);       // not used before Apply
  u.ctx.state.cfg.gyro_sd[0] = 9.0f;             // from an earlier calibration
  u.click();                                     // Apply
  CHECK(u.ctx.state.settings_save_request);
  CHECK_NEAR(u.ctx.state.cfg.gyro_bias[0], 0.5, 1e-4);
  CHECK(u.ctx.state.cfg.gyro_sd[0] == 0.0f);     // sd of this (steady) measurement, for the EKF
  CHECK_NEAR(u.ctx.state.cfg.gyro_bias[1], -0.2, 1e-4);
  CHECK(u.ui.manager().depth() == 2);
  CHECK(!u.ctx.state.motor_inhibit);             // the motor may run again
}

TEST(ui_gyro_calibration_shock_and_discard) {
  UiFixture u;
  u.ctx.tel.imu.raw.az = 9.80665f;
  u.open(3); u.click();
  u.runTo(5000);
  u.ctx.tel.imu.raw.wx = 20.0f;                      // someone touched the mount
  u.runTo(5100);
  CHECK_STR(u.f.lines[2], "Shock detected.");
  u.ctx.tel.imu.raw.wx = 0.0f;
  u.click();                                     // Retry
  CHECK_STR(u.f.lines[2], "Keep still  0/30 s");
  u.runTo(40000);
  CHECK_STR(u.f.lines[2], "Apply?  new      old");
  u.step(+1); u.click();                         // Discard
  CHECK(!u.ctx.state.settings_save_request);
  CHECK(u.ui.manager().depth() == 2);
}

TEST(ui_accel_calibration_first_step_and_cancel) {
  UiFixture u;
  u.ctx.tel.imu.raw.az = 9.80665f;                   // Z up, but X+ is asked first
  u.open(3);
  CHECK_STR(u.f.lines[2] + 1, "Gyro Bias");
  CHECK_STR(u.f.lines[3], " Accel 6-pos");
  CHECK_STR(u.f.lines[4], " Mag");
  CHECK_STR(u.f.lines[5], " Back");
  u.step(1); u.click();
  CHECK_STR(u.f.lines[1], "*Accel Calib");
  CHECK_STR(u.f.lines[2], "Step 1/6 Ax +9.8");
  CHECK_STR(u.f.lines[3], "Ax    +0.00000 mpss");   // live values as on the gyro screen
  CHECK_STR(u.f.lines[5], "Az    +9.80665 mpss");
  CHECK_STR(u.f.lines[6], "Turn to Ax +9.8, hold");
  CHECK(u.ctx.state.motor_inhibit);
  u.ctx.tel.imu.raw.az = 0.0f; u.ctx.tel.imu.raw.ax = 9.80665f;
  u.runTo(500);
  CHECK_STR(u.f.lines[6], "Hold still...");
  u.click();                                     // Cancel
  CHECK(u.ui.manager().depth() == 2);
  CHECK(u.cursorAt(3) != ' ' && u.has(3, "Accel 6-pos"));   // back on the item
  CHECK(u.ctx.state.cfg.accel_scale[0] == 1.0f);
}

// Mag (DES-MAG-01): turn every way, Done, Apply
TEST(ui_mag_calibration_sphere_fit_apply) {
  UiFixture u;
  u.ctx.state.cfg.mag_scale[1] = 0.9f;           // an older per-axis scale goes back to 1
  u.open(3); u.step(2); u.click();
  CHECK_STR(u.f.lines[1], "*Mag Calib");
  CHECK(u.ctx.state.motor_inhibit);
  u.click();                                     // Done too early: keeps measuring
  CHECK(u.ui.manager().depth() == 3);
  CHECK_STR(u.f.lines[6], "Keep turning (10s)");
  // a 45 uT field turned every way, hard iron (12, -30, 5)
  const float c[3] = {12.0f, -30.0f, 5.0f};
  for (int k = 0; k < 200; k++) {
    const double th = acos(1.0 - 2.0 * (k + 0.5) / 200.0), ph = k * 2.399963;   // spiral
    u.ctx.tel.imu.raw.mx = c[0] + 45.0f * (float)(sin(th) * cos(ph));
    u.ctx.tel.imu.raw.my = c[1] + 45.0f * (float)(sin(th) * sin(ph));
    u.ctx.tel.imu.raw.mz = c[2] + 45.0f * (float)cos(th);
    u.step();
  }
  for (int r = 3; r <= 5; r++) CHECK(u.has(r, "span 8") && !u.has(r, "<"));   // ~90 uT each axis
  CHECK(u.has(6, "ready, Done"));
  u.click();                                     // Done
  CHECK_STR(u.f.lines[2], "Apply?  new      old");
  CHECK(u.has(6, "R  45.0 uT rms  0.0"));
  u.click();                                     // Apply
  CHECK(u.ui.manager().depth() == 2);
  CHECK_NEAR(u.ctx.state.cfg.mag_offset[0], 12.0, 0.05);
  CHECK_NEAR(u.ctx.state.cfg.mag_offset[1], -30.0, 0.05);
  CHECK_NEAR(u.ctx.state.cfg.mag_offset[2], 5.0, 0.05);
  CHECK(u.ctx.state.cfg.mag_scale[1] == 1.0f);
  CHECK(u.ctx.state.settings_save_request);
}

TEST(ui_accel_calibration_result_in_gyro_layout) {
  UiFixture u;
  u.ctx.state.cfg.accel_bias[0] = -0.05f;        // from an earlier calibration
  u.open(3); u.step(1); u.click();               // Accel 6-pos
  // X+, X-, Y+, Y-, Z+, Z- up; bias +0.1 m/s^2 on X, scale 1 elsewhere
  const float g = 9.80665f;
  const float pose[6][3] = {{g + 0.1f, 0, 0}, {-g + 0.1f, 0, 0}, {0, g, 0},
                            {0, -g, 0}, {0, 0, g}, {0, 0, -g}};
  unsigned long t = 0;
  for (int k = 0; k < 6; k++) {
    u.ctx.tel.imu.raw.ax = pose[k][0]; u.ctx.tel.imu.raw.ay = pose[k][1]; u.ctx.tel.imu.raw.az = pose[k][2];
    if (k == 0) { u.runTo(t += 300); CHECK_STR(u.f.lines[6], "Hold still..."); }
    u.runTo(t += 3500);
    if (k == 0) CHECK_STR(u.f.lines[6], "Measuring 2/5 s");
    u.runTo(t += 3500);
  }
  CHECK_STR(u.f.lines[2], "Apply?  new      old");
  CHECK_STR(u.f.lines[3], "Ax +0.10000 -0.05000");   // new bias, bias in use
  CHECK_STR(u.f.lines[4], "Ay +0.00000 +0.00000");
  CHECK_STR(u.f.lines[5], "Az +0.00000 +0.00000");
  CHECK_STR(u.f.lines[6], "s1.0000 1.0000 1.0000");
  CHECK(u.has(7, "Apply") && u.has(7, "Discard"));
  u.ctx.state.cfg.accel_sd[2] = 9.0f;
  u.click();                                     // Apply
  CHECK_NEAR(u.ctx.state.cfg.accel_bias[0], 0.1, 1e-4);
  CHECK(u.ctx.state.cfg.accel_sd[2] == 0.0f);    // noise of these (steady) poses, for the EKF
  CHECK(u.ctx.state.settings_save_request);
}

/************************************/
// Polar alignment (DES-PA)
/************************************/
TEST(ui_polar_align_altitude_guidance_and_confirm) {
  UiFixture u;
  known(u.ctx.tel, 37.5);
  u.ctx.tel.scope.tube_alt_deg = 36.0;
  u.ctx.tel.scope.polaris_valid = true; u.ctx.tel.scope.polaris_ha_deg = 90.0;
  u.open(1);
  CHECK_STR(u.f.lines[1], "*2Polar Align");
  CHECK(u.ctx.state.motor_inhibit);              // DES-PA-01
  // the cursor on Confirm (line 7 of 8): window starts at line 2
  CHECK_STR(u.f.lines[2], "ALT +36.00 LAT +37.50");
  CHECK_STR(u.f.lines[3], "dALT  -1.50 UP");
  CHECK_STR(u.f.lines[4], "dAZ    --- no mag");
  CHECK_STR(u.f.lines[5], "Polaris at  9:00");
  CHECK_STR(u.f.lines[6], "State: adjust");
  CHECK_STR(u.f.lines[7] + 1, "(Confirm: wait OK)");
  u.click();                                     // not OK yet: nothing
  CHECK(!u.ctx.state.polar_aligned);
  u.ctx.tel.scope.tube_alt_deg = 38.5;
  u.step();
  CHECK_STR(u.f.lines[3], "dALT  +1.00 DOWN");
  u.ctx.tel.scope.tube_alt_deg = 37.6;
  u.runTo(1000);
  CHECK_STR(u.f.lines[3], "dALT  +0.10 OK");
  CHECK_STR(u.f.lines[6], "State: adjust");      // held for 2 s first
  u.runTo(3200);
  CHECK_STR(u.f.lines[6], "ALT OK. AZ: Polaris");
  CHECK_STR(u.f.lines[7] + 1, "Confirm aligned");
  u.click();
  CHECK(u.ctx.state.polar_aligned);
  CHECK_STR(u.f.lines[6], "State: ALIGNED");
  CHECK_STR(u.f.lines[7] + 1, "Clear aligned");
  u.step(1);                                     // Back : page scrolls one line
  CHECK_STR(u.f.lines[2], "dALT  +0.10 OK");
  CHECK_STR(u.f.lines[7] + 1, "Back");
  u.click();
  CHECK(u.ui.manager().depth() == 1);
  CHECK(u.ctx.state.polar_aligned);              // kept after leaving
  CHECK(!u.ctx.state.motor_inhibit);
}

TEST(ui_polar_align_without_location) {
  UiFixture u;
  u.ctx.tel.scope.tube_alt_deg = 12.0;
  u.open(1);
  CHECK_STR(u.f.lines[2], "ALT +12.00 LAT    ---");
  CHECK_STR(u.f.lines[3], "dALT   --- no loc");
  CHECK_STR(u.f.lines[5], "Polaris       ---");
}

/************************************/
// Target : guidance, tracking (DES-PNT, DES-TRK)
/************************************/
TEST(ui_target_select_guidance_and_tracking) {
  UiFixture u;
  Telemetry& t = u.ctx.tel;
  u.open(0);
  CHECK_STR(u.f.lines[1], "*1Target");
  CHECK_STR(u.f.lines[2] + 1, "Moon");
  CHECK(u.cursorAt(3) != ' ');                   // starts on the current target (Mercury)
  u.step(2); u.click();                          // Mars
  CHECK(u.ctx.state.cfg.track_target == 3);
  CHECK(u.ctx.state.cfg.track_mode == UiState::TRACK_SIDEREAL);
  CHECK_STR(u.f.lines[1], "*Mars    computing...");
  t.target_index = 3;                            // computed, no position/time
  u.step();
  CHECK_STR(u.f.lines[1], "*Mars    no loc/time");
  // cursor on Track (line 8 of 11): window starts at T.R.A.
  CHECK_STR(u.f.lines[2], "T.R.A.       ---");
  CHECK_STR(u.f.lines[4], "dRA          ---");
  CHECK_STR(u.f.lines[6], "ALT   --- AZ   ---");
  CHECK(u.cursorAt(7) != ' ');
  CHECK(u.has(7, "Track OFF 15.0411\"/s"));     // sidereal needs no position
  u.click();                                     // Track on
  CHECK(u.ctx.state.tracking);
  // target and tube known, mount not confirmed aligned
  t.target.valid = true;
  t.target.ra_deg = 151.48; t.target.dec_deg = 13.93; t.target.alt_deg = 40.25; t.target.az_deg = 120.5;
  t.scope.valid = true; t.scope.ra_deg = 140.0; t.scope.dec_deg = 15.0;
  t.ra_calibrated = true;
  u.step();
  CHECK_STR(u.f.lines[1], "*Mars");
  CHECK_STR(u.f.lines[2], "T.R.A. 140.00000 DEG?");
  CHECK_STR(u.f.lines[3], "T.DEC.  15.00000 DEG?");
  CHECK_STR(u.f.lines[4], "dRA    +45.92 min E");
  CHECK_STR(u.f.lines[5], "dDEC    -1.07 deg S");
  CHECK_STR(u.f.lines[6], "ALT +40.25 AZ 120.50");
  CHECK(u.has(7, "Track ON  15.0411"));
  u.step(-1);                                    // up from Track: the page scrolls, no item selected
  CHECK_STR(u.f.lines[2], "DEC.    13.93000 DEG");
  CHECK_STR(u.f.lines[7], "ALT +40.25 AZ 120.50");
  u.step(-5);                                    // stops at the first line
  CHECK_STR(u.f.lines[2], "R.A.   151.48000 DEG");
  u.click();                                     // a click while scrolled up does nothing
  CHECK(u.ctx.state.tracking);
  CHECK(u.ui.manager().depth() == 3);
  u.step(+2);                                    // back on Track
  CHECK(u.cursorAt(7) != ' ');
  // tube close to the target: ON TARGET (guide tolerance 1 deg)
  t.scope.ra_deg = 151.2; t.scope.dec_deg = 13.5;
  u.ctx.state.polar_aligned = true;
  u.step();
  CHECK_STR(u.f.lines[1], "*Mars    ON TARGET");
  CHECK(!u.has(2, "?"));
  CHECK_STR(u.f.lines[4], "dRA     +1.12 min E");
  CHECK_STR(u.f.lines[5], "dDEC    +0.43 deg N");
  u.ctx.state.cfg.guide_tolerance_deg = 0.2f;
  u.step();
  CHECK_STR(u.f.lines[1], "*Mars");
  // Rate : Lunar needs the Moon
  u.step(1); u.click();
  CHECK(u.ctx.state.cfg.track_mode == UiState::TRACK_LUNAR);
  CHECK_STR(u.f.lines[7] + 1, "Rate Lunar");
  CHECK_STR(u.f.lines[6], " Track ON    ---");
  t.moon.valid = true; t.moon.rate_arcsec_s = 14.4856;
  u.step();
  CHECK_STR(u.f.lines[6], " Track ON  14.4856\"/s");
  u.click();
  CHECK(u.ctx.state.cfg.track_mode == UiState::TRACK_SIDEREAL);
  // Offset : edit with the dial
  u.step(1); u.click();
  u.step(3);
  CHECK_NEAR(u.ctx.state.cfg.track_offset, 3.0, 1e-6);
  u.step(-5);
  CHECK_NEAR(u.ctx.state.cfg.track_offset, -2.0, 1e-6);
  CHECK_STR(u.f.lines[7] + 1, "Offset     -2.0 PWM");
  u.click();                                     // done; the dial moves the cursor again
  u.step(1);
  CHECK_NEAR(u.ctx.state.cfg.track_offset, -2.0, 1e-6);
  // Sync: needs the two mirror answers of the tube
  CHECK_STR(u.f.lines[7] + 1, "Sync to target");
  u.click();
  CHECK(!u.ctx.state.synced);                    // no candidates: nothing to sync
  t.target.ha_deg = 10.0;
  t.scope.cand_valid = true;
  t.scope.cand_ha_deg[0] = 8.5;   t.scope.cand_dec_deg[0] = 14.2;   // near the target
  t.scope.cand_ha_deg[1] = -8.5;  t.scope.cand_dec_deg[1] = 14.2;   // its mirror image
  u.click();
  CHECK(u.ctx.state.synced);
  CHECK(u.ctx.state.sync_count == 1);
  CHECK_NEAR(u.ctx.state.sync_dha_deg, 1.5, 1e-5);
  CHECK_NEAR(u.ctx.state.sync_ddec_deg, -0.27, 1e-5);
  u.step();
  CHECK_STR(u.f.lines[7] + 1, "Sync  +1.50  -0.27");
  u.step(1);
  CHECK_STR(u.f.lines[7] + 1, "Back");
  t.ra_calibrated = false;
  u.step();
  CHECK_STR(u.f.lines[7] + 1, "Back   (RA uncal)");
  u.click();                                     // Back : tracking stays on
  CHECK(u.ctx.state.tracking);
  CHECK_STR(u.f.lines[1], "*1Target");
  CHECK_STR(u.f.lines[5] + 1, "Mars     TRACKING");
  u.step(-3); u.click();                         // Moon : starts stopped, lunar rate
  CHECK(u.ctx.state.cfg.track_target == 0);
  CHECK(!u.ctx.state.tracking);
  CHECK(u.ctx.state.cfg.track_mode == UiState::TRACK_LUNAR);
  u.step(0);
  u.click();                                     // same target again keeps the settings
  CHECK(u.ctx.state.tracking);
  u.step(3); u.click();                          // Back to the target menu
  u.click();
  CHECK(u.ctx.state.cfg.track_target == 0);
  CHECK(u.ctx.state.tracking);
  CHECK(u.ctx.state.cfg.track_mode == UiState::TRACK_LUNAR);
}

/************************************/
// Settings, Location, Time (DES-CFG, DES-LOC)
/************************************/
TEST(ui_settings_items_and_scrolling) {
  UiFixture u;
  u.ctx.tel.settings_status = Telemetry::SETTINGS_LOADED;
  u.ctx.state.ra_speed_cmd = 123.0f;             // found on RA Speed
  u.open(4);
  CHECK_STR(u.f.lines[1], "*5Settings");
  CHECK_STR(u.f.lines[2], "Flash: loaded");
  CHECK_STR(u.f.lines[3], "RAduty      +0.0 PWM");
  CHECK_STR(u.f.lines[4] + 1, "RAduty = RRcmd");
  CHECK(u.cursorAt(4) != ' ');
  CHECK_STR(u.f.lines[5] + 1, "Location >");
  CHECK_STR(u.f.lines[6] + 1, "Time >");
  CHECK_STR(u.f.lines[7] + 1, "Motor dir Normal");
  u.click();                                     // RAduty = RRcmd
  CHECK(u.ctx.state.cfg.ra_duty_at_sidereal == 123.0f);
  CHECK(u.ctx.state.settings_save_request);
  CHECK_STR(u.f.lines[3], "RAduty    +123.0 PWM");
  u.ctx.state.settings_save_request = false;
  u.step(3); u.click();                          // Motor dir
  CHECK(u.ctx.state.cfg.motor_reverse);
  CHECK_STR(u.f.lines[7] + 1, "Motor dir Reverse");
  u.step(1);                                     // Guide tol : page scrolls
  CHECK_STR(u.f.lines[2], "RAduty    +123.0 PWM");
  CHECK_STR(u.f.lines[7] + 1, "Guide tol  1.00 deg");
  u.click(); u.step(5); u.click();
  CHECK_NEAR(u.ctx.state.cfg.guide_tolerance_deg, 1.5, 1e-5);
  u.step(-30);                                   // not editing: the cursor goes to the top
  CHECK(u.cursorAt(4) != ' ');
  u.step(4); u.click(); u.step(-30); u.click();  // tolerance clamps at 0.1
  CHECK_NEAR(u.ctx.state.cfg.guide_tolerance_deg, 0.1, 1e-5);
  u.step(1);                                     // Att filter : CF <-> EKF
  CHECK_STR(u.f.lines[7] + 1, "Att filter CF");
  u.click();
  CHECK(u.ctx.state.cfg.att_filter == config::ATT_FILTER_EKF);
  CHECK_STR(u.f.lines[7] + 1, "Att filter EKF");
  CHECK(!u.ctx.state.settings_save_request);     // kept by Save, like Motor dir
  u.step(1);                                     // Mag decl : 0.1 deg steps, +-30
  CHECK_STR(u.f.lines[7] + 1, "Mag decl  +0.0 deg");
  u.click(); u.step(-85);
  CHECK_STR(u.f.lines[7] + 1, "Mag decl  -8.5 deg");
  u.click();
  CHECK_NEAR(u.ctx.state.cfg.declination_deg, -8.5, 1e-5);
  u.click(); u.step(-400); u.click();
  CHECK_NEAR(u.ctx.state.cfg.declination_deg, -30.0, 1e-5);
  CHECK(!u.ctx.state.settings_save_request);
  u.step(1); u.click();                          // Save
  CHECK(u.ctx.state.settings_save_request);
}

TEST(ui_settings_reset_needs_a_second_click) {
  UiFixture u;
  u.open(4);
  u.step(8); u.click();                          // Reset defaults : first click
  CHECK_STR(u.f.lines[7] + 1, "Reset? click again");
  CHECK(!u.ctx.state.settings_reset_request);
  u.step(1); u.step(-1);                         // turning cancels
  CHECK_STR(u.f.lines[7] + 1, "Reset defaults");
  u.click(); u.click();
  CHECK(u.ctx.state.settings_reset_request);
  u.step(1); u.click();                          // Back
  CHECK(u.ui.manager().depth() == 1);
}

TEST(ui_location_manual_entry) {
  UiFixture u;
  Telemetry& t = u.ctx.tel;
  u.open(4); u.step(1); u.click();               // Location >
  CHECK_STR(u.f.lines[1], "*Location");
  CHECK_STR(u.f.lines[2], "In use: ---");
  CHECK_STR(u.f.lines[3] + 1, "Mode Auto");
  CHECK_STR(u.f.lines[4], " Lat   +0.0000 deg");
  u.click();                                     // Mode
  CHECK(u.ctx.state.cfg.location_mode == loc::MODE_MANUAL);
  CHECK_STR(u.f.lines[3] + 1, "Mode Manual");
  u.step(1); u.click();                          // edit Lat, tens first
  CHECK_STR(u.f.lines[1], "*Lat step 10");
  CHECK(u.cursorAt(4) == '*');
  u.step(3);
  CHECK(u.ctx.state.cfg.manual_set);
  u.click(); u.step(7);                          // ones
  u.click(); u.step(5);                          // tenths
  CHECK_STR(u.f.lines[4], "*Lat  +37.5000 deg");
  u.step(+20);                                   // clamped at 90
  CHECK_NEAR(u.ctx.state.cfg.manual_lat_deg, 39.5, 1e-9);
  for (int i = 0; i < 4; i++) u.click();         // through the last digit: done
  CHECK_STR(u.f.lines[1], "*Location");
  CHECK(u.cursorAt(4) != '*');
  u.step(3);                                     // Copy GPS fix: none
  CHECK_STR(u.f.lines[7] + 1, "Copy GPS fix (none)");
  u.click();
  CHECK_NEAR(u.ctx.state.cfg.manual_lat_deg, 39.5, 1e-9);
  t.gps.fixquality = 1; t.gps.latitude = 35.1796; t.gps.longitude = 129.0756; t.gps.altitude_m = 12.0f;
  u.click();
  CHECK_NEAR(u.ctx.state.cfg.manual_lat_deg, 35.1796, 1e-9);
  CHECK_NEAR(u.ctx.state.cfg.manual_lon_deg, 129.0756, 1e-9);
  t.obs.loc_source = loc::SRC_MANUAL;
  u.step(1); u.click();                          // Save
  CHECK(u.ctx.state.settings_save_request);
  u.step(-10);
  CHECK_STR(u.f.lines[2], "In use: MAN");
  u.step(10); u.click();                         // Back to Settings
  CHECK(u.ui.manager().depth() == 2);
  CHECK_STR(u.f.lines[1], "*5Settings");
}

TEST(ui_time_manual_clock) {
  UiFixture u;
  u.ctx.tel.now_ms = 5000;
  u.open(4); u.step(2); u.click();               // Time >
  CHECK_STR(u.f.lines[1], "*Time (local)");
  CHECK_STR(u.f.lines[2], "In use: ---");
  CHECK_STR(u.f.lines[3] + 1, "Year   2026");
  u.step(1); u.click(); u.step(10); u.click();   // Month 1 + 10 = 11
  u.step(1); u.click(); u.step(-7); u.click();   // Day 1 - 7 wraps to 25
  u.step(1); u.click(); u.step(-3); u.click();   // Hour 0 - 3 wraps to 21
  CHECK_STR(u.f.lines[4], " Month  11");
  CHECK_STR(u.f.lines[5], " Day    25");
  CHECK_STR(u.f.lines[6] + 1, "Hour   21");
  u.step(3); u.click(); u.step(36); u.click();   // UTC +09:00
  CHECK(u.ctx.state.cfg.utc_offset_min == 540);
  CHECK_STR(u.f.lines[7] + 1, "UTC +09:00");
  u.step(1); u.click();                          // Set clock
  CHECK(u.ctx.state.manual_clock_valid);
  CHECK(u.ctx.state.manual_clock_ms == 5000);
  CHECK(u.ctx.state.settings_save_request);
  CHECK_NEAR(u.ctx.state.manual_clock_jd, astro::julianDate({2026, 11, 25, 12, 0, 0.0}), 1e-9);
  CHECK_STR(u.f.lines[7] + 1, "Set clock  (set)");
  // the loop now uses it; the page shows it in local time
  u.ctx.tel.obs.time_source = loc::TIME_MANUAL;
  u.ctx.tel.obs.jd_ut = u.ctx.state.manual_clock_jd;
  u.step(-10);
  CHECK_STR(u.f.lines[2], "In use MAN 21:00:00");
  u.step(10); u.click();
  CHECK_STR(u.f.lines[1], "*5Settings");
}

// Status bar clock: UTC by default, local (UTC + offset) once Bar clock is Local
TEST(ui_status_bar_clock_utc_or_local) {
  UiFixture u;
  Telemetry& t = u.ctx.tel;
  t.obs.time_source = loc::TIME_GPS;
  t.obs.clock_hour = 20; t.obs.clock_minute = 30; t.obs.clock_second = 5; t.obs.clock_ms = 400;
  u.ctx.state.cfg.utc_offset_min = 540;            // UTC+9
  u.step();
  CHECK_STR(u.f.lines[0], "T 20:30: 5.4 V 12.60");
  u.open(4); u.step(2); u.click();                // Time >
  u.step(8);
  CHECK_STR(u.f.lines[7] + 1, "Bar clock UTC");
  u.click();
  CHECK_STR(u.f.lines[7] + 1, "Bar clock Local");
  CHECK(u.ctx.state.cfg.bar_clock_local == 1);
  CHECK(u.ctx.state.settings_save_request);
  u.step();                                        // status bar drawn before the click
  CHECK_STR(u.f.lines[0], "T  5:30: 5.4 V 12.60");   // 20:30 UTC = 05:30 next day
  u.ctx.state.cfg.utc_offset_min = -330;            // UTC-05:30
  u.step();
  CHECK_STR(u.f.lines[0], "T 15: 0: 5.4 V 12.60");
}

TEST(ui_time_set_clamps_the_day) {
  UiFixture u;
  u.open(4); u.step(2); u.click();
  u.step(1); u.click(); u.step(1); u.click();    // February
  u.step(1); u.click(); u.step(-1); u.click();   // Day 31
  u.step(5); u.click();                          // Set clock
  CHECK_STR(u.f.lines[7] + 1, "Set clock  (set)");
  CHECK_NEAR(u.ctx.state.manual_clock_jd, astro::julianDate({2026, 2, 28, 0, 0, 0.0}), 1e-9);
}

/************************************/
// Every screen with large values: no line overflows (UiFixture::step checks it)
/************************************/
TEST(ui_lines_never_overflow) {
  UiFixture u;
  Telemetry& t = u.ctx.tel;
  UiState& s = u.ctx.state;
  known(t, -89.9999);
  t.obs.jd_ut = astro::julianDate({2026, 11, 24, 23, 59, 59.9});
  t.gps.fixquality = 2; t.gps.satellites = 24; t.gps.latitude = -89.99999999; t.gps.longitude = -179.99999999;
  t.imu.raw.ax = -156.9f; t.imu.raw.wx = -999.0f; t.imu.raw.mx = -4800.0f; t.imu.raw.temperature = -40.0f;
  t.imu.corr = t.imu.raw;
  t.imu.roll_acc_deg = -180.0f; t.imu.pitch_acc_deg = -90.0f; t.imu.roll_est_deg = -180.0f; t.imu.pitch_est_deg = -90.0f;
  t.health.loop_hz_avg = 12345.0f; t.health.net_us = 1234567; t.health.imu_us = 999999;
  t.imu.roll_std_deg = 123.0f; t.imu.pitch_std_deg = -5.0f;
  t.health.loop_us = 999999; t.health.loop_hz = 999.9f; t.health.main_us = 999999; t.health.est_us = 999999; t.health.astro_us = 99999;
  t.scope.tube_alt_deg = -90.0; t.scope.polaris_valid = true; t.scope.polaris_ha_deg = -179.99;
  t.target.valid = true; t.target_index = 1; t.target.ra_deg = 359.99999; t.target.dec_deg = -89.9;
  t.target.alt_deg = -90.0; t.target.az_deg = 359.99;
  t.i2c.valid = true; t.i2c.count = I2cScanResult::MAX; t.i2c.more = true;   // a stuck bus
  for (int i = 0; i < I2cScanResult::MAX; i++) t.i2c.addr[i] = (uint8_t)(0x68 + i);
  t.scope.valid = true; t.scope.ra_deg = 0.00001; t.scope.dec_deg = 89.9;
  s.ra_speed_cmd = -9999.0f; s.cfg.ra_duty_at_sidereal = -9999.0f; s.cfg.track_offset = -9999.0f;
  s.cfg.gyro_bias[0] = -999.0f; s.cfg.accel_bias[0] = -99.0f; s.cfg.accel_scale[0] = 1.1f;
  s.cfg.manual_lat_deg = -90.0; s.cfg.manual_lon_deg = -180.0; s.cfg.manual_alt_m = -1000.0f;
  s.cfg.utc_offset_min = -720; s.cfg.guide_tolerance_deg = 20.0f;
  // sub pages opened from each main item (-1 = none)
  static const int SUBS[SimpleGoToUi::MAIN_ITEMS][10] = {
    {1, -1},                          // Target menu : Mercury
    {-1}, {0, 1, 2, 3, 4, 5, 6, 7, -1},  // Polar Align ; Status screens
    {0, 1, 2, -1},                    // Calibration : Gyro, Accel, Mag
    {1, 2, -1},                       // Settings : Location, Time
    {-1}, {-1},
  };
  for (int item = 0; item < SimpleGoToUi::MAIN_ITEMS; item++) {
    u.step(-20); u.step(item); u.click();
    for (int k = 0; k < 12; k++) u.step(1);      // every line of the page
    for (int j = 0; SUBS[item][j] >= 0; j++) {
      u.step(-20); u.step(SUBS[item][j]); u.click();
      CHECK(u.ui.manager().depth() == 3);
      for (int k = 0; k < 12; k++) u.step(1);
      for (int k = 0; k < 12; k++) u.step(-1);   // scrolled up to the first line too
      if (item == 3) u.runTo(t.now_ms + 32000);  // calibration result pages
      while (u.ui.manager().depth() > 2) { u.step(20); u.click(); }
    }
    while (u.ui.manager().depth() > 1) { u.step(20); u.click(); }
    CHECK(u.ui.manager().depth() == 1);
  }
}
