#pragma once

#include <Arduino.h>

// Optional local-only overrides. The real file is ignored by git.
#if defined(__has_include)
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#endif

#ifndef PARKING_WIFI_SSID
#define PARKING_WIFI_SSID ""
#endif
#ifndef PARKING_WIFI_PASSWORD
#define PARKING_WIFI_PASSWORD ""
#endif
#ifndef PARKING_MQTT_HOST
#define PARKING_MQTT_HOST ""
#endif
#ifndef PARKING_MQTT_PORT
#define PARKING_MQTT_PORT 1883
#endif
#ifndef PARKING_MQTT_TOKEN
#define PARKING_MQTT_TOKEN ""
#endif
#ifndef PARKING_DISABLE_RADIO
#define PARKING_DISABLE_RADIO 0
#endif
#ifndef PARKING_SIMULATE_RPC_FAILURE
#define PARKING_SIMULATE_RPC_FAILURE 0
#endif

namespace cfg {

// ESP32-S3 N16R8 pin assignment. Do not use GPIO26-37 (flash/PSRAM),
// GPIO43/44 (UART0), or the boot/USB pins listed in README.md.
constexpr uint8_t I2C_SDA_PIN = 8;
constexpr uint8_t I2C_SCL_PIN = 9;
constexpr uint32_t I2C_CLOCK_HZ = 50000;

constexpr uint8_t ULTRASONIC_TRIG_PIN = 4;
constexpr uint8_t ULTRASONIC_ECHO_PIN = 5;
constexpr uint8_t INFRARED_PIN = 6;
constexpr uint8_t PIR_PIN = 7;
constexpr bool INFRARED_INPUT_ENABLED = true;
constexpr bool PIR_INPUT_ENABLED = false;

constexpr uint8_t SERVO_PIN = 10;
constexpr uint8_t BUZZER_PIN = 11;
constexpr uint8_t LED_RED_PIN = 12;
constexpr uint8_t LED_YELLOW_PIN = 13;
constexpr uint8_t LED_GREEN_PIN = 14;
constexpr uint8_t ONBOARD_RGB_PIN = 48;

// LED module polarity is not known yet. Set to true for common cathode
// modules (HIGH turns the LED on), or false for common anode modules.
constexpr bool LED_ACTIVE_HIGH = true;

// The selected active buzzer module is low-level triggered.
constexpr bool BUZZER_ACTIVE_LOW = true;

// Most IR obstacle boards output LOW when an object is detected.
constexpr bool INFRARED_ACTIVE_LOW = true;
constexpr bool PIR_ACTIVE_HIGH = true;
constexpr uint32_t INFRARED_HOLD_MS = 2000;

constexpr uint32_t SERIAL_BAUD = 115200;
constexpr uint32_t SAMPLE_INTERVAL_MS = 200;
constexpr uint32_t ULTRASONIC_INTERVAL_MS = 500;
constexpr uint32_t JSON_INTERVAL_MS = 1000;
constexpr uint32_t CALIBRATION_MS = 10000;
constexpr uint32_t OCCUPY_CONFIRM_MS = 3000;
constexpr uint32_t FREE_CONFIRM_MS = 3000;
constexpr uint32_t DETECT_TO_FREE_MS = 1000;
constexpr uint32_t UNKNOWN_TIMEOUT_MS = 15000;
constexpr uint32_t SENSOR_RECOVERY_INTERVAL_MS = 5000;
constexpr uint32_t SENSOR_SETTLE_MS = 1000;

constexpr float MAGNETIC_DELTA_THRESHOLD_PERCENT = 30.0f;
constexpr float MAGNETIC_FILTER_ALPHA = 0.25f;
constexpr float MAGNETIC_BASELINE_ALPHA = 0.01f;

constexpr float ULTRASONIC_OCCUPIED_CM = 120.0f;
constexpr float ULTRASONIC_FREE_CM = 180.0f;
constexpr uint32_t ULTRASONIC_TIMEOUT_US = 30000;

constexpr float IMU_TILT_FAULT_DEG = 15.0f;
constexpr bool IMU_TILT_IS_FAULT = false;

constexpr uint8_t SERVO_CHANNEL = 0;
constexpr uint16_t SERVO_FREQUENCY_HZ = 50;
constexpr uint8_t SERVO_RESOLUTION_BITS = 14;
constexpr uint16_t SERVO_LOCK_US = 500;
constexpr uint16_t SERVO_UNLOCK_US = 2500;

constexpr uint16_t BUZZER_BEEP_MS = 120;
constexpr uint32_t STATE_LED_BLINK_MS = 500;

// M2 network defaults. Runtime values provisioned over BLE are stored in NVS
// and take precedence over these compile-time defaults.
constexpr char DEFAULT_WIFI_SSID[] = PARKING_WIFI_SSID;
constexpr char DEFAULT_WIFI_PASSWORD[] = PARKING_WIFI_PASSWORD;
constexpr char DEFAULT_MQTT_HOST[] = PARKING_MQTT_HOST;
constexpr uint16_t DEFAULT_MQTT_PORT = PARKING_MQTT_PORT;
constexpr char DEFAULT_MQTT_TOKEN[] = PARKING_MQTT_TOKEN;
constexpr char SPOT_CODE[] = "A-01";

constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t WIFI_RETRY_INTERVAL_MS = 10000;
constexpr uint32_t MQTT_RECONNECT_MIN_MS = 5000;
constexpr uint32_t MQTT_RECONNECT_MAX_MS = 60000;
constexpr uint32_t MQTT_SOCKET_TIMEOUT_MS = 2000;
constexpr uint16_t MQTT_BUFFER_SIZE = 1024;
constexpr uint16_t MQTT_KEEPALIVE_SECONDS = 60;
constexpr uint32_t MQTT_TELEMETRY_INTERVAL_MS = 30000;
constexpr uint32_t BLE_STATUS_INTERVAL_MS = 1000;
constexpr uint16_t BLE_PHONE_CHUNK_SIZE = 20;
// The supplied Android app queues each notification to its UI thread. 20 ms
// is fast enough for BLE but can be overwritten before the UI consumes it.
constexpr uint32_t BLE_PHONE_CHUNK_INTERVAL_MS = 100;
constexpr uint16_t BLE_PHONE_COMMAND_MAX_LENGTH = 256;

constexpr char MQTT_RPC_REQUEST_TOPIC[] =
    "v1/devices/me/rpc/request/+";
constexpr char MQTT_RPC_REQUEST_PREFIX[] =
    "v1/devices/me/rpc/request/";
constexpr uint32_t RPC_SUBSCRIBE_RETRY_MS = 5000;
constexpr uint32_t RPC_ACTION_TIME_MS = 1000;
constexpr uint32_t RPC_ACTION_TIMEOUT_MS = 3000;
constexpr uint8_t RPC_COMMAND_QUEUE_CAPACITY = 2;
constexpr uint8_t RPC_RESULT_QUEUE_CAPACITY = 2;
constexpr uint8_t RPC_RAW_MESSAGE_CAPACITY = 2;
constexpr uint16_t RPC_PAYLOAD_MAX_LENGTH = 256;
constexpr uint8_t RPC_COMMAND_ID_MAX_LENGTH = 64;
constexpr bool SIMULATE_RPC_FAILURE =
    PARKING_SIMULATE_RPC_FAILURE == 1;

constexpr char NTP_SERVER_PRIMARY[] = "pool.ntp.org";
constexpr char NTP_SERVER_SECONDARY[] = "time.nist.gov";
constexpr char TIMEZONE[] = "CST-8";

constexpr char BLE_DEVICE_PREFIX[] = "Parking-";
constexpr char BLE_SERVICE_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331914b";
constexpr char BLE_SSID_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c202";
constexpr char BLE_PASSWORD_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c203";
constexpr char BLE_APPLY_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c204";
constexpr char BLE_COMMAND_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c205";
constexpr char BLE_STATUS_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c206";
constexpr char BLE_MQTT_HOST_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c207";
constexpr char BLE_MQTT_PORT_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c208";
constexpr char BLE_MQTT_TOKEN_UUID[] =
    "4fafc201-1fb5-459e-8fcc-c5c9c331c209";
// Common Bluetooth-serial profile used by the supplied Android app.
constexpr char BLE_PHONE_SERVICE_UUID[] =
    "0000ffe0-0000-1000-8000-00805f9b34fb";
constexpr char BLE_PHONE_CHARACTERISTIC_UUID[] =
    "0000ffe1-0000-1000-8000-00805f9b34fb";

constexpr bool RADIO_ENABLED = PARKING_DISABLE_RADIO == 0;

}  // namespace cfg

