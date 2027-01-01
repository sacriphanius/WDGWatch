#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define RF_RAW_MAX_PULSES 1024

struct RfRawCapture {
    float freq_mhz;
    int32_t *pulses;
    uint16_t count;
    char proto[16];
    uint32_t key;
    uint8_t bits;
    uint16_t te_us;
};

void rf_service_init(void);
void rf_service_loop(void);

bool rf_radio_wake(float freq_mhz);
void rf_radio_sleep(void);

bool rf_jammer_start(uint32_t freq_hz);
void rf_jammer_stop(void);
bool rf_jammer_is_active(void);
uint32_t rf_jammer_get_freq(void);

void rf_tesla_send(void);
bool rf_tesla_is_sending(void);

bool rf_cc1101_is_ready(void);
int16_t rf_cc1101_version(void);
float rf_cc1101_read_rssi(float freq_mhz);

// T-Embed CC1101 Sub-GHz extensions
int rf_cc1101_scan_count(void);
float rf_cc1101_scan_freq_mhz(int idx);
float rf_cc1101_scan_channel(int idx);

bool rf_raw_rx_start(float freq_mhz);
void rf_raw_rx_stop(void);
bool rf_raw_rx_is_active(void);
uint16_t rf_raw_rx_count(void);
float rf_raw_rx_rssi(void);
bool rf_raw_rx_get_capture(RfRawCapture *out);
void rf_raw_rx_clear(void);

bool rf_raw_tx(float freq_mhz, const int32_t *pulses, uint16_t count, int repeats);

bool rf_sub_save_raw(const RfRawCapture *cap, char *saved_path_out, size_t path_sz);
bool rf_sub_inspect(const char *path, float *freq_out, char *proto_out, size_t proto_sz,
                    uint32_t *key_out, uint16_t *count_out);
bool rf_sub_load_and_tx(const char *path, char *info_out, size_t info_sz);

// ProtoPirate (T-Embed CC1101)
bool rf_proto_rx_start(float freq_mhz, const char *preset_name);
void rf_proto_rx_stop(void);
bool rf_proto_rx_is_active(void);
uint16_t rf_proto_rx_count(void);
float rf_proto_rx_rssi(void);
void rf_proto_rx_clear(void);
bool rf_proto_decode_capture(char *proto_out, size_t proto_sz,
                             char *text_out, size_t text_sz,
                             char *sub_data_out, size_t sub_sz,
                             bool *has_encoder_out);
bool rf_proto_decode_file(const char *path,
                          char *proto_out, size_t proto_sz,
                          char *text_out, size_t text_sz,
                          char *sub_data_out, size_t sub_sz,
                          bool *has_encoder_out);
bool rf_proto_emulate(const char *sub_data, int repeat,
                      bool inc_counter, int button_override,
                      char *updated_sub_out, size_t updated_sz,
                      char *text_out, size_t text_sz,
                      char *err_out, size_t err_sz);
bool rf_proto_save_sub(const char *sub_data, char *saved_path_out, size_t path_sz);
bool rf_proto_replay_raw_capture(void);
