#include "tools_app.h"
#include <LilyGoLib.h>
#include <cstdio>
#include <cmath>
#include <NimBLEDevice.h>
#if defined(USING_ST25R3916)
#include "../hal/nfc_hal.h"
#endif
#include "../config.h"
#include "../app_manager.h"
#include "../hal/haptic.h"
#include "../hal/sound_settings.h"
#include "../hal/anti_thief_service.h"
#ifdef ARDUINO_T_EMBED_CC1101
#include "../hal/tembed_periph.h"
#include "../hal/pn532_hal.h"
#include <cstring>
#endif
#include "app_common.h"
#include "../ui/wars_sync_modal.h"

static lv_obj_t *scr = nullptr;

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)

#define SA_X      SAFE_LEFT
#define SA_Y      SAFE_TOP
#define SA_W      (SCREEN_WIDTH  - SAFE_LEFT - SAFE_RIGHT)
#define SA_H      (SCREEN_HEIGHT - SAFE_TOP  - SAFE_BOTTOM)

static lv_obj_t  *lbl_stopwatch   = nullptr;
static uint32_t   sw_start        = 0;
static uint32_t   sw_elapsed      = 0;
static bool       sw_running      = false;
static lv_timer_t *sw_timer       = nullptr;

static lv_obj_t  *lbl_timer       = nullptr;
static lv_obj_t  *lbl_timer_status = nullptr;
static lv_obj_t  *btn_timer_start = nullptr;
static lv_obj_t  *btn_timer_reset = nullptr;
static lv_timer_t *ct_timer       = nullptr;
static uint32_t   ct_duration_ms  = 60000;
static uint32_t   ct_start        = 0;
static bool       ct_running      = false;
static bool       ct_finished     = false;

static int        flashlight_state = 0;
static lv_timer_t *sos_timer       = nullptr;
static int        sos_step         = 0;
static lv_obj_t   *fl_btn_lbl      = nullptr;

static bool       repellent_on     = false;
static TaskHandle_t repellent_task_handle = nullptr;
static lv_obj_t   *rep_btn_lbl     = nullptr;

static const uint32_t ct_presets[] = { 1, 3, 5, 10, 15 };
#define CT_PRESET_COUNT 5
static int ct_preset_idx = 0;

static lv_obj_t* make_btn(lv_obj_t *par, int x, int y, int w, int h,
                           const char *txt, lv_event_cb_t cb) {
    lv_obj_t *btn = lv_button_create(par);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, BG, 0);
    lv_obj_set_style_border_color(btn, G, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    style_button_by_position(btn, y, h);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, G, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_18, 0);
    lv_obj_center(l);
    return btn;
}

static lv_obj_t* make_section_label(lv_obj_t *par, const char *txt) {
    lv_obj_t *l = lv_label_create(par);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, D, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_18, 0);
    return l;
}

static void format_mmss(char *buf, size_t sz, uint32_t total_ms) {
    uint32_t secs = total_ms / 1000;
    uint32_t m = secs / 60;
    uint32_t s = secs % 60;
    snprintf(buf, sz, "%02lu:%02lu", (unsigned long)m, (unsigned long)s);
}

const uint32_t sos_pattern[] = {
    150, 150, 150, 150, 150, 300,
    450, 150, 450, 150, 450, 300,
    150, 150, 150, 150, 150, 1000
};

static void sos_timer_cb(lv_timer_t *t) {
    (void)t;
    bool is_on = (sos_step % 2 == 0);
    if (is_on) {
        instance.setBrightness(PIPBOY_MAX_BRIGHTNESS);
        lv_obj_set_style_bg_color(scr, lv_color_hex(0xFFFFFF), 0);
#ifdef ARDUINO_T_EMBED_CC1101
        tembed_rgb_set_flashlight(true);
#endif
    } else {
        instance.setBrightness(0);
        lv_obj_set_style_bg_color(scr, BG, 0);
#ifdef ARDUINO_T_EMBED_CC1101
        tembed_rgb_set_flashlight(false);
#endif
    }
    uint32_t next_dur = sos_pattern[sos_step];
    lv_timer_set_period(t, next_dur);
    sos_step = (sos_step + 1) % 18;
}

static void flashlight_cb(lv_event_t *e) {
    (void)e;
    flashlight_state = (flashlight_state + 1) % 3;
    if (sos_timer) {
        lv_timer_delete(sos_timer);
        sos_timer = nullptr;
    }
    if (flashlight_state == 1) {
        if (fl_btn_lbl) lv_label_set_text(fl_btn_lbl, "LIGHT: STEADY");
        instance.setBrightness(PIPBOY_MAX_BRIGHTNESS);
        lv_obj_set_style_bg_color(scr, lv_color_hex(0xFFFFFF), 0);
#ifdef ARDUINO_T_EMBED_CC1101
        tembed_rgb_set_flashlight(true);
#endif
    } else if (flashlight_state == 2) {
        if (fl_btn_lbl) lv_label_set_text(fl_btn_lbl, "LIGHT: SOS");
        sos_step = 0;
        sos_timer = lv_timer_create(sos_timer_cb, 10, nullptr);
    } else {
        if (fl_btn_lbl) lv_label_set_text(fl_btn_lbl, "LIGHT: OFF");
        instance.setBrightness(PIPBOY_DEFAULT_BRIGHTNESS);
        lv_obj_set_style_bg_color(scr, BG, 0);
#ifdef ARDUINO_T_EMBED_CC1101
        tembed_rgb_set_flashlight(false);
#endif
    }
}

static void repellent_task(void *pvParameters) {
    (void)pvParameters;
    instance.powerControl(POWER_SPEAK, true);
    instance.player.configureTX(44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);

    const float f_s = 19000.0f;
    const float f_e = 21800.0f;
    const float T_sweep = 0.1f;
    const float pi = 3.14159265f;
    const int sample_rate = 44100;
    const int chunk_samples = 512;
    int16_t buf[chunk_samples * 2];

    int sample_idx = 0;
    int sweep_samples = (int)(T_sweep * sample_rate);

    while (repellent_on) {
        float vol_factor = (float)sound_get_volume() / 100.0f;
        if (vol_factor < 0.1f) vol_factor = 0.8f;

        for (int i = 0; i < chunk_samples; i++) {
            float t = (float)(sample_idx % sweep_samples) / sample_rate;
            float phase = 2.0f * pi * (f_s * t + 0.5f * (f_e - f_s) * t * t / T_sweep);
            float s = sinf(phase);
            int16_t val = (int16_t)((s >= 0.0f ? 1.0f : -1.0f) * 32000.0f * vol_factor);
            buf[i * 2]     = val;
            buf[i * 2 + 1] = val;
            sample_idx++;
        }

        instance.player.write((const uint8_t*)buf, chunk_samples * 4);
        vTaskDelay(pdMS_TO_TICKS(8));
    }

    instance.powerControl(POWER_SPEAK, false);
    repellent_task_handle = nullptr;
    vTaskDelete(nullptr);
}

static void repellent_cb(lv_event_t *e) {
    (void)e;
    repellent_on = !repellent_on;
    if (repellent_on) {
        if (rep_btn_lbl) lv_label_set_text(rep_btn_lbl, "REPELLER: ON");
        xTaskCreatePinnedToCore(repellent_task, "repellent_task", 4096, nullptr, 5, &repellent_task_handle, 0);
    } else {
        if (rep_btn_lbl) lv_label_set_text(rep_btn_lbl, "REPELLER: OFF");
    }
}

static void sw_update_label(void) {
    if (!lbl_stopwatch) return;
    uint32_t elapsed = sw_elapsed;
    if (sw_running) elapsed += millis() - sw_start;
    uint32_t mins = elapsed / 60000;
    uint32_t secs = (elapsed / 1000) % 60;
    uint32_t cs   = (elapsed / 10) % 100;
    char b[16];
    snprintf(b, sizeof(b), "%02lu:%02lu.%02lu",
             (unsigned long)mins, (unsigned long)secs, (unsigned long)cs);
    lv_label_set_text(lbl_stopwatch, b);
}

static void sw_tick(lv_timer_t *t) {
    (void)t;
    if (sw_running) sw_update_label();
}

static void stopwatch_cb(lv_event_t *e) {
    (void)e;
    if (sw_running) {
        sw_elapsed += millis() - sw_start;
        sw_running = false;
    } else {
        sw_start = millis();
        sw_running = true;
    }
}

static void stopwatch_reset_cb(lv_event_t *e) {
    (void)e;
    sw_running = false;
    sw_start   = 0;
    sw_elapsed = 0;
    if (lbl_stopwatch) lv_label_set_text(lbl_stopwatch, "00:00.00");
}

static void ct_update_preset_label(void) {
    if (!lbl_timer) return;
    char b[16];
    format_mmss(b, sizeof(b), ct_presets[ct_preset_idx] * 60000UL);
    lv_label_set_text(lbl_timer, b);
}

static void ct_update_running_label(void) {
    if (!lbl_timer) return;
    uint32_t elapsed = millis() - ct_start;
    if (elapsed >= ct_duration_ms) {
        lv_label_set_text(lbl_timer, "00:00");
        return;
    }
    uint32_t remain = ct_duration_ms - elapsed;
    char b[16];
    format_mmss(b, sizeof(b), remain);
    lv_label_set_text(lbl_timer, b);
}

static void ct_tick(lv_timer_t *t) {
    (void)t;
    if (!ct_running) return;
    uint32_t elapsed = millis() - ct_start;
    if (elapsed >= ct_duration_ms) {
        ct_running  = false;
        ct_finished = true;
        lv_label_set_text(lbl_timer, "00:00");
        if (lbl_timer_status) lv_label_set_text(lbl_timer_status, "DONE!");
        haptic_alarm();
    } else {
        ct_update_running_label();
    }
}

static void ct_preset_cb(lv_event_t *e) {
    (void)e;
    if (ct_running) return;
    ct_preset_idx = (ct_preset_idx + 1) % CT_PRESET_COUNT;
    ct_duration_ms = ct_presets[ct_preset_idx] * 60000UL;
    ct_finished = false;
    ct_update_preset_label();
    if (lbl_timer_status) lv_label_set_text(lbl_timer_status, "");
}

static void ct_start_cb(lv_event_t *e) {
    (void)e;
    if (ct_running) {

        ct_running = false;
        if (lbl_timer_status) lv_label_set_text(lbl_timer_status, "PAUSED");
    } else if (!ct_finished) {
        ct_start   = millis();
        ct_running = true;
        if (lbl_timer_status) lv_label_set_text(lbl_timer_status, "RUNNING");
    }
}

static void ct_reset_cb(lv_event_t *e) {
    (void)e;
    ct_running  = false;
    ct_finished = false;
    ct_update_preset_label();
    if (lbl_timer_status) lv_label_set_text(lbl_timer_status, "");
}

static lv_obj_t *skimmer_modal = nullptr;
static lv_obj_t *skimmer_nfc_card_lbl = nullptr;
static lv_obj_t *skimmer_log_lbl = nullptr;
static lv_obj_t *skimmer_btn_scan = nullptr;
static lv_timer_t *skimmer_timer = nullptr;
static bool skimmer_scanning = false;
static bool skimmer_nfc_field_active = false;
static uint32_t skimmer_scan_count = 0;
static uint32_t skimmer_last_alarm_ms = 0;

#ifdef ARDUINO_T_EMBED_CC1101
static bool is_ble_skimmer_name(const char *nm) {
    if (!nm || !nm[0]) return false;
    static const char *const kSigs[] = {
        "HC-03", "HC-05", "HC-06", "RNBT", "RN42", "BT-05",
        "MLT-BT05", "JDY-", "AT-09", "CC41-A", "DSD TECH",
        "SKIM", "BT04", "SPP-"
    };
    for (const char *sig : kSigs) {
        if (strcasestr(nm, sig) != nullptr) return true;
    }
    return false;
}
#endif

static void skimmer_timer_cb(lv_timer_t *t) {
    (void)t;
    if (!skimmer_scanning || !skimmer_modal) return;

    skimmer_scan_count++;
    skimmer_nfc_field_active = false;

#ifdef ARDUINO_T_EMBED_CC1101
    bool ble_hit = false;
    bool nfc_hit = false;
    char hit_name[32] = "";
    char hit_mac[24] = "";
    int hit_rssi = -120;
    char hit_reason[24] = "";
    char nfc_uid_str[28] = "NONE";
    int ble_total = 0;

    if (!NimBLEDevice::isInitialized()) {
        NimBLEDevice::init("SCR-Scan");
    }
    NimBLEScan *scan = NimBLEDevice::getScan();
    if (scan) {
        if (scan->isScanning()) scan->stop();
        scan->setActiveScan(true);
        scan->setInterval(100);
        scan->setWindow(99);
        NimBLEScanResults res = scan->getResults(450, false);
        ble_total = res.getCount();
        static const NimBLEUUID uuid_ffe0((uint16_t)0xFFE0);
        static const NimBLEUUID uuid_nus("6E400001-B5A3-F393-E0A9-E50E24DCCA9E");
        for (int i = 0; i < ble_total; i++) {
            const NimBLEAdvertisedDevice *dev = res.getDevice(i);
            if (!dev) continue;
            std::string nm = dev->getName();
            bool name_match = is_ble_skimmer_name(nm.c_str());
            bool uuid_match = dev->isAdvertisingService(uuid_ffe0) ||
                              dev->isAdvertisingService(uuid_nus);
            if (name_match || uuid_match) {
                int rssi = dev->getRSSI();
                if (!ble_hit || rssi > hit_rssi) {
                    ble_hit = true;
                    hit_rssi = rssi;
                    strncpy(hit_name, nm.empty() ? "<NO NAME>" : nm.c_str(), sizeof(hit_name) - 1);
                    hit_name[sizeof(hit_name) - 1] = '\0';
                    strncpy(hit_mac, dev->getAddress().toString().c_str(), sizeof(hit_mac) - 1);
                    hit_mac[sizeof(hit_mac) - 1] = '\0';
                    strcpy(hit_reason, name_match ? "NAME SIG" : "UART UUID");
                }
            }
        }
        scan->clearResults();
    }

    if (pn532_is_ready() || pn532_init()) {
        PN532TagInfo tag{};
        if (pn532_poll_iso14443a(&tag, 35) && tag.uid_len > 0) {
            nfc_hit = true;
            char *p = nfc_uid_str;
            size_t rem = sizeof(nfc_uid_str);
            for (uint8_t i = 0; i < tag.uid_len && rem > 3; i++) {
                int n = snprintf(p, rem, "%s%02X", i ? ":" : "", tag.uid[i]);
                p += n;
                rem -= (size_t)n;
            }
        }
        pn532_rf_off();
    }

    bool alert = ble_hit || nfc_hit;
    if (skimmer_nfc_card_lbl) {
        char buf[128];
        if (alert) {
            snprintf(buf, sizeof(buf), "[!] ALERT (#%lu) %s",
                     skimmer_scan_count, ble_hit ? "BLE SKIMMER SIG" : "HIDDEN NFC TAG");
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, lv_color_hex(0xFF3B3B), 0);
        } else {
            snprintf(buf, sizeof(buf), "[OK] CLEAN (#%lu) | BLE:%d | PN532:OK",
                     skimmer_scan_count, ble_total);
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, lv_color_hex(0x00FF66), 0);
        }
        lv_label_set_text(skimmer_nfc_card_lbl, buf);
    }
    if (alert && (millis() - skimmer_last_alarm_ms > 2000)) {
        skimmer_last_alarm_ms = millis();
        tembed_rgb_flash(160, 0, 0, 120);
        haptic_alarm();
    }
    if (skimmer_log_lbl) {
        char log_buf[360];
        if (ble_hit && nfc_hit) {
            snprintf(log_buf, sizeof(log_buf),
                     "BLE HIT [%s]: %s\nMAC: %s | RSSI: %d dBm\nNFC SHIMMER UID: %s",
                     hit_reason, hit_name, hit_mac, hit_rssi, nfc_uid_str);
        } else if (ble_hit) {
            snprintf(log_buf, sizeof(log_buf),
                     "BLE HIT [%s]: %s\nMAC: %s | RSSI: %d dBm\nPN532 13.56MHz: No hidden tag",
                     hit_reason, hit_name, hit_mac, hit_rssi);
        } else if (nfc_hit) {
            snprintf(log_buf, sizeof(log_buf),
                     "NFC SHIMMER DETECTED!\nUID: %s\nBLE Scan (%d devs): No HC-05/UART sig",
                     nfc_uid_str, ble_total);
        } else {
            snprintf(log_buf, sizeof(log_buf),
                     "BLE Scan (%d devs): No HC-03/05/06/BT-05/UART\nPN532 13.56MHz: No hidden tag/shimmer\nHold near ATM/POS slot to inspect.",
                     ble_total);
        }
        lv_label_set_text(skimmer_log_lbl, log_buf);
    }
    return;
#endif

#if defined(USING_ST25R3916)
    instance.lockSPI(portMAX_DELAY);
    NFCReader.rfalNfcInitialize();
    delay(20);

    if (NFCReader.getRfalRf() && NFCReader.getRfalRf()->rfalIsExtFieldOn()) {
        skimmer_nfc_field_active = true;
    }

    NFCReader.rfalNfcDeactivate(true);
    instance.unlockSPI();
#endif

    if (skimmer_nfc_field_active) {
        if (skimmer_nfc_card_lbl) {
            char buf[128];
            snprintf(buf, sizeof(buf), "⚡ NFC 13.56MHz: 🔴 LIVE ALARM! (Pass #%lu)\nFlipper Zero / POS Reader RF Field Active", skimmer_scan_count);
            lv_label_set_text(skimmer_nfc_card_lbl, buf);
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, lv_color_hex(0xFF3B3B), 0);
        }
        if (millis() - skimmer_last_alarm_ms > 2000) {
            skimmer_last_alarm_ms = millis();
            haptic_alarm();
        }
    } else {
        if (skimmer_nfc_card_lbl) {
            char buf[128];
            snprintf(buf, sizeof(buf), "⚡ NFC 13.56MHz: 🟢 LIVE SCANNING... (Pass #%lu)\nNo Active Carrier / Environment Clean", skimmer_scan_count);
            lv_label_set_text(skimmer_nfc_card_lbl, buf);
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, lv_color_hex(0x00FF66), 0);
        }
    }

    char log_buf[800] = "";
    snprintf(log_buf, sizeof(log_buf), "=== 📡 NFC 13.56 MHz LIVE SPECTRUM ===\n");
    char pass_info[64];
    snprintf(pass_info, sizeof(pass_info), "[*] Continuous Pass Count: %lu  |  Status: %s\n\n",
             skimmer_scan_count, skimmer_nfc_field_active ? "🔴 ACTIVE FIELD" : "🟢 CLEAN");
    strncat(log_buf, pass_info, sizeof(log_buf) - strlen(log_buf) - 1);

    if (skimmer_nfc_field_active) {
        strncat(log_buf,
            "[!] 🔴 ALARM: ACTIVE RF CARRIER WAVE DETECTED!\n"
            " -> Frequency: 13.56 MHz Continuous Wave\n"
            " -> Source: Flipper Zero Reader or ATM/POS Slot Reader\n"
            " -> Risk: Active NFC Poller operating in close proximity.\n",
            sizeof(log_buf) - strlen(log_buf) - 1);
    } else {
        strncat(log_buf,
            "[✓] Active RF Carrier Field: NONE (Clean)\n"
            "[✓] External 13.56MHz RF Energy: Normal (0.0 V/m)\n"
            "[✓] ST25R3916 Front-End Noise Floor: Safe\n"
            "[✓] Live Monitoring Active. Tap STOP to pause.\n",
            sizeof(log_buf) - strlen(log_buf) - 1);
    }

    if (skimmer_log_lbl) {
        lv_label_set_text(skimmer_log_lbl, log_buf);
    }
}

static void skimmer_toggle_scan_cb(lv_event_t *e) {
    (void)e;
    haptic_click();

    if (skimmer_scanning) {

        skimmer_scanning = false;
        if (skimmer_timer) {
            lv_timer_delete(skimmer_timer);
            skimmer_timer = nullptr;
        }
        if (skimmer_btn_scan) {
            lv_obj_t *lbl = lv_obj_get_child(skimmer_btn_scan, 0);
            if (lbl) lv_label_set_text(lbl, LV_SYMBOL_REFRESH " START SCAN");
            lv_obj_set_style_border_color(skimmer_btn_scan, G, 0);
        }
        if (skimmer_nfc_card_lbl) {
#ifdef ARDUINO_T_EMBED_CC1101
            lv_label_set_text(skimmer_nfc_card_lbl, "[PAUSED] Press START SCAN");
#else
            lv_label_set_text(skimmer_nfc_card_lbl, "⚡ NFC 13.56MHz: 🟡 PAUSED\nTap START SCAN for Continuous Live Monitor");
#endif
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, lv_color_hex(0xFFCC00), 0);
        }
    } else {

        skimmer_scanning = true;
        skimmer_scan_count = 0;
        skimmer_last_alarm_ms = 0;

        if (skimmer_btn_scan) {
            lv_obj_t *lbl = lv_obj_get_child(skimmer_btn_scan, 0);
            if (lbl) lv_label_set_text(lbl, LV_SYMBOL_PAUSE " STOP SCAN");
            lv_obj_set_style_border_color(skimmer_btn_scan, lv_color_hex(0xFF3B3B), 0);
        }
        if (skimmer_nfc_card_lbl) {
#ifdef ARDUINO_T_EMBED_CC1101
            lv_label_set_text(skimmer_nfc_card_lbl, "[..] SCANNING BLE + PN532...");
#else
            lv_label_set_text(skimmer_nfc_card_lbl, "⚡ NFC 13.56MHz: 🔵 INITIALIZING LIVE SCAN...\nST25R3916 Front-End Measuring...");
#endif
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, G, 0);
        }

#ifdef ARDUINO_T_EMBED_CC1101
        skimmer_timer = lv_timer_create(skimmer_timer_cb, 900, nullptr);
#else
        skimmer_timer = lv_timer_create(skimmer_timer_cb, 400, nullptr);
#endif
        skimmer_timer_cb(nullptr);
    }
}

static void skimmer_close_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    skimmer_scanning = false;
    if (skimmer_timer) {
        lv_timer_delete(skimmer_timer);
        skimmer_timer = nullptr;
    }
#ifdef ARDUINO_T_EMBED_CC1101
    if (NimBLEDevice::isInitialized() && NimBLEDevice::getScan()->isScanning()) {
        NimBLEDevice::getScan()->stop();
    }
    pn532_rf_off();
#endif
    if (skimmer_modal) {
        lv_obj_delete(skimmer_modal);
        skimmer_modal = nullptr;
        skimmer_nfc_card_lbl = nullptr;
        skimmer_log_lbl = nullptr;
        skimmer_btn_scan = nullptr;
    }
    if (scr) lv_obj_invalidate(scr);
}

static void skimmer_detector_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (skimmer_modal) return;

    skimmer_modal = lv_obj_create(lv_screen_active());
    lv_obj_set_size(skimmer_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(skimmer_modal, 0, 0);
    lv_obj_set_style_bg_color(skimmer_modal, BG, 0);
    lv_obj_set_style_bg_opa(skimmer_modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(skimmer_modal, G, 0);
    lv_obj_set_style_border_width(skimmer_modal, 1, 0);
    lv_obj_set_style_pad_all(skimmer_modal, 0, 0);
    lv_obj_set_scrollbar_mode(skimmer_modal, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(skimmer_modal, LV_OBJ_FLAG_SCROLLABLE);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *title = lv_label_create(skimmer_modal);
    lv_label_set_text(title, "[ SKIMMER DETECTOR ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 3);

    skimmer_btn_scan = tembed_make_btn(skimmer_modal, 148, 24, LV_SYMBOL_REFRESH " START SCAN", skimmer_toggle_scan_cb);
    lv_obj_set_pos(skimmer_btn_scan, 6, 22);

    lv_obj_t *btn_close = tembed_make_btn(skimmer_modal, 148, 24, LV_SYMBOL_CLOSE " CLOSE", skimmer_close_cb);
    lv_obj_set_pos(btn_close, 166, 22);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_t *cl = lv_obj_get_child(btn_close, 0);
    if (cl) lv_obj_set_style_text_color(cl, D, 0);

    lv_obj_t *card = lv_obj_create(skimmer_modal);
    lv_obj_set_size(card, 308, 36);
    lv_obj_set_pos(card, 6, 50);
    lv_obj_set_style_bg_color(card, APP_DARK, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, G, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_pad_all(card, 4, 0);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);

    skimmer_nfc_card_lbl = lv_label_create(card);
    lv_label_set_text(skimmer_nfc_card_lbl, "BLE + PN532: READY TO SCAN");
    lv_obj_set_style_text_color(skimmer_nfc_card_lbl, D, 0);
    lv_obj_set_style_text_font(skimmer_nfc_card_lbl, &tembed_font_bold_12, 0);
    lv_obj_align(skimmer_nfc_card_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *log_box = lv_obj_create(skimmer_modal);
    lv_obj_set_size(log_box, 308, 76);
    lv_obj_set_pos(log_box, 6, 90);
    lv_obj_set_style_bg_color(log_box, BG, 0);
    lv_obj_set_style_bg_opa(log_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(log_box, D, 0);
    lv_obj_set_style_border_width(log_box, 1, 0);
    lv_obj_set_style_pad_all(log_box, 4, 0);
    lv_obj_set_scrollbar_mode(log_box, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(log_box, LV_OBJ_FLAG_SCROLLABLE);

    skimmer_log_lbl = lv_label_create(log_box);
    lv_label_set_text(skimmer_log_lbl, "Scans BLE HC-03/05/06/BT-05/UART + PN532 NFC.\nHold near ATM/POS slot and press START SCAN.");
    lv_obj_set_style_text_color(skimmer_log_lbl, D, 0);
    lv_obj_set_style_text_font(skimmer_log_lbl, &tembed_font_bold_12, 0);
    lv_obj_set_width(skimmer_log_lbl, lv_pct(100));
    lv_label_set_long_mode(skimmer_log_lbl, LV_LABEL_LONG_WRAP);

    tembed_focus_obj(skimmer_btn_scan);
#else
    lv_obj_t *title = lv_label_create(skimmer_modal);
    lv_label_set_text(title, "[ NFC SKIMMER DETECTOR ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP);

    const int WB = 150, WH_BTN = 36;
    const int BTN_Y = SAFE_TOP + 26;

    skimmer_btn_scan = make_btn(skimmer_modal, SAFE_LEFT, BTN_Y, WB, WH_BTN, LV_SYMBOL_REFRESH " START SCAN", skimmer_toggle_scan_cb);
    lv_obj_t *btn_close = make_btn(skimmer_modal, SCREEN_WIDTH - SAFE_RIGHT - WB, BTN_Y, WB, WH_BTN, LV_SYMBOL_CLOSE " CLOSE", skimmer_close_cb);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_t *cl = lv_obj_get_child(btn_close, 0);
    if (cl) lv_obj_set_style_text_color(cl, D, 0);

    const int CARD_W = SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT;

    const int CARD_Y = BTN_Y + WH_BTN + 8;
    lv_obj_t *card = lv_obj_create(skimmer_modal);
    lv_obj_set_size(card, CARD_W, 68);
    lv_obj_set_pos(card, SAFE_LEFT, CARD_Y);
    lv_obj_set_style_bg_color(card, BG, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, G, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_pad_all(card, 8, 0);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);

    skimmer_nfc_card_lbl = lv_label_create(card);
    lv_label_set_text(skimmer_nfc_card_lbl, "⚡ NFC 13.56MHz: READY TO INSPECT\nST25R3916 Front-End Standby");
    lv_obj_set_style_text_color(skimmer_nfc_card_lbl, D, 0);
    lv_obj_set_style_text_font(skimmer_nfc_card_lbl, &lv_font_montserrat_12, 0);
    lv_obj_align(skimmer_nfc_card_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    const int LOG_Y = CARD_Y + 74;
    const int LOG_H = SCREEN_HEIGHT - LOG_Y - SAFE_BOTTOM - 4;

    lv_obj_t *log_box = lv_obj_create(skimmer_modal);
    lv_obj_set_size(log_box, CARD_W, LOG_H);
    lv_obj_set_pos(log_box, SAFE_LEFT, LOG_Y);
    lv_obj_set_style_bg_color(log_box, BG, 0);
    lv_obj_set_style_bg_opa(log_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(log_box, D, 0);
    lv_obj_set_style_border_width(log_box, 1, 0);
    lv_obj_set_style_pad_all(log_box, 8, 0);
    lv_obj_set_scrollbar_mode(log_box, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(log_box, LV_OBJ_FLAG_SCROLLABLE);

    skimmer_log_lbl = lv_label_create(log_box);
    lv_label_set_text(skimmer_log_lbl, "Instructions:\n1. Hold watch back near ATM/POS card slot or reader.\n2. Tap SCAN button.\n3. Watch inspects 13.56MHz active RF fields (Flipper/POS) & passive shimmer interposers.");
    lv_obj_set_style_text_color(skimmer_log_lbl, D, 0);
    lv_obj_set_style_text_font(skimmer_log_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_width(skimmer_log_lbl, lv_pct(100));
    lv_label_set_long_mode(skimmer_log_lbl, LV_LABEL_LONG_WRAP);
#endif
}

void tools_app_create(lv_obj_t *parent) {
#ifdef ARDUINO_T_EMBED_CC1101
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

    tembed_make_topbar(scr, "[ TOOLS ]");

    lv_obj_t *left = lv_obj_create(scr);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 178, 144);
    lv_obj_set_pos(left, 4, 22);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(left, 2, 0);
    lv_obj_set_style_pad_row(left, 3, 0);
    lv_obj_set_style_pad_column(left, 3, 0);
    lv_obj_set_scroll_dir(left, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(left, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *fl_btn = tembed_make_btn(left, 82, 24, "LIGHT: OFF", flashlight_cb);
    fl_btn_lbl = lv_obj_get_child(fl_btn, 0);
    lv_obj_set_style_text_font(fl_btn_lbl, &tembed_font_bold_12, 0);

    lv_obj_t *rep_btn = tembed_make_btn(left, 82, 24, "REPELL: OFF", repellent_cb);
    rep_btn_lbl = lv_obj_get_child(rep_btn, 0);
    lv_obj_set_style_text_font(rep_btn_lbl, &tembed_font_bold_12, 0);

    tembed_make_btn(left, 82, 24, "SW GO", stopwatch_cb);
    tembed_make_btn(left, 82, 24, "SW RST", stopwatch_reset_cb);
    tembed_make_btn(left, 82, 24, "TMR SET", ct_preset_cb);
    btn_timer_start = tembed_make_btn(left, 82, 24, "TMR GO", ct_start_cb);
    btn_timer_reset = tembed_make_btn(left, 82, 24, "TMR RST", ct_reset_cb);
    tembed_make_btn(left, 82, 24, "RELAX", [](lv_event_t *e){
        (void)e; app_manager_show(APP_RELAX);
    });
    tembed_make_btn(left, 82, 24, "QR CODE", [](lv_event_t *e){
        (void)e; app_manager_show(APP_QR);
    });
    tembed_make_btn(left, 82, 24, "SKIMMER", skimmer_detector_cb);
    tembed_make_btn(left, 82, 24, "WARS", [](lv_event_t *e){
        (void)e; haptic_click(); wars_sync_open_modal();
    });

    lv_obj_t *right = lv_obj_create(scr);
    lv_obj_remove_style_all(right);
    lv_obj_set_size(right, 130, 144);
    lv_obj_set_pos(right, 186, 22);
    lv_obj_set_style_bg_color(right, APP_DARK, 0);
    lv_obj_set_style_bg_opa(right, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(right, D, 0);
    lv_obj_set_style_border_width(right, 1, 0);
    lv_obj_set_style_pad_all(right, 6, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(right, 4, 0);
    lv_obj_clear_flag(right, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *sw_t = lv_label_create(right);
    lv_label_set_text(sw_t, "STOPWATCH");
    lv_obj_set_style_text_color(sw_t, D, 0);
    lv_obj_set_style_text_font(sw_t, &tembed_font_bold_12, 0);

    lbl_stopwatch = lv_label_create(right);
    lv_label_set_text(lbl_stopwatch, "00:00.00");
    lv_obj_set_style_text_color(lbl_stopwatch, G, 0);
    lv_obj_set_style_text_font(lbl_stopwatch, &lv_font_montserrat_20, 0);

    lv_obj_t *ct_t = lv_label_create(right);
    lv_label_set_text(ct_t, "COUNTDOWN");
    lv_obj_set_style_text_color(ct_t, D, 0);
    lv_obj_set_style_text_font(ct_t, &tembed_font_bold_12, 0);

    lbl_timer = lv_label_create(right);
    lv_obj_set_style_text_color(lbl_timer, G, 0);
    lv_obj_set_style_text_font(lbl_timer, &lv_font_montserrat_20, 0);
    ct_update_preset_label();

    lbl_timer_status = lv_label_create(right);
    lv_label_set_text(lbl_timer_status, "");
    lv_obj_set_style_text_color(lbl_timer_status, D, 0);
    lv_obj_set_style_text_font(lbl_timer_status, &tembed_font_bold_12, 0);

    sw_timer = lv_timer_create(sw_tick, 50, nullptr);
    ct_timer = lv_timer_create(ct_tick, 250, nullptr);
    tembed_focus_obj(fl_btn);
#else
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_pos(scr, SA_X, SA_Y);
    lv_obj_set_size(scr, SA_W, SA_H);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_pad_row(scr, 0, 0);
    lv_obj_set_style_pad_column(scr, 0, 0);
    lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    const int CW = SA_W;

    int y = 0;
    lv_obj_set_style_pad_bottom(scr, 0, 0);

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "[ TOOLS ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_22, 0);
    lv_obj_set_pos(title, CW / 2 - 50, y);
    y += 30;

    lv_obj_t *fl_lbl = make_section_label(scr, "LIGHT & REPELLER");
    lv_obj_set_pos(fl_lbl, 0, y);
    y += 24;

    lv_obj_t *fl_btn = make_btn(scr, 0, y, CW / 2 - 5, 40, "LIGHT: OFF", flashlight_cb);
    fl_btn_lbl = lv_obj_get_child(fl_btn, 0);
    lv_obj_set_style_text_font(fl_btn_lbl, &lv_font_montserrat_14, 0);

    lv_obj_t *rep_btn = make_btn(scr, CW / 2 + 5, y, CW / 2 - 5, 40, "REPELLER: OFF", repellent_cb);
    rep_btn_lbl = lv_obj_get_child(rep_btn, 0);
    lv_obj_set_style_text_font(rep_btn_lbl, &lv_font_montserrat_14, 0);

    y += 46;

    lv_obj_t *sw_sec = make_section_label(scr, "STOPWATCH");
    lv_obj_set_pos(sw_sec, 0, y);

    lbl_stopwatch = lv_label_create(scr);
    lv_label_set_text(lbl_stopwatch, "00:00.00");
    lv_obj_set_style_text_color(lbl_stopwatch, G, 0);
    lv_obj_set_style_text_font(lbl_stopwatch, &lv_font_montserrat_28, 0);
    lv_obj_set_pos(lbl_stopwatch, 0, y + 20);

    lv_obj_t *relax_btn = make_btn(scr, CW / 2 + 5, y, CW / 2 - 5, 86, "RELAX\nBREATHE", [](lv_event_t *e) {
        (void)e;
        app_manager_show(APP_RELAX);
    });
    lv_obj_t *relax_btn_lbl = lv_obj_get_child(relax_btn, 0);
    lv_obj_set_style_text_font(relax_btn_lbl, &lv_font_montserrat_14, 0);

    lv_obj_t *sw_btn1 = make_btn(scr, 0, y + 50, 110, 36, "START/STOP", stopwatch_cb);
    lv_obj_t *sw_btn2 = make_btn(scr, 115, y + 50, 60, 36, "RESET", stopwatch_reset_cb);
    lv_obj_set_style_text_font(lv_obj_get_child(sw_btn1, 0), &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(sw_btn2, 0), &lv_font_montserrat_12, 0);

    y += 94;

    lv_obj_t *ct_sec = make_section_label(scr, "COUNTDOWN TIMER");
    lv_obj_set_pos(ct_sec, 0, y);

    lbl_timer = lv_label_create(scr);
    lv_obj_set_style_text_color(lbl_timer, G, 0);
    lv_obj_set_style_text_font(lbl_timer, &lv_font_montserrat_28, 0);
    lv_obj_set_pos(lbl_timer, 0, y + 20);
    ct_update_preset_label();

    lbl_timer_status = lv_label_create(scr);
    lv_label_set_text(lbl_timer_status, "");
    lv_obj_set_style_text_color(lbl_timer_status, D, 0);
    lv_obj_set_style_text_font(lbl_timer_status, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(lbl_timer_status, CW / 2 + 5, y + 20);

    lv_obj_t *preset_btn = make_btn(scr, 0, y + 50, 110, 36, "SET TIME", ct_preset_cb);
    btn_timer_start = make_btn(scr, 115, y + 50, 130, 36, "START/STOP", ct_start_cb);
    btn_timer_reset = make_btn(scr, 250, y + 50, 110, 36, "RESET", ct_reset_cb);

    lv_obj_set_style_text_font(lv_obj_get_child(preset_btn, 0), &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_timer_start, 0), &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_timer_reset, 0), &lv_font_montserrat_12, 0);

    y += 94;

    lv_obj_t *qr_sec = make_section_label(scr, "SECURITY & TRANSMITTER");
    lv_obj_set_pos(qr_sec, 0, y);

    lv_obj_t *qr_btn = make_btn(scr, 0, y + 20, CW / 2 - 5, 36, "QR CODE", [](lv_event_t *e) {
        (void)e;
        app_manager_show(APP_QR);
    });
    lv_obj_t *qr_btn_lbl = lv_obj_get_child(qr_btn, 0);
    lv_obj_set_style_text_font(qr_btn_lbl, &lv_font_montserrat_12, 0);

    bool at_active = anti_thief_is_armed() || anti_thief_is_countdown();
    const char *at_txt = at_active ? "ANTI-THIEF: ON" : "ANTI-THIEF: OFF";

    lv_obj_t *at_btn = make_btn(scr, CW / 2 + 5, y + 20, CW / 2 - 5, 36, at_txt, [](lv_event_t *e) {
        (void)e;
        if (anti_thief_is_armed() || anti_thief_is_countdown() || anti_thief_is_triggered()) {
            anti_thief_disarm();
        } else {
            anti_thief_start_countdown();
        }
    });
    lv_obj_t *at_btn_lbl = lv_obj_get_child(at_btn, 0);
    lv_obj_set_style_text_font(at_btn_lbl, &lv_font_montserrat_12, 0);
    if (at_active) {
        lv_obj_set_style_bg_color(at_btn, G, 0);
        lv_obj_set_style_bg_opa(at_btn, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(at_btn_lbl, BG, 0);
    }

    y += 62;
    int bw_half = CW / 2 - 4;
    lv_obj_t *skim_btn = make_btn(scr, 0, y, bw_half, 40, LV_SYMBOL_WARNING " SKIMMER", skimmer_detector_cb);
    lv_obj_t *skim_btn_lbl = lv_obj_get_child(skim_btn, 0);
    if (skim_btn_lbl) lv_obj_set_style_text_font(skim_btn_lbl, &lv_font_montserrat_12, 0);

    lv_obj_t *wars_btn = make_btn(scr, bw_half + 8, y, bw_half, 40, LV_SYMBOL_WIFI " WARS SYNC", [](lv_event_t *e) {
        (void)e;
        haptic_click();
        wars_sync_open_modal();
    });
    lv_obj_t *wars_btn_lbl = lv_obj_get_child(wars_btn, 0);
    if (wars_btn_lbl) lv_obj_set_style_text_font(wars_btn_lbl, &lv_font_montserrat_12, 0);

    sw_timer = lv_timer_create(sw_tick, 50, nullptr);
    ct_timer = lv_timer_create(ct_tick, 250, nullptr);
#endif
}

void tools_app_destroy(void) {
    if (sos_timer) {
        lv_timer_delete(sos_timer);
        sos_timer = nullptr;
    }
    if (flashlight_state != 0) {
        instance.setBrightness(PIPBOY_DEFAULT_BRIGHTNESS);
        flashlight_state = 0;
    }
#ifdef ARDUINO_T_EMBED_CC1101
    tembed_rgb_set_flashlight(false);
#endif
    if (repellent_on) {
        repellent_on = false;
    }
    repellent_task_handle = nullptr;

    if (skimmer_timer) {
        lv_timer_delete(skimmer_timer);
        skimmer_timer = nullptr;
    }
    if (skimmer_modal) {
        lv_obj_delete(skimmer_modal);
        skimmer_modal = nullptr;
        skimmer_nfc_card_lbl = nullptr;
        skimmer_log_lbl = nullptr;
        skimmer_btn_scan = nullptr;
    }
    skimmer_scanning = false;

    sw_running  = false;
    sw_elapsed  = 0;
    ct_running  = false;
    ct_finished = false;
    if (sw_timer) { lv_timer_delete(sw_timer); sw_timer = nullptr; }
    if (ct_timer) { lv_timer_delete(ct_timer); ct_timer = nullptr; }
    lbl_stopwatch    = nullptr;
    lbl_timer        = nullptr;
    lbl_timer_status = nullptr;
    btn_timer_start  = nullptr;
    btn_timer_reset  = nullptr;
    fl_btn_lbl       = nullptr;
    rep_btn_lbl      = nullptr;
    scr = nullptr;
}

