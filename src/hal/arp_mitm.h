#pragma once
#include <stdint.h>
#include <stdbool.h>

struct ArpMitmConfig {
    uint8_t victim_ip[4];
    uint8_t victim_mac[6];
    uint8_t gateway_ip[4];
    uint8_t gateway_mac[6];
    char    save_path[64];
};

struct ArpMitmStats {
    uint32_t packets_captured;
    uint32_t bytes_captured;
    uint32_t arp_sends;
    uint32_t elapsed_sec;
    char     save_path[64];
    char     last_proto[32];   // last detected protocol (HTTP/DNS/TLS/etc.)
    char     last_summary[64]; // last packet one-liner
};

void     arp_mitm_start(const ArpMitmConfig& cfg);
void     arp_mitm_stop(void);
bool     arp_mitm_is_active(void);
void     arp_mitm_get_stats(ArpMitmStats* out);
void     arp_mitm_loop(void);  // call from recon_service_loop
