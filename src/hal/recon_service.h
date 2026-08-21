#pragma once
#include <LilyGoLib.h>
#include "arp_mitm.h"

#define BEACON_SSID_COUNT 15
#define BEACON_SSID_LEN   33
#define MAX_ARP_RESULTS   32
#define MAX_SNIFF_IPS     32

struct ReconWiFi {
    char ssid[33];
    char bssid[18];
    int  rssi;
    int  channel;
    char auth[16];
    bool is_suspicious;
    char threat_type[16];
};

struct ArpDevice {
    char ip[16];
    char mac[18];
    char vendor[32];
};

struct BleDevice {
    char mac[18];
    char name[33];
    int  rssi;
    bool is_airtag;
    bool is_smarttag;
    bool is_flipper;
    bool is_meshtastic;
    bool is_meshcore;
    bool is_camera;
    char camera_type[16];
};

void recon_service_init(void);
void recon_service_loop(void);

void recon_request_wifi_scan(void);
void recon_request_ble_scan(int duration_sec = 10);
void recon_request_deauth(const char* bssid, int channel);
void recon_request_deauth_all(void);
void recon_request_sniffer(int channel = 0);
void recon_request_deauth_detect(void);
void recon_request_stop(void);
void recon_safe_stop_all(void);

void recon_request_beacon_spam(const char ssids[][BEACON_SSID_LEN], int count);

void recon_request_evil_twin(const char* ssid, int channel);

void recon_request_evil_twin_full(const char* ssid, int channel,
                                   const char* bssid,
                                   const char* html_path);

bool recon_is_scanning(void);
bool recon_is_wifi_scanning(void);
bool recon_is_ble_scanning(void);
bool recon_is_deauthing(void);
bool recon_is_sniffing(void);
bool recon_is_evil_twin(void);
bool recon_is_beacon_spamming(void);
bool recon_is_deauth_detecting(void);
void recon_set_deauth_shield(bool enable);
bool recon_is_deauth_shield_active(void);
uint32_t recon_get_deauth_shield_frames(void);

int recon_sniffer_packet_count(void);
int recon_deauth_detect_count(void);
int recon_get_deauth_event_count(void);
bool recon_get_deauth_event(int idx, uint8_t* src, uint8_t* dst, uint8_t* bssid, uint8_t* subtype, uint32_t* time);

struct DeauthEventExt {
    uint8_t  src[6];
    uint8_t  dst[6];
    uint8_t  bssid[6];
    uint8_t  subtype;
    uint32_t time;
    int8_t   rssi;
    uint8_t  channel;
    char     vendor[24];
    uint8_t  burst_count;
    bool     is_broadcast;
    float    est_distance_m;
    char     suspect_mac[18];
    char     suspect_type[16];
};
bool recon_get_deauth_event_ext(int idx, DeauthEventExt* out);

uint32_t recon_get_channel_packets(int ch);
void     recon_reset_channel_packets(void);
int recon_beacon_active_count(void);

const char* recon_et_last_cred(void);
bool        recon_et_has_new_cred(void);

int recon_wifi_count(void);
int recon_ble_count(void);
int recon_arp_count(void);

const ReconWiFi* recon_get_wifi(int idx);
const BleDevice* recon_get_ble(int idx);
const ArpDevice* recon_get_arp_device(int idx);

void recon_request_arp_scan(void);
bool recon_is_arp_scanning(void);
bool recon_is_arp_waiting_wifi(void);
int  recon_arp_scan_progress(void);

void recon_request_arp_mitm(const char* victim_ip, const char* victim_mac,
                             const char* gateway_ip, const char* gateway_mac);
void recon_stop_arp_mitm(void);
bool recon_is_arp_mitm_active(void);
void recon_arp_mitm_get_stats(ArpMitmStats* out);

void recon_request_arp_block(const char* victim_ip, const char* victim_mac,
                              const char* gateway_ip, const char* gateway_mac);
void recon_stop_arp_block(void);
bool recon_is_arp_block_active(void);

void recon_request_arp_block_grp(const ArpBlockTarget* targets, int count,
                                  const char* gateway_ip, const char* gateway_mac);
void recon_stop_arp_block_grp(void);
bool recon_is_arp_block_grp_active(void);
int  recon_arp_block_grp_count(void);
uint32_t recon_arp_block_grp_tx_count(void);

void recon_request_ip_sniff(const char* target_ip);
bool recon_is_ip_sniffing(void);
const char* recon_sniff_target_ip(void);
int  recon_sniff_unique_ip_count(void);
const char* recon_sniff_get_ip(int idx);

typedef enum {
    BITGOTCHI_OFF    = 0,
    BITGOTCHI_PASSIVE = 1,
    BITGOTCHI_HYBRID  = 2
} BitgotchiMode;

void recon_request_bitgotchi(bool active);
void recon_set_bitgotchi_mode(BitgotchiMode mode);
BitgotchiMode recon_get_bitgotchi_mode(void);
bool recon_is_bitgotchi_active(void);
int  recon_bitgotchi_friends_count(void);
int  recon_bitgotchi_handshakes_count(void);
const char* recon_bitgotchi_last_event(void);
bool recon_bitgotchi_has_new_event(void);

struct AdsbAircraft {
    char flight[16];
    char reg[16];
    char type[16];
    int alt_baro;
    float gs;
    float true_heading;
    int baro_rate;
    char squawk[8];
    char emergency[16];
    char route[32];
    float distance;
    float bearing;
};

#define MAX_ADSB_AIRCRAFT 4
void recon_request_adsb_track(double lat, double lon, const char* name);
bool recon_is_adsb_tracking(void);
bool recon_adsb_has_aircraft(void);
const AdsbAircraft* recon_get_adsb_aircraft(int idx = 0);
int recon_get_adsb_aircraft_count(void);
const char* recon_get_adsb_status(void);

