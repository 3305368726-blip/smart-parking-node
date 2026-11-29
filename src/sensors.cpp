#include "sensors.h"

#include <Wire.h>
#include <math.h>

#include "config.h"

namespace {

constexpr uint8_t HMC5883L_ADDRESS = 0x1E;
constexpr uint8_t HMC5883L_REG_CONFIG_A = 0x00;
constexpr uint8_t HMC5883L_REG_CONFIG_B = 0x01;
constexpr uint8_t HMC5883L_REG_MODE = 0x02;
constexpr uint8_t HMC5883L_REG_DATA_START = 0x03;
constexpr uint8_t HMC5883L_REG_STATUS = 0x09;
constexpr uint8_t HMC5883L_REG_ID_START = 0x0A;
constexpr float HMC5883L_GAIN_LSB_PER_GAUSS = 1090.0f;

constexpr uint8_t QMC5883P_ADDRESS = 0x2C;
constexpr uint8_t QMC5883P_REG_CHIP_ID = 0x00;
constexpr uint8_t QMC5883P_REG_DATA_START = 0x01;
constexpr uint8_t QMC5883P_REG_CONTROL_1 = 0x0A;
constexpr uint8_t QMC5883P_REG_CONTROL_2 = 0x0B;
constexpr uint8_t QMC5883P_CHIP_ID = 0x80;
constexpr float QMC5883P_LSB_PER_GAUSS_8G = 3750.0f;

constexpr uint8_t MPU6500_ADDRESS = 0x68;
constexpr uint8_t MPU6500_REG_SMPLRT_DIV = 0x19;
constexpr uint8_t MPU6500_REG_CONFIG = 0x1A;
constexpr uint8_t MPU6500_REG_GYRO_CONFIG = 0x1B;
constexpr uint8_t MPU6500_REG_ACCEL_CONFIG = 0x1C;
constexpr uint8_t MPU6500_REG_ACCEL_CONFIG_2 = 0x1D;
constexpr uint8_t MPU6500_REG_ACCEL_XOUT_H = 0x3B;
constexpr uint8_t MPU6500_REG_PWR_MGMT_1 = 0x6B;
constexpr uint8_t MPU6500_REG_WHO_AM_I = 0x75;
constexpr uint8_t MPU6500_WHO_AM_I_VALUE = 0x70;
constexpr float ACCEL_LSB_PER_G = 16384.0f;
constexpr float GYRO_LSB_PER_DPS = 131.0f;

int16_t readInt16Be(const uint8_t* data, size_t offset) {
  return static_cast<int16_t>((static_cast<uint16_t>(data[offset]) << 8) | data[offset + 1]);
}

int16_t readInt16Le(const uint8_t* data, size_t offset) {
  return static_cast<int16_t>((static_cast<uint16_t>(data[offset + 1]) << 8) |
                              data[offset]);
}

float clampFloat(float value, float minimum, float maximum) {
  if (value < minimum) {
    return minimum;
  }
  if (value > maximum) {
    return maximum;
  }
  return value;
}

}  // namespace

bool SensorManager::begin() {
  Wire.begin(cfg::I2C_SDA_PIN, cfg::I2C_SCL_PIN, cfg::I2C_CLOCK_HZ);

  pinMode(cfg::ULTRASONIC_TRIG_PIN, OUTPUT);
  digitalWrite(cfg::ULTRASONIC_TRIG_PIN, LOW);
  pinMode(cfg::ULTRASONIC_ECHO_PIN, INPUT);

  snapshot_.infraredEnabled = cfg::INFRARED_INPUT_ENABLED;
  snapshot_.pirEnabled = cfg::PIR_INPUT_ENABLED;
  if (cfg::INFRARED_INPUT_ENABLED) {
    pinMode(cfg::INFRARED_PIN, INPUT_PULLUP);
  }
  if (cfg::PIR_INPUT_ENABLED) {
    pinMode(cfg::PIR_PIN, INPUT_PULLUP);
  }

  scanI2CBus();
  const bool magnetometerStarted = beginMagnetometer();
  const bool imuStarted = beginImu();
  return magnetometerStarted && imuStarted;
}

bool SensorManager::reinitializeMagnetometer() {
  snapshot_.magnetometerOk = false;
  return beginMagnetometer();
}

bool SensorManager::reinitializeImu() {
  return beginImu();
}

bool SensorManager::restartI2CBus() {
  Wire.end();

  // Manually recover a bus held by a slave: release SDA, pulse SCL nine
  // times, then create a STOP condition before reinitializing the driver.
  pinMode(cfg::I2C_SDA_PIN, INPUT_PULLUP);
  pinMode(cfg::I2C_SCL_PIN, OUTPUT_OPEN_DRAIN);
  digitalWrite(cfg::I2C_SCL_PIN, HIGH);
  delayMicroseconds(5);
  for (uint8_t pulse = 0; pulse < 9; ++pulse) {
    digitalWrite(cfg::I2C_SCL_PIN, LOW);
    delayMicroseconds(5);
    digitalWrite(cfg::I2C_SCL_PIN, HIGH);
    delayMicroseconds(5);
  }
  pinMode(cfg::I2C_SDA_PIN, OUTPUT_OPEN_DRAIN);
  digitalWrite(cfg::I2C_SDA_PIN, LOW);
  delayMicroseconds(5);
  digitalWrite(cfg::I2C_SCL_PIN, HIGH);
  delayMicroseconds(5);
  digitalWrite(cfg::I2C_SDA_PIN, HIGH);
  delayMicroseconds(5);
  pinMode(cfg::I2C_SDA_PIN, INPUT_PULLUP);
  pinMode(cfg::I2C_SCL_PIN, INPUT_PULLUP);
  delay(5);

  const bool started =
      Wire.begin(cfg::I2C_SDA_PIN, cfg::I2C_SCL_PIN, cfg::I2C_CLOCK_HZ);
  snapshot_.magnetometerOk = false;
  snapshot_.imuOk = false;
  magnetometerReadFailures_ = 0;
  imuReadFailures_ = 0;
  return started;
}

void SensorManager::scanI2CBus() {
  Serial.print("{\"type\":\"i2c_scan\",\"addresses\":[");
  bool first = true;
  for (uint8_t address = 1; address < 127; ++address) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      if (!first) {
        Serial.print(",");
      }
      Serial.printf("\"0x%02X\"", address);
      first = false;
    }
  }
  Serial.println("]}");
}

SensorSnapshot SensorManager::poll(uint32_t nowMs) {
  snapshot_.sampledAtMs = nowMs;

  if (snapshot_.imuWhoAmI == MPU6500_WHO_AM_I_VALUE) {
    if (readImu()) {
      imuReadFailures_ = 0;
      snapshot_.imuOk = true;
    } else if (imuReadFailures_ < UINT8_MAX) {
      ++imuReadFailures_;
      if (imuReadFailures_ >= 3) {
        snapshot_.imuOk = false;
      }
    }
  }

  if (snapshot_.magnetometerType != MagnetometerType::None) {
    if (readMagnetometer()) {
      magnetometerReadFailures_ = 0;
      snapshot_.magnetometerOk = true;
    } else if (magnetometerReadFailures_ < UINT8_MAX) {
      ++magnetometerReadFailures_;
      if (magnetometerReadFailures_ >= 3) {
        snapshot_.magnetometerOk = false;
      }
    }
  }

  if (snapshot_.infraredEnabled) {
    const bool irLevel = digitalRead(cfg::INFRARED_PIN) == HIGH;
    snapshot_.infraredRawHigh = irLevel;
    const bool active = cfg::INFRARED_ACTIVE_LOW ? !irLevel : irLevel;
    if (active) {
      infraredHoldUntilMs_ = nowMs + cfg::INFRARED_HOLD_MS;
    }
    snapshot_.infraredDetected =
        active || static_cast<int32_t>(nowMs - infraredHoldUntilMs_) < 0;
  } else {
    snapshot_.infraredDetected = false;
    snapshot_.infraredRawHigh = true;
    infraredHoldUntilMs_ = 0;
  }

  if (snapshot_.pirEnabled) {
    const bool pirLevel = digitalRead(cfg::PIR_PIN) == HIGH;
    snapshot_.pirRawHigh = pirLevel;
    snapshot_.pirDetected = cfg::PIR_ACTIVE_HIGH ? pirLevel : !pirLevel;
  } else {
    snapshot_.pirDetected = false;
    snapshot_.pirRawHigh = false;
  }

  if (nowMs - lastUltrasonicMs_ >= cfg::ULTRASONIC_INTERVAL_MS) {
    lastUltrasonicMs_ = nowMs;
    snapshot_.ultrasonicOk = readUltrasonic();
  }

  return snapshot_;
}

bool SensorManager::writeRegister(uint8_t address, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  const uint8_t status = Wire.endTransmission();
  if (status != 0) {
    Serial.printf(
        "{\"type\":\"i2c_write_error\",\"address\":\"0x%02X\","
        "\"register\":\"0x%02X\",\"value\":%u,\"status\":%u}\n",
        address, reg, value, status);
    return false;
  }
  return true;
}

bool SensorManager::isDevicePresent(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool SensorManager::readRegisters(uint8_t address, uint8_t reg, uint8_t* data,
                                  size_t length) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  const uint8_t received = Wire.requestFrom(address, static_cast<uint8_t>(length));
  if (received != length) {
    return false;
  }

  for (size_t index = 0; index < length; ++index) {
    if (!Wire.available()) {
      return false;
    }
    data[index] = Wire.read();
  }
  return true;
}

bool SensorManager::beginMagnetometer() {
  snapshot_.magnetometerType = MagnetometerType::None;
  snapshot_.magnetometerChipId = 0;

  if (isDevicePresent(HMC5883L_ADDRESS) && beginHmc()) {
    return true;
  }

  if (isDevicePresent(QMC5883P_ADDRESS) && beginQmc()) {
    return true;
  }

  snapshot_.magnetometerOk = false;
  return false;
}

bool SensorManager::beginHmc() {
  uint8_t identity[3] = {0, 0, 0};
  if (!readRegisters(HMC5883L_ADDRESS, HMC5883L_REG_ID_START, identity,
                     sizeof(identity))) {
    snapshot_.magnetometerOk = false;
    return false;
  }

  const bool identityOk =
      identity[0] == 'H' && identity[1] == '4' && identity[2] == '3';
  const bool configured =
      writeRegister(HMC5883L_ADDRESS, HMC5883L_REG_CONFIG_A, 0x70) &&
      writeRegister(HMC5883L_ADDRESS, HMC5883L_REG_CONFIG_B, 0x20) &&
      writeRegister(HMC5883L_ADDRESS, HMC5883L_REG_MODE, 0x00);

  if (!identityOk || !configured) {
    snapshot_.magnetometerOk = false;
    return false;
  }

  snapshot_.magnetometerType = MagnetometerType::Hmc5883l;
  snapshot_.magnetometerChipId = 0x43;
  snapshot_.magnetometerOk = true;
  return true;
}

bool SensorManager::beginQmc() {
  uint8_t chipId = 0;
  if (!readRegisters(QMC5883P_ADDRESS, QMC5883P_REG_CHIP_ID, &chipId, 1) ||
      chipId != QMC5883P_CHIP_ID) {
    snapshot_.magnetometerChipId = chipId;
    snapshot_.magnetometerOk = false;
    return false;
  }

  // Adafruit's QMC5883P configuration: normal mode, 50Hz, OSR=4, DSR=2,
  // range=8G, set/reset on. The module does not produce data in continuous
  // mode with the older 0x07/0x08 combination.
  const bool configured =
      writeRegister(QMC5883P_ADDRESS, QMC5883P_REG_CONTROL_2, 0x08) &&
      writeRegister(QMC5883P_ADDRESS, QMC5883P_REG_CONTROL_1, 0x55);

  snapshot_.magnetometerType = MagnetometerType::Qmc5883p;
  snapshot_.magnetometerChipId = chipId;
  snapshot_.magnetometerOk = configured;
  return configured;
}

bool SensorManager::readMagnetometer() {
  switch (snapshot_.magnetometerType) {
    case MagnetometerType::Hmc5883l:
      return readHmc();
    case MagnetometerType::Qmc5883p:
      return readQmc();
    case MagnetometerType::None:
      return false;
  }
  return false;
}

bool SensorManager::readHmc() {
  uint8_t status = 0;
  if (!readRegisters(HMC5883L_ADDRESS, HMC5883L_REG_STATUS, &status, 1)) {
    return false;
  }

  uint8_t data[6] = {0};
  if (!readRegisters(HMC5883L_ADDRESS, HMC5883L_REG_DATA_START, data,
                     sizeof(data))) {
    return false;
  }

  snapshot_.magX = readInt16Be(data, 0);
  snapshot_.magZ = readInt16Be(data, 2);
  snapshot_.magY = readInt16Be(data, 4);
  snapshot_.magXGauss =
      static_cast<float>(snapshot_.magX) / HMC5883L_GAIN_LSB_PER_GAUSS;
  snapshot_.magYGauss =
      static_cast<float>(snapshot_.magY) / HMC5883L_GAIN_LSB_PER_GAUSS;
  snapshot_.magZGauss =
      static_cast<float>(snapshot_.magZ) / HMC5883L_GAIN_LSB_PER_GAUSS;
  return true;
}

bool SensorManager::readQmc() {
  uint8_t data[6] = {0};
  if (!readRegisters(QMC5883P_ADDRESS, QMC5883P_REG_DATA_START, data,
                     sizeof(data))) {
    return false;
  }

  snapshot_.magX = readInt16Le(data, 0);
  snapshot_.magY = readInt16Le(data, 2);
  snapshot_.magZ = readInt16Le(data, 4);
  snapshot_.magXGauss =
      static_cast<float>(snapshot_.magX) / QMC5883P_LSB_PER_GAUSS_8G;
  snapshot_.magYGauss =
      static_cast<float>(snapshot_.magY) / QMC5883P_LSB_PER_GAUSS_8G;
  snapshot_.magZGauss =
      static_cast<float>(snapshot_.magZ) / QMC5883P_LSB_PER_GAUSS_8G;
  return true;
}

bool SensorManager::beginImu() {
  uint8_t identity = 0;
  if (!readRegisters(MPU6500_ADDRESS, MPU6500_REG_WHO_AM_I, &identity, 1)) {
    snapshot_.imuOk = false;
    return false;
  }

  snapshot_.imuWhoAmI = identity;
  if (identity != MPU6500_WHO_AM_I_VALUE) {
    snapshot_.imuOk = false;
    return false;
  }

  // The MPU6500 is already reset at power-on. A second software reset can
  // leave this module unresponsive on the shared bus, so wake it directly.
  const bool configured =
      writeRegister(MPU6500_ADDRESS, MPU6500_REG_PWR_MGMT_1, 0x01) &&
      writeRegister(MPU6500_ADDRESS, MPU6500_REG_SMPLRT_DIV, 0x09) &&
      writeRegister(MPU6500_ADDRESS, MPU6500_REG_CONFIG, 0x03) &&
      writeRegister(MPU6500_ADDRESS, MPU6500_REG_GYRO_CONFIG, 0x00) &&
      writeRegister(MPU6500_ADDRESS, MPU6500_REG_ACCEL_CONFIG, 0x00) &&
      writeRegister(MPU6500_ADDRESS, MPU6500_REG_ACCEL_CONFIG_2, 0x03);

  snapshot_.imuOk = configured;
  haveGravityReference_ = false;
  return snapshot_.imuOk;
}

bool SensorManager::readImu() {
  uint8_t data[14] = {0};
  if (!readRegisters(MPU6500_ADDRESS, MPU6500_REG_ACCEL_XOUT_H, data,
                     sizeof(data))) {
    return false;
  }

  const int16_t accelX = readInt16Be(data, 0);
  const int16_t accelY = readInt16Be(data, 2);
  const int16_t accelZ = readInt16Be(data, 4);
  const int16_t gyroX = readInt16Be(data, 8);
  const int16_t gyroY = readInt16Be(data, 10);
  const int16_t gyroZ = readInt16Be(data, 12);

  snapshot_.accelXG = static_cast<float>(accelX) / ACCEL_LSB_PER_G;
  snapshot_.accelYG = static_cast<float>(accelY) / ACCEL_LSB_PER_G;
  snapshot_.accelZG = static_cast<float>(accelZ) / ACCEL_LSB_PER_G;
  snapshot_.gyroXDps = static_cast<float>(gyroX) / GYRO_LSB_PER_DPS;
  snapshot_.gyroYDps = static_cast<float>(gyroY) / GYRO_LSB_PER_DPS;
  snapshot_.gyroZDps = static_cast<float>(gyroZ) / GYRO_LSB_PER_DPS;

  const float norm =
      sqrt(snapshot_.accelXG * snapshot_.accelXG +
           snapshot_.accelYG * snapshot_.accelYG +
           snapshot_.accelZG * snapshot_.accelZG);
  if (norm < 0.2f) {
    return false;
  }

  const float current[3] = {
      snapshot_.accelXG / norm,
      snapshot_.accelYG / norm,
      snapshot_.accelZG / norm,
  };

  if (!haveGravityReference_) {
    for (size_t index = 0; index < 3; ++index) {
      gravityReference_[index] = current[index];
    }
    haveGravityReference_ = true;
    snapshot_.tiltDeg = 0.0f;
    return true;
  }

  const float dot = clampFloat(
      current[0] * gravityReference_[0] +
          current[1] * gravityReference_[1] +
          current[2] * gravityReference_[2],
      -1.0f, 1.0f);
  snapshot_.tiltDeg = acos(dot) * 57.2957795f;
  return true;
}

bool SensorManager::readUltrasonic() {
  digitalWrite(cfg::ULTRASONIC_TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(cfg::ULTRASONIC_TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(cfg::ULTRASONIC_TRIG_PIN, LOW);

  const unsigned long duration =
      pulseIn(cfg::ULTRASONIC_ECHO_PIN, HIGH, cfg::ULTRASONIC_TIMEOUT_US);

  if (duration == 0) {
    if (ultrasonicTimeouts_ < UINT8_MAX) {
      ++ultrasonicTimeouts_;
    }
    if (ultrasonicTimeouts_ >= 3) {
      snapshot_.distanceCm = -1.0f;
      return false;
    }
    return snapshot_.ultrasonicOk;
  }

  ultrasonicTimeouts_ = 0;
  snapshot_.distanceCm = static_cast<float>(duration) * 0.0343f / 2.0f;
  return true;
}

