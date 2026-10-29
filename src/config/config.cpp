#include "config.h"
#include "core/logging.h"
#include "wifi_secret.h"

// Fallback Wi-Fi when FRAM holds no credentials — from ~/.secrets/iot.env via
// scripts/wifi_secret.py (generated header), never stored in the repo. Empty = no fallback.
const char* WIFI_SSID          = WIFI_FALLBACK_SSID;
const char* WIFI_PASSWORD      = WIFI_FALLBACK_PASSWORD;
const char* ADMIN_PASSWORD_HASH = nullptr;
const char* DEVICE_ID          = "UNCONFIGURED_DEVICE";
const IPAddress TRUSTED_PROXY_IP(10, 99, 0, 1);

