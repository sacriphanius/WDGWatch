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
    char     last_proto[32];   
    char     last_summary[64]; 
};

void     arp_mitm_start(const ArpMitmConfig& cfg);
void     arp_mitm_stop(void);
bool     arp_mitm_is_active(void);
void     arp_mitm_get_stats(ArpMitmStats* out);
void     arp_mitm_loop(void);

// Block modu: ARP poisoning devam eder ama paketler iletilmez (internet kesilir)
void     arp_block_start(const ArpMitmConfig& cfg);
void     arp_block_stop(void);
bool     arp_block_is_active(void);
void     arp_block_restore(void);  // ARP önbelleğini restore et, internet geri gelsin

// ── Group Block modu: Birden fazla hedefin bağlantısını kes ────────────────
#define BLOCK_GRP_MAX 16

struct ArpBlockTarget {
    uint8_t victim_ip[4];
    uint8_t victim_mac[6];
};

void     arp_block_grp_start(const ArpBlockTarget* targets, int count,
                              const uint8_t* gateway_ip, const uint8_t* gateway_mac);
void     arp_block_grp_stop(void);
bool     arp_block_grp_is_active(void);
int      arp_block_grp_count(void);
uint32_t arp_block_grp_tx_count(void);
