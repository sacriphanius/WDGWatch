#ifdef ARDUINO_T_EMBED_CC1101

#include "tembed_periph.h"
#include "sound_settings.h"
#include <LilyGoLib.h>
#include <Wire.h>
#include <SD.h>
#include <ESP_I2S.h>
#include <math.h>

#ifndef BQ27220_I2C_ADDR
#define BQ27220_I2C_ADDR 0x55
#endif
#ifndef BQ25896_I2C_ADDR
#define BQ25896_I2C_ADDR 0x6B
#endif
#ifndef RGB_LED_PIN
#define RGB_LED_PIN 14
#endif
#ifndef RGB_LED_COUNT
#define RGB_LED_COUNT 8
#endif
#ifndef I2S_BCLK_PIN
#define I2S_BCLK_PIN 46
#endif
#ifndef I2S_LRCLK_PIN
#define I2S_LRCLK_PIN 40
#endif
#ifndef I2S_DIN_PIN
#define I2S_DIN_PIN 7
#endif
#ifndef SDCARD_CS
#define SDCARD_CS 13
#endif

// --- PMU State ---
static bool has_bq27220 = false;
static bool has_bq25896 = false;
static uint8_t pmu_pct = 100;
static uint16_t pmu_mv = 4000;
static bool pmu_charging = false;
static bool pmu_vbus = false;
static float pmu_temp_c = 28.0f;
static uint32_t pmu_last_ms = 0;

// --- RGB State ---
static bool rgb_ready = false;
static bool rgb_flashlight_active = false;
static bool rgb_flash_active = false;
static uint32_t rgb_flash_until_ms = 0;

// --- Audio State ---
static I2SClass tembed_i2s;
static bool audio_ready = false;
static uint32_t current_audio_rate = 0;

// --- SD State ---
static bool sd_mounted = false;
static uint32_t sd_mb = 0;

static bool i2c_probe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return (Wire.endTransmission() == 0);
}

static bool i2c_read_u16_le(uint8_t addr, uint8_t reg, uint16_t *out) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)2) < 2) return false;
    uint8_t lo = Wire.read();
    uint8_t hi = Wire.read();
    *out = (uint16_t)((hi << 8) | lo);
    return true;
}

static bool i2c_read_u8(uint8_t addr, uint8_t reg, uint8_t *out) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)1) < 1) return false;
    *out = Wire.read();
    return true;
}

static uint8_t lipo_mv_to_pct(uint16_t mv) {
    struct Pt { uint16_t mv; uint8_t pct; };
    static const Pt curve[] = {
        { 4200, 100 }, { 4150, 95 }, { 4100, 90 }, { 4020, 80 },
        { 3950, 70 },  { 3880, 60 }, { 3820, 50 }, { 3780, 40 },
        { 3740, 30 },  { 3690, 20 }, { 3610, 10 }, { 3500, 5 },
        { 3300, 0 }
    };
    const int n = (int)(sizeof(curve) / sizeof(curve[0]));
    if (mv >= curve[0].mv) return 100;
    if (mv <= curve[n - 1].mv) return 0;
    for (int i = 0; i < n - 1; i++) {
        if (mv >= curve[i + 1].mv) {
            int span_mv = (int)curve[i].mv - (int)curve[i + 1].mv;
            int span_pct = (int)curve[i].pct - (int)curve[i + 1].pct;
            int pct = (int)curve[i + 1].pct + ((int)mv - (int)curve[i + 1].mv) * span_pct / span_mv;
            return (uint8_t)((pct < 0) ? 0 : (pct > 100) ? 100 : pct);
        }
    }
    return 0;
}

static uint8_t pmu_chrg_stat = 0;
static float pmu_pct_ema = -1.0f;

static void tembed_pmu_refresh(bool force = false) {
    uint32_t now = millis();
    if (!force && (now - pmu_last_ms < 2000) && pmu_last_ms != 0) return;
    pmu_last_ms = now;

    if (!has_bq27220 && !has_bq25896) return;

    instance.lockI2C(portMAX_DELAY);

    if (has_bq25896) {
        uint8_t reg0b = 0;
        if (i2c_read_u8(BQ25896_I2C_ADDR, 0x0B, &reg0b)) {
            uint8_t vbus_stat = (reg0b >> 5) & 0x07;
            pmu_chrg_stat = (reg0b >> 3) & 0x03;
            bool pg_stat = (reg0b & 0x04) != 0;
            pmu_vbus = (vbus_stat != 0) || pg_stat;
            pmu_charging = (pmu_chrg_stat == 1 || pmu_chrg_stat == 2);
        }
    }

    if (has_bq27220) {
        uint16_t raw_mv = 0, raw_temp = 0;
        if (i2c_read_u16_le(BQ27220_I2C_ADDR, 0x08, &raw_mv)) {
            if (raw_mv >= 2500 && raw_mv <= 5000) {
                pmu_mv = raw_mv;
            }
        }
        bool chrg_done = (pmu_chrg_stat == 3);
        uint8_t target = 0;
        if (chrg_done && pmu_mv >= 4080) {
            target = 100;
        } else {
            uint16_t comp_mv = (pmu_charging && pmu_mv > 60) ? (uint16_t)(pmu_mv - 60) : pmu_mv;
            target = lipo_mv_to_pct(comp_mv);
        }
        if (force || pmu_pct_ema < 0.0f) {
            pmu_pct_ema = (float)target;
        } else {
            pmu_pct_ema = pmu_pct_ema * 0.75f + (float)target * 0.25f;
        }
        long rounded = lroundf(pmu_pct_ema);
        if (rounded < 0) rounded = 0;
        if (rounded > 100) rounded = 100;
        pmu_pct = (uint8_t)rounded;

        if (i2c_read_u16_le(BQ27220_I2C_ADDR, 0x06, &raw_temp)) {
            float tc = (float)raw_temp * 0.1f - 273.15f;
            if (tc > -20.0f && tc < 85.0f) {
                pmu_temp_c = tc;
            }
        }
    }

    instance.unlockI2C();
}

static void tembed_pmu_init(void) {
    instance.lockI2C(portMAX_DELAY);
    has_bq27220 = i2c_probe(BQ27220_I2C_ADDR);
    has_bq25896 = i2c_probe(BQ25896_I2C_ADDR);
    instance.unlockI2C();

    tembed_pmu_refresh(true);
    Serial.printf("[PMU] BQ27220: %s (%umV, %u%%, %.1fC) | BQ25896: %s (VBUS=%d, CHG=%d, CHG_ST=%u)\n",
                  has_bq27220 ? "OK" : "MISSING",
                  (unsigned)pmu_mv, (unsigned)pmu_pct, pmu_temp_c,
                  has_bq25896 ? "OK" : "MISSING",
                  pmu_vbus ? 1 : 0, pmu_charging ? 1 : 0, (unsigned)pmu_chrg_stat);
}

extern "C" {

bool tembed_pmu_has_gauge(void)   { return has_bq27220; }
bool tembed_pmu_has_charger(void) { return has_bq25896; }

uint8_t tembed_pmu_battery_percent(void) {
    tembed_pmu_refresh(false);
    return pmu_pct;
}

uint16_t tembed_pmu_battery_mv(void) {
    tembed_pmu_refresh(false);
    return pmu_mv;
}

bool tembed_pmu_is_charging(void) {
    tembed_pmu_refresh(false);
    return pmu_charging;
}

bool tembed_pmu_is_vbus_in(void) {
    tembed_pmu_refresh(false);
    return pmu_vbus;
}

float tembed_pmu_temperature(void) {
    tembed_pmu_refresh(false);
    return pmu_temp_c;
}

// --- WS2812B 8-LED Ring (RMT TX @ 10MHz: 1 tick = 100ns) ---
void tembed_rgb_init(void) {
    rgb_ready = rmtInit(RGB_LED_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000);
    if (rgb_ready) {
        tembed_rgb_off();
        Serial.printf("[RGB] WS2812B init OK (GPIO %d, %d LEDs)\n", RGB_LED_PIN, RGB_LED_COUNT);
    } else {
        Serial.printf("[RGB] WS2812B init FAILED (GPIO %d)\n", RGB_LED_PIN);
    }
}

void tembed_rgb_set_all(uint8_t r, uint8_t g, uint8_t b) {
    if (!rgb_ready) return;
    rmt_data_t symbols[RGB_LED_COUNT * 24];
    uint8_t grb[3] = { g, r, b };
    size_t idx = 0;
    for (int led = 0; led < RGB_LED_COUNT; led++) {
        for (int ch = 0; ch < 3; ch++) {
            uint8_t val = grb[ch];
            for (int bit = 7; bit >= 0; bit--) {
                if (val & (1 << bit)) {
                    symbols[idx].duration0 = 9;
                    symbols[idx].level0 = 1;
                    symbols[idx].duration1 = 3;
                    symbols[idx].level1 = 0;
                } else {
                    symbols[idx].duration0 = 3;
                    symbols[idx].level0 = 1;
                    symbols[idx].duration1 = 9;
                    symbols[idx].level1 = 0;
                }
                idx++;
            }
        }
    }
    rmtWrite(RGB_LED_PIN, symbols, idx, RMT_WAIT_FOR_EVER);
}

void tembed_rgb_off(void) {
    rgb_flash_active = false;
    tembed_rgb_set_all(0, 0, 0);
}

void tembed_rgb_flash(uint8_t r, uint8_t g, uint8_t b, uint32_t ms) {
    if (!rgb_ready || rgb_flashlight_active) return;
    tembed_rgb_set_all(r, g, b);
    rgb_flash_active = true;
    rgb_flash_until_ms = millis() + ms;
}

void tembed_rgb_set_flashlight(bool on) {
    rgb_flashlight_active = on;
    rgb_flash_active = false;
    if (on) {
        tembed_rgb_set_all(255, 255, 255);
    } else {
        tembed_rgb_set_all(0, 0, 0);
    }
}

// --- I2S Speaker (MAX98357A) ---
static void tembed_audio_init(void) {
    tembed_i2s.setPins(I2S_BCLK_PIN, I2S_LRCLK_PIN, I2S_DIN_PIN);
    audio_ready = tembed_i2s.begin(I2S_MODE_STD, 44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    current_audio_rate = 44100;
    Serial.printf("[AUDIO] MAX98357A I2S %s (BCLK=%d LRCLK=%d DIN=%d)\n",
                  audio_ready ? "OK" : "FAIL",
                  I2S_BCLK_PIN, I2S_LRCLK_PIN, I2S_DIN_PIN);
}

bool tembed_audio_is_ready(void) {
    return audio_ready;
}

void tembed_audio_configure(uint32_t rate, int bits, int slots) {
    (void)bits;
    (void)slots;
    if (rate == 0) rate = 44100;
    if (audio_ready && rate == current_audio_rate) return;
    if (audio_ready) {
        tembed_i2s.end();
    }
    tembed_i2s.setPins(I2S_BCLK_PIN, I2S_LRCLK_PIN, I2S_DIN_PIN);
    audio_ready = tembed_i2s.begin(I2S_MODE_STD, rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    current_audio_rate = rate;
}

void tembed_audio_write(const uint8_t *data, size_t len) {
    if (!audio_ready || !data || len == 0) return;
    tembed_i2s.write(data, len);
}

void tembed_audio_beep(uint16_t freq_hz, uint16_t duration_ms, uint8_t gain_pct) {
    if (!audio_ready || freq_hz == 0 || duration_ms == 0) return;
    uint8_t vol = sound_get_volume();
    if (vol == 0) return;

    if (current_audio_rate != 44100) {
        tembed_audio_configure(44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
        if (!audio_ready) return;
    }

    const uint32_t sr = 44100;
    uint32_t total_frames = (sr * duration_ms) / 1000;
    if (total_frames == 0) return;
    uint32_t fade_frames = (sr * 2) / 1000;
    if (fade_frames > total_frames / 2) fade_frames = total_frames / 2;

    float amp = 30000.0f * ((float)vol / 100.0f) * ((float)gain_pct / 100.0f);
    if (amp > 30000.0f) amp = 30000.0f;

    const float two_pi = 6.2831853f;
    float phase_inc = two_pi * (float)freq_hz / (float)sr;
    float phase = 0.0f;

    int16_t buf[128 * 2];
    uint32_t pos = 0;
    while (pos < total_frames) {
        uint32_t n = total_frames - pos;
        if (n > 128) n = 128;
        for (uint32_t i = 0; i < n; i++) {
            float env = 1.0f;
            uint32_t frame_idx = pos + i;
            if (fade_frames > 0 && frame_idx >= total_frames - fade_frames) {
                env = (float)(total_frames - frame_idx) / (float)fade_frames;
            }
            int16_t s = (int16_t)(sinf(phase) * amp * env);
            buf[i * 2] = s;
            buf[i * 2 + 1] = s;
            phase += phase_inc;
            if (phase >= two_pi) phase -= two_pi;
        }
        tembed_i2s.write((const uint8_t *)buf, n * 4);
        pos += n;
    }

    // Trailing silence to eliminate pop
    memset(buf, 0, sizeof(buf));
    tembed_i2s.write((const uint8_t *)buf, 64 * 4);
}

// --- microSD Card ---
static void tembed_sd_init(void) {
    instance.lockSPI(portMAX_DELAY);
    sd_mounted = SD.begin(SDCARD_CS, tft.getSPIinstance(), 10000000);
    if (sd_mounted) {
        uint8_t ctype = SD.cardType();
        if (ctype == CARD_NONE) {
            sd_mounted = false;
            sd_mb = 0;
        } else {
            sd_mb = (uint32_t)(SD.cardSize() / (1024ULL * 1024ULL));
        }
    }
    instance.unlockSPI();

    if (sd_mounted) {
        Serial.printf("[SD] Mounted OK (%lu MB)\n", (unsigned long)sd_mb);
    } else {
        Serial.println("[SD] No card");
    }
}

bool tembed_sd_is_mounted(void) {
    return sd_mounted;
}

uint32_t tembed_sd_size_mb(void) {
    return sd_mb;
}

void tembed_periph_init(void) {
    tembed_pmu_init();
    tembed_rgb_init();
    tembed_audio_init();
    tembed_sd_init();
}

void tembed_periph_loop(void) {
    if (rgb_flash_active && !rgb_flashlight_active) {
        if ((int32_t)(millis() - rgb_flash_until_ms) >= 0) {
            rgb_flash_active = false;
            tembed_rgb_set_all(0, 0, 0);
        }
    }
}

} // extern "C"

#endif // ARDUINO_T_EMBED_CC1101
