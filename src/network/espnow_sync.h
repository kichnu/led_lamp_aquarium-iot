#ifndef ESPNOW_SYNC_H
#define ESPNOW_SYNC_H

#include <Arduino.h>

// ============================================================
// ESP-NOW between lamps (docs/ESPNOW_PLAN.md, RL90_HANDOFF.md §9.3–9.4).
// No master: heartbeat broadcast every 15 s (and right after a catalog/active/mode change),
// catalog hash differs → exchange of id + tombstone lists → each lamp fetches missing programs
// in chunks by itself. Time: a lamp without fresh NTP takes UTC from a lamp that has it.
// Mode sync: Night/Test/Auto and live Test Light values on all lamps online, last command wins.
// Frames: HMAC-SHA256 (16 B) keyed from the Wi-Fi password + counter against replays.
// Controller (touch panel, FT_CTRL_HB): may send set-on-all / mode / list + program requests, is not a lamp.
// FRAM error: heartbeat flag, but no library / mode / set-on-all sent to other lamps.
// Channel = Wi-Fi connection channel (single AP), modem sleep off (otherwise frames are lost).
// RX callback only queues; processing in updateEspNow() from loop() under LampLock.
// ============================================================

#define ESPNOW_MAX_PEERS 6

struct PeerInfo {
    uint8_t  mac[6];
    char     name[32];
    uint32_t ip;
    bool     online;            // heartbeat within the last 45 s
    uint32_t last_seen_s;
    uint64_t active_id;
    char     active_name[24];
    bool     active_orphan;
    uint8_t  mode;              // LampMode
    uint8_t  time_quality;      // 2 NTP, 1 RTC, 0 none
    bool     in_sync;           // same catalog hash
    uint8_t  prog_count;
    char     fw[12];
};

struct EspNowStatus {
    bool     enabled;           // group key derived, esp_now_init OK
    uint8_t  mac[6];
    uint8_t  channel;
    uint32_t catalog_hash;      // own catalog hash — GUI reloads the list when it changes
    uint8_t  fetch_queue;       // programs waiting to be fetched
    uint64_t fetching_id;       // 0 = no transfer
    uint64_t pending_activate;  // "set on all lamps" waiting for the program fetch
    uint32_t rx_ok, rx_bad;     // frames accepted / rejected (HMAC, replay, format)
    uint32_t tx_fail;
    bool     fram_blocked;      // FRAM error: library / mode / set-on-all not sent to other lamps
    uint8_t  ctrl_count;        // controllers (touch panel) known
    char     ctrl_name[32];     // most recently heard controller
    bool     ctrl_online;
    uint32_t ctrl_last_ms;
};

void initEspNow();              // after initWiFi() (WiFi.mode(STA))
void updateEspNow();            // in loop()

uint8_t espnowPeerCount();
bool    espnowPeer(uint8_t i, PeerInfo& out);
void    espnowStatus(EspNowStatus& out);

// A lamp online with this program active (name may be nullptr)
bool espnowActiveOnPeer(uint64_t id, char* name, size_t nameLen);

// "Set on all lamps": command to lamps online (acked, with retries).
// The caller activates locally. Returns the number of lamps the command was sent to.
uint8_t espnowActivateAll(uint64_t id);

// Mode sync: call after a local change of mode / Test Light values (light engine already updated).
// Sends the current mode (+ Test Light values) to all lamps online; Night uses each lamp's own preset.
// newSession: mode switch or "apply mode to all"; final: last slider value. Both → unicast with ACK
// and retries, otherwise one broadcast without ACK. Returns the number of lamps sent with ACK.
uint8_t espnowModeChanged(bool newSession, bool final);

#endif
