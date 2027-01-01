#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stddef.h>

#define TEMBED_IR_MAX_RAW 256

struct TembedIrCapture {
    uint16_t raw[TEMBED_IR_MAX_RAW];
    uint16_t count;
    char proto[16];
    uint32_t address;
    uint32_t command;
    uint32_t freq;
};

struct TembedIrBuiltinCode {
    const char *label;
    const char *btn_name;
    const char *proto;
    uint32_t address;
    uint32_t command;
};

enum TembedIrCategory {
    IR_CAT_TV = 0,
    IR_CAT_AUDIO,
    IR_CAT_PROJ,
    IR_CAT_LED,
    IR_CAT_FAN,
    IR_CAT_AC,
    IR_CAT_COUNT
};

enum TembedIrJamMode {
    IR_JAM_38K_FLOOD = 0,
    IR_JAM_SWEEP_36_40K,
    IR_JAM_NEC_STORM,
    IR_JAM_MODE_COUNT
};

void tembed_ir_init(void);
void tembed_ir_send_nec(uint32_t code);
void tembed_ir_send_samsung(uint32_t code);
void tembed_ir_send_sony(uint32_t code, uint8_t bits);
void tembed_ir_send_raw(const uint16_t *pulses, size_t count);
void tembed_ir_send_raw_freq(const uint16_t *pulses, size_t count, uint32_t freq_hz);
bool tembed_ir_send_parsed(const char *proto, uint32_t address, uint32_t command);

uint32_t tembed_ir_parse_hex_le(const char *s);
bool tembed_ir_rx_poll(TembedIrCapture *out);
bool tembed_ir_save_capture(const TembedIrCapture *cap, const char *remote_name,
                            const char *btn_name, char *saved_path_out, size_t path_sz);

// Universal remote categories & built-in fallback tables
const char *tembed_ir_cat_name(TembedIrCategory cat);
const char *tembed_ir_cat_asset_path(TembedIrCategory cat);
int tembed_ir_cat_btn_count(TembedIrCategory cat);
const char *tembed_ir_cat_btn_label(TembedIrCategory cat, int idx);
const char *tembed_ir_cat_btn_flipper_name(TembedIrCategory cat, int idx);
int tembed_ir_builtin_for_btn(TembedIrCategory cat, const char *flipper_btn_name,
                              const TembedIrBuiltinCode **out_arr);
bool tembed_ir_load_embedded_asset(TembedIrCategory cat, char **out_buf, size_t *out_len);

// IR Jammer (FreeRTOS task on Core 0)
void tembed_ir_jammer_start(TembedIrJamMode mode);
void tembed_ir_jammer_stop(void);
bool tembed_ir_jammer_is_active(void);
uint32_t tembed_ir_jammer_bursts(void);
TembedIrJamMode tembed_ir_jammer_get_mode(void);
const char *tembed_ir_jammer_mode_name(TembedIrJamMode mode);
uint32_t tembed_ir_jammer_mode_freq(TembedIrJamMode mode);
