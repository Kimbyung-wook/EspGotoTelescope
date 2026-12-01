#include "imu.h"
#include "imu_ranges.h"
#include "../board_config.h"

namespace {

// board_config.h numbers <-> Adafruit_ICM20948 enums
icm20948_accel_range_t accelRange(int g) {
  switch (g) {
    case 2:  return ICM20948_ACCEL_RANGE_2_G;
    case 4:  return ICM20948_ACCEL_RANGE_4_G;
    case 8:  return ICM20948_ACCEL_RANGE_8_G;
    default: return ICM20948_ACCEL_RANGE_16_G;
  }
}
icm20948_gyro_range_t gyroRange(int dps) {
  switch (dps) {
    case 500:  return ICM20948_GYRO_RANGE_500_DPS;
    case 1000: return ICM20948_GYRO_RANGE_1000_DPS;
    case 2000: return ICM20948_GYRO_RANGE_2000_DPS;
    default:   return ICM20948_GYRO_RANGE_250_DPS;
  }
}
ak09916_data_rate_t magRate(int hz) {
  switch (hz) {
    case 0:   return AK09916_MAG_DATARATE_SHUTDOWN;
    case 1:   return AK09916_MAG_DATARATE_SINGLE;
    case 20:  return AK09916_MAG_DATARATE_20_HZ;
    case 50:  return AK09916_MAG_DATARATE_50_HZ;
    case 100: return AK09916_MAG_DATARATE_100_HZ;
    default:  return AK09916_MAG_DATARATE_10_HZ;
  }
}

static_assert(IMU_SAMPLE_PERIOD_MS >= 2 && IMU_SAMPLE_PERIOD_MS <= 50, "IMU_SAMPLE_PERIOD_MS: 2..50");
static_assert(IMU_DLPF_HZ == 0 || IMU_DLPF_HZ == 6 || IMU_DLPF_HZ == 12 ||
              IMU_DLPF_HZ == 24 || IMU_DLPF_HZ == 50, "IMU_DLPF_HZ: 0, 6, 12, 24 or 50");

icm20x_accel_cutoff_t accelCutoff(int hz) {
  switch (hz) {
    case 6:  return ICM20X_ACCEL_FREQ_5_7_HZ;
    case 12: return ICM20X_ACCEL_FREQ_11_5_HZ;
    case 24: return ICM20X_ACCEL_FREQ_23_9_HZ;
    default: return ICM20X_ACCEL_FREQ_50_4_HZ;
  }
}
icm20x_gyro_cutoff_t gyroCutoff(int hz) {
  switch (hz) {
    case 6:  return ICM20X_GYRO_FREQ_5_7_HZ;
    case 12: return ICM20X_GYRO_FREQ_11_6_HZ;
    case 24: return ICM20X_GYRO_FREQ_23_9_HZ;
    default: return ICM20X_GYRO_FREQ_51_2_HZ;
  }
}

}  // namespace

bool Imu::begin() {
  bool ok = device_.begin_I2C();
  device_.setAccelRange(accelRange(IMU_ACCEL_RANGE_G));
  device_.setGyroRange(gyroRange(IMU_GYRO_RANGE_DPS));
  device_.setMagDataRate(magRate(IMU_MAG_RATE_HZ));
  // Full output rate (1125 / 1100 Hz) so that the averaged reads are new samples
  device_.setAccelRateDivisor(0);
  device_.setGyroRateDivisor(0);
  device_.enableAccelDLPF(IMU_DLPF_HZ > 0, accelCutoff(IMU_DLPF_HZ));
  device_.enableGyrolDLPF(IMU_DLPF_HZ > 0, gyroCutoff(IMU_DLPF_HZ));
  return ok;
}

void Imu::sample(unsigned long now_us) {
  sensors_event_t accel, gyro, mag, temp;
  device_.getEvent(&accel, &gyro, &temp, &mag);
  const float a[3] = {accel.acceleration.x, accel.acceleration.y, accel.acceleration.z};
  const float w[3] = {gyro.gyro.x, gyro.gyro.y, gyro.gyro.z};
  mean_.add(a, w, icmTemperatureFix(temp.temperature));   // sign lost in the library
  mag_[0] = mag.magnetic.x; mag_[1] = mag.magnetic.y; mag_[2] = mag.magnetic.z;
  last_sample_us_ = now_us;
}

void Imu::sampleIfDue(unsigned long now_us) {
  if (now_us - last_sample_us_ >= (unsigned long)IMU_SAMPLE_PERIOD_MS * 1000UL) sample(now_us);
}

void Imu::read(unsigned long now_us) {
  sample(now_us);                      // at least this one
  mean_.finish();
  samples_ = mean_.n;
  data_ = imuSensorToBody(mean_.acc, mean_.gyro, mag_, mean_.temperature);
  mean_ = ImuSensorMean();             // next frame
}

// The ranges read back from the sensor
const char* Imu::accelRangeText() {
  switch (device_.getAccelRange()) {
    case ICM20948_ACCEL_RANGE_2_G:  return imuAccelRangeText(2);
    case ICM20948_ACCEL_RANGE_4_G:  return imuAccelRangeText(4);
    case ICM20948_ACCEL_RANGE_8_G:  return imuAccelRangeText(8);
    case ICM20948_ACCEL_RANGE_16_G: return imuAccelRangeText(16);
  }
  return imuAccelRangeText(-1);
}

const char* Imu::gyroRangeText() {
  switch (device_.getGyroRange()) {
    case ICM20948_GYRO_RANGE_250_DPS:  return imuGyroRangeText(250);
    case ICM20948_GYRO_RANGE_500_DPS:  return imuGyroRangeText(500);
    case ICM20948_GYRO_RANGE_1000_DPS: return imuGyroRangeText(1000);
    case ICM20948_GYRO_RANGE_2000_DPS: return imuGyroRangeText(2000);
  }
  return imuGyroRangeText(-1);
}

const char* Imu::magRateText() {
  switch (device_.getMagDataRate()) {
    case AK09916_MAG_DATARATE_SHUTDOWN: return imuMagRateText(0);
    case AK09916_MAG_DATARATE_SINGLE:   return imuMagRateText(1);
    case AK09916_MAG_DATARATE_10_HZ:    return imuMagRateText(10);
    case AK09916_MAG_DATARATE_20_HZ:    return imuMagRateText(20);
    case AK09916_MAG_DATARATE_50_HZ:    return imuMagRateText(50);
    case AK09916_MAG_DATARATE_100_HZ:   return imuMagRateText(100);
  }
  return imuMagRateText(-1);
}
