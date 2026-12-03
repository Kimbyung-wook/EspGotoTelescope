#include "test_main.h"
#include "../app/src/sensors/imu_data.h"
#include "../app/src/gps/gps_link.h"

TEST(imu_sensor_to_body_axes_and_dps) {
  const float a[3] = {1.0f, 2.0f, 3.0f};
  const float w[3] = {0.1f, 0.2f, 0.3f};      // rad/s
  const float m[3] = {10.0f, 20.0f, 30.0f};
  ImuData d = imuSensorToBody(a, w, m, 25.0f);
  CHECK_NEAR(d.ax, -1.0, 1e-6);
  CHECK_NEAR(d.ay,  2.0, 1e-6);
  CHECK_NEAR(d.az,  3.0, 1e-6);
  CHECK_NEAR(d.wx,  0.1 * 57.29578, 1e-3);
  CHECK_NEAR(d.wy, -0.2 * 57.29578, 1e-3);
  CHECK_NEAR(d.wz, -0.3 * 57.29578, 1e-3);
  CHECK_NEAR(d.mx, -10.0, 1e-6);                     // AK09916 axes, X reversed
  CHECK_NEAR(d.my, -20.0, 1e-6);
  CHECK_NEAR(d.mz, -30.0, 1e-6);
  CHECK_NEAR(d.temperature, 25.0, 1e-6);
}

TEST(tilt_level_is_zero) {
  ImuData d; d.ax = 0; d.ay = 0; d.az = 9.80665f;
  CHECK_NEAR(rollFromAccelDeg(d), 0.0, 1e-4);
  CHECK_NEAR(pitchFromAccelDeg(d), 0.0, 1e-4);
  CHECK_NEAR(accelNorm(d), 9.80665, 1e-4);
}

TEST(tilt_roll_30deg) {
  ImuData d; d.ax = 0;
  d.ay = 9.80665f * 0.5f; d.az = 9.80665f * 0.8660254f;
  CHECK_NEAR(rollFromAccelDeg(d), 30.0, 1e-3);
  CHECK_NEAR(pitchFromAccelDeg(d), 0.0, 1e-3);
}

TEST(tilt_pitch_37_5deg_like_latitude) {
  const double p = 37.5 * 3.14159265358979 / 180.0;
  ImuData d; d.ax = (float)(-9.80665 * std::sin(p)); d.ay = 0; d.az = (float)(9.80665 * std::cos(p));
  CHECK_NEAR(pitchFromAccelDeg(d), 37.5, 1e-3);
}

TEST(tilt_zero_accel_does_not_nan) {
  ImuData d;
  CHECK(!std::isnan(pitchFromAccelDeg(d)));
}

TEST(gps_link_alive_rules) {
  CHECK(gpsLinkAlive(0, 1000, 3000) == false);      // nothing received yet
  CHECK(gpsLinkAlive(1000, 2000, 3000) == true);
  CHECK(gpsLinkAlive(1000, 4000, 3000) == true);     // exactly at timeout
  CHECK(gpsLinkAlive(1000, 4001, 3000) == false);
  CHECK(gpsLinkAlive(0xFFFFFF00UL, 0x100UL, 3000) == true); // millis() wrap
}

TEST(gps_fix_text_fits_5_chars) {
  char buf[6];
  gpsFixText(0, buf, sizeof(buf)); CHECK_STR(buf, "NoFix");
  gpsFixText(1, buf, sizeof(buf)); CHECK_STR(buf, "GPS");
  gpsFixText(2, buf, sizeof(buf)); CHECK_STR(buf, "DGPS");
  gpsFixText(6, buf, sizeof(buf)); CHECK_STR(buf, "Q6");
}

TEST(gps_utc_from_gps) {
  astro::UtcTime u;
  CHECK(!utcFromGps(0, 0, 0, 0, 0, 0, 0, u));          // GPS before the first RMC
  CHECK(utcFromGps(26, 11, 22, 13, 5, 7, 250, u));
  CHECK(u.year == 2026 && u.month == 11 && u.day == 22 && u.hour == 13 && u.minute == 5);
  CHECK_NEAR(u.second, 7.25, 1e-12);
}

#include "../app/src/sensors/imu_ranges.h"
#include "../app/src/app/boot_text.h"
#include <cstring>

TEST(boot_texts_fit_the_screen) {
  const char* all[] = {boot::TITLE, boot::IMU_PENDING, boot::IMU_ON, boot::IMU_FAILED,
                       boot::GPS_PENDING, boot::GPS_ON, boot::GPS_TIMEOUT, boot::BUTTONS_PENDING,
                       boot::BUTTONS_ON, boot::MOTOR_ON, boot::WIFI_AP,
                       imuAccelRangeText(IMU_ACCEL_RANGE_G), imuGyroRangeText(IMU_GYRO_RANGE_DPS),
                       imuMagRateText(IMU_MAG_RATE_HZ), imuMagRateText(1), imuGyroRangeText(2000)};
  for (const char* s : all) CHECK(std::strlen(s) <= 21);
  char line[22];
  boot::displayLine(line, sizeof(line), 160);
  CHECK_STR(line, "1. Display ON 160MHz");
  CHECK_STR(imuAccelRangeText(16), "Acc +-16G");
  CHECK_STR(imuGyroRangeText(250), "Gyro 250 dps");
  CHECK_STR(imuMagRateText(10), "Mag 10 Hz");
  CHECK_STR(imuAccelRangeText(3), "Acc ?");
}

TEST(imu_sensor_mean_averages_accel_gyro_temperature) {
  ImuSensorMean m;
  m.finish();                                    // nothing added: stays zero
  CHECK(m.n == 0 && m.acc[0] == 0.0f);
  const float a1[3] = {1.0f, -2.0f, 9.0f}, w1[3] = {0.1f, 0.0f, -0.4f};
  const float a2[3] = {3.0f, -4.0f, 10.0f}, w2[3] = {0.3f, 0.2f, 0.0f};
  m.add(a1, w1, 24.0f);
  m.add(a2, w2, 26.0f);
  m.finish();
  CHECK(m.n == 2);
  CHECK_NEAR(m.acc[0], 2.0, 1e-6);  CHECK_NEAR(m.acc[1], -3.0, 1e-6); CHECK_NEAR(m.acc[2], 9.5, 1e-6);
  CHECK_NEAR(m.gyro[0], 0.2, 1e-6); CHECK_NEAR(m.gyro[1], 0.1, 1e-6); CHECK_NEAR(m.gyro[2], -0.2, 1e-6);
  CHECK_NEAR(m.temperature, 25.0, 1e-6);
}
