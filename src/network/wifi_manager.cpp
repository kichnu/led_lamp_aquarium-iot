

#include "wifi_manager.h"
#include "../config/config.h"
#include "../core/logging.h"
#include <WiFi.h>
#include "../config/credentials_manager.h"

unsigned long lastReconnectAttempt = 0;
const unsigned long RECONNECT_INTERVAL = 30000; // 30 seconds

void initWiFi() {
    WiFi.mode(WIFI_STA);
    
    // Use dynamic credentials
    const char* ssid = getWiFiSSID();
    const char* password = getWiFiPassword();
    
    if (ssid[0] == '\0') {
        // No FRAM credentials and no build-time fallback — STA mode stays for ESP-NOW
        LOG_WARNING("WiFi: no credentials (FRAM empty, no fallback) — use provisioning");
        return;
    }
    LOG_INFO("Connecting to WiFi: %s", ssid);
    if (!areCredentialsLoaded()) LOG_WARNING("WiFi: using build-time FALLBACK credentials (no FRAM credentials)");
    
    // Bez czekania na połączenie (termostat czekał do 25 s) — lampa ma świecić wg
    // programu od razu po starcie, także bez sieci. Wynik logowany w updateWiFi().
    WiFi.begin(ssid, password);
    lastReconnectAttempt = millis();
}

void updateWiFi() {
    static bool wasConnected = false;
    bool connected = WiFi.status() == WL_CONNECTED;
    if (connected != wasConnected) {
        wasConnected = connected;
        if (connected) LOG_INFO("WiFi connected - IP: %s", WiFi.localIP().toString().c_str());
        else LOG_WARNING("WiFi disconnected");
    }
    if (!connected && getWiFiSSID()[0] != '\0') {
        unsigned long now = millis();
        if (now - lastReconnectAttempt > RECONNECT_INTERVAL) {
            LOG_WARNING("WiFi reconnecting...");
            
            // Use dynamic credentials for reconnection
            WiFi.begin(getWiFiSSID(), getWiFiPassword());
            lastReconnectAttempt = now;
        }
    }
}

bool isWiFiConnected() {
    return WiFi.status() == WL_CONNECTED;
}

String getWiFiStatus() {
    switch (WiFi.status()) {
        case WL_CONNECTED: return "Connected";
        case WL_NO_SSID_AVAIL: return "SSID not found";
        case WL_CONNECT_FAILED: return "Connection failed";
        case WL_CONNECTION_LOST: return "Connection lost";
        case WL_DISCONNECTED: return "Disconnected";
        default: return "Unknown";
    }
}

IPAddress getLocalIP() {
    return WiFi.localIP();
}
