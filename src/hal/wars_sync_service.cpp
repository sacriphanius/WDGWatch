#include "wars_sync_service.h"
#include <SD.h>
#include <FS.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <NimBLEDevice.h>
#include <ArduinoJson.h>
#include <set>
#include <mbedtls/md.h>
#include <mbedtls/base64.h>
#include "recon_service.h"
#include "time_sync.h"

static char cached_api_key[65] = "";
static char cached_wifi_ssid[33] = "";
static char cached_wifi_pass[64] = "";

static String clean_string(const String& s) {
    String res = s;
    res.trim();
    if (res.endsWith("\r")) res.remove(res.length() - 1);
    return res;
}

static String map_auth(const String& raw_auth) {
    String a = raw_auth;
    a.toUpperCase();
    if (a.indexOf("WPA3") >= 0 || a.indexOf("SAE") >= 0) return "WPA3";
    if (a.indexOf("WPA2") >= 0) return "WPA2";
    if (a.indexOf("WPA") >= 0) return "WPA";
    if (a.indexOf("WEP") >= 0) return "WEP";
    return "OPEN";
}

// ---------------------------------------------------------------------
// HMAC-SHA256 & Base64 Payload Signing for wdgwars.pl
// ---------------------------------------------------------------------

static String calc_base64(const String& input) {
    size_t out_len = 0;
    mbedtls_base64_encode(nullptr, 0, &out_len, (const unsigned char*)input.c_str(), input.length());
    char* b64_buf = (char*)malloc(out_len + 1);
    if (!b64_buf) return "";
    mbedtls_base64_encode((unsigned char*)b64_buf, out_len, &out_len, (const unsigned char*)input.c_str(), input.length());
    b64_buf[out_len] = '\0';
    String res = String(b64_buf);
    free(b64_buf);
    return res;
}

static String calc_hmac_sha256(const String& key, const String& msg) {
    uint8_t hmac_res[32];
    mbedtls_md_context_t ctx;
    mbedtls_md_type_t md_type = MBEDTLS_MD_SHA256;

    mbedtls_md_init(&ctx);
    mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(md_type), 1);
    mbedtls_md_hmac_starts(&ctx, (const unsigned char*)key.c_str(), key.length());
    mbedtls_md_hmac_update(&ctx, (const unsigned char*)msg.c_str(), msg.length());
    mbedtls_md_hmac_finish(&ctx, hmac_res);
    mbedtls_md_free(&ctx);

    char hex_out[65];
    for (int i = 0; i < 32; i++) {
        snprintf(hex_out + (i * 2), 3, "%02x", hmac_res[i]);
    }
    hex_out[64] = '\0';
    return String(hex_out);
}

static String generate_nonce(void) {
    char nonce[17];
    snprintf(nonce, sizeof(nonce), "%08x%08x", (uint32_t)esp_random(), (uint32_t)esp_random());
    return String(nonce);
}

bool wars_sync_has_key(void) {
    char key[65];
    return wars_sync_read_key(key, sizeof(key));
}

bool wars_sync_read_key(char* out_key, size_t max_len) {
    if (!out_key || max_len < 16) return false;
    if (strlen(cached_api_key) >= 16) {
        strncpy(out_key, cached_api_key, max_len - 1);
        out_key[max_len - 1] = '\0';
        return true;
    }

    if (SD.cardType() == CARD_NONE) return false;

    const char* paths[] = {
        "/wdgwars/key.txt",
        "/wdgwars/config.txt",
        "/wdgwars.cfg"
    };

    for (const char* path : paths) {
        if (SD.exists(path)) {
            File f = SD.open(path, FILE_READ);
            if (f) {
                while (f.available()) {
                    String line = clean_string(f.readStringUntil('\n'));
                    if (line.startsWith("#") || line.length() == 0) continue;
                    if (line.startsWith("key=")) {
                        line = line.substring(4);
                        line.trim();
                    }
                    if (line.length() >= 16) {
                        strncpy(cached_api_key, line.c_str(), sizeof(cached_api_key) - 1);
                        strncpy(out_key, cached_api_key, max_len - 1);
                        out_key[max_len - 1] = '\0';
                        f.close();
                        return true;
                    }
                }
                f.close();
            }
        }
    }
    return false;
}

bool wars_sync_read_wifi_config(char* out_ssid, size_t ssid_len, char* out_pass, size_t pass_len) {
    if (!out_ssid || ssid_len < 2) return false;
    out_ssid[0] = '\0';
    if (out_pass && pass_len > 0) out_pass[0] = '\0';

    if (strlen(cached_wifi_ssid) > 0) {
        strncpy(out_ssid, cached_wifi_ssid, ssid_len - 1);
        if (out_pass && pass_len > 0) strncpy(out_pass, cached_wifi_pass, pass_len - 1);
        return true;
    }

    if (SD.cardType() == CARD_NONE) return false;

    const char* paths[] = {
        "/wdgwars/wifi.txt",
        "/wdgwars/config.txt",
        "/wdgwars.cfg"
    };

    for (const char* path : paths) {
        if (SD.exists(path)) {
            File f = SD.open(path, FILE_READ);
            if (f) {
                String line1 = "", line2 = "";
                while (f.available()) {
                    String l = clean_string(f.readStringUntil('\n'));
                    if (l.startsWith("#") || l.length() == 0) continue;

                    if (l.startsWith("ssid=")) {
                        line1 = l.substring(5);
                    } else if (l.startsWith("pass=")) {
                        line2 = l.substring(5);
                    } else if (l.indexOf(',') > 0 && line1.length() == 0) {
                        int idx = l.indexOf(',');
                        line1 = l.substring(0, idx);
                        line2 = l.substring(idx + 1);
                    } else if (line1.length() == 0) {
                        line1 = l;
                    } else if (line2.length() == 0) {
                        line2 = l;
                    }
                }
                f.close();

                line1.trim();
                line2.trim();
                if (line1.length() > 0) {
                    strncpy(cached_wifi_ssid, line1.c_str(), sizeof(cached_wifi_ssid) - 1);
                    strncpy(cached_wifi_pass, line2.c_str(), sizeof(cached_wifi_pass) - 1);

                    strncpy(out_ssid, cached_wifi_ssid, ssid_len - 1);
                    if (out_pass && pass_len > 0) strncpy(out_pass, cached_wifi_pass, pass_len - 1);
                    return true;
                }
            }
        }
    }
    return false;
}

#include "../web/web_server.h"

bool wars_sync_connect_wifi(const char* ssid, const char* pass, int timeout_sec) {
    if (web_server_is_active()) {
        web_server_stop();
        delay(150);
    }

    // 0. Stop all background RF/RECON scans to free internal DRAM for MbedTLS SSL
    recon_safe_stop_all();
    Serial.printf("[WARS_SYNC] DRAM Free: %u bytes, Max alloc chunk: %u bytes\n", 
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());

    WiFi.disconnect(true, true);
    delay(100);

    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
        return true;
    }

    bool ble_was_adv = false;
    if (NimBLEDevice::isInitialized() && NimBLEDevice::getAdvertising()->isAdvertising()) {
        NimBLEDevice::getAdvertising()->stop();
        ble_was_adv = true;
    }

    WiFi.mode(WIFI_STA);
    delay(150);

    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
        if (ble_was_adv && NimBLEDevice::isInitialized()) {
            NimBLEDevice::getAdvertising()->start();
        }
        return true;
    }

    char cfg_ssid[33] = "";
    char cfg_pass[64] = "";

    // 1. Try SD Card config if available
    if ((!ssid || strlen(ssid) == 0) && wars_sync_read_wifi_config(cfg_ssid, sizeof(cfg_ssid), cfg_pass, sizeof(cfg_pass))) {
        ssid = cfg_ssid;
        pass = cfg_pass;
    }

    if (ssid && strlen(ssid) > 0) {
        WiFi.begin(ssid, pass);
    } else {
        // 2. Search saved networks from watch time_sync / NVS
        time_sync_load_networks();
        int saved_cnt = time_sync_get_saved_network_count();

        // Quick check if last auto-connect succeeds
        WiFi.begin();
        uint32_t q_start = millis();
        while ((WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) && (millis() - q_start < 4000)) {
            delay(150);
        }

        if ((WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) && saved_cnt > 0) {
            for (int i = 0; i < saved_cnt; i++) {
                String s_ssid, s_pwd;
                bool s_hid;
                if (time_sync_get_saved_network(i, s_ssid, s_pwd, s_hid) && s_ssid.length() > 0) {
                    WiFi.disconnect(false);
                    delay(50);
                    if (s_hid) {
                        WiFi.begin(s_ssid.c_str(), s_pwd.c_str(), 0, nullptr, true);
                    } else {
                        WiFi.begin(s_ssid.c_str(), s_pwd.c_str());
                    }

                    uint32_t try_start = millis();
                    while ((WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) && (millis() - try_start < 6000)) {
                        delay(150);
                    }

                    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
                        break;
                    }
                }
            }
        }
    }

    uint32_t start = millis();
    int wait_limit = timeout_sec > 0 ? timeout_sec * 1000 : 15000;
    while ((WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) && (millis() - start < (uint32_t)wait_limit)) {
        delay(200);
    }

    bool success = (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0));

    if (ble_was_adv && NimBLEDevice::isInitialized()) {
        NimBLEDevice::getAdvertising()->start();
    }

    return success;
}

void wars_sync_disconnect_wifi(void) {
    WiFi.disconnect(false);
    WiFi.mode(WIFI_OFF);
}

// ---------------------------------------------------------------------
// Universal Deduplicated SD Card Logging (/wdgwars/*.csv)
// ---------------------------------------------------------------------

void wars_sync_log_wifi(const char* bssid, const char* ssid, const char* auth, int channel, int rssi) {
    if (SD.cardType() == CARD_NONE || !bssid || strlen(bssid) == 0) return;
    if (!SD.exists("/wdgwars")) SD.mkdir("/wdgwars");

    const char* path = "/wdgwars/wardriving.csv";
    bool is_new = !SD.exists(path);

    std::set<String> existing;
    if (!is_new) {
        File rf = SD.open(path, FILE_READ);
        if (rf) {
            while (rf.available()) {
                String line = clean_string(rf.readStringUntil('\n'));
                if (line.length() > 8 && !line.startsWith("MAC")) {
                    int comma = line.indexOf(',');
                    if (comma > 0) {
                        String mac = line.substring(0, comma);
                        mac.toUpperCase();
                        existing.insert(mac);
                    }
                }
            }
            rf.close();
        }
    }

    String key = String(bssid);
    key.toUpperCase();
    if (existing.find(key) != existing.end()) return;

    File wf = SD.open(path, FILE_APPEND);
    if (wf) {
        if (is_new) wf.println("MAC,SSID,AuthMode,Channel,RSSI");
        wf.printf("%s,%s,%s,%d,%d\n", bssid, ssid ? ssid : "", auth ? auth : "OPEN", channel, rssi);
        wf.close();
    }
}

void wars_sync_log_ble(const char* mac, const char* name, int rssi) {
    if (SD.cardType() == CARD_NONE || !mac || strlen(mac) == 0) return;
    if (!SD.exists("/wdgwars")) SD.mkdir("/wdgwars");

    const char* path = "/wdgwars/ble.csv";
    bool is_new = !SD.exists(path);

    std::set<String> existing;
    if (!is_new) {
        File rf = SD.open(path, FILE_READ);
        if (rf) {
            while (rf.available()) {
                String line = clean_string(rf.readStringUntil('\n'));
                if (line.length() > 8 && !line.startsWith("MAC")) {
                    int comma = line.indexOf(',');
                    if (comma > 0) {
                        String m = line.substring(0, comma);
                        m.toUpperCase();
                        existing.insert(m);
                    }
                }
            }
            rf.close();
        }
    }

    String key = String(mac);
    key.toUpperCase();
    if (existing.find(key) != existing.end()) return;

    File wf = SD.open(path, FILE_APPEND);
    if (wf) {
        if (is_new) wf.println("MAC,Name,RSSI");
        wf.printf("%s,%s,%d\n", mac, name ? name : "", rssi);
        wf.close();
    }
}

void wars_sync_log_mesh(const char* node_id, const char* name, const char* node_type, int rssi) {
    if (SD.cardType() == CARD_NONE || !node_id || strlen(node_id) == 0) return;
    if (!SD.exists("/wdgwars")) SD.mkdir("/wdgwars");

    const char* path = "/wdgwars/mesh.csv";
    bool is_new = !SD.exists(path);

    std::set<String> existing;
    if (!is_new) {
        File rf = SD.open(path, FILE_READ);
        if (rf) {
            while (rf.available()) {
                String line = clean_string(rf.readStringUntil('\n'));
                if (line.length() > 8 && !line.startsWith("NodeID")) {
                    int comma = line.indexOf(',');
                    if (comma > 0) {
                        String nid = line.substring(0, comma);
                        nid.toUpperCase();
                        existing.insert(nid);
                    }
                }
            }
            rf.close();
        }
    }

    String key = String(node_id);
    key.toUpperCase();
    if (existing.find(key) != existing.end()) return;

    File wf = SD.open(path, FILE_APPEND);
    if (wf) {
        if (is_new) wf.println("NodeID,Name,NodeType,RSSI");
        wf.printf("%s,%s,%s,%d\n", node_id, name ? name : "", node_type ? node_type : "MESHCORE", rssi);
        wf.close();
    }
}

void wars_sync_log_aircraft(const char* icao, const char* callsign, double lat, double lon, int alt_ft, int speed_kt, int heading) {
    if (SD.cardType() == CARD_NONE || !icao || strlen(icao) == 0) return;
    if (!SD.exists("/wdgwars")) SD.mkdir("/wdgwars");

    const char* path = "/wdgwars/aircraft.csv";
    bool is_new = !SD.exists(path);

    std::set<String> existing;
    if (!is_new) {
        File rf = SD.open(path, FILE_READ);
        if (rf) {
            while (rf.available()) {
                String line = clean_string(rf.readStringUntil('\n'));
                if (line.length() > 4 && !line.startsWith("Timestamp")) {
                    int comma1 = line.indexOf(',');
                    if (comma1 > 0) {
                        int comma2 = line.indexOf(',', comma1 + 1);
                        if (comma2 > 0) {
                            String code = line.substring(comma1 + 1, comma2);
                            code.toUpperCase();
                            existing.insert(code);
                        }
                    }
                }
            }
            rf.close();
        }
    }

    String key = String(icao);
    key.toUpperCase();

    if (existing.find(key) == existing.end()) {
        File wf = SD.open(path, FILE_APPEND);
        if (wf) {
            if (is_new) {
                wf.println("Timestamp,ICAO,Callsign,Lat,Lon,Alt_FT,Speed_KT,Heading");
            }
            char time_str[32];
            struct tm timeinfo;
            if (getLocalTime(&timeinfo, 0)) {
                strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", &timeinfo);
            } else {
                snprintf(time_str, sizeof(time_str), "2026-08-26 12:00:00");
            }

            char line_buf[192];
            snprintf(line_buf, sizeof(line_buf), "%s,%s,%s,%.6f,%.6f,%d,%d,%d",
                     time_str, key.c_str(), (callsign && strlen(callsign) > 0) ? callsign : "N/A",
                     lat, lon, alt_ft, speed_kt, heading);
            wf.println(line_buf);
            wf.close();
        }
    }
}

void wars_sync_log_all_recon(void) {
    // Flush active Wi-Fi scan results
    int w_cnt = recon_wifi_count();
    for (int i = 0; i < w_cnt; i++) {
        const ReconWiFi* w = recon_get_wifi(i);
        if (w && strlen(w->bssid) > 0) {
            wars_sync_log_wifi(w->bssid, w->ssid, w->auth, w->channel, w->rssi);
        }
    }

    // Flush active BLE & Mesh scan results
    int b_cnt = recon_ble_count();
    for (int i = 0; i < b_cnt; i++) {
        const BleDevice* b = recon_get_ble(i);
        if (b && strlen(b->mac) > 0) {
            if (b->is_meshcore || b->is_meshtastic) {
                const char* type = b->is_meshcore ? "MESHCORE" : "MESHTASTIC";
                wars_sync_log_mesh(b->mac, b->name, type, b->rssi);
            } else {
                wars_sync_log_ble(b->mac, b->name, b->rssi);
            }
        }
    }
}

// Reset/wipe SD logs after successful upload to keep SD card clean
void wars_sync_reset_sd_logs(void) {
    if (SD.cardType() == CARD_NONE) return;

    File f1 = SD.open("/wdgwars/wardriving.csv", FILE_WRITE);
    if (f1) {
        f1.println("MAC,SSID,AuthMode,Channel,RSSI");
        f1.close();
    }

    File f2 = SD.open("/wdgwars/ble.csv", FILE_WRITE);
    if (f2) {
        f2.println("MAC,Name,RSSI");
        f2.close();
    }

    File f3 = SD.open("/wdgwars/mesh.csv", FILE_WRITE);
    if (f3) {
        f3.println("NodeID,Name,NodeType,RSSI");
        f3.close();
    }

    File f4 = SD.open("/wdgwars/aircraft.csv", FILE_WRITE);
    if (f4) {
        f4.println("Timestamp,ICAO,Callsign,Lat,Lon,Alt_FT,Speed_KT,Heading");
        f4.close();
    }
}

WarsSyncStats wars_sync_upload_data(void (*status_cb)(const char* msg)) {
    WarsSyncStats stats;
    char api_key[65] = "";
    if (!wars_sync_read_key(api_key, sizeof(api_key))) {
        stats.success = false;
        strncpy(stats.message, "API Key not found in /wdgwars/key.txt", sizeof(stats.message) - 1);
        return stats;
    }

    // 1. Flush active RECON scan memory to SD card CSV files with deduplication
    wars_sync_log_all_recon();

    if (status_cb) status_cb("Reading SD Card logs (/wdgwars/*.csv)...");

    String signed_payload = "";

    // Scope block to free JsonDocument and std::set heap memory before starting SSL network connection
    {
        JsonDocument inner_doc;
        JsonArray nets = inner_doc["networks"].to<JsonArray>();
        JsonArray ble_arr = inner_doc["ble_devices"].to<JsonArray>();
        JsonArray mesh_arr = inner_doc["meshcore_nodes"].to<JsonArray>();
        JsonArray aircraft_arr = inner_doc["aircraft"].to<JsonArray>();

        std::set<String> bssid_set;
        std::set<String> ble_set;
        std::set<String> mesh_set;

        // Read /wdgwars/wardriving.csv
        if (SD.cardType() != CARD_NONE && SD.exists("/wdgwars/wardriving.csv")) {
            File f = SD.open("/wdgwars/wardriving.csv", FILE_READ);
            if (f) {
                while (f.available()) {
                    String line = clean_string(f.readStringUntil('\n'));
                    if (line.length() > 8 && !line.startsWith("MAC")) {
                        int i1 = line.indexOf(',');
                        if (i1 > 0) {
                            String bssid = line.substring(0, i1);
                            String key = bssid;
                            key.toUpperCase();

                            if (bssid_set.find(key) == bssid_set.end()) {
                                bssid_set.insert(key);
                                JsonObject n = nets.add<JsonObject>();
                                n["bssid"] = bssid;

                                String raw_ssid = "";
                                String raw_auth = "OPEN";
                                int chan = 1;
                                int rssi_val = -70;

                                int i2 = line.indexOf(',', i1 + 1);
                                if (i2 > 0) raw_ssid = line.substring(i1 + 1, i2);

                                int i3 = line.indexOf(',', i2 + 1);
                                if (i3 > 0) raw_auth = line.substring(i2 + 1, i3);

                                int i4 = line.indexOf(',', i3 + 1);
                                if (i4 > 0) chan = line.substring(i3 + 1, i4).toInt();

                                int i5 = line.indexOf(',', i4 + 1);
                                if (i5 > 0) rssi_val = line.substring(i4 + 1).toInt();

                                n["ssid"] = raw_ssid;
                                n["auth"] = map_auth(raw_auth);
                                n["channel"] = chan > 0 ? chan : 1;
                                n["rssi"] = rssi_val;

                                stats.wifi_count++;
                            }
                        }
                    }
                }
                f.close();
            }
        }

        // Read /wdgwars/ble.csv
        if (SD.cardType() != CARD_NONE && SD.exists("/wdgwars/ble.csv")) {
            File f = SD.open("/wdgwars/ble.csv", FILE_READ);
            if (f) {
                while (f.available()) {
                    String line = clean_string(f.readStringUntil('\n'));
                    if (line.length() > 6 && !line.startsWith("MAC")) {
                        int i1 = line.indexOf(',');
                        if (i1 > 0) {
                            String mac = line.substring(0, i1);
                            String key = mac;
                            key.toUpperCase();

                            if (ble_set.find(key) == ble_set.end()) {
                                ble_set.insert(key);
                                JsonObject b = ble_arr.add<JsonObject>();
                                b["mac"] = mac;

                                int i2 = line.indexOf(',', i1 + 1);
                                if (i2 > 0) b["name"] = line.substring(i1 + 1, i2);

                                int i3 = line.indexOf(',', i2 + 1);
                                if (i3 > 0) b["rssi"] = line.substring(i2 + 1).toInt();

                                stats.ble_count++;
                            }
                        }
                    }
                }
                f.close();
            }
        }

        // Read /wdgwars/mesh.csv
        if (SD.cardType() != CARD_NONE && SD.exists("/wdgwars/mesh.csv")) {
            File f = SD.open("/wdgwars/mesh.csv", FILE_READ);
            if (f) {
                while (f.available()) {
                    String line = clean_string(f.readStringUntil('\n'));
                    if (line.length() > 6 && !line.startsWith("NodeID")) {
                        int i1 = line.indexOf(',');
                        if (i1 > 0) {
                            String nid = line.substring(0, i1);
                            String key = nid;
                            key.toUpperCase();

                            if (mesh_set.find(key) == mesh_set.end()) {
                                mesh_set.insert(key);
                                JsonObject m = mesh_arr.add<JsonObject>();
                                m["node_id"] = nid;

                                int i2 = line.indexOf(',', i1 + 1);
                                if (i2 > 0) m["name"] = line.substring(i1 + 1, i2);

                                int i3 = line.indexOf(',', i2 + 1);
                                if (i3 > 0) m["node_type"] = line.substring(i2 + 1, i3);

                                int i4 = line.indexOf(',', i3 + 1);
                                if (i4 > 0) m["rssi"] = line.substring(i3 + 1).toInt();

                                stats.mesh_count++;
                            }
                        }
                    }
                }
                f.close();
            }
        }

        // Read /wdgwars/aircraft.csv
        std::set<String> aircraft_set;
        if (SD.cardType() != CARD_NONE && SD.exists("/wdgwars/aircraft.csv")) {
            File f = SD.open("/wdgwars/aircraft.csv", FILE_READ);
            if (f) {
                while (f.available()) {
                    String line = clean_string(f.readStringUntil('\n'));
                    if (line.length() > 6 && !line.startsWith("Timestamp")) {
                        int i1 = line.indexOf(',');
                        if (i1 > 0) {
                            String timestamp = line.substring(0, i1);
                            int i2 = line.indexOf(',', i1 + 1);
                            if (i2 > 0) {
                                String icao = line.substring(i1 + 1, i2);
                                String key = icao;
                                key.toUpperCase();

                                if (aircraft_set.find(key) == aircraft_set.end()) {
                                    aircraft_set.insert(key);
                                    JsonObject a = aircraft_arr.add<JsonObject>();
                                    a["icao"] = key;

                                    String callsign = "N/A";
                                    double lat = 0.0, lon = 0.0;
                                    int alt_ft = 0, speed_kt = 0, heading = 0;

                                    int i3 = line.indexOf(',', i2 + 1);
                                    if (i3 > 0) callsign = line.substring(i2 + 1, i3);

                                    int i4 = line.indexOf(',', i3 + 1);
                                    if (i4 > 0) lat = line.substring(i3 + 1, i4).toDouble();

                                    int i5 = line.indexOf(',', i4 + 1);
                                    if (i5 > 0) lon = line.substring(i4 + 1, i5).toDouble();

                                    int i6 = line.indexOf(',', i5 + 1);
                                    if (i6 > 0) alt_ft = line.substring(i5 + 1, i6).toInt();

                                    int i7 = line.indexOf(',', i6 + 1);
                                    if (i7 > 0) speed_kt = line.substring(i6 + 1, i7).toInt();

                                    int i8 = line.indexOf(',', i7 + 1);
                                    if (i8 > 0) heading = line.substring(i7 + 1).toInt();

                                    a["callsign"] = callsign;
                                    a["lat"] = lat;
                                    a["lon"] = lon;
                                    a["alt_ft"] = alt_ft;
                                    a["speed_kt"] = speed_kt;
                                    a["heading"] = heading;
                                    a["first_seen"] = timestamp;
                                    a["type"] = "ADSB";

                                    stats.aircraft_count++;
                                }
                            }
                        }
                    }
                }
                f.close();
            }
        }

        if (stats.wifi_count > 0 || stats.ble_count > 0 || stats.mesh_count > 0 || stats.aircraft_count > 0) {
            inner_doc["source"] = "WDGWatch";
            inner_doc["client"] = "WDGWatch";
            inner_doc["device"] = "WDGWatch";

            String raw_json;
            serializeJson(inner_doc, raw_json);

            String data_b64 = calc_base64(raw_json);
            String nonce = generate_nonce();
            String sig = calc_hmac_sha256(String(api_key), nonce + data_b64);

            JsonDocument outer_doc;
            outer_doc["data"] = data_b64;
            outer_doc["nonce"] = nonce;
            outer_doc["sig"] = sig;
            outer_doc["source"] = "WDGWatch";
            outer_doc["client"] = "WDGWatch";
            outer_doc["device"] = "WDGWatch";

            serializeJson(outer_doc, signed_payload);
        }
    } // Memory for inner_doc, outer_doc, and sets is FREED HERE!

    if (stats.wifi_count == 0 && stats.ble_count == 0 && stats.mesh_count == 0 && stats.aircraft_count == 0) {
        stats.success = false;
        strncpy(stats.message, "No new data in SD logs to upload!", sizeof(stats.message) - 1);
        return stats;
    }

    if (status_cb) status_cb("Connecting WiFi & acquiring IP...");
    if (!wars_sync_connect_wifi(nullptr, nullptr, 15)) {
        stats.success = false;
        strncpy(stats.message, "WiFi connection failed!", sizeof(stats.message) - 1);
        return stats;
    }

    if (status_cb) status_cb("Uploading signed payload to wdgwars.pl...");

    bool post_success = false;
    int httpCode = -1;
    String resp_payload = "";

    // 1. Primary Attempt: HTTPS with WiFiClientSecure
    {
        WiFiClientSecure client;
        client.setInsecure();
        client.setTimeout(15000);
        client.setHandshakeTimeout(15);
        HTTPClient http;
        http.setTimeout(15000);

        if (http.begin(client, "https://wdgwars.pl/api/upload/")) {
            http.addHeader("Content-Type", "application/json");
            http.addHeader("Accept", "application/json");
            http.addHeader("X-API-Key", api_key);
            http.addHeader("X-Client-Name", "WDGWatch");
            http.addHeader("X-Device-Type", "WDGWatch");
            http.addHeader("User-Agent", "WDGWatch/2.7.0 (T-Watch Ultra; ESP32-S3)");

            httpCode = http.POST(signed_payload);
            if (httpCode > 0) {
                resp_payload = http.getString();
                post_success = true;
            }
            http.end();
        }
    }

    // 2. Secondary Fallback: Plain HTTP if SSL memory allocation failed (-32512) or HTTPS failed
    if (!post_success) {
        if (status_cb) status_cb("Low SSL RAM, using HTTP fallback...");
        WiFiClient plain_client;
        plain_client.setTimeout(15);
        HTTPClient http;
        http.setTimeout(15000);

        if (http.begin(plain_client, "http://wdgwars.pl/api/upload/")) {
            http.addHeader("Content-Type", "application/json");
            http.addHeader("Accept", "application/json");
            http.addHeader("X-API-Key", api_key);
            http.addHeader("X-Client-Name", "WDGWatch");
            http.addHeader("X-Device-Type", "WDGWatch");
            http.addHeader("User-Agent", "WDGWatch/2.7.0 (T-Watch Ultra; ESP32-S3)");

            httpCode = http.POST(signed_payload);
            if (httpCode > 0) {
                resp_payload = http.getString();
                post_success = true;
            }
            http.end();
        }
    }

    if (post_success) {
        if (httpCode == 200 || httpCode == 201 || httpCode == 202) {
            JsonDocument respDoc;
            deserializeJson(respDoc, resp_payload);
            stats.imported = respDoc["imported"] | (stats.wifi_count + stats.ble_count + stats.mesh_count);
            stats.duplicates = respDoc["duplicates"] | 0;
            stats.success = true;
            snprintf(stats.message, sizeof(stats.message), "Success: +%d imported, %d dupes", stats.imported, stats.duplicates);

            // Successful upload -> Reset/clear SD logs to avoid duplication and bloat!
            wars_sync_reset_sd_logs();
            if (status_cb) status_cb("#00FF00 [OK] SD logs cleared & reset for new scans!#");
        } else {
            stats.success = false;
            snprintf(stats.message, sizeof(stats.message), "HTTP %d: %s", httpCode, resp_payload.substring(0, 40).c_str());
        }
    } else {
        stats.success = false;
        snprintf(stats.message, sizeof(stats.message), "HTTP Error: %d", httpCode);
    }

    return stats;
}

WarsProfileData wars_sync_fetch_profile(void) {
    WarsProfileData profile;
    char api_key[65] = "";
    if (!wars_sync_read_key(api_key, sizeof(api_key))) {
        profile.valid = false;
        return profile;
    }

    if (!wars_sync_connect_wifi(nullptr, nullptr, 15)) {
        profile.valid = false;
        return profile;
    }

    String resp_payload = "";
    bool get_success = false;

    // 1. Primary Attempt: HTTPS
    {
        WiFiClientSecure client;
        client.setInsecure();
        client.setTimeout(15000);
        client.setHandshakeTimeout(15);
        HTTPClient http;
        http.setTimeout(15000);

        if (http.begin(client, "https://wdgwars.pl/api/me")) {
            http.addHeader("Accept", "application/json");
            http.addHeader("X-API-Key", api_key);
            http.addHeader("User-Agent", "WatchDogsGo/2.7.0 (T-Watch Ultra; ESP32-S3)");

            int httpCode = http.GET();
            if (httpCode == 200) {
                resp_payload = http.getString();
                get_success = true;
            }
            http.end();
        }
    }

    // 2. Secondary Fallback: Plain HTTP if SSL memory failed
    if (!get_success) {
        WiFiClient plain_client;
        plain_client.setTimeout(15);
        HTTPClient http;
        http.setTimeout(15000);

        if (http.begin(plain_client, "http://wdgwars.pl/api/me")) {
            http.addHeader("Accept", "application/json");
            http.addHeader("X-API-Key", api_key);
            http.addHeader("User-Agent", "WatchDogsGo/2.7.0 (T-Watch Ultra; ESP32-S3)");

            int httpCode = http.GET();
            if (httpCode == 200) {
                resp_payload = http.getString();
                get_success = true;
            }
            http.end();
        }
    }

    if (get_success) {
        JsonDocument doc;
        deserializeJson(doc, resp_payload);

        profile.valid = true;
        strncpy(profile.username, doc["username"] | "Agent", sizeof(profile.username) - 1);

        const char* g_val = doc["gang"] | "";
        if (!g_val || strlen(g_val) == 0 || strcmp(g_val, "null") == 0) {
            g_val = "(no gang)";
        }
        strncpy(profile.gang, g_val, sizeof(profile.gang) - 1);

        profile.rank = doc["rank"] | 1;
        profile.level = doc["level"] | 1;
        strncpy(profile.level_title, doc["level_title"] | "NOOB", sizeof(profile.level_title) - 1);
        profile.xp = doc["xp"] | 0;

        JsonArray badges = doc["badges"];
        String bstr = "";
        int bcnt = 0;
        for (JsonVariant b : badges) {
            if (bstr.length() > 0) bstr += " ";
            bstr += "[" + String(b.as<const char*>()) + "]";
            bcnt++;
        }
        profile.badges_count = bcnt;
        strncpy(profile.badges_str, bstr.c_str(), sizeof(profile.badges_str) - 1);
    }
    return profile;
}
