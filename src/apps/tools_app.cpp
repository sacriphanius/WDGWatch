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
#include "app_common.h"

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
    } else {
        instance.setBrightness(0);
        lv_obj_set_style_bg_color(scr, BG, 0);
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
    } else if (flashlight_state == 2) {
        if (fl_btn_lbl) lv_label_set_text(fl_btn_lbl, "LIGHT: SOS");
        sos_step = 0;
        sos_timer = lv_timer_create(sos_timer_cb, 10, nullptr);
    } else {
        if (fl_btn_lbl) lv_label_set_text(fl_btn_lbl, "LIGHT: OFF");
        instance.setBrightness(PIPBOY_DEFAULT_BRIGHTNESS);
        lv_obj_set_style_bg_color(scr, BG, 0);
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
static lv_obj_t *skimmer_bt_card_lbl = nullptr;
static lv_obj_t *skimmer_nfc_card_lbl = nullptr;
static lv_obj_t *skimmer_log_lbl = nullptr;
static bool skimmer_scanning = false;

struct SkimmerDeviceResult {
    char name[32];
    char mac[18];
    int rssi;
    char reason[32];
};

static SkimmerDeviceResult skimmer_results[10];
static int skimmer_result_count = 0;
static bool skimmer_alert_found = false;
static int skimmer_peak_rssi = -120;
static int skimmer_total_devs = 0;
static bool skimmer_nfc_field_active = false;

class SkimmerScanCB : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* dev) override {
        if (!skimmer_scanning) return;
        String name = dev->getName().c_str();
        String mac = dev->getAddress().toString().c_str();
        int rssi = dev->getRSSI();
        name.toLowerCase();
        mac.toLowerCase();

        skimmer_total_devs++;
        if (rssi > skimmer_peak_rssi) {
            skimmer_peak_rssi = rssi;
        }

        bool is_suspicious = false;
        char reason_buf[32] = "";

        if (name.indexOf("hc-03") >= 0 || name.indexOf("hc-05") >= 0 ||
            name.indexOf("hc-06") >= 0 || name.indexOf("hc-08") >= 0 ||
            name.indexOf("spp-ca") >= 0 || name.indexOf("bt-05") >= 0 ||
            name.indexOf("bk3254") >= 0 || name.indexOf("rn-42") >= 0 ||
            name.indexOf("skimmer") >= 0 || name.indexOf("spp") >= 0) {
            is_suspicious = true;
            snprintf(reason_buf, sizeof(reason_buf), "Known BT Skimmer Name");
        }
        else if (mac.startsWith("00:14:03") || mac.startsWith("20:13:06") ||
                 mac.startsWith("00:18:e6") || mac.startsWith("00:19:01") ||
                 mac.startsWith("00:12:6f") || mac.startsWith("00:15:ff") ||
                 mac.startsWith("00:06:66") || mac.startsWith("00:13:04")) {
            is_suspicious = true;
            snprintf(reason_buf, sizeof(reason_buf), "Known BT Skimmer MAC");
        }
        else if (rssi >= -48) {
            is_suspicious = true;
            snprintf(reason_buf, sizeof(reason_buf), "Extreme Proximity (Near Slot)");
        }

        if (is_suspicious && skimmer_result_count < 10) {
            skimmer_alert_found = true;
            SkimmerDeviceResult& res = skimmer_results[skimmer_result_count++];
            snprintf(res.name, sizeof(res.name), "%s", dev->getName().c_str()[0] ? dev->getName().c_str() : "Unknown");
            snprintf(res.mac, sizeof(res.mac), "%s", dev->getAddress().toString().c_str());
            res.rssi = rssi;
            snprintf(res.reason, sizeof(res.reason), "%s", reason_buf);
        }
    }
};

static void skimmer_start_scan_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (skimmer_scanning) return;
    skimmer_scanning = true;
    skimmer_result_count = 0;
    skimmer_alert_found = false;
    skimmer_peak_rssi = -120;
    skimmer_total_devs = 0;
    skimmer_nfc_field_active = false;

    if (skimmer_bt_card_lbl) {
        lv_label_set_text(skimmer_bt_card_lbl, "📶 BLE 2.4GHz: 🔵 SCANNING SPECTRUM...\nPeak RSSI: Measuring... | Devices: 0");
        lv_obj_set_style_text_color(skimmer_bt_card_lbl, G, 0);
    }
    if (skimmer_nfc_card_lbl) {
        lv_label_set_text(skimmer_nfc_card_lbl, "⚡ NFC 13.56MHz: ⚪ CHECKING CARRIER FIELD...\nST25R3916 Front-End Active");
        lv_obj_set_style_text_color(skimmer_nfc_card_lbl, G, 0);
    }
    if (skimmer_log_lbl) {
        lv_label_set_text(skimmer_log_lbl, "[*] Inspecting 13.56MHz RF Field (Flipper / ATM Reader)...\n[*] Scanning 2.4GHz BLE spectrum (HC-05/06)...");
    }

    lv_refr_now(nullptr);

    // 1. NFC Carrier / External Field & Reader Inspection
#if defined(USING_ST25R3916)
    instance.lockSPI(portMAX_DELAY);
    NFCReader.rfalNfcInitialize();
    delay(50);
    if (NFCReader.getRfalRf() && NFCReader.getRfalRf()->rfalIsExtFieldOn()) {
        skimmer_nfc_field_active = true;
    }
    NFCReader.rfalNfcDeactivate(true);
    instance.unlockSPI();
#endif

    if (skimmer_nfc_field_active) {
        if (skimmer_nfc_card_lbl) {
            lv_label_set_text(skimmer_nfc_card_lbl, "⚡ NFC 13.56MHz: 🔴 ACTIVE FIELD DETECTED!\nFlipper Zero Reader / POS Carrier Present");
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, lv_color_hex(0xFF3B3B), 0);
        }
    } else {
        if (skimmer_nfc_card_lbl) {
            lv_label_set_text(skimmer_nfc_card_lbl, "⚡ NFC 13.56MHz: 🟢 SAFE (No Active Field)\nEnvironment Passive / No Carrier Wave");
            lv_obj_set_style_text_color(skimmer_nfc_card_lbl, lv_color_hex(0x00FF66), 0);
        }
    }

    // 2. BLE Skimmer Module Scan
    if (!NimBLEDevice::isInitialized()) NimBLEDevice::init("WDGSkimmer");
    NimBLEScan* pScan = NimBLEDevice::getScan();
    pScan->setScanCallbacks(new SkimmerScanCB(), true);
    pScan->setActiveScan(true);
    pScan->setInterval(100);
    pScan->setWindow(80);
    pScan->setMaxResults(0);

    pScan->start(3, [](NimBLEScanResults) {
        skimmer_scanning = false;
        if (!skimmer_modal) return;

        char bt_card_buf[128];
        if (skimmer_alert_found) {
            snprintf(bt_card_buf, sizeof(bt_card_buf), "📶 BLE 2.4GHz: 🔴 ROGUE DETECTED!\nPeak RSSI: %ddBm | Scanned: %d Devs",
                     skimmer_peak_rssi, skimmer_total_devs);
            if (skimmer_bt_card_lbl) {
                lv_label_set_text(skimmer_bt_card_lbl, bt_card_buf);
                lv_obj_set_style_text_color(skimmer_bt_card_lbl, lv_color_hex(0xFF3B3B), 0);
            }
        } else {
            snprintf(bt_card_buf, sizeof(bt_card_buf), "📶 BLE 2.4GHz: 🟢 SAFE (No Skimmers)\nPeak RSSI: %ddBm | Scanned: %d Devs",
                     skimmer_peak_rssi > -120 ? skimmer_peak_rssi : -99, skimmer_total_devs);
            if (skimmer_bt_card_lbl) {
                lv_label_set_text(skimmer_bt_card_lbl, bt_card_buf);
                lv_obj_set_style_text_color(skimmer_bt_card_lbl, lv_color_hex(0x00FF66), 0);
            }
        }

        char log_buf[700] = "";
        snprintf(log_buf, sizeof(log_buf), "=== BLUETOOTH 2.4GHz SPECTRUM ===\n");
        char bt_stats[128];
        snprintf(bt_stats, sizeof(bt_stats), "[*] Total Devices: %d  |  Peak RSSI: %ddBm\n", skimmer_total_devs, skimmer_peak_rssi > -120 ? skimmer_peak_rssi : -99);
        strncat(log_buf, bt_stats, sizeof(log_buf) - strlen(log_buf) - 1);

        if (skimmer_alert_found) {
            char bt_info[128];
            snprintf(bt_info, sizeof(bt_info), "[!] ALARM: Found %d suspicious BLE target(s):\n", skimmer_result_count);
            strncat(log_buf, bt_info, sizeof(log_buf) - strlen(log_buf) - 1);
            for (int i = 0; i < skimmer_result_count; i++) {
                char item[128];
                snprintf(item, sizeof(item), " -> %s (%s) %ddBm [%s]\n",
                         skimmer_results[i].name, skimmer_results[i].mac,
                         skimmer_results[i].rssi, skimmer_results[i].reason);
                strncat(log_buf, item, sizeof(log_buf) - strlen(log_buf) - 1);
            }
        } else {
            strncat(log_buf, "[✓] No HC-05/06/SPP skimmer signatures.\n[✓] Proximity RSSI levels within safe bounds.\n", sizeof(log_buf) - strlen(log_buf) - 1);
        }

        strncat(log_buf, "\n=== NFC 13.56 MHz SPECTRUM ===\n", sizeof(log_buf) - strlen(log_buf) - 1);

        if (skimmer_nfc_field_active) {
            strncat(log_buf, "[!] ⚡ ACTIVE CARRIER FIELD DETECTED!\n -> 13.56 MHz Continuous Wave active.\n -> Flipper Zero or POS Slot Reader present.\n", sizeof(log_buf) - strlen(log_buf) - 1);
            haptic_alarm();
        } else {
            strncat(log_buf, "[✓] Passive environment (No active RF field).\n[✓] Terminal slot appears CLEAN.\n", sizeof(log_buf) - strlen(log_buf) - 1);
            if (!skimmer_alert_found) haptic_click();
            else haptic_alarm();
        }

        if (skimmer_log_lbl) {
            lv_label_set_text(skimmer_log_lbl, log_buf);
        }
    }, false);
}

static void skimmer_close_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    skimmer_scanning = false;
    if (skimmer_modal) {
        lv_obj_delete(skimmer_modal);
        skimmer_modal = nullptr;
        skimmer_bt_card_lbl = nullptr;
        skimmer_nfc_card_lbl = nullptr;
        skimmer_log_lbl = nullptr;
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

    // Title
    lv_obj_t *title = lv_label_create(skimmer_modal);
    lv_label_set_text(title, "[ SKIMMER DETECTOR ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP);

    // Top action buttons (SCAN & CLOSE)
    const int WB = 150, WH_BTN = 36;
    const int BTN_Y = SAFE_TOP + 26;

    lv_obj_t *btn_scan = make_btn(skimmer_modal, SAFE_LEFT, BTN_Y, WB, WH_BTN, LV_SYMBOL_REFRESH " SCAN", skimmer_start_scan_cb);
    lv_obj_t *btn_close = make_btn(skimmer_modal, SCREEN_WIDTH - SAFE_RIGHT - WB, BTN_Y, WB, WH_BTN, LV_SYMBOL_CLOSE " CLOSE", skimmer_close_cb);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_t *cl = lv_obj_get_child(btn_close, 0);
    if (cl) lv_obj_set_style_text_color(cl, D, 0);

    const int CARD_W = SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT;

    // Stacked Card 1: Bluetooth Spectrum
    const int CARD1_Y = BTN_Y + WH_BTN + 8;
    lv_obj_t *card1 = lv_obj_create(skimmer_modal);
    lv_obj_set_size(card1, CARD_W, 64);
    lv_obj_set_pos(card1, SAFE_LEFT, CARD1_Y);
    lv_obj_set_style_bg_color(card1, BG, 0);
    lv_obj_set_style_bg_opa(card1, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card1, G, 0);
    lv_obj_set_style_border_width(card1, 1, 0);
    lv_obj_set_style_pad_all(card1, 6, 0);
    lv_obj_set_scrollbar_mode(card1, LV_SCROLLBAR_MODE_OFF);

    skimmer_bt_card_lbl = lv_label_create(card1);
    lv_label_set_text(skimmer_bt_card_lbl, "📶 BLE 2.4GHz: READY TO SCAN\nPeak RSSI: -- dBm | Devices: 0");
    lv_obj_set_style_text_color(skimmer_bt_card_lbl, D, 0);
    lv_obj_set_style_text_font(skimmer_bt_card_lbl, &lv_font_montserrat_12, 0);
    lv_obj_align(skimmer_bt_card_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    // Stacked Card 2: NFC 13.56MHz Carrier Spectrum
    const int CARD2_Y = CARD1_Y + 70;
    lv_obj_t *card2 = lv_obj_create(skimmer_modal);
    lv_obj_set_size(card2, CARD_W, 64);
    lv_obj_set_pos(card2, SAFE_LEFT, CARD2_Y);
    lv_obj_set_style_bg_color(card2, BG, 0);
    lv_obj_set_style_bg_opa(card2, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card2, G, 0);
    lv_obj_set_style_border_width(card2, 1, 0);
    lv_obj_set_style_pad_all(card2, 6, 0);
    lv_obj_set_scrollbar_mode(card2, LV_SCROLLBAR_MODE_OFF);

    skimmer_nfc_card_lbl = lv_label_create(card2);
    lv_label_set_text(skimmer_nfc_card_lbl, "⚡ NFC 13.56MHz: READY TO INSPECT\nST25R3916 Front-End Ready");
    lv_obj_set_style_text_color(skimmer_nfc_card_lbl, D, 0);
    lv_obj_set_style_text_font(skimmer_nfc_card_lbl, &lv_font_montserrat_12, 0);
    lv_obj_align(skimmer_nfc_card_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    // Console Log Box (Detailed Logs)
    const int LOG_Y = CARD2_Y + 70;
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
    lv_label_set_text(skimmer_log_lbl, "Instructions:\n1. Hold watch back near ATM/POS card slot or reader.\n2. Tap SCAN button.\n3. Watch inspects 13.56MHz active fields (Flipper/POS) & BLE skimmer modules.");
    lv_obj_set_style_text_color(skimmer_log_lbl, D, 0);
    lv_obj_set_style_text_font(skimmer_log_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_width(skimmer_log_lbl, lv_pct(100));
    lv_label_set_long_mode(skimmer_log_lbl, LV_LABEL_LONG_WRAP);
}

void tools_app_create(lv_obj_t *parent) {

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
    lv_obj_t *skim_btn = make_btn(scr, 0, y, CW, 40, LV_SYMBOL_WARNING "  SKIMMER DETECTOR", skimmer_detector_cb);
    lv_obj_t *skim_btn_lbl = lv_obj_get_child(skim_btn, 0);
    if (skim_btn_lbl) lv_obj_set_style_text_font(skim_btn_lbl, &lv_font_montserrat_14, 0);

    sw_timer = lv_timer_create(sw_tick, 50, nullptr);
    ct_timer = lv_timer_create(ct_tick, 250, nullptr);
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
    if (repellent_on) {
        repellent_on = false;
    }
    repellent_task_handle = nullptr;

    if (skimmer_modal) {
        lv_obj_delete(skimmer_modal);
        skimmer_modal = nullptr;
        skimmer_bt_card_lbl = nullptr;
        skimmer_nfc_card_lbl = nullptr;
        skimmer_log_lbl = nullptr;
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

