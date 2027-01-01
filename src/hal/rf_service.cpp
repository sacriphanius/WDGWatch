#include "rf_service.h"
#include <RadioLib.h>
#include <LilyGoLib.h>
#include <esp_rom_sys.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "freertos/portmacro.h"
#include <cmath>
#include "../config.h"
#include "lora_service.h"
#include "haptic.h"

#ifdef ARDUINO_T_EMBED_CC1101
#include <SD.h>
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <sstream>
#include "rf_protocols/rf_protocol_engine.h"
#include "rf_protocols/rf_presets.h"
#ifndef CC1101_CS
#define CC1101_CS 12
#endif
#ifndef CC1101_GDO0
#define CC1101_GDO0 3
#endif
#ifndef CC1101_GDO2
#define CC1101_GDO2 38
#endif
#ifndef CC1101_SW0_PIN
#define CC1101_SW0_PIN 48
#endif
#ifndef CC1101_SW1_PIN
#define CC1101_SW1_PIN 47
#endif

static Module *cc_mod = nullptr;
static CC1101 *cc_radio = nullptr;
static bool cc_hw_ok = false;
static int16_t cc_ver = -1;
static int8_t cc_last_ant_band = -1;
static float cc_cur_freq = 433.92f;
static bool cc_in_rx_direct = false;

static void cc1101_ensure(void) {
    if (!cc_mod) {
        cc_mod = new Module(CC1101_CS, CC1101_GDO0, RADIOLIB_NC, CC1101_GDO2,
                            tft.getSPIinstance(), SPISettings(4000000, MSBFIRST, SPI_MODE0));
    }
    if (!cc_radio) {
        cc_radio = new CC1101(cc_mod);
    }
}

static void cc1101_select_antenna(float freq_mhz) {
    int8_t band;
    if (freq_mhz <= 350.0f) {
        band = 0; // 315 MHz: SW1=HIGH, SW0=LOW
    } else if (freq_mhz < 500.0f) {
        band = 1; // 433/434 MHz: SW1=HIGH, SW0=HIGH
    } else {
        band = 2; // 868/915 MHz: SW1=LOW, SW0=HIGH
    }
    if (band == cc_last_ant_band) return;
    if (band == 0) {
        digitalWrite(CC1101_SW1_PIN, HIGH);
        digitalWrite(CC1101_SW0_PIN, LOW);
    } else if (band == 1) {
        digitalWrite(CC1101_SW1_PIN, HIGH);
        digitalWrite(CC1101_SW0_PIN, HIGH);
    } else {
        digitalWrite(CC1101_SW1_PIN, LOW);
        digitalWrite(CC1101_SW0_PIN, HIGH);
    }
    cc_last_ant_band = band;
    delay(10);
}
#endif

static volatile bool jammer_active   = false;
static volatile uint32_t jam_freq_hz = 433920000;
static TaskHandle_t jammer_task_h    = nullptr;

static volatile bool tesla_pending   = false;
static volatile bool tesla_sending   = false;
static TaskHandle_t tesla_task_h     = nullptr;

static volatile bool radio_lifecycle_on = false;

static const uint16_t TESLA_RAW[] = {
    400,  400,  400,  400,  400,  400,  400,  400,  400,  400,
    400,  400,  400,  400,  400,  400,  400,  400,  400,  400,
    400,  400,  400,  400,  400, 1200,  400,  400,  400,  400,
    800,  800,  400,  400,  800,  800,  800,  800,  400,  400,
    800,  800,  800,  800,  800,  800,  800,  800,  800,  800,
    400,  400,  800,  400,  400,  800,  800,  400,  400,  800,
    400,  400,  800,  400,  400,  400,  400,  800,  400,  400,
    400,  400,  800,  400,  400,  800,  800,  400,  400,  800,
    800,  800,  400,  400,  400,  400,  400,  400,  800,  400,
    400,  800,  400,  400,  800, 1200
};
static const size_t TESLA_RAW_LEN = sizeof(TESLA_RAW) / sizeof(uint16_t);

#define RF_TCXO_VOLTAGE 3.0f

#ifdef ARDUINO_T_EMBED_CC1101
static bool radio_configure(float freq_mhz) {
    cc1101_ensure();
    if (!cc_hw_ok) return false;
    cc1101_select_antenna(freq_mhz);
    instance.lockSPI(portMAX_DELAY);
    int16_t ret = cc_radio->begin(freq_mhz);
    if (ret == RADIOLIB_ERR_NONE) {
        cc_radio->setOutputPower(10);
    }
    instance.unlockSPI();
    if (ret != RADIOLIB_ERR_NONE) {
        Serial.printf("[RF-CC1101] Radio configure failed @ %.3f MHz (err %d)\n", freq_mhz, ret);
        return false;
    }
    cc_cur_freq = freq_mhz;
    cc_in_rx_direct = false;
    return true;
}

bool rf_radio_wake(float freq_mhz) {
    if (!cc_hw_ok) return false;
    if (radio_lifecycle_on && fabsf(freq_mhz - cc_cur_freq) <= 0.05f && !cc_in_rx_direct) return true;

    if (!radio_configure(freq_mhz)) {
        return false;
    }

    instance.lockSPI(portMAX_DELAY);
    cc_radio->standby();
    instance.unlockSPI();
    radio_lifecycle_on = true;
    cc_in_rx_direct = false;
    Serial.printf("[RF-CC1101] Radio warm @ %.3f MHz\n", freq_mhz);
    return true;
}

void rf_radio_sleep(void) {
    if (jammer_active) rf_jammer_stop();
    if (!cc_radio) return;
    if (!radio_lifecycle_on && !cc_in_rx_direct) return;

    instance.lockSPI(portMAX_DELAY);
    cc_radio->sleep();
    instance.unlockSPI();
    radio_lifecycle_on = false;
    cc_in_rx_direct = false;
    Serial.println("[RF-CC1101] Radio sleep");
}

static void jammer_task(void *arg) {
    (void)arg;
    float center_mhz = (float)jam_freq_hz / 1000000.0f;
    float step_mhz   = 0.025f;
    float range_mhz  = 1.0f;
    float start_mhz  = center_mhz - range_mhz;
    float end_mhz    = center_mhz + range_mhz;

    if (!rf_radio_wake(center_mhz)) {
        jammer_active = false;
        jammer_task_h = nullptr;
        vTaskDelete(nullptr);
        return;
    }

    instance.lockSPI(portMAX_DELAY);
    cc_radio->setOutputPower(10);
    cc_radio->transmitDirect(0);
    instance.unlockSPI();
    Serial.printf("[RF-CC1101] Jammer active @ %.3f MHz (range ±%.0f kHz, step %.0f kHz)\n",
                  center_mhz, range_mhz * 1000.0f, step_mhz * 1000.0f);

    while (jammer_active) {
        for (float f = start_mhz; f <= end_mhz && jammer_active; f += step_mhz) {
            uint32_t frf = (uint32_t)((f * 65536.0f) / 26.0f);
            instance.lockSPI(portMAX_DELAY);
            cc_radio->transmitDirect(frf);
            instance.unlockSPI();
            esp_rom_delay_us(150);
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }

    instance.lockSPI(portMAX_DELAY);
    cc_radio->standby();
    cc_radio->sleep();
    instance.unlockSPI();
    radio_lifecycle_on = false;
    cc_in_rx_direct = false;
    Serial.println("[RF-CC1101] Jammer stopped");
    jammer_task_h = nullptr;
    vTaskDelete(nullptr);
}

static void tesla_task(void *arg) {
    (void)arg;
    Serial.println("[RF-CC1101] Tesla: task started");

    cc1101_ensure();
    if (!cc_hw_ok) {
        tesla_sending = false;
        tesla_task_h  = nullptr;
        vTaskDelete(nullptr);
        return;
    }

    cc1101_select_antenna(433.92f);
    instance.lockSPI(portMAX_DELAY);
    int16_t ret = cc_radio->begin(433.92f);
    if (ret == RADIOLIB_ERR_NONE) {
        cc_radio->setOOK(true);
        cc_radio->setOutputPower(10);
        cc_radio->standby();
    }
    instance.unlockSPI();

    if (ret != RADIOLIB_ERR_NONE) {
        Serial.printf("[RF-CC1101] Tesla: configure failed (%d)\n", ret);
        tesla_sending = false;
        tesla_task_h  = nullptr;
        vTaskDelete(nullptr);
        return;
    }

    instance.lockSPI(portMAX_DELAY);
    cc_radio->transmitDirect(0);
    instance.unlockSPI();
    esp_rom_delay_us(500);
    instance.lockSPI(portMAX_DELAY);
    cc_radio->standby();
    instance.unlockSPI();
    esp_rom_delay_us(200);

    for (size_t i = 0; i < TESLA_RAW_LEN; i++) {
        instance.lockSPI(portMAX_DELAY);
        if (i % 2 == 0) {
            cc_radio->transmitDirect(0);
        } else {
            cc_radio->standby();
        }
        instance.unlockSPI();
        esp_rom_delay_us(TESLA_RAW[i]);
    }

    instance.lockSPI(portMAX_DELAY);
    cc_radio->setOOK(false);
    cc_radio->standby();
    cc_radio->sleep();
    instance.unlockSPI();
    radio_lifecycle_on = false;
    cc_in_rx_direct = false;

    Serial.println("[RF-CC1101] Tesla: burst done");
    tesla_sending = false;
    tesla_task_h  = nullptr;
    vTaskDelete(nullptr);
}

void rf_service_init(void) {
    pinMode(CC1101_SW0_PIN, OUTPUT);
    pinMode(CC1101_SW1_PIN, OUTPUT);
    cc_last_ant_band = -1;
    cc1101_select_antenna(433.92f);

    cc1101_ensure();
    instance.lockSPI(portMAX_DELAY);
    int16_t ret = cc_radio->begin(433.92f);
    cc_ver = cc_radio->getChipVersion();
    if (ret == RADIOLIB_ERR_NONE) {
        cc_hw_ok = true;
        cc_radio->sleep();
    } else {
        cc_hw_ok = false;
    }
    instance.unlockSPI();

    if (cc_hw_ok) {
        Serial.printf("[RF-CC1101] Init OK (ver=0x%02X)\n", (unsigned)(cc_ver & 0xFF));
    } else {
        Serial.printf("[RF-CC1101] Init FAILED (err=%d, ver=0x%02X)\n", ret, (unsigned)(cc_ver & 0xFF));
    }
    Serial.println("[RF] Service initialized");
}

bool rf_cc1101_is_ready(void) { return cc_hw_ok; }
int16_t rf_cc1101_version(void) { return cc_ver; }

float rf_cc1101_read_rssi(float freq_mhz) {
    if (!cc_hw_ok || jammer_active || tesla_sending || !cc_radio) return -120.0f;
    if (!radio_lifecycle_on || fabsf(freq_mhz - cc_cur_freq) > 0.05f || !cc_in_rx_direct) {
        cc1101_select_antenna(freq_mhz);
        instance.lockSPI(portMAX_DELAY);
        int16_t ret = cc_radio->begin(freq_mhz);
        if (ret == RADIOLIB_ERR_NONE) {
            cc_radio->receiveDirectAsync();
        }
        instance.unlockSPI();
        if (ret != RADIOLIB_ERR_NONE) return -120.0f;
        cc_cur_freq = freq_mhz;
        radio_lifecycle_on = true;
        cc_in_rx_direct = true;
        delay(5);
    }
    instance.lockSPI(portMAX_DELAY);
    float r = cc_radio->getRSSI();
    instance.unlockSPI();
    return r;
}

// --- Frequency Analyzer ---
static const float RF_SCAN_FREQS[10] = {
    315.00f, 318.00f, 390.00f, 433.42f, 433.92f,
    434.42f, 438.90f, 868.35f, 868.95f, 915.00f
};
static bool scan_mode_active = false;

int rf_cc1101_scan_count(void) { return 10; }
float rf_cc1101_scan_freq_mhz(int idx) {
    return (idx >= 0 && idx < 10) ? RF_SCAN_FREQS[idx] : 433.92f;
}

float rf_cc1101_scan_channel(int idx) {
    if (!cc_hw_ok || jammer_active || tesla_sending || !cc_radio) return -120.0f;
    if (idx < 0 || idx >= 10) return -120.0f;
    float f = RF_SCAN_FREQS[idx];
    cc1101_select_antenna(f);
    instance.lockSPI(portMAX_DELAY);
    if (!scan_mode_active) {
        cc_radio->begin(f);
        cc_radio->setRxBandwidth(270.0f);
        cc_radio->receiveDirectAsync();
        scan_mode_active = true;
    } else {
        cc_radio->setFrequency(f);
        cc_radio->receiveDirectAsync();
    }
    cc_cur_freq = f;
    radio_lifecycle_on = true;
    cc_in_rx_direct = true;
    delay(4);
    float rssi = cc_radio->getRSSI();
    instance.unlockSPI();
    return rssi;
}

// --- Read RAW OOK Capture (GDO0 interrupt) ---
static volatile bool raw_rx_active = false;
static volatile uint16_t raw_rx_idx = 0;
static volatile uint32_t raw_rx_last_us = 0;
static int32_t *raw_rx_buf = nullptr;
static float raw_rx_freq_mhz = 433.92f;

static void IRAM_ATTR raw_rx_isr(void) {
    if (!raw_rx_active || !raw_rx_buf) return;
    uint32_t now = (uint32_t)esp_timer_get_time();
    uint32_t prev = raw_rx_last_us;
    raw_rx_last_us = now;
    if (prev == 0) return;
    uint32_t dur = now - prev;
    if (dur < 80 || dur > 25000) return;
    uint16_t idx = raw_rx_idx;
    if (idx >= RF_RAW_MAX_PULSES) return;
    int lvl = digitalRead(CC1101_GDO0);
    // If pin is now LOW, the pulse that just ended was HIGH (+)
    raw_rx_buf[idx] = (lvl == LOW) ? (int32_t)dur : -(int32_t)dur;
    raw_rx_idx = idx + 1;
}

void rf_raw_rx_clear(void) {
    raw_rx_idx = 0;
    raw_rx_last_us = 0;
}

bool rf_raw_rx_start(float freq_mhz) {
    if (!cc_hw_ok || !cc_radio) return false;
    if (jammer_active) rf_jammer_stop();
    scan_mode_active = false;

    if (!raw_rx_buf) {
        raw_rx_buf = (int32_t *)ps_malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
        if (!raw_rx_buf) raw_rx_buf = (int32_t *)malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
        if (!raw_rx_buf) return false;
    }

    rf_raw_rx_stop();
    rf_raw_rx_clear();
    raw_rx_freq_mhz = freq_mhz;

    cc1101_select_antenna(freq_mhz);
    instance.lockSPI(portMAX_DELAY);
    int16_t ret = cc_radio->begin(freq_mhz);
    if (ret == RADIOLIB_ERR_NONE) {
        cc_radio->setOOK(true);
        cc_radio->setRxBandwidth(270.0f);
        ret = cc_radio->receiveDirectAsync();
    }
    instance.unlockSPI();
    if (ret != RADIOLIB_ERR_NONE) {
        Serial.printf("[RF-RAW] RX start failed (%d)\n", ret);
        return false;
    }

    cc_cur_freq = freq_mhz;
    radio_lifecycle_on = true;
    cc_in_rx_direct = true;
    pinMode(CC1101_GDO0, INPUT);
    raw_rx_active = true;
    attachInterrupt(digitalPinToInterrupt(CC1101_GDO0), raw_rx_isr, CHANGE);
    Serial.printf("[RF-RAW] Listening @ %.2f MHz\n", freq_mhz);
    return true;
}

void rf_raw_rx_stop(void) {
    if (raw_rx_active) {
        raw_rx_active = false;
        detachInterrupt(digitalPinToInterrupt(CC1101_GDO0));
    }
    if (cc_radio && cc_hw_ok && !jammer_active && !tesla_sending) {
        instance.lockSPI(portMAX_DELAY);
        cc_radio->setOOK(false);
        cc_radio->standby();
        instance.unlockSPI();
        cc_in_rx_direct = false;
    }
}

bool rf_raw_rx_is_active(void) { return raw_rx_active; }
uint16_t rf_raw_rx_count(void) { return raw_rx_idx; }

float rf_raw_rx_rssi(void) {
    if (!cc_hw_ok || !cc_radio || !cc_in_rx_direct) return -120.0f;
    instance.lockSPI(portMAX_DELAY);
    float r = cc_radio->getRSSI();
    instance.unlockSPI();
    return r;
}

static bool try_decode_princeton(const int32_t *p, uint16_t n, uint32_t *key_out, uint16_t *te_out) {
    // Princeton 24-bit: 24 pairs of (+short, -long)=0 or (+long, -short)=1, ratio ~1:3
    for (uint16_t i = 0; i + 48 <= n; i++) {
        if (p[i] <= 0) continue;
        uint32_t key = 0;
        uint32_t sum_te = 0;
        bool ok = true;
        for (int b = 0; b < 24; b++) {
            int32_t hi = p[i + b * 2];
            int32_t lo = -p[i + b * 2 + 1];
            if (hi < 150 || lo < 150 || hi > 3000 || lo > 3000) { ok = false; break; }
            float ratio = (hi > lo) ? ((float)hi / (float)lo) : ((float)lo / (float)hi);
            if (ratio < 2.0f || ratio > 4.6f) { ok = false; break; }
            key <<= 1;
            if (hi > lo) {
                key |= 1U;
                sum_te += (uint32_t)lo;
            } else {
                sum_te += (uint32_t)hi;
            }
        }
        if (ok && key != 0) {
            *key_out = key;
            *te_out = (uint16_t)(sum_te / 24);
            return true;
        }
    }
    return false;
}

static bool try_decode_came(const int32_t *p, uint16_t n, uint32_t *key_out, uint16_t *te_out) {
    // CAME 12-bit: 12 pairs of (-long, +short)=0 or (-short, +long)=1, ratio ~1:2
    for (uint16_t i = 0; i + 24 <= n; i++) {
        if (p[i] >= 0) continue;
        uint32_t key = 0;
        uint32_t sum_te = 0;
        bool ok = true;
        for (int b = 0; b < 12; b++) {
            int32_t lo = -p[i + b * 2];
            int32_t hi = p[i + b * 2 + 1];
            if (hi < 180 || lo < 180 || hi > 1600 || lo > 1600) { ok = false; break; }
            float ratio = (hi > lo) ? ((float)hi / (float)lo) : ((float)lo / (float)hi);
            if (ratio < 1.5f || ratio > 2.8f) { ok = false; break; }
            key <<= 1;
            if (hi > lo) {
                key |= 1U;
                sum_te += (uint32_t)lo;
            } else {
                sum_te += (uint32_t)hi;
            }
        }
        if (ok && key != 0) {
            *key_out = key;
            *te_out = (uint16_t)(sum_te / 12);
            return true;
        }
    }
    return false;
}

bool rf_raw_rx_get_capture(RfRawCapture *out) {
    if (!out || !raw_rx_buf) return false;
    uint16_t cnt = raw_rx_idx;
    if (cnt < 24) return false;
    if (cnt > RF_RAW_MAX_PULSES) cnt = RF_RAW_MAX_PULSES;

    if (!out->pulses) {
        out->pulses = (int32_t *)ps_malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
        if (!out->pulses) out->pulses = (int32_t *)malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
        if (!out->pulses) return false;
    }
    memcpy(out->pulses, raw_rx_buf, cnt * sizeof(int32_t));
    out->freq_mhz = raw_rx_freq_mhz;
    out->count = cnt;
    out->key = 0;
    out->bits = 0;
    out->te_us = 0;
    strncpy(out->proto, "RAW", sizeof(out->proto) - 1);
    out->proto[sizeof(out->proto) - 1] = '\0';

    uint32_t k = 0;
    uint16_t te = 0;
    if (try_decode_princeton(out->pulses, cnt, &k, &te)) {
        strncpy(out->proto, "Princeton", sizeof(out->proto) - 1);
        out->key = k;
        out->bits = 24;
        out->te_us = te;
    } else if (try_decode_came(out->pulses, cnt, &k, &te)) {
        strncpy(out->proto, "CAME", sizeof(out->proto) - 1);
        out->key = k;
        out->bits = 12;
        out->te_us = te;
    }
    return true;
}

bool rf_raw_tx(float freq_mhz, const int32_t *pulses, uint16_t count, int repeats) {
    if (!cc_hw_ok || !cc_radio || !pulses || count == 0) return false;
    if (repeats < 1) repeats = 1;
    if (repeats > 6) repeats = 6;

    if (jammer_active) rf_jammer_stop();
    if (raw_rx_active) rf_raw_rx_stop();
    scan_mode_active = false;

    cc1101_select_antenna(freq_mhz);
    instance.lockSPI(portMAX_DELAY);
    int16_t ret = cc_radio->begin(freq_mhz);
    if (ret == RADIOLIB_ERR_NONE) {
        cc_radio->setOOK(true);
        cc_radio->setOutputPower(10);
        ret = cc_radio->transmitDirectAsync(0);
    }
    instance.unlockSPI();
    if (ret != RADIOLIB_ERR_NONE) {
        Serial.printf("[RF-TX] start failed (%d)\n", ret);
        return false;
    }

    pinMode(CC1101_GDO0, OUTPUT);
    digitalWrite(CC1101_GDO0, LOW);

    for (int r = 0; r < repeats; r++) {
        for (uint16_t i = 0; i < count; i++) {
            int32_t p = pulses[i];
            if (p == 0) continue;
            uint32_t us = (uint32_t)(p > 0 ? p : -p);
            if (us > 30000U) us = 30000U;
            digitalWrite(CC1101_GDO0, (p > 0) ? HIGH : LOW);
            esp_rom_delay_us(us);
        }
        digitalWrite(CC1101_GDO0, LOW);
        if (r < repeats - 1) delay(2);
    }

    pinMode(CC1101_GDO0, INPUT);
    instance.lockSPI(portMAX_DELAY);
    cc_radio->setOOK(false);
    cc_radio->standby();
    cc_radio->sleep();
    instance.unlockSPI();
    radio_lifecycle_on = false;
    cc_in_rx_direct = false;
    Serial.printf("[RF-TX] Sent %u pulses x%d @ %.2f MHz\n", (unsigned)count, repeats, freq_mhz);
    return true;
}

static uint32_t parse_sub_hex_be(const char *s) {
    uint32_t val = 0;
    while (*s) {
        while (*s == ' ' || *s == '\t') s++;
        if (!*s) break;
        char *end = nullptr;
        unsigned long b = strtoul(s, &end, 16);
        if (end == s) break;
        val = (val << 8) | (uint32_t)(b & 0xFF);
        s = end;
    }
    return val;
}

bool rf_sub_save_raw(const RfRawCapture *cap, char *saved_path_out, size_t path_sz) {
    if (!cap || !cap->pulses || cap->count == 0) return false;
    if (!instance.lockSPI(pdMS_TO_TICKS(1500))) return false;
    if (SD.cardType() == CARD_NONE) {
        instance.unlockSPI();
        return false;
    }
    if (!SD.exists("/subghz")) SD.mkdir("/subghz");

    char path[64];
    int idx = 1;
    do {
        snprintf(path, sizeof(path), "/subghz/cap_%03d.sub", idx++);
    } while (SD.exists(path) && idx < 999);

    File f = SD.open(path, FILE_WRITE);
    if (!f) {
        instance.unlockSPI();
        return false;
    }

    f.println("Filetype: Flipper SubGhz RAW File");
    f.println("Version: 1");
    f.printf("Frequency: %lu\n", (unsigned long)(cap->freq_mhz * 1000000.0f));
    f.println("Preset: FuriHalSubGhzPresetOok270Async");
    f.println("Protocol: RAW");
    for (uint16_t i = 0; i < cap->count; i++) {
        if ((i % 64) == 0) f.print("RAW_Data:");
        f.printf(" %ld", (long)cap->pulses[i]);
        if (((i + 1) % 64) == 0 || (i + 1) == cap->count) f.println();
    }
    f.close();
    instance.unlockSPI();

    if (saved_path_out && path_sz > 0) {
        strncpy(saved_path_out, path, path_sz - 1);
        saved_path_out[path_sz - 1] = '\0';
    }
    return true;
}

bool rf_sub_inspect(const char *path, float *freq_out, char *proto_out, size_t proto_sz,
                    uint32_t *key_out, uint16_t *count_out) {
    if (!path || !instance.lockSPI(pdMS_TO_TICKS(1000))) return false;
    File f = SD.open(path, FILE_READ);
    if (!f) {
        instance.unlockSPI();
        return false;
    }
    float freq = 433.92f;
    char proto[16] = "RAW";
    uint32_t key = 0;
    uint16_t cnt = 0;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.startsWith("Frequency:")) {
            freq = (float)strtoul(line.c_str() + 10, nullptr, 10) / 1000000.0f;
        } else if (line.startsWith("Protocol:")) {
            String v = line.substring(9); v.trim();
            strncpy(proto, v.c_str(), sizeof(proto) - 1);
        } else if (line.startsWith("Key:")) {
            key = parse_sub_hex_be(line.c_str() + 4);
        } else if (line.startsWith("RAW_Data:")) {
            const char *p = line.c_str() + 9;
            while (*p) {
                while (*p == ' ' || *p == '\t') p++;
                if (!*p) break;
                char *end = nullptr;
                strtol(p, &end, 10);
                if (end == p) break;
                cnt++;
                p = end;
            }
        }
    }
    f.close();
    instance.unlockSPI();
    if (freq_out) *freq_out = freq;
    if (proto_out && proto_sz > 0) {
        strncpy(proto_out, proto, proto_sz - 1);
        proto_out[proto_sz - 1] = '\0';
    }
    if (key_out) *key_out = key;
    if (count_out) *count_out = cnt;
    return true;
}

bool rf_sub_load_and_tx(const char *path, char *info_out, size_t info_sz) {
    if (!path) return false;
    int32_t *pulses = (int32_t *)ps_malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
    if (!pulses) pulses = (int32_t *)malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
    if (!pulses) return false;

    if (!instance.lockSPI(pdMS_TO_TICKS(1500))) {
        free(pulses);
        return false;
    }
    File f = SD.open(path, FILE_READ);
    if (!f) {
        instance.unlockSPI();
        free(pulses);
        return false;
    }

    float freq = 433.92f;
    char proto[16] = "RAW";
    uint32_t key = 0;
    uint16_t bits = 24;
    uint16_t te = 350;
    uint16_t cnt = 0;

    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.startsWith("Frequency:")) {
            freq = (float)strtoul(line.c_str() + 10, nullptr, 10) / 1000000.0f;
        } else if (line.startsWith("Protocol:")) {
            String v = line.substring(9); v.trim();
            strncpy(proto, v.c_str(), sizeof(proto) - 1);
        } else if (line.startsWith("Key:")) {
            key = parse_sub_hex_be(line.c_str() + 4);
        } else if (line.startsWith("Bit:")) {
            bits = (uint16_t)strtoul(line.c_str() + 4, nullptr, 10);
        } else if (line.startsWith("TE:")) {
            te = (uint16_t)strtoul(line.c_str() + 3, nullptr, 10);
        } else if (line.startsWith("RAW_Data:")) {
            const char *p = line.c_str() + 9;
            while (*p && cnt < RF_RAW_MAX_PULSES) {
                while (*p == ' ' || *p == '\t') p++;
                if (!*p) break;
                char *end = nullptr;
                long v = strtol(p, &end, 10);
                if (end == p) break;
                pulses[cnt++] = (int32_t)v;
                p = end;
            }
        }
    }
    f.close();
    instance.unlockSPI();

    int repeats = 2;
    if (cnt == 0 && strcasecmp(proto, "Princeton") == 0 && key != 0) {
        if (te < 150 || te > 1200) te = 350;
        if (bits == 0 || bits > 32) bits = 24;
        for (int b = (int)bits - 1; b >= 0 && cnt + 2 < RF_RAW_MAX_PULSES; b--) {
            if ((key >> b) & 1U) {
                pulses[cnt++] = te * 3;
                pulses[cnt++] = -te;
            } else {
                pulses[cnt++] = te;
                pulses[cnt++] = -(te * 3);
            }
        }
        pulses[cnt++] = te;
        pulses[cnt++] = -(te * 31);
        repeats = 5;
    } else if (cnt == 0 && strcasecmp(proto, "CAME") == 0 && key != 0) {
        if (te < 180 || te > 800) te = 320;
        if (bits == 0 || bits > 24) bits = 12;
        pulses[cnt++] = -(te * 36);
        pulses[cnt++] = te;
        for (int b = (int)bits - 1; b >= 0 && cnt + 2 < RF_RAW_MAX_PULSES; b--) {
            if ((key >> b) & 1U) {
                pulses[cnt++] = -te;
                pulses[cnt++] = te * 2;
            } else {
                pulses[cnt++] = -(te * 2);
                pulses[cnt++] = te;
            }
        }
        repeats = 5;
    }

    bool ok = false;
    if (cnt > 0) {
        ok = rf_raw_tx(freq, pulses, cnt, repeats);
    }
    if (info_out && info_sz > 0) {
        if (ok) {
            snprintf(info_out, info_sz, "TX OK: %s\n%.2f MHz\n%u pulses", proto, freq, (unsigned)cnt);
        } else {
            snprintf(info_out, info_sz, "UNSUPPORTED:\n%s", proto);
        }
    }
    free(pulses);
    return ok;
}

// --- ProtoPirate Engine Integration (T-Embed CC1101) ---
static char proto_rx_preset[32] = "Ook650Async";

static bool cc1101_tx_pulses_preset(float freq_mhz, const char *preset_name,
                                    const int32_t *pulses, size_t count) {
    if (!cc_hw_ok || !cc_radio || !pulses || count == 0) return false;
    if (jammer_active) rf_jammer_stop();
    if (raw_rx_active) rf_raw_rx_stop();
    scan_mode_active = false;

    const RfPreset *rp = rf_find_preset(preset_name ? String(preset_name) : String("Ook650Async"));
    cc1101_select_antenna(freq_mhz);
    instance.lockSPI(portMAX_DELAY);
    int16_t ret = cc_radio->begin(freq_mhz);
    if (ret == RADIOLIB_ERR_NONE) {
        if (rp && rp->modulation == 0) {
            cc_radio->setOOK(false);
            cc_radio->setFrequencyDeviation(rp->deviation > 0.1f ? rp->deviation : 2.38f);
            cc_radio->setRxBandwidth(rp->rxBW > 1.0f ? rp->rxBW : 270.0f);
        } else {
            cc_radio->setOOK(true);
            cc_radio->setRxBandwidth((rp && rp->rxBW > 1.0f) ? rp->rxBW : 650.0f);
        }
        cc_radio->setOutputPower(10);
        ret = cc_radio->transmitDirectAsync(0);
    }
    instance.unlockSPI();
    if (ret != RADIOLIB_ERR_NONE) {
        Serial.printf("[ProtoPirate] TX start failed (%d)\n", ret);
        return false;
    }

    pinMode(CC1101_GDO0, OUTPUT);
    digitalWrite(CC1101_GDO0, LOW);
    for (size_t i = 0; i < count; i++) {
        int32_t p = pulses[i];
        if (p == 0) continue;
        uint32_t us = (uint32_t)(p > 0 ? p : -p);
        if (us > 100000U) us = 100000U;
        digitalWrite(CC1101_GDO0, (p > 0) ? HIGH : LOW);
        esp_rom_delay_us(us);
    }
    digitalWrite(CC1101_GDO0, LOW);
    pinMode(CC1101_GDO0, INPUT);

    instance.lockSPI(portMAX_DELAY);
    cc_radio->setOOK(false);
    cc_radio->standby();
    cc_radio->sleep();
    instance.unlockSPI();
    radio_lifecycle_on = false;
    cc_in_rx_direct = false;
    return true;
}

bool rf_proto_rx_start(float freq_mhz, const char *preset_name) {
    if (!cc_hw_ok || !cc_radio) return false;
    if (jammer_active) rf_jammer_stop();
    scan_mode_active = false;

    if (!raw_rx_buf) {
        raw_rx_buf = (int32_t *)ps_malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
        if (!raw_rx_buf) raw_rx_buf = (int32_t *)malloc(RF_RAW_MAX_PULSES * sizeof(int32_t));
        if (!raw_rx_buf) return false;
    }

    rf_raw_rx_stop();
    rf_raw_rx_clear();
    raw_rx_freq_mhz = freq_mhz;
    strncpy(proto_rx_preset, preset_name ? preset_name : "Ook650Async", sizeof(proto_rx_preset) - 1);
    proto_rx_preset[sizeof(proto_rx_preset) - 1] = '\0';

    const RfPreset *rp = rf_find_preset(String(proto_rx_preset));
    cc1101_select_antenna(freq_mhz);
    instance.lockSPI(portMAX_DELAY);
    int16_t ret = cc_radio->begin(freq_mhz);
    if (ret == RADIOLIB_ERR_NONE) {
        if (rp && rp->modulation == 0) {
            cc_radio->setOOK(false);
            cc_radio->setFrequencyDeviation(rp->deviation > 0.1f ? rp->deviation : 2.38f);
            cc_radio->setRxBandwidth(rp->rxBW > 1.0f ? rp->rxBW : 270.0f);
        } else {
            cc_radio->setOOK(true);
            cc_radio->setRxBandwidth((rp && rp->rxBW > 1.0f) ? rp->rxBW : 650.0f);
        }
        ret = cc_radio->receiveDirectAsync();
    }
    instance.unlockSPI();
    if (ret != RADIOLIB_ERR_NONE) return false;

    cc_cur_freq = freq_mhz;
    radio_lifecycle_on = true;
    cc_in_rx_direct = true;
    pinMode(CC1101_GDO0, INPUT);
    raw_rx_active = true;
    attachInterrupt(digitalPinToInterrupt(CC1101_GDO0), raw_rx_isr, CHANGE);
    return true;
}

void rf_proto_rx_stop(void) { rf_raw_rx_stop(); }
bool rf_proto_rx_is_active(void) { return raw_rx_active; }
uint16_t rf_proto_rx_count(void) { return raw_rx_idx; }
float rf_proto_rx_rssi(void) { return rf_raw_rx_rssi(); }
void rf_proto_rx_clear(void) { rf_raw_rx_clear(); }

static String sub_get_field(const String &data, const char *key) {
    String prefix = String(key) + ":";
    int pos = 0;
    while (pos < (int)data.length()) {
        int nl = data.indexOf('\n', pos);
        String line = (nl < 0) ? data.substring(pos) : data.substring(pos, nl);
        line.trim();
        if (line.startsWith(prefix)) {
            String v = line.substring(prefix.length());
            v.trim();
            return v;
        }
        if (nl < 0) break;
        pos = nl + 1;
    }
    return "";
}

static String sub_set_field(const String &data, const char *key, const String &val) {
    String prefix = String(key) + ":";
    String out;
    bool replaced = false;
    int pos = 0;
    while (pos < (int)data.length()) {
        int nl = data.indexOf('\n', pos);
        String line = (nl < 0) ? data.substring(pos) : data.substring(pos, nl);
        String trimmed = line;
        trimmed.trim();
        if (trimmed.startsWith(prefix)) {
            out += prefix + " " + val + "\n";
            replaced = true;
        } else {
            out += line + "\n";
        }
        if (nl < 0) break;
        pos = nl + 1;
    }
    if (!replaced) out += prefix + " " + val + "\n";
    return out;
}

static bool proto_parse_decode_json(const String &json,
                                    char *proto_out, size_t proto_sz,
                                    char *text_out, size_t text_sz,
                                    char *sub_data_out, size_t sub_sz,
                                    bool *has_encoder_out) {
    JsonDocument doc;
    if (deserializeJson(doc, json) != DeserializationError::Ok) return false;
    if (!(doc["ok"] | false)) return false;
    JsonArray frames = doc["frames"].as<JsonArray>();
    if (frames.isNull() || frames.size() == 0) return false;
    JsonObject f0 = frames[0];
    const char *p = f0["protocol"] | "";
    const char *t = f0["text"] | "";
    const char *d = f0["data"] | "";
    if (!p[0]) return false;
    if (proto_out && proto_sz) { strncpy(proto_out, p, proto_sz - 1); proto_out[proto_sz - 1] = '\0'; }
    if (text_out && text_sz)   { strncpy(text_out, t, text_sz - 1);   text_out[text_sz - 1] = '\0'; }
    if (sub_data_out && sub_sz){ strncpy(sub_data_out, d, sub_sz - 1); sub_data_out[sub_sz - 1] = '\0'; }
    if (has_encoder_out) *has_encoder_out = f0["encoder"] | false;
    return true;
}

bool rf_proto_decode_capture(char *proto_out, size_t proto_sz,
                             char *text_out, size_t text_sz,
                             char *sub_data_out, size_t sub_sz,
                             bool *has_encoder_out) {
    if (!raw_rx_buf) return false;
    uint16_t cnt = raw_rx_idx;
    if (cnt < 24) return false;
    if (cnt > RF_RAW_MAX_PULSES) cnt = RF_RAW_MAX_PULSES;

    String sub;
    sub.reserve(cnt * 7 + 160);
    sub += "Filetype: Flipper SubGhz RAW File\nVersion: 1\n";
    sub += "Frequency: " + String((unsigned long)(raw_rx_freq_mhz * 1000000.0f)) + "\n";
    sub += "Preset: FuriHalSubGhzPreset" + String(proto_rx_preset) + "\n";
    sub += "Protocol: RAW\n";
    for (uint16_t i = 0; i < cnt; i++) {
        if ((i % 64) == 0) sub += "RAW_Data:";
        sub += " " + String((long)raw_rx_buf[i]);
        if (((i + 1) % 64) == 0 || (i + 1) == cnt) sub += "\n";
    }
    String json = rf_protocol_decode_json(sub.c_str());
    return proto_parse_decode_json(json, proto_out, proto_sz, text_out, text_sz,
                                   sub_data_out, sub_sz, has_encoder_out);
}

bool rf_proto_decode_file(const char *path,
                          char *proto_out, size_t proto_sz,
                          char *text_out, size_t text_sz,
                          char *sub_data_out, size_t sub_sz,
                          bool *has_encoder_out) {
    if (!path || !instance.lockSPI(pdMS_TO_TICKS(1500))) return false;
    File f = SD.open(path, FILE_READ);
    if (!f) {
        instance.unlockSPI();
        return false;
    }
    size_t sz = f.size();
    if (sz == 0 || sz > 131072) {
        f.close();
        instance.unlockSPI();
        return false;
    }
    String content;
    content.reserve(sz + 1);
    while (f.available()) content += (char)f.read();
    f.close();
    instance.unlockSPI();
    String json = rf_protocol_decode_json(content.c_str());
    return proto_parse_decode_json(json, proto_out, proto_sz, text_out, text_sz,
                                   sub_data_out, sub_sz, has_encoder_out);
}

bool rf_proto_emulate(const char *sub_data, int repeat,
                      bool inc_counter, int button_override,
                      char *updated_sub_out, size_t updated_sz,
                      char *text_out, size_t text_sz,
                      char *err_out, size_t err_sz) {
    if (!sub_data || !sub_data[0]) return false;
    if (repeat < 1) repeat = 1;
    if (repeat > 6) repeat = 6;

    String src(sub_data);
    String protoName = sub_get_field(src, "Protocol");
    const char *cntField = sub_get_field(src, "Cnt").isEmpty() ? "Counter" : "Cnt";
    const char *btnField = sub_get_field(src, "Btn").isEmpty() ? "Button" : "Btn";

    if (inc_counter) {
        String cStr = sub_get_field(src, cntField);
        if (!cStr.isEmpty()) {
            uint32_t c = (uint32_t)strtoul(cStr.c_str(), nullptr, 0) + 1U;
            if (strcmp(cntField, "Counter") == 0) c &= 65535U;
            else if (protoName == "Kia V1" || protoName == "Kia V2") c &= 4095U;
            else if (protoName == "Ford V0") c &= 524287U;
            else if (protoName == "Renault V0") c &= 255U;
            src = sub_set_field(src, cntField, String(c));
        }
    }
    if (button_override >= 0 && !sub_get_field(src, btnField).isEmpty()) {
        src = sub_set_field(src, btnField, String(button_override));
    }
    src = sub_set_field(src, "Repeat", String(repeat));

    String encJson = rf_protocol_encode_json(src.c_str());
    JsonDocument enc;
    if (deserializeJson(enc, encJson) != DeserializationError::Ok || !(enc["ok"] | false)) {
        const char *e = enc["error"] | "Encode failed";
        if (err_out && err_sz) { strncpy(err_out, e, err_sz - 1); err_out[err_sz - 1] = '\0'; }
        return false;
    }

    const char *raw_str = enc["raw"] | "";
    if (!raw_str[0]) {
        if (err_out && err_sz) strncpy(err_out, "Empty waveform", err_sz - 1);
        return false;
    }

    std::istringstream iss(raw_str);
    std::string line;
    float freq_mhz = 433.92f;
    std::string preset = "Ook650Async";
    std::vector<int32_t> pulses;
    while (std::getline(iss, line)) {
        if (line.compare(0, 10, "Frequency:") == 0) {
            uint32_t hz = strtoul(line.c_str() + 10, nullptr, 10);
            if (hz > 0) freq_mhz = hz / 1000000.0f;
        } else if (line.compare(0, 7, "Preset:") == 0) {
            std::string p = line.substr(7);
            size_t s = p.find_first_not_of(" \t\r");
            if (s != std::string::npos) preset = p.substr(s);
        } else if (line.compare(0, 9, "RAW_Data:") == 0 || line.compare(0, 9, "Data_RAW:") == 0) {
            std::istringstream vals(line.substr(9));
            long v;
            while (vals >> v) pulses.push_back((int32_t)v);
        }
    }

    if (!cc1101_tx_pulses_preset(freq_mhz, preset.c_str(), pulses.data(), pulses.size())) {
        if (err_out && err_sz) strncpy(err_out, "CC1101 TX failed", err_sz - 1);
        return false;
    }

    const char *upd = enc["updated"] | "";
    if (updated_sub_out && updated_sz && upd[0]) {
        strncpy(updated_sub_out, upd, updated_sz - 1);
        updated_sub_out[updated_sz - 1] = '\0';
        String refJson = rf_protocol_decode_json(updated_sub_out);
        proto_parse_decode_json(refJson, nullptr, 0, text_out, text_sz, nullptr, 0, nullptr);
    }
    return true;
}

bool rf_proto_save_sub(const char *sub_data, char *saved_path_out, size_t path_sz) {
    if (!sub_data || !sub_data[0]) return false;
    if (!instance.lockSPI(pdMS_TO_TICKS(1500))) return false;
    if (SD.cardType() == CARD_NONE) {
        instance.unlockSPI();
        return false;
    }
    if (!SD.exists("/subghz")) SD.mkdir("/subghz");
    char path[64];
    int idx = 1;
    do {
        snprintf(path, sizeof(path), "/subghz/pp_%03d.sub", idx++);
    } while (SD.exists(path) && idx < 999);

    File f = SD.open(path, FILE_WRITE);
    if (!f) {
        instance.unlockSPI();
        return false;
    }
    f.print(sub_data);
    f.close();
    instance.unlockSPI();
    if (saved_path_out && path_sz) {
        strncpy(saved_path_out, path, path_sz - 1);
        saved_path_out[path_sz - 1] = '\0';
    }
    return true;
}

bool rf_proto_replay_raw_capture(void) {
    if (!raw_rx_buf || raw_rx_idx < 12) return false;
    uint16_t cnt = raw_rx_idx;
    if (cnt > RF_RAW_MAX_PULSES) cnt = RF_RAW_MAX_PULSES;
    return cc1101_tx_pulses_preset(raw_rx_freq_mhz, proto_rx_preset, raw_rx_buf, cnt);
}
#else
static bool radio_configure(float freq_mhz) {
    int ret = radio.begin(freq_mhz, 125.0f, 9, 7,
                          RADIOLIB_SX126X_SYNC_WORD_PRIVATE,
                          22, 8, RF_TCXO_VOLTAGE);
    if (ret != RADIOLIB_ERR_NONE) {
        Serial.printf("[RF] Radio configure failed @ %.3f MHz (err %d)\n", freq_mhz, ret);
        return false;
    }
    radio.setOutputPower(22);
    radio.setDio2AsRfSwitch(true);
    return true;
}

bool rf_radio_wake(float freq_mhz) {
    if (radio_lifecycle_on) return true;

    lora_svc_stop();
    vTaskDelay(pdMS_TO_TICKS(100));

    instance.powerControl(POWER_RADIO, true);
    vTaskDelay(pdMS_TO_TICKS(50));

    if (!radio_configure(freq_mhz)) {
        instance.powerControl(POWER_RADIO, false);
        return false;
    }

    radio.standby();
    radio_lifecycle_on = true;
    Serial.printf("[RF] Radio warm @ %.3f MHz\n", freq_mhz);
    return true;
}

void rf_radio_sleep(void) {
    if (!radio_lifecycle_on) return;

    if (jammer_active) rf_jammer_stop();

    radio.standby();
    instance.powerControl(POWER_RADIO, false);
    radio_lifecycle_on = false;
    Serial.println("[RF] Radio powered down (lifecycle)");
}

static void jammer_task(void *arg) {
    float center_mhz = (float)jam_freq_hz / 1000000.0f;
    float step_mhz   = 0.010f;
    float range_mhz  = 1.0f;
    float start_mhz  = center_mhz - range_mhz;
    float end_mhz    = center_mhz + range_mhz;

    if (!rf_radio_wake(center_mhz)) {
        jammer_active = false;
        jammer_task_h = nullptr;
        vTaskDelete(nullptr);
        return;
    }

    radio.transmitDirect();
    Serial.printf("[RF] Jammer active @ %.3f MHz (range ±%.0f kHz, step %.0f kHz)\n",
                  center_mhz, range_mhz * 1000.0f, step_mhz * 1000.0f);

    while (jammer_active) {
        for (float f = start_mhz; f <= end_mhz && jammer_active; f += step_mhz) {
            radio.setFrequency(f);
            esp_rom_delay_us(100);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    radio.standby();
    instance.powerControl(POWER_RADIO, false);
    radio_lifecycle_on = false;
    Serial.println("[RF] Jammer stopped");
    jammer_task_h = nullptr;
    vTaskDelete(nullptr);
}

static void tesla_task(void *arg) {
    Serial.println("[RF] Tesla: task started");

    if (!radio_configure(433.92f)) {
        Serial.println("[RF] Tesla: radio configure failed");
        tesla_sending = false;
        tesla_task_h  = nullptr;
        vTaskDelete(nullptr);
        return;
    }

    radio.transmitDirect();
    esp_rom_delay_us(500);
    radio.standby();
    esp_rom_delay_us(200);

    Serial.println("[RF] Tesla: PLL warm-up done, sending burst...");

    for (size_t i = 0; i < TESLA_RAW_LEN; i++) {
        if (i % 2 == 0) {
            radio.transmitDirect();
        } else {
            radio.standby();
        }
        esp_rom_delay_us(TESLA_RAW[i]);
    }

    radio.standby();

    if (radio_lifecycle_on) {
        radio_configure((float)jam_freq_hz / 1000000.0f);
        radio.standby();
    } else {
        instance.powerControl(POWER_RADIO, false);
    }

    Serial.println("[RF] Tesla: burst done");
    tesla_sending = false;
    tesla_task_h  = nullptr;
    vTaskDelete(nullptr);
}

void rf_service_init(void) {
    Serial.println("[RF] Service initialized");
}

bool rf_cc1101_is_ready(void) { return false; }
int16_t rf_cc1101_version(void) { return -1; }
float rf_cc1101_read_rssi(float freq_mhz) { (void)freq_mhz; return -120.0f; }
int rf_cc1101_scan_count(void) { return 0; }
float rf_cc1101_scan_freq_mhz(int idx) { (void)idx; return 433.92f; }
float rf_cc1101_scan_channel(int idx) { (void)idx; return -120.0f; }
bool rf_raw_rx_start(float freq_mhz) { (void)freq_mhz; return false; }
void rf_raw_rx_stop(void) {}
bool rf_raw_rx_is_active(void) { return false; }
uint16_t rf_raw_rx_count(void) { return 0; }
float rf_raw_rx_rssi(void) { return -120.0f; }
bool rf_raw_rx_get_capture(RfRawCapture *out) { (void)out; return false; }
void rf_raw_rx_clear(void) {}
bool rf_raw_tx(float freq_mhz, const int32_t *pulses, uint16_t count, int repeats) {
    (void)freq_mhz; (void)pulses; (void)count; (void)repeats; return false;
}
bool rf_sub_save_raw(const RfRawCapture *cap, char *saved_path_out, size_t path_sz) {
    (void)cap; (void)saved_path_out; (void)path_sz; return false;
}
bool rf_sub_inspect(const char *path, float *freq_out, char *proto_out, size_t proto_sz,
                    uint32_t *key_out, uint16_t *count_out) {
    (void)path; (void)freq_out; (void)proto_out; (void)proto_sz; (void)key_out; (void)count_out; return false;
}
bool rf_sub_load_and_tx(const char *path, char *info_out, size_t info_sz) {
    (void)path; (void)info_out; (void)info_sz; return false;
}
bool rf_proto_rx_start(float freq_mhz, const char *preset_name) {
    (void)freq_mhz; (void)preset_name; return false;
}
void rf_proto_rx_stop(void) {}
bool rf_proto_rx_is_active(void) { return false; }
uint16_t rf_proto_rx_count(void) { return 0; }
float rf_proto_rx_rssi(void) { return -120.0f; }
void rf_proto_rx_clear(void) {}
bool rf_proto_decode_capture(char *p, size_t ps, char *t, size_t ts,
                             char *s, size_t ss, bool *e) {
    (void)p; (void)ps; (void)t; (void)ts; (void)s; (void)ss; (void)e; return false;
}
bool rf_proto_decode_file(const char *path, char *p, size_t ps, char *t, size_t ts,
                          char *s, size_t ss, bool *e) {
    (void)path; (void)p; (void)ps; (void)t; (void)ts; (void)s; (void)ss; (void)e; return false;
}
bool rf_proto_emulate(const char *sd, int r, bool ic, int bo,
                      char *us, size_t usz, char *t, size_t ts, char *er, size_t es) {
    (void)sd; (void)r; (void)ic; (void)bo; (void)us; (void)usz;
    (void)t; (void)ts; (void)er; (void)es; return false;
}
bool rf_proto_save_sub(const char *sd, char *p, size_t ps) {
    (void)sd; (void)p; (void)ps; return false;
}
bool rf_proto_replay_raw_capture(void) { return false; }
#endif

bool rf_jammer_start(uint32_t freq_hz) {
    if (jammer_active) return true;

    jam_freq_hz   = freq_hz;
    jammer_active = true;

    xTaskCreatePinnedToCore(
        jammer_task, "rf_jammer", 4096, nullptr, 5, &jammer_task_h, 0
    );
    return true;
}

void rf_jammer_stop(void) {
    if (!jammer_active) return;
    jammer_active = false;

    uint32_t wait_start = millis();
    while (jammer_task_h != nullptr && (millis() - wait_start < 500)) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (jammer_task_h != nullptr) {
        Serial.println("[RF] Jammer task did not exit in time, force killing");
        vTaskDelete(jammer_task_h);
        jammer_task_h = nullptr;
        radio.standby();
        if (!radio_lifecycle_on) {
            instance.powerControl(POWER_RADIO, false);
        }
    }
    Serial.println("[RF] Jammer stopped");
}

bool rf_jammer_is_active(void) { return jammer_active; }
uint32_t rf_jammer_get_freq(void) { return jam_freq_hz; }

void rf_tesla_send(void) {
    if (tesla_sending || jammer_active) return;
    if (radio_lifecycle_on) {
        rf_radio_sleep();
    }
    if (!radio_lifecycle_on) {
        if (!rf_radio_wake(433.92f)) return;
    }
    tesla_sending = true;

    xTaskCreatePinnedToCore(
        tesla_task, "rf_tesla", 4096, nullptr, 6, &tesla_task_h, 1
    );
}

bool rf_tesla_is_sending(void) { return tesla_sending; }

static const uint32_t common_frequencies[] = {
    315000000, 318000000, 390000000, 433075000, 433420000,
    433889000, 433920000, 434420000, 434775000, 438900000,
    868350000, 868850000, 868950000, 915000000, 925000000
};
#define COMMON_FREQ_COUNT (sizeof(common_frequencies) / sizeof(common_frequencies[0]))

struct FreqRange {
    uint32_t start;
    uint32_t end;
};

static const FreqRange scan_ranges[] = {
    {300000000, 348000000},
    {387000000, 464000000},
    {779000000, 928000000},
};
#define RANGE_COUNT (sizeof(scan_ranges) / sizeof(scan_ranges[0]))

void rf_service_loop(void) {
    (void)tesla_pending;
}

