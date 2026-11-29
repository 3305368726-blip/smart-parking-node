#include <Arduino.h>
#include <Wire.h>

namespace {

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint8_t MPU6500_ADDRESS = 0x68;
constexpr uint8_t QMC5883P_ADDRESS = 0x2C;

void scanBus() {
  Serial.print("{\"probe\":\"scan\",\"addresses\":[");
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

bool readRegisters(uint8_t address, uint8_t reg, uint8_t* data, size_t length) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  const uint8_t pointerStatus = Wire.endTransmission(false);
  const uint8_t received =
      pointerStatus == 0 ? Wire.requestFrom(address, static_cast<uint8_t>(length))
                         : 0;
  if (pointerStatus != 0 || received != length) {
    Serial.printf(
        "{\"probe\":\"read_fail\",\"address\":\"0x%02X\","
        "\"register\":\"0x%02X\",\"pointer_status\":%u,"
        "\"received\":%u}\n",
        address, reg, pointerStatus, received);
    return false;
  }
  for (size_t i = 0; i < length; ++i) {
    data[i] = Wire.read();
  }
  return true;
}

bool writeRegister(uint8_t address, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  const uint8_t status = Wire.endTransmission();
  Serial.printf(
      "{\"probe\":\"write\",\"address\":\"0x%02X\",\"register\":\"0x%02X\","
      "\"value\":%u,\"status\":%u}\n",
      address, reg, value, status);
  return status == 0;
}

void readSensors() {
  uint8_t whoAmI = 0;
  if (readRegisters(MPU6500_ADDRESS, 0x75, &whoAmI, 1)) {
    Serial.printf("{\"probe\":\"mpu_who_am_i\",\"value\":%u}\n", whoAmI);
  }

  uint8_t qmcStatus = 0;
  if (readRegisters(QMC5883P_ADDRESS, 0x09, &qmcStatus, 1)) {
    Serial.printf("{\"probe\":\"qmc_status\",\"value\":%u}\n", qmcStatus);
  }
}

void dumpQmc() {
  uint8_t control[2] = {0, 0};
  if (readRegisters(QMC5883P_ADDRESS, 0x0A, control, 2)) {
    Serial.printf(
        "{\"probe\":\"qmc_control\",\"c1\":%u,\"c2\":%u}\n",
        control[0], control[1]);
  }
  uint8_t data[6] = {0, 0, 0, 0, 0, 0};
  if (readRegisters(QMC5883P_ADDRESS, 0x01, data, sizeof(data))) {
    Serial.printf(
        "{\"probe\":\"qmc_data\",\"bytes\":[%u,%u,%u,%u,%u,%u]}\n",
        data[0], data[1], data[2], data[3], data[4], data[5]);
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin(SDA_PIN, SCL_PIN, 100000);
  delay(100);
  Serial.println("{\"probe\":\"boot\",\"i2c_hz\":100000}");
}

void loop() {
  static uint8_t cycle = 0;
  ++cycle;

  Serial.printf("{\"probe\":\"cycle\",\"n\":%u}\n", cycle);
  scanBus();
  readSensors();
  dumpQmc();

  if (cycle == 3) {
    Serial.println("{\"probe\":\"apply_config\"}");
    writeRegister(MPU6500_ADDRESS, 0x6B, 0x01);
    writeRegister(QMC5883P_ADDRESS, 0x0B, 0x08);
    writeRegister(QMC5883P_ADDRESS, 0x0A, 0x55);
    dumpQmc();
    scanBus();
    const uint16_t waits[] = {10, 50, 100, 250, 500, 1000};
    for (uint16_t waitMs : waits) {
      delay(waitMs);
      Serial.printf("{\"probe\":\"after_wait\",\"ms\":%u}\n", waitMs);
      readSensors();
    }
  }

  delay(1000);
}
