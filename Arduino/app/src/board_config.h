#pragma once
#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_
/************************************/
// Board : NodeMCU v3 (ESP-12F, ESP8266)
// All pin assignments and fixed settings live here.
/************************************/

/************************************/
// ESP-12F GPIO numbers of NodeMCU pins
/************************************/
#define GPIO_S1  8
#define GPIO_S2  9
#define GPIO_S3 10
#define GPIO_D0 16 // no interrupt
#define GPIO_D1  5 // I2C SCL
#define GPIO_D2  4 // I2C SDA
#define GPIO_D3  0 // boot strap : must be HIGH at boot
#define GPIO_D4  2 // boot strap : must be HIGH at boot, on-board LED
#define GPIO_D5 14
#define GPIO_D6 12
#define GPIO_D7 13
#define GPIO_D8 15 // boot strap : must be LOW at boot

/************************************/
// Rotary encoder with push button
/************************************/
#define BUTTON_KEY  GPIO_D4
#define BUTTON_S1   GPIO_D6
#define BUTTON_S2   GPIO_D7

/************************************/
// RA axis DC motor (H-bridge)
/************************************/
#define MOTOR_PWM   GPIO_D8 // speed (enable)
#define MOTOR_IN1   GPIO_D0 // direction
#define MOTOR_IN2   GPIO_D3 // direction
// Default RRcmd (PWM duty) that turns the RA axis at the sidereal rate (15.041"/s).
// The value in use is a setting (5Settings > "RAduty = RRcmd" after finding
// the RRcmd on 6RA Speed by following a star); this is only the factory default.
// 0 = not calibrated: tracking then drives the motor with the Offset only.
#define RA_DUTY_AT_SIDEREAL 0.0f

// ICM20948 on the telescope tube: which IMU body axis (1 = x, 2 = y, 3 = z,
// negative = opposite direction) runs along the optical axis and along the Dec axis.
// (assumed) Check: point the tube at the celestial pole -> 1Target "T.DEC." ~ +90.
#define IMU_TUBE_OPTICAL_AXIS  1
#define IMU_TUBE_DEC_AXIS      2

// Body frame of the IMU (sensors/imu_data.h imuSensorToBody): the accelerometer
// X axis is reversed, so the body frame is a mirror image of the chip frame
// (left-handed): -1. Cross products in body coordinates flip sign (heading).
#define IMU_BODY_HANDED        -1
// Magnetometer (AK09916 inside the ICM20948) -> body axes. The AK09916 axes are
// the accelerometer's X, -Y, -Z (ICM-20948 datasheet), and the library passes
// them on as they are; with the X reversal above: body = -mag on every axis.
// Check: 3Status > Magneto "Dip" stays near the local inclination (Korea ~+53)
// whichever way the sensor is turned; if it swings, an axis sign is wrong.
#define IMU_MAG_TO_BODY_X     -1    // 1 = x, 2 = y, 3 = z, negative = opposite
#define IMU_MAG_TO_BODY_Y     -2
#define IMU_MAG_TO_BODY_Z     -3
// Yaw: gyro about the vertical, pulled toward the tilt-compensated magnetic
// heading with this time constant [s] (longer while the tube is still)
#define YAW_TAU_S              2.0f
#define YAW_TAU_STILL_S        10.0f

// ICM20948 ranges set by Imu::begin() (texts on the boot screen: sensors/imu_ranges.h)
// Accel range: 2 g gives 0.06 mg per count (~0.004 deg of tilt); 16 g would be
// 0.49 mg (~0.03 deg), which shows as steps in the second decimal.
#define IMU_ACCEL_RANGE_G    2      // 2 / 4 / 8 / 16
#define IMU_GYRO_RANGE_DPS   250    // 250 / 500 / 1000 / 2000
#define IMU_MAG_RATE_HZ      10     // 0 = shutdown, 1 = single shot, 10 / 20 / 50 / 100
// Noise : accel / gyro / temperature of a frame are the mean of samples taken
// every IMU_SAMPLE_PERIOD_MS across the whole frame (also while the loop waits
// for the next period; ~1.2 ms of I2C each), so the mean covers ~100 ms. The
// sensor runs at its full output rate (~1.1 kHz) behind its own low-pass filter
// (IMU_DLPF_HZ : 0 = off, 6 / 12 / 24 / 50); 6 Hz suits the 10 Hz frame (no
// noise above half the frame rate folds in). The magnetometer keeps its own
// rate (last read).
#define IMU_SAMPLE_PERIOD_MS 10
#define IMU_DLPF_HZ          6

// Calibration shock limits (DES-CAL-02): a sample whose |w| or |a| is further than
// this from the running mean spoils the measurement. Tune on the real mount.
#define CAL_SHOCK_GYRO_DPS    2.0f   // [deg/s]
#define CAL_SHOCK_ACCEL_MPS2  0.5f   // [m/s^2]

// Attitude EKF noise (estimation/attitude_ekf.h). The calibrations measure the
// sensor sd (Gyro Bias, Accel 6-pos); these are used until then, and the MIN
// values keep the filter from trusting one sensor completely.
#define EKF_GYRO_SD_DPS        0.05f    // [deg/s]  default gyro noise
#define EKF_GYRO_SD_MIN_DPS    0.005f
#define EKF_ACCEL_SD_MPS2      0.05f    // [m/s^2]  default accelerometer noise
#define EKF_ACCEL_SD_MIN_MPS2  0.02f
#define EKF_BIAS_WALK_DPS      0.002f   // [deg/s per sqrt(s)] gyro bias drift

// Still detection (estimation/still_detector.h): the RA motor stopped (last
// frame's command 0), every corrected gyro axis under STILL_GYRO_DPS, |a|
// within STILL_ACCEL_MPS2 of g and the accelerometer within STILL_TILT_DEG of
// its 1 s mean, for STILL_HOLD_S. Tracking turns the tube by
// only ~0.004 deg/s, below the gyro noise, so the motor command decides that
// part, not the gyro. While still: the gyro rate is taken as 0, the complementary
// filter averages the tilt over CF_STILL_TAU_S, the EKF lets the angle walk only
// EKF_STILL_ANGLE_WALK_DEG and learns the gyro bias from the reading.
#define STILL_GYRO_DPS            0.2f     // [deg/s]
#define STILL_ACCEL_MPS2          0.1f     // [m/s^2]
#define STILL_TILT_DEG            1.0f     // [deg]
#define STILL_HOLD_S              1.0f     // [s]
#define CF_STILL_TAU_S            10.0f    // [s]
#define EKF_STILL_ANGLE_WALK_DEG  0.001f   // [deg per sqrt(s)]

// Polar alignment (DES-PA-04): both errors inside these for PA_OK_HOLD_MS -> OK
#define PA_ALT_TOL_DEG  0.5f
#define PA_AZ_TOL_DEG   2.0f
#define PA_OK_HOLD_MS   2000

/************************************/
// Supply voltage on A0 (status bar "V 12.60")
//   NodeMCU has 220k/100k on A0 (pin 0..3.2 V -> ADC 0..1 V). A series resistor
//   from the battery + to A0 extends that: full scale = 1.0 V * (R + 320k) / 100k.
//   (assumed) R = 1.2M -> 15.2 V full scale. Set VBAT_SENSE_ENABLE 1 once it is
//   wired; with 0 the status bar shows "V --.--" (A0 open reads noise).
/************************************/
#ifndef VBAT_SENSE_ENABLE
#define VBAT_SENSE_ENABLE 0
#endif
#define VBAT_FULL_SCALE_V  15.2f   // [V] at ADC 1023
#define VBAT_FILTER_ALPHA  0.2f    // low-pass per sample
#define VBAT_PERIOD_MS     500     // analogRead every 0.5 s (frequent reads disturb Wi-Fi)

/************************************/
// Devices
/************************************/
#define GPS_PORT    Serial  // UART0 : shared with USB, no debug print
#define OLED_I2C_ADDRESS 0x3C
// 3Status > I2C Scan: rescan period while the screen is open (names: sensors/i2c_devices.h)
#define I2C_SCAN_PERIOD_MS 2000

/************************************/
// Main loop
/************************************/
#define MAIN_LOOP_HZ 10.0f

/************************************/
// Remote UI : phone browser over Wi-Fi (docs/REMOTE_UI_PLAN.md)
//   0 = Wi-Fi is turned off at boot. 1 = SoftAP + web page + WebSocket.
//   Override without editing: --build-property "compiler.cpp.extra_flags=-DREMOTE_UI_ENABLE=1"
//   Needs the "WebSockets" library (Markus Sattler, links2004) when 1.
/************************************/
#ifndef REMOTE_UI_ENABLE
#define REMOTE_UI_ENABLE 0
#endif
#define REMOTE_UI_AP_SSID    "SimpleGoTo"
#define REMOTE_UI_AP_PASS    "simplegoto"  // WPA2, at least 8 characters
#define REMOTE_UI_AP_CHANNEL 6
#define REMOTE_UI_POLL_US    5000UL       // HTTP / WebSocket poll period while waiting for the next frame
#define REMOTE_UI_TX_DBM     10.0f        // 0 .. 20.5 dBm (lower = less current and Mag noise)
#define REMOTE_UI_HTTP_PORT  80           // page : http://192.168.4.1/
#define REMOTE_UI_WS_PORT    81           // WebSocket : ws://192.168.4.1:81/

#endif // _BOARD_CONFIG_H_
