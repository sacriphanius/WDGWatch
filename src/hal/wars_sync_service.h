#pragma once
#include <Arduino.h>

struct WarsProfileData {
    bool valid = false;
    char username[32] = "";
    char gang[32] = "";
    int rank = 0;
    int level = 1;
    char level_title[32] = "";
    uint32_t xp = 0;
    int badges_count = 0;
    char badges_str[128] = "";
};

struct WarsSyncStats {
    int wifi_count = 0;
    int ble_count = 0;
    int mesh_count = 0;
    int aircraft_count = 0;
    int imported = 0;
    int duplicates = 0;
    bool success = false;
    char message[128] = "";
};

bool wars_sync_has_key(void);
bool wars_sync_read_key(char* out_key, size_t max_len);
bool wars_sync_read_wifi_config(char* out_ssid, size_t ssid_len, char* out_pass, size_t pass_len);

bool wars_sync_connect_wifi(const char* ssid, const char* pass, int timeout_sec = 12);
void wars_sync_disconnect_wifi(void);

// Universal SD logging functions with deduplication (/wdgwars/*.csv)
void wars_sync_log_wifi(const char* bssid, const char* ssid, const char* auth, int channel, int rssi);
void wars_sync_log_ble(const char* mac, const char* name, int rssi);
void wars_sync_log_mesh(const char* node_id, const char* name, const char* node_type, int rssi);
void wars_sync_log_aircraft(const char* icao, const char* callsign, double lat, double lon, int alt_ft, int speed_kt, int heading);
void wars_sync_log_all_recon(void);

// Reset/clear SD logs after successful upload
void wars_sync_reset_sd_logs(void);

WarsSyncStats wars_sync_upload_data(void (*status_cb)(const char* msg));
WarsProfileData wars_sync_fetch_profile(void);
