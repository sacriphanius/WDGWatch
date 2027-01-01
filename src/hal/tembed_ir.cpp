#ifdef ARDUINO_T_EMBED_CC1101

#include "tembed_ir.h"
#include "tembed_ir_assets.h"
#include <miniz.h>
#include <LilyGoLib.h>
#include <SD.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>

#ifndef IR_TX_PIN
#define IR_TX_PIN 2
#endif
#ifndef IR_RX_PIN
#define IR_RX_PIN 1
#endif

static bool ir_initialized = false;
static uint32_t current_ir_freq = 0;

static volatile bool jam_active = false;
static volatile uint32_t jam_bursts = 0;
static volatile TembedIrJamMode jam_mode = IR_JAM_38K_FLOOD;
static TaskHandle_t jam_task_handle = nullptr;

static void ir_set_freq(uint32_t hz) {
    if (hz < 20000) hz = 20000;
    if (hz > 60000) hz = 60000;
    if (ir_initialized && current_ir_freq == hz) return;
    if (ir_initialized) {
        ledcWrite(IR_TX_PIN, 0);
        ledcDetach(IR_TX_PIN);
    }
    ledcAttach(IR_TX_PIN, hz, 8);
    ledcWrite(IR_TX_PIN, 0);
    current_ir_freq = hz;
    ir_initialized = true;
}

static inline void ir_mark(uint32_t us) {
    ledcWrite(IR_TX_PIN, 85); // ~33% duty cycle
    delayMicroseconds(us);
}

static inline void ir_space(uint32_t us) {
    ledcWrite(IR_TX_PIN, 0);
    if (us > 0) delayMicroseconds(us);
}

void tembed_ir_init(void) {
    if (!ir_initialized) {
        ir_set_freq(38000);
        pinMode(IR_RX_PIN, INPUT_PULLUP);
    }
}

static void ir_send_lsb_bits(uint64_t data, int bits, uint32_t mark_us, uint32_t one_sp, uint32_t zero_sp) {
    for (int i = 0; i < bits; i++) {
        ir_mark(mark_us);
        ir_space(((data >> i) & 1ULL) ? one_sp : zero_sp);
    }
}

void tembed_ir_send_nec(uint32_t code) {
    tembed_ir_init();
    ir_set_freq(38000);
    ir_mark(9000);
    ir_space(4500);
    for (int i = 31; i >= 0; i--) {
        ir_mark(562);
        ir_space(((code >> i) & 1U) ? 1687 : 562);
    }
    ir_mark(562);
    ir_space(0);
}

void tembed_ir_send_samsung(uint32_t code) {
    tembed_ir_init();
    ir_set_freq(38000);
    ir_mark(4500);
    ir_space(4500);
    for (int i = 31; i >= 0; i--) {
        ir_mark(560);
        ir_space(((code >> i) & 1U) ? 1690 : 560);
    }
    ir_mark(560);
    ir_space(0);
}

void tembed_ir_send_sony(uint32_t code, uint8_t bits) {
    tembed_ir_init();
    ir_set_freq(40000);
    if (bits == 0) bits = 12;
    for (int rep = 0; rep < 3; rep++) {
        ir_mark(2400);
        ir_space(600);
        for (int i = 0; i < bits; i++) {
            ir_mark(((code >> i) & 1U) ? 1200 : 600);
            ir_space(600);
        }
        if (rep < 2) delay(25);
    }
    ir_space(0);
}

static void ir_send_rc5(uint32_t address, uint32_t command, bool rc5x) {
    tembed_ir_init();
    ir_set_freq(36000);
    uint32_t s1 = 1;
    uint32_t s2 = rc5x ? ((command & 0x40) ? 0 : 1) : 1;
    uint32_t toggle = 0;
    uint16_t frame = (uint16_t)((s1 << 13) | (s2 << 12) | (toggle << 11) |
                                ((address & 0x1F) << 6) | (command & 0x3F));
    // Manchester bi-phase (889us half-bit): 1 = low-high, 0 = high-low
    for (int i = 13; i >= 0; i--) {
        bool bit = ((frame >> i) & 1U) != 0;
        if (bit) {
            ir_space(889);
            ir_mark(889);
        } else {
            ir_mark(889);
            ir_space(889);
        }
    }
    ir_space(0);
}

static void ir_send_rc6(uint32_t address, uint32_t command) {
    tembed_ir_init();
    ir_set_freq(36000);
    // Leader pulse
    ir_mark(2666);
    ir_space(889);
    // Start bit (1)
    ir_mark(444);
    ir_space(444);
    // Mode bits (000)
    for (int i = 0; i < 3; i++) {
        ir_space(444);
        ir_mark(444);
    }
    // Toggle bit (double width)
    ir_space(889);
    ir_mark(889);
    uint16_t payload = (uint16_t)(((address & 0xFF) << 8) | (command & 0xFF));
    for (int i = 15; i >= 0; i--) {
        if ((payload >> i) & 1U) {
            ir_mark(444);
            ir_space(444);
        } else {
            ir_space(444);
            ir_mark(444);
        }
    }
    ir_space(0);
}

bool tembed_ir_send_parsed(const char *proto, uint32_t address, uint32_t command) {
    if (!proto || !proto[0]) return false;
    tembed_ir_init();

    if (strcasecmp(proto, "NEC") == 0) {
        ir_set_freq(38000);
        uint32_t a0 = address & 0xFF;
        uint32_t c0 = command & 0xFF;
        uint64_t frame = a0 | (((~a0) & 0xFF) << 8) | (c0 << 16) | (((~c0) & 0xFF) << 24);
        ir_mark(9000);
        ir_space(4500);
        ir_send_lsb_bits(frame, 32, 562, 1687, 562);
        ir_mark(562);
        ir_space(0);
        return true;
    }
    if (strcasecmp(proto, "NECext") == 0 || strcasecmp(proto, "Pioneer") == 0) {
        ir_set_freq(strcasecmp(proto, "Pioneer") == 0 ? 40000 : 38000);
        uint64_t frame = (uint64_t)(address & 0xFFFF) | ((uint64_t)(command & 0xFFFF) << 16);
        ir_mark(strcasecmp(proto, "Pioneer") == 0 ? 8500 : 9000);
        ir_space(strcasecmp(proto, "Pioneer") == 0 ? 4250 : 4500);
        ir_send_lsb_bits(frame, 32, 562, 1687, 562);
        ir_mark(562);
        ir_space(0);
        return true;
    }
    if (strcasecmp(proto, "NEC42") == 0 || strcasecmp(proto, "NEC42ext") == 0) {
        ir_set_freq(38000);
        uint64_t a = address & 0x1FFF;
        uint64_t c = command & 0xFF;
        uint64_t frame;
        if (strcasecmp(proto, "NEC42") == 0) {
            frame = a | (((~a) & 0x1FFF) << 13) | (c << 26) | (((~c) & 0xFF) << 34);
        } else {
            frame = (uint64_t)(address & 0x3FFFFFF) | ((uint64_t)(command & 0xFFFF) << 26);
        }
        ir_mark(9000);
        ir_space(4500);
        ir_send_lsb_bits(frame, 42, 562, 1687, 562);
        ir_mark(562);
        ir_space(0);
        return true;
    }
    if (strcasecmp(proto, "Samsung32") == 0) {
        ir_set_freq(38000);
        uint64_t a0 = address & 0xFF;
        uint64_t c0 = command & 0xFF;
        uint64_t frame = a0 | (a0 << 8) | (c0 << 16) | (((~c0) & 0xFF) << 24);
        ir_mark(4500);
        ir_space(4500);
        ir_send_lsb_bits(frame, 32, 560, 1690, 560);
        ir_mark(560);
        ir_space(0);
        return true;
    }
    if (strcasecmp(proto, "SIRC") == 0 || strcasecmp(proto, "SIRC15") == 0 || strcasecmp(proto, "SIRC20") == 0) {
        uint8_t bits = 12;
        if (strcasecmp(proto, "SIRC15") == 0) bits = 15;
        else if (strcasecmp(proto, "SIRC20") == 0) bits = 20;
        uint32_t frame = (command & 0x7F) | ((address & 0x1FFF) << 7);
        tembed_ir_send_sony(frame, bits);
        return true;
    }
    if (strcasecmp(proto, "RC5") == 0 || strcasecmp(proto, "RC5X") == 0) {
        ir_send_rc5(address, command, strcasecmp(proto, "RC5X") == 0);
        return true;
    }
    if (strcasecmp(proto, "RC6") == 0) {
        ir_send_rc6(address, command);
        return true;
    }
    if (strcasecmp(proto, "RCA") == 0) {
        ir_set_freq(56000);
        uint64_t a = address & 0x0F;
        uint64_t c = command & 0xFF;
        uint64_t frame = a | (c << 4) | (((~a) & 0x0F) << 12) | (((~c) & 0xFF) << 16);
        ir_mark(4000);
        ir_space(4000);
        ir_send_lsb_bits(frame, 24, 500, 2000, 1000);
        ir_mark(500);
        ir_space(0);
        return true;
    }
    if (strcasecmp(proto, "Kaseikyo") == 0) {
        ir_set_freq(37000);
        uint64_t frame = (uint64_t)(address & 0xFFFFFF) | ((uint64_t)(command & 0xFFFFFF) << 24);
        ir_mark(3360);
        ir_space(1680);
        ir_send_lsb_bits(frame, 48, 420, 1260, 420);
        ir_mark(420);
        ir_space(0);
        return true;
    }

    // Unknown protocol fallback -> NECext attempt
    return false;
}

void tembed_ir_send_raw_freq(const uint16_t *pulses, size_t count, uint32_t freq_hz) {
    if (!pulses || count == 0) return;
    tembed_ir_init();
    ir_set_freq(freq_hz ? freq_hz : 38000);
    for (size_t i = 0; i < count; i++) {
        if ((i & 1U) == 0) {
            ir_mark(pulses[i]);
        } else {
            ir_space(pulses[i]);
        }
    }
    ir_space(0);
}

void tembed_ir_send_raw(const uint16_t *pulses, size_t count) {
    tembed_ir_send_raw_freq(pulses, count, 38000);
}

uint32_t tembed_ir_parse_hex_le(const char *s) {
    if (!s) return 0;
    uint32_t val = 0;
    int shift = 0;
    while (*s && shift < 32) {
        while (*s == ' ' || *s == '\t') s++;
        if (!*s) break;
        char *end = nullptr;
        unsigned long b = strtoul(s, &end, 16);
        if (end == s) break;
        val |= ((uint32_t)(b & 0xFF) << shift);
        shift += 8;
        s = end;
    }
    return val;
}

bool tembed_ir_rx_poll(TembedIrCapture *out) {
    if (!out) return false;
    tembed_ir_init();
    if (digitalRead(IR_RX_PIN) == HIGH) return false;

    memset(out, 0, sizeof(TembedIrCapture));
    out->freq = 38000;
    strncpy(out->proto, "RAW", sizeof(out->proto) - 1);

    uint16_t count = 0;
    int expected = LOW; // active-low demodulator
    uint32_t edge_start = micros();

    while (count < TEMBED_IR_MAX_RAW) {
        while (digitalRead(IR_RX_PIN) == expected) {
            if ((uint32_t)(micros() - edge_start) > 25000U) {
                goto done;
            }
        }
        uint32_t now = micros();
        uint32_t dur = now - edge_start;
        if (dur > 65535U) dur = 65535U;
        out->raw[count++] = (uint16_t)dur;
        edge_start = now;
        expected = (expected == LOW) ? HIGH : LOW;
    }

done:
    if (count < 6) return false;
    out->count = count;

    // Decode NEC / NECext / Samsung32 (LSB-first 32-bit)
    if (count >= 66) {
        uint16_t hm = out->raw[0];
        uint16_t hs = out->raw[1];
        bool is_nec = (hm >= 7500 && hm <= 10500 && hs >= 3500 && hs <= 5500);
        bool is_sam = (hm >= 3500 && hm <= 5500 && hs >= 3500 && hs <= 5500);
        if (is_nec || is_sam) {
            uint32_t lsb = 0;
            bool ok = true;
            for (int b = 0; b < 32; b++) {
                uint16_t m = out->raw[2 + b * 2];
                uint16_t s = out->raw[3 + b * 2];
                if (m < 280 || m > 950) { ok = false; break; }
                if (s > 1100) lsb |= (1U << b);
            }
            if (ok) {
                uint8_t b0 = (uint8_t)(lsb & 0xFF);
                uint8_t b1 = (uint8_t)((lsb >> 8) & 0xFF);
                uint8_t b2 = (uint8_t)((lsb >> 16) & 0xFF);
                uint8_t b3 = (uint8_t)((lsb >> 24) & 0xFF);
                if (is_sam) {
                    strncpy(out->proto, "Samsung32", sizeof(out->proto) - 1);
                    out->address = b0;
                    out->command = b2;
                } else if (b0 == (uint8_t)(~b1) && b2 == (uint8_t)(~b3)) {
                    strncpy(out->proto, "NEC", sizeof(out->proto) - 1);
                    out->address = b0;
                    out->command = b2;
                } else {
                    strncpy(out->proto, "NECext", sizeof(out->proto) - 1);
                    out->address = (uint32_t)b0 | ((uint32_t)b1 << 8);
                    out->command = (uint32_t)b2 | ((uint32_t)b3 << 8);
                }
                return true;
            }
        }
    }

    // Decode Sony SIRC 12/15/20-bit
    if (out->raw[0] >= 2000 && out->raw[0] <= 2800 && out->raw[1] >= 350 && out->raw[1] <= 850) {
        int bits = 0;
        if (count >= 40) bits = 20;
        else if (count >= 30) bits = 15;
        else if (count >= 24) bits = 12;
        if (bits > 0) {
            uint32_t lsb = 0;
            bool ok = true;
            for (int b = 0; b < bits; b++) {
                uint16_t m = out->raw[2 + b * 2];
                if (m < 350 || m > 1600) { ok = false; break; }
                if (m > 900) lsb |= (1U << b);
            }
            if (ok) {
                out->freq = 40000;
                out->command = lsb & 0x7F;
                out->address = lsb >> 7;
                if (bits == 20) strncpy(out->proto, "SIRC20", sizeof(out->proto) - 1);
                else if (bits == 15) strncpy(out->proto, "SIRC15", sizeof(out->proto) - 1);
                else strncpy(out->proto, "SIRC", sizeof(out->proto) - 1);
                return true;
            }
        }
    }

    return true;
}

bool tembed_ir_save_capture(const TembedIrCapture *cap, const char *remote_name,
                            const char *btn_name, char *saved_path_out, size_t path_sz) {
    if (!cap || cap->count == 0) return false;
    if (!instance.lockSPI(pdMS_TO_TICKS(1500))) return false;

    if (SD.cardType() == CARD_NONE) {
        instance.unlockSPI();
        return false;
    }
    if (!SD.exists("/infrared")) {
        SD.mkdir("/infrared");
    }

    char path[64];
    if (remote_name && remote_name[0]) {
        snprintf(path, sizeof(path), "/infrared/%s.ir", remote_name);
    } else {
        int idx = 1;
        do {
            snprintf(path, sizeof(path), "/infrared/cap_%03d.ir", idx++);
        } while (SD.exists(path) && idx < 999);
    }

    bool exists = SD.exists(path);
    File f = SD.open(path, exists ? FILE_APPEND : FILE_WRITE);
    if (!f) {
        instance.unlockSPI();
        return false;
    }

    if (!exists) {
        f.println("Filetype: IR signals file");
        f.println("Version: 1");
    }
    f.println("#");
    f.printf("name: %s\n", (btn_name && btn_name[0]) ? btn_name : "Button");

    if (cap->proto[0] && strcasecmp(cap->proto, "RAW") != 0) {
        f.println("type: parsed");
        f.printf("protocol: %s\n", cap->proto);
        f.printf("address: %02lX %02lX %02lX %02lX\n",
                 (unsigned long)(cap->address & 0xFF),
                 (unsigned long)((cap->address >> 8) & 0xFF),
                 (unsigned long)((cap->address >> 16) & 0xFF),
                 (unsigned long)((cap->address >> 24) & 0xFF));
        f.printf("command: %02lX %02lX %02lX %02lX\n",
                 (unsigned long)(cap->command & 0xFF),
                 (unsigned long)((cap->command >> 8) & 0xFF),
                 (unsigned long)((cap->command >> 16) & 0xFF),
                 (unsigned long)((cap->command >> 24) & 0xFF));
    } else {
        f.println("type: raw");
        f.printf("frequency: %lu\n", (unsigned long)(cap->freq ? cap->freq : 38000));
        f.println("duty_cycle: 0.330000");
        f.print("data:");
        for (uint16_t i = 0; i < cap->count; i++) {
            f.printf(" %u", (unsigned)cap->raw[i]);
        }
        f.println();
    }

    f.close();
    instance.unlockSPI();

    if (saved_path_out && path_sz > 0) {
        strncpy(saved_path_out, path, path_sz - 1);
        saved_path_out[path_sz - 1] = '\0';
    }
    return true;
}

// --- Universal Remote Categories & Built-in Fallback Codes ---
static const char *cat_names[IR_CAT_COUNT] = { "TV", "AUDIO", "PROJ", "LED", "FAN", "AC" };
static const char *cat_assets[IR_CAT_COUNT] = {
    "/infrared/assets/tv.ir",
    "/infrared/assets/audio.ir",
    "/infrared/assets/projectors.ir",
    "/infrared/assets/leds.ir",
    "/infrared/assets/fans.ir",
    "/infrared/assets/ac.ir"
};

struct BtnSpec { const char *label; const char *flipper; };

static const BtnSpec tv_btns[] = {
    { "POWER", "Power" }, { "MUTE", "Mute" },
    { "VOL +", "Vol_up" }, { "VOL -", "Vol_dn" },
    { "CH +", "Ch_next" }, { "CH -", "Ch_prev" }
};
static const BtnSpec audio_btns[] = {
    { "POWER", "Power" }, { "MUTE", "Mute" },
    { "PLAY", "Play" }, { "PAUSE", "Pause" },
    { "VOL +", "Vol_up" }, { "VOL -", "Vol_dn" }
};
static const BtnSpec proj_btns[] = {
    { "POWER", "Power" }, { "MUTE", "Mute" },
    { "VOL +", "Vol_up" }, { "VOL -", "Vol_dn" },
    { "PLAY", "Play" }, { "PAUSE", "Pause" }
};
static const BtnSpec led_btns[] = {
    { "ON", "Power_on" }, { "OFF", "Power_off" },
    { "BRI +", "Brightness_up" }, { "BRI -", "Brightness_dn" },
    { "RED", "Red" }, { "BLUE", "Blue" }
};
static const BtnSpec fan_btns[] = {
    { "POWER", "Power" }, { "MODE", "Mode" },
    { "SPD +", "Speed_up" }, { "SPD -", "Speed_dn" },
    { "ROTATE", "Rotate" }, { "TIMER", "Timer" }
};
static const BtnSpec ac_btns[] = {
    { "OFF", "Off" }, { "DRY", "Dh" },
    { "COOL HI", "Cool_hi" }, { "COOL LO", "Cool_lo" },
    { "HEAT HI", "Heat_hi" }, { "HEAT LO", "Heat_lo" }
};

static const BtnSpec *get_cat_specs(TembedIrCategory cat, int *cnt) {
    switch (cat) {
        case IR_CAT_TV:    *cnt = 6; return tv_btns;
        case IR_CAT_AUDIO: *cnt = 6; return audio_btns;
        case IR_CAT_PROJ:  *cnt = 6; return proj_btns;
        case IR_CAT_LED:   *cnt = 6; return led_btns;
        case IR_CAT_FAN:   *cnt = 6; return fan_btns;
        case IR_CAT_AC:    *cnt = 6; return ac_btns;
        default:           *cnt = 0; return nullptr;
    }
}

const char *tembed_ir_cat_name(TembedIrCategory cat) {
    return (cat >= 0 && cat < IR_CAT_COUNT) ? cat_names[cat] : "?";
}

const char *tembed_ir_cat_asset_path(TembedIrCategory cat) {
    return (cat >= 0 && cat < IR_CAT_COUNT) ? cat_assets[cat] : "";
}

int tembed_ir_cat_btn_count(TembedIrCategory cat) {
    int c = 0;
    get_cat_specs(cat, &c);
    return c;
}

const char *tembed_ir_cat_btn_label(TembedIrCategory cat, int idx) {
    int c = 0;
    const BtnSpec *s = get_cat_specs(cat, &c);
    return (s && idx >= 0 && idx < c) ? s[idx].label : "";
}

const char *tembed_ir_cat_btn_flipper_name(TembedIrCategory cat, int idx) {
    int c = 0;
    const BtnSpec *s = get_cat_specs(cat, &c);
    return (s && idx >= 0 && idx < c) ? s[idx].flipper : "";
}

static const TembedIrBuiltinCode builtin_tv_pwr[] = {
    { "Samsung", "Power", "Samsung32", 0x07, 0x02 },
    { "LG",      "Power", "NEC",       0x04, 0x08 },
    { "Sony",    "Power", "SIRC",      0x01, 0x15 },
    { "TCL",     "Power", "NEC",       0xFB, 0x10 },
    { "Vestel",  "Power", "RC5",       0x00, 0x0C },
    { "Hisense", "Power", "NEC",       0xBF, 0x12 },
    { "NEC-Gen", "Power", "NEC",       0x00, 0x00 },
    { "Sharp",   "Power", "NEC",       0xFE, 0x40 },
};

static const TembedIrBuiltinCode builtin_tv_mute[] = {
    { "Samsung", "Mute", "Samsung32", 0x07, 0x0F },
    { "LG",      "Mute", "NEC",       0x04, 0x09 },
    { "Sony",    "Mute", "SIRC",      0x01, 0x14 },
};

static const TembedIrBuiltinCode builtin_tv_vol_up[] = {
    { "Samsung", "Vol_up", "Samsung32", 0x07, 0x07 },
    { "LG",      "Vol_up", "NEC",       0x04, 0x02 },
    { "Sony",    "Vol_up", "SIRC",      0x01, 0x12 },
};

static const TembedIrBuiltinCode builtin_tv_vol_dn[] = {
    { "Samsung", "Vol_dn", "Samsung32", 0x07, 0x0B },
    { "LG",      "Vol_dn", "NEC",       0x04, 0x03 },
    { "Sony",    "Vol_dn", "SIRC",      0x01, 0x13 },
};

static const TembedIrBuiltinCode builtin_tv_ch_next[] = {
    { "Samsung", "Ch_next", "Samsung32", 0x07, 0x12 },
    { "LG",      "Ch_next", "NEC",       0x04, 0x00 },
    { "Sony",    "Ch_next", "SIRC",      0x01, 0x10 },
};

static const TembedIrBuiltinCode builtin_tv_ch_prev[] = {
    { "Samsung", "Ch_prev", "Samsung32", 0x07, 0x10 },
    { "LG",      "Ch_prev", "NEC",       0x04, 0x01 },
    { "Sony",    "Ch_prev", "SIRC",      0x01, 0x11 },
};

static const TembedIrBuiltinCode builtin_led_codes[] = {
    { "LED-ON",   "Power_on",      "NEC", 0x00, 0x03 },
    { "LED-OFF",  "Power_off",     "NEC", 0x00, 0x02 },
    { "LED-BRI+", "Brightness_up", "NEC", 0x00, 0x00 },
    { "LED-BRI-", "Brightness_dn", "NEC", 0x00, 0x01 },
    { "LED-RED",  "Red",           "NEC", 0x00, 0x04 },
    { "LED-BLUE", "Blue",          "NEC", 0x00, 0x06 },
};

static const TembedIrBuiltinCode builtin_misc_pwr[] = {
    { "NEC-00", "Power", "NEC",       0x00, 0x08 },
    { "NEC-01", "Power", "NEC",       0x01, 0x08 },
    { "NEC-04", "Power", "NEC",       0x04, 0x08 },
    { "Sony",   "Power", "SIRC",      0x10, 0x15 },
    { "Sams",   "Power", "Samsung32", 0x07, 0x02 },
};

int tembed_ir_builtin_for_btn(TembedIrCategory cat, const char *flipper_btn_name,
                              const TembedIrBuiltinCode **out_arr) {
    if (!flipper_btn_name || !out_arr) return 0;
    if (cat == IR_CAT_TV) {
        if (strcasecmp(flipper_btn_name, "Power") == 0)   { *out_arr = builtin_tv_pwr;     return sizeof(builtin_tv_pwr) / sizeof(builtin_tv_pwr[0]); }
        if (strcasecmp(flipper_btn_name, "Mute") == 0)    { *out_arr = builtin_tv_mute;    return sizeof(builtin_tv_mute) / sizeof(builtin_tv_mute[0]); }
        if (strcasecmp(flipper_btn_name, "Vol_up") == 0)  { *out_arr = builtin_tv_vol_up;  return sizeof(builtin_tv_vol_up) / sizeof(builtin_tv_vol_up[0]); }
        if (strcasecmp(flipper_btn_name, "Vol_dn") == 0)  { *out_arr = builtin_tv_vol_dn;  return sizeof(builtin_tv_vol_dn) / sizeof(builtin_tv_vol_dn[0]); }
        if (strcasecmp(flipper_btn_name, "Ch_next") == 0) { *out_arr = builtin_tv_ch_next; return sizeof(builtin_tv_ch_next) / sizeof(builtin_tv_ch_next[0]); }
        if (strcasecmp(flipper_btn_name, "Ch_prev") == 0) { *out_arr = builtin_tv_ch_prev; return sizeof(builtin_tv_ch_prev) / sizeof(builtin_tv_ch_prev[0]); }
    }
    if (cat == IR_CAT_LED) {
        for (size_t i = 0; i < sizeof(builtin_led_codes) / sizeof(builtin_led_codes[0]); i++) {
            if (strcasecmp(flipper_btn_name, builtin_led_codes[i].btn_name) == 0) {
                *out_arr = &builtin_led_codes[i];
                return 1;
            }
        }
    }
    *out_arr = builtin_misc_pwr;
    return sizeof(builtin_misc_pwr) / sizeof(builtin_misc_pwr[0]);
}

// --- IR Jammer Engine ---
static void ir_jammer_task(void *param) {
    (void)param;
    uint32_t rng = esp_random();
    const uint32_t sweep_freqs[3] = { 36000, 38000, 40000 };
    uint8_t sweep_idx = 0;
    uint32_t yield_counter = 0;

    while (jam_active) {
        TembedIrJamMode m = jam_mode;
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;

        if (m == IR_JAM_38K_FLOOD) {
            ir_set_freq(38000);
            uint32_t mark = 250 + (rng % 600);
            uint32_t sp = 180 + ((rng >> 8) % 320);
            ir_mark(mark);
            ir_space(sp);
            jam_bursts++;
            if ((++yield_counter & 0x0F) == 0) {
                vTaskDelay(1);
            }
        } else if (m == IR_JAM_SWEEP_36_40K) {
            ir_set_freq(sweep_freqs[sweep_idx]);
            sweep_idx = (sweep_idx + 1) % 3;
            for (int k = 0; k < 4 && jam_active; k++) {
                ir_mark(400);
                ir_space(260);
                jam_bursts++;
            }
            vTaskDelay(1);
        } else {
            // NEC STORM: rapid randomized valid-header NEC frames
            tembed_ir_send_nec(rng);
            jam_bursts++;
            vTaskDelay(pdMS_TO_TICKS(4));
        }
    }

    ledcWrite(IR_TX_PIN, 0);
    jam_task_handle = nullptr;
    vTaskDelete(nullptr);
}

void tembed_ir_jammer_start(TembedIrJamMode mode) {
    tembed_ir_init();
    jam_mode = mode;
    if (jam_active) return;
    jam_bursts = 0;
    jam_active = true;
    xTaskCreatePinnedToCore(ir_jammer_task, "ir_jam", 3072, nullptr, 3, &jam_task_handle, 0);
}

void tembed_ir_jammer_stop(void) {
    if (!jam_active && !jam_task_handle) {
        if (ir_initialized) ledcWrite(IR_TX_PIN, 0);
        return;
    }
    jam_active = false;
    uint32_t wait_start = millis();
    while (jam_task_handle && (millis() - wait_start < 300)) {
        delay(5);
    }
    if (ir_initialized) ledcWrite(IR_TX_PIN, 0);
}

bool tembed_ir_jammer_is_active(void) { return jam_active; }
uint32_t tembed_ir_jammer_bursts(void) { return jam_bursts; }
TembedIrJamMode tembed_ir_jammer_get_mode(void) { return jam_mode; }

const char *tembed_ir_jammer_mode_name(TembedIrJamMode mode) {
    switch (mode) {
        case IR_JAM_38K_FLOOD:    return "38K FLOOD";
        case IR_JAM_SWEEP_36_40K: return "SWEEP 36-40K";
        case IR_JAM_NEC_STORM:    return "NEC STORM";
        default:                  return "UNKNOWN";
    }
}

uint32_t tembed_ir_jammer_mode_freq(TembedIrJamMode mode) {
    switch (mode) {
        case IR_JAM_38K_FLOOD:    return 38;
        case IR_JAM_SWEEP_36_40K: return 36;
        case IR_JAM_NEC_STORM:    return 38;
        default:                  return 38;
    }
}

bool tembed_ir_load_embedded_asset(TembedIrCategory cat, char **out_buf, size_t *out_len) {
    if (!out_buf || !out_len || cat < 0 || cat >= IR_CAT_COUNT) return false;
    const TembedIrAssetBlob &blob = IR_EMBEDDED_ASSETS[cat];
    char *buf = (char *)ps_malloc(blob.raw_len + 1);
    if (!buf) buf = (char *)malloc(blob.raw_len + 1);
    if (!buf) return false;

    tinfl_decompressor *decomp = (tinfl_decompressor *)malloc(sizeof(tinfl_decompressor));
    if (!decomp) {
        free(buf);
        return false;
    }
    tinfl_init(decomp);
    size_t in_bytes = blob.zlen;
    size_t out_bytes = blob.raw_len;
    tinfl_status st = tinfl_decompress(
        decomp,
        (const mz_uint8 *)blob.zdata, &in_bytes,
        (mz_uint8 *)buf, (mz_uint8 *)buf, &out_bytes,
        TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF
    );
    free(decomp);

    if (st != TINFL_STATUS_DONE || out_bytes != blob.raw_len) {
        free(buf);
        return false;
    }
    buf[blob.raw_len] = '\0';
    *out_buf = buf;
    *out_len = blob.raw_len;
    return true;
}

#endif // ARDUINO_T_EMBED_CC1101
