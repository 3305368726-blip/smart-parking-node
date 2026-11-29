#pragma once

// Copy this file to include/secrets.h for local compile-time defaults.
// The real secrets.h is ignored by git. BLE-provisioned values stored in NVS
// override these defaults at runtime.
#define PARKING_WIFI_SSID "your-2.4g-ssid"
#define PARKING_WIFI_PASSWORD "your-wifi-password"
#define PARKING_MQTT_HOST "thingsboard-host-or-ip"
#define PARKING_MQTT_PORT 1883
#define PARKING_MQTT_TOKEN "thingsboard-device-access-token"
