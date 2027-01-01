#include "app_common.h"
#include "rf_app.h"
#include <LilyGoLib.h>
#include <bosch/bhy2_parse.h>
#include <cmath>
#include "../config.h"
#include "../hal/rf_service.h"
#include "../hal/lora_service.h"
#include "../hal/haptic.h"

#ifdef ARDUINO_T_EMBED_CC1101
#include <SD.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "../hal/tembed_periph.h"

#define G   lv_color_hex(PIPBOY_GREEN)
#define D   lv_color_hex(PIPBOY_GREEN_DIM)
#define DK  lv_color_hex(PIPBOY_GREEN_DARK)
#define R   lv_color_hex(0xFF3B30)
#define YEL lv_color_hex(0xFFCC00)
#define BG  lv_color_hex(PIPBOY_BG)

static lv_obj_t *scr = nullptr;
static lv_obj_t *lbl_top_stat = nullptr;
static lv_obj_t *lbl_main_info = nullptr;
static lv_obj_t *bar_main_rssi = nullptr;
static lv_obj_t *lbl_main_freq_btn = nullptr;
static lv_obj_t *sub_modal = nullptr;

static lv_obj_t *btn_main_an = nullptr;
static lv_obj_t *btn_main_rx = nullptr;
static lv_obj_t *btn_main_pp = nullptr;
static lv_obj_t *btn_main_sd = nullptr;
static lv_obj_t *btn_main_tx = nullptr;

struct RfFreqOpt { const char *short_lbl; float mhz; uint32_t hz; };
static const RfFreqOpt RF_FREQ_OPTS[] = {
    { "315.0M", 315.00f, 315000000 },
    { "390.0M", 390.00f, 390000000 },
    { "433.9M", 433.92f, 433920000 },
    { "434.4M", 434.42f, 434420000 },
    { "868.3M", 868.35f, 868350000 },
    { "915.0M", 915.00f, 915000000 },
};
static const int RF_FREQ_OPT_COUNT = sizeof(RF_FREQ_OPTS) / sizeof(RF_FREQ_OPTS[0]);
static int sel_freq_idx = 2; // 433.92 MHz default
static float active_freq_mhz = 433.92f;
static uint32_t active_freq_hz = 433920000;

struct DurationPreset { const char *label; uint32_t secs; };
static const DurationPreset DURATIONS[] = {
    { "10s", 10 }, { "20s", 20 }, { "30s", 30 },
    { "1m",  60 }, { "3m",  180 }, { "5m", 300 }
};
static const int DURATION_COUNT = sizeof(DURATIONS) / sizeof(DURATIONS[0]);
static int sel_dur_idx = 2; // 30s default
static uint32_t jam_start_ms = 0;
static uint32_t jam_duration_secs = 30;
static uint32_t last_rssi_poll_ms = 0;
static float last_main_rssi = -110.0f;
static char last_rf_event[40] = "READY";

// Analyzer state
static lv_timer_t *an_timer = nullptr;
static lv_obj_t *an_bars[10] = {};
static lv_obj_t *an_peak_lbl = nullptr;
static int an_idx = 0;
static float an_peak_rssi = -120.0f;
static float an_peak_mhz = 433.92f;

// Read RAW state
static lv_timer_t *rx_ui_timer = nullptr;
static lv_obj_t *rx_rec_lbl = nullptr;
static lv_obj_t *rx_rssi_bar = nullptr;
static lv_obj_t *rx_stat_lbl = nullptr;
static RfRawCapture last_cap = { 433.92f, nullptr, 0, "RAW", 0, 0, 0 };
static bool has_cap = false;

// Saved .sub state
static char sub_files[24][32];
static int sub_file_count = 0;
static char current_sub_path[64] = "";
static lv_obj_t *sub_stat_lbl = nullptr;

// TX/Jam state
static lv_obj_t *jam_freq_lbl = nullptr;
static lv_obj_t *jam_dur_lbl = nullptr;
static lv_obj_t *jam_toggle_btn = nullptr;
static lv_obj_t *jam_toggle_lbl = nullptr;
static lv_obj_t *jam_stat_lbl = nullptr;

// ProtoPirate state
struct PpPresetOpt { const char *short_lbl; const char *preset; };
static const PpPresetOpt PP_PRESETS[] = {
    { "AM650", "Ook650Async" },
    { "AM270", "Ook270Async" },
    { "FM238", "2FSKDev238Async" },
    { "FM476", "2FSKDev476Async" },
};
static const int PP_PRESET_COUNT = sizeof(PP_PRESETS) / sizeof(PP_PRESETS[0]);
static int pp_preset_idx = 0;
static bool pp_inc_cnt = true;
static int pp_btn_override = -1; // -1 = AUTO
static lv_timer_t *pp_timer = nullptr;
static lv_obj_t *pp_rec_lbl = nullptr;
static lv_obj_t *pp_preset_lbl = nullptr;
static lv_obj_t *pp_cnt_lbl = nullptr;
static lv_obj_t *pp_btn_lbl = nullptr;
static lv_obj_t *pp_stat_lbl = nullptr;
static char pp_proto[48] = "";
static char pp_text[512] = "";
static char pp_sub_data[2048] = "";
static bool pp_has_encoder = false;
static char pp_last_msg[48] = "READY";

static const char *ant_band_str(float mhz) {
    if (mhz <= 350.0f) return "315";
    if (mhz < 500.0f) return "433";
    return "868/915";
}

static int rssi_to_pct(float rssi) {
    int p = (int)((rssi + 110.0f) * 100.0f / 80.0f);
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    return p;
}

static int count_sd_sub_files(void) {
    if (!tembed_sd_is_mounted()) return 0;
    int cnt = 0;
    if (!instance.lockSPI(pdMS_TO_TICKS(500))) return 0;
    File dir = SD.open("/subghz");
    if (dir && dir.isDirectory()) {
        File f = dir.openNextFile();
        while (f) {
            if (!f.isDirectory()) {
                const char *nm = f.name();
                size_t len = strlen(nm);
                if (len > 4 && strcasecmp(nm + len - 4, ".sub") == 0) cnt++;
            }
            f = dir.openNextFile();
        }
        dir.close();
    }
    instance.unlockSPI();
    return cnt;
}

static lv_obj_t *make_tbox(lv_obj_t *par, int x, int y, int w, int h, const char *txt) {
    lv_obj_t *box = lv_obj_create(par);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, w, h);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_style_bg_color(box, DK, 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(box, D, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_pad_all(box, 5, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *l = lv_label_create(box);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, G, 0);
    lv_obj_set_style_text_font(l, &tembed_font_bold_12, 0);
    lv_obj_set_width(l, w - 12);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    return l;
}

static void make_sub_topbar(lv_obj_t *m, const char *title, lv_event_cb_t back_cb) {
    lv_obj_t *bar = lv_obj_create(m);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 320, 20);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, DK, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(bar, D, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);

    lv_obj_t *t = lv_label_create(bar);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_color(t, G, 0);
    lv_obj_set_style_text_font(t, &tembed_font_bold_14, 0);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 6, 0);

    lv_obj_t *b = tembed_make_btn(bar, 58, 16, "BACK", back_cb);
    lv_obj_align(b, LV_ALIGN_RIGHT_MID, -4, 0);
    lv_obj_set_style_border_color(b, R, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), R, 0);
}

static void style_rssi_bar(lv_obj_t *bar) {
    lv_bar_set_range(bar, 0, 100);
    lv_obj_set_style_bg_color(bar, BG, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar, G, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_border_color(bar, D, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_radius(bar, 1, 0);
    lv_obj_set_style_radius(bar, 1, LV_PART_INDICATOR);
}

static void close_sub_modal(lv_obj_t *refocus_btn = nullptr) {
    if (an_timer) {
        lv_timer_delete(an_timer);
        an_timer = nullptr;
    }
    if (rx_ui_timer) {
        lv_timer_delete(rx_ui_timer);
        rx_ui_timer = nullptr;
    }
    if (pp_timer) {
        lv_timer_delete(pp_timer);
        pp_timer = nullptr;
    }
    if (rf_raw_rx_is_active()) {
        rf_raw_rx_stop();
    }
    if (rf_jammer_is_active()) {
        rf_jammer_stop();
    }
    for (int i = 0; i < 10; i++) an_bars[i] = nullptr;
    an_peak_lbl = nullptr;
    rx_rec_lbl = nullptr;
    rx_rssi_bar = nullptr;
    rx_stat_lbl = nullptr;
    sub_stat_lbl = nullptr;
    jam_freq_lbl = nullptr;
    jam_dur_lbl = nullptr;
    jam_toggle_btn = nullptr;
    jam_toggle_lbl = nullptr;
    pp_rec_lbl = nullptr;
    pp_preset_lbl = nullptr;
    pp_cnt_lbl = nullptr;
    pp_btn_lbl = nullptr;
    pp_stat_lbl = nullptr;

    if (sub_modal) {
        lv_obj_delete(sub_modal);
        sub_modal = nullptr;
    }
    if (refocus_btn) tembed_focus_obj(refocus_btn);
}

static void refresh_main_ui(void) {
    if (lbl_main_freq_btn) {
        char fb[20];
        snprintf(fb, sizeof(fb), "F: %.1fM", active_freq_mhz);
        lv_label_set_text(lbl_main_freq_btn, fb);
    }
    if (lbl_top_stat) {
        if (rf_jammer_is_active()) {
            lv_label_set_text(lbl_top_stat, "JAM!");
            lv_obj_set_style_text_color(lbl_top_stat, R, 0);
        } else if (rf_raw_rx_is_active()) {
            lv_label_set_text(lbl_top_stat, "RX");
            lv_obj_set_style_text_color(lbl_top_stat, G, 0);
        } else {
            lv_label_set_text(lbl_top_stat, rf_cc1101_is_ready() ? "IDLE" : "ERR");
            lv_obj_set_style_text_color(lbl_top_stat, rf_cc1101_is_ready() ? G : R, 0);
        }
    }
    if (lbl_main_info) {
        char b[160];
        if (rf_cc1101_is_ready()) {
            snprintf(b, sizeof(b),
                     "CC1101: OK (0x%02X)\n"
                     "FREQ: %.2f MHz\n"
                     "SW: %s | SD: %d .sub\n"
                     "RSSI: %.1f dBm\n"
                     "LAST: %s",
                     (unsigned)(rf_cc1101_version() & 0xFF),
                     active_freq_mhz,
                     ant_band_str(active_freq_mhz),
                     count_sd_sub_files(),
                     last_main_rssi,
                     last_rf_event);
            lv_obj_set_style_text_color(lbl_main_info, G, 0);
        } else {
            snprintf(b, sizeof(b), "CC1101: NOT FOUND\nCheck SPI / CS=12");
            lv_obj_set_style_text_color(lbl_main_info, R, 0);
        }
        lv_label_set_text(lbl_main_info, b);
    }
    if (bar_main_rssi) {
        lv_bar_set_value(bar_main_rssi, rssi_to_pct(last_main_rssi), LV_ANIM_OFF);
    }
}

// =========================================================================
// 1. FREQUENCY ANALYZER
// =========================================================================
static void an_tick(lv_timer_t *t) {
    (void)t;
    int ch = an_idx;
    int cnt = rf_cc1101_scan_count();
    if (cnt <= 0) return;

    float rssi = rf_cc1101_scan_channel(ch);
    float f = rf_cc1101_scan_freq_mhz(ch);
    if (an_bars[ch]) {
        lv_bar_set_value(an_bars[ch], rssi_to_pct(rssi), LV_ANIM_OFF);
        lv_obj_set_style_bg_color(an_bars[ch], (rssi > -68.0f) ? YEL : G, LV_PART_INDICATOR);
    }
    if (rssi > an_peak_rssi) {
        an_peak_rssi = rssi;
        an_peak_mhz = f;
    }
    if (an_peak_lbl) {
        char pb[64];
        snprintf(pb, sizeof(pb), "PEAK: %.2f MHz  (%.1f dBm)", an_peak_mhz, an_peak_rssi);
        lv_label_set_text(an_peak_lbl, pb);
    }
    an_idx = (ch + 1) % cnt;
}

static void open_analyzer(void) {
    close_sub_modal(nullptr);
    an_idx = 0;
    an_peak_rssi = -120.0f;
    an_peak_mhz = active_freq_mhz;

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ RF ANALYZER ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_an); refresh_main_ui();
    });

    static const char *short_f[10] = { "315", "318", "390", "433a", "433", "434", "438", "868a", "868", "915" };
    for (int i = 0; i < 10; i++) {
        int bx = 10 + i * 30;
        an_bars[i] = lv_bar_create(sub_modal);
        lv_obj_set_size(an_bars[i], 22, 68);
        lv_obj_set_pos(an_bars[i], bx, 26);
        style_rssi_bar(an_bars[i]);
        lv_bar_set_value(an_bars[i], 0, LV_ANIM_OFF);

        lv_obj_t *fl = lv_label_create(sub_modal);
        lv_label_set_text(fl, short_f[i]);
        lv_obj_set_style_text_color(fl, D, 0);
        lv_obj_set_style_text_font(fl, &tembed_font_bold_12, 0);
        lv_obj_set_pos(fl, bx - 2, 95);
    }

    an_peak_lbl = lv_label_create(sub_modal);
    lv_label_set_text(an_peak_lbl, "PEAK: SCANNING...");
    lv_obj_set_style_text_color(an_peak_lbl, G, 0);
    lv_obj_set_style_text_font(an_peak_lbl, &tembed_font_bold_14, 0);
    lv_obj_align(an_peak_lbl, LV_ALIGN_TOP_MID, 0, 117);

    lv_obj_t *btn_lock = tembed_make_btn(sub_modal, 150, 26, "LOCK PEAK FREQ", [](lv_event_t *e) {
        (void)e; haptic_click();
        active_freq_mhz = an_peak_mhz;
        active_freq_hz = (uint32_t)(an_peak_mhz * 1000000.0f);
        snprintf(last_rf_event, sizeof(last_rf_event), "LOCK %.2fM", active_freq_mhz);
        close_sub_modal(btn_main_an);
        refresh_main_ui();
    });
    lv_obj_set_pos(btn_lock, 6, 140);

    lv_obj_t *btn_rst = tembed_make_btn(sub_modal, 150, 26, "RESET PEAK", [](lv_event_t *e) {
        (void)e; haptic_click();
        an_peak_rssi = -120.0f;
        an_peak_mhz = active_freq_mhz;
        if (an_peak_lbl) lv_label_set_text(an_peak_lbl, "PEAK: RESET...");
    });
    lv_obj_set_pos(btn_rst, 164, 140);

    an_timer = lv_timer_create(an_tick, 60, nullptr);
    tembed_focus_obj(btn_lock);
}

// =========================================================================
// 2. READ RAW
// =========================================================================
static void update_rx_ui(void) {
    bool rec = rf_raw_rx_is_active();
    if (rx_rec_lbl) lv_label_set_text(rx_rec_lbl, rec ? "STOP RX" : "START RX");
    float rssi = rec ? rf_raw_rx_rssi() : -110.0f;
    if (rx_rssi_bar) lv_bar_set_value(rx_rssi_bar, rssi_to_pct(rssi), LV_ANIM_OFF);
    if (rx_stat_lbl) {
        uint16_t live_cnt = rf_raw_rx_count();
        char b[150];
        if (rec) {
            snprintf(b, sizeof(b),
                     "RX: LISTENING\n"
                     "FREQ: %.2f MHz\n"
                     "RSSI: %.1f dBm\n"
                     "PULSES: %u",
                     active_freq_mhz, rssi, (unsigned)live_cnt);
        } else if (has_cap) {
            if (strcasecmp(last_cap.proto, "RAW") != 0) {
                snprintf(b, sizeof(b),
                         "CAPTURED!\n"
                         "PROTO: %s\n"
                         "KEY: 0x%06lX\n"
                         "TE:%uus | %u p",
                         last_cap.proto, (unsigned long)last_cap.key,
                         (unsigned)last_cap.te_us, (unsigned)last_cap.count);
            } else {
                snprintf(b, sizeof(b),
                         "CAPTURED: RAW\n"
                         "FREQ: %.2f MHz\n"
                         "PULSES: %u\n"
                         "Ready to TX/SAVE",
                         last_cap.freq_mhz, (unsigned)last_cap.count);
            }
        } else {
            snprintf(b, sizeof(b),
                     "STANDBY\n"
                     "FREQ: %.2f MHz\n"
                     "Press START RX\n"
                     "then remote key",
                     active_freq_mhz);
        }
        lv_label_set_text(rx_stat_lbl, b);
    }
}

static void rx_ui_tick(lv_timer_t *t) {
    (void)t;
    if (rf_raw_rx_is_active()) {
        uint16_t cnt = rf_raw_rx_count();
        if (cnt >= RF_RAW_MAX_PULSES) {
            if (rf_raw_rx_get_capture(&last_cap)) {
                has_cap = true;
                tembed_rgb_flash(0, 120, 60, 120);
                snprintf(last_rf_event, sizeof(last_rf_event), "RX %s", last_cap.proto);
            }
            rf_raw_rx_stop();
        }
    }
    update_rx_ui();
}

static void open_read_raw(void) {
    close_sub_modal(nullptr);

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ READ RAW ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_rx); refresh_main_ui();
    });

    lv_obj_t *left = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 122, 142);
    lv_obj_set_pos(left, 4, 24);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(left, 2, 0);
    lv_obj_set_style_pad_row(left, 5, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_rec = tembed_make_btn(left, 118, 30, "START RX", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_raw_rx_is_active()) {
            if (rf_raw_rx_get_capture(&last_cap)) {
                has_cap = true;
                tembed_rgb_flash(0, 120, 60, 120);
                snprintf(last_rf_event, sizeof(last_rf_event), "RX %s", last_cap.proto);
            }
            rf_raw_rx_stop();
        } else {
            rf_raw_rx_start(active_freq_mhz);
        }
        update_rx_ui();
    });
    rx_rec_lbl = lv_obj_get_child(btn_rec, 0);

    tembed_make_btn(left, 118, 30, "REPLAY", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_raw_rx_is_active()) {
            if (rf_raw_rx_get_capture(&last_cap)) has_cap = true;
            rf_raw_rx_stop();
        }
        if (!has_cap || !last_cap.pulses || last_cap.count == 0) {
            if (rx_stat_lbl) lv_label_set_text(rx_stat_lbl, "NO CAPTURE\nTO REPLAY!");
            return;
        }
        rf_raw_tx(last_cap.freq_mhz, last_cap.pulses, last_cap.count, 3);
        tembed_rgb_flash(0, 80, 120, 90);
        snprintf(last_rf_event, sizeof(last_rf_event), "TX RAW");
        if (rx_stat_lbl) lv_label_set_text(rx_stat_lbl, "REPLAY SENT!\n(x3 repeats)");
    });

    tembed_make_btn(left, 118, 30, "SAVE .sub", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_raw_rx_is_active()) {
            if (rf_raw_rx_get_capture(&last_cap)) has_cap = true;
            rf_raw_rx_stop();
        }
        if (!has_cap || !last_cap.pulses || last_cap.count == 0) {
            if (rx_stat_lbl) lv_label_set_text(rx_stat_lbl, "NO CAPTURE\nTO SAVE!");
            return;
        }
        char sp[64] = "";
        if (rf_sub_save_raw(&last_cap, sp, sizeof(sp))) {
            tembed_rgb_flash(0, 120, 40, 100);
            if (rx_stat_lbl) {
                char msg[96];
                snprintf(msg, sizeof(msg), "SAVED!\n%s", sp);
                lv_label_set_text(rx_stat_lbl, msg);
            }
        } else {
            if (rx_stat_lbl) lv_label_set_text(rx_stat_lbl, "SAVE FAILED\nCheck SD card");
        }
    });

    tembed_make_btn(left, 118, 30, "CLEAR", [](lv_event_t *e) {
        (void)e; haptic_click();
        rf_raw_rx_clear();
        has_cap = false;
        update_rx_ui();
    });

    rx_stat_lbl = make_tbox(sub_modal, 130, 26, 184, 114, "");
    rx_rssi_bar = lv_bar_create(sub_modal);
    lv_obj_set_size(rx_rssi_bar, 184, 18);
    lv_obj_set_pos(rx_rssi_bar, 130, 146);
    style_rssi_bar(rx_rssi_bar);

    update_rx_ui();
    rx_ui_timer = lv_timer_create(rx_ui_tick, 120, nullptr);
    tembed_focus_obj(btn_rec);
}

// =========================================================================
// 3. SAVED .sub
// =========================================================================
static void open_saved_sub(void);

static void open_sub_actions(const char *fname) {
    close_sub_modal(nullptr);
    snprintf(current_sub_path, sizeof(current_sub_path), "/subghz/%s", fname);

    float freq = 433.92f;
    char proto[16] = "RAW";
    uint32_t key = 0;
    uint16_t cnt = 0;
    rf_sub_inspect(current_sub_path, &freq, proto, sizeof(proto), &key, &cnt);

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    char tbuf[48];
    snprintf(tbuf, sizeof(tbuf), "[ %s ]", fname);
    make_sub_topbar(sub_modal, tbuf, [](lv_event_t *e) {
        (void)e; haptic_click(); open_saved_sub();
    });

    lv_obj_t *left = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 124, 140);
    lv_obj_set_pos(left, 4, 24);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(left, 2, 0);
    lv_obj_set_style_pad_row(left, 8, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_tx = tembed_make_btn(left, 120, 40, "SEND TX", [](lv_event_t *e) {
        (void)e; haptic_click();
        char info[80] = "";
        bool ok = rf_sub_load_and_tx(current_sub_path, info, sizeof(info));
        tembed_rgb_flash(ok ? 0 : 120, ok ? 100 : 0, ok ? 40 : 0, 100);
        if (sub_stat_lbl) lv_label_set_text(sub_stat_lbl, info);
        snprintf(last_rf_event, sizeof(last_rf_event), ok ? "TX .sub OK" : "TX ERR");
    });

    lv_obj_t *btn_del = tembed_make_btn(left, 120, 36, "DELETE", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (current_sub_path[0] && instance.lockSPI(pdMS_TO_TICKS(500))) {
            SD.remove(current_sub_path);
            instance.unlockSPI();
        }
        open_saved_sub();
    });
    lv_obj_set_style_border_color(btn_del, R, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_del, 0), R, 0);

    char msg[120];
    if (cnt > 0) {
        snprintf(msg, sizeof(msg), "PROTO: %s\nFREQ: %.2f MHz\nRAW: %u pulses\nPress SEND TX", proto, freq, (unsigned)cnt);
    } else {
        snprintf(msg, sizeof(msg), "PROTO: %s\nFREQ: %.2f MHz\nKEY: 0x%06lX\nPress SEND TX", proto, freq, (unsigned long)key);
    }
    sub_stat_lbl = make_tbox(sub_modal, 134, 26, 180, 138, msg);
    tembed_focus_obj(btn_tx);
}

static void open_saved_sub(void) {
    close_sub_modal(nullptr);
    sub_file_count = 0;

    if (tembed_sd_is_mounted() && instance.lockSPI(pdMS_TO_TICKS(800))) {
        if (!SD.exists("/subghz")) SD.mkdir("/subghz");
        File dir = SD.open("/subghz");
        if (dir && dir.isDirectory()) {
            File f = dir.openNextFile();
            while (f && sub_file_count < 24) {
                if (!f.isDirectory()) {
                    const char *nm = f.name();
                    const char *base = strrchr(nm, '/');
                    base = base ? (base + 1) : nm;
                    size_t len = strlen(base);
                    if (len > 4 && strcasecmp(base + len - 4, ".sub") == 0) {
                        strncpy(sub_files[sub_file_count], base, 31);
                        sub_files[sub_file_count][31] = '\0';
                        sub_file_count++;
                    }
                }
                f = dir.openNextFile();
            }
            dir.close();
        }
        instance.unlockSPI();
    }

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ SAVED .SUB ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_sd); refresh_main_ui();
    });

    lv_obj_t *list = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 312, 142);
    lv_obj_set_pos(list, 4, 24);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 3, 0);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);

    if (sub_file_count == 0) {
        lv_obj_t *empty = lv_label_create(list);
        lv_label_set_text(empty, tembed_sd_is_mounted()
            ? "No .sub files in /subghz/\nUse READ RAW to capture."
            : "SD card not mounted!");
        lv_obj_set_style_text_color(empty, D, 0);
        lv_obj_set_style_text_font(empty, &tembed_font_bold_14, 0);
        return;
    }

    lv_obj_t *first = nullptr;
    for (int i = 0; i < sub_file_count; i++) {
        lv_obj_t *b = tembed_make_btn(list, 300, 26, sub_files[i], [](lv_event_t *e) {
            haptic_click();
            int idx = (int)(intptr_t)lv_event_get_user_data(e);
            if (idx >= 0 && idx < sub_file_count) open_sub_actions(sub_files[idx]);
        }, (void *)(intptr_t)i);
        if (!first) first = b;
    }
    if (first) tembed_focus_obj(first);
}

// =========================================================================
// 4. TX / JAM
// =========================================================================
static void update_jam_modal_ui(void) {
    bool active = rf_jammer_is_active();
    if (jam_freq_lbl) {
        char fb[24];
        snprintf(fb, sizeof(fb), "FREQ: %s", RF_FREQ_OPTS[sel_freq_idx].short_lbl);
        lv_label_set_text(jam_freq_lbl, fb);
    }
    if (jam_dur_lbl) {
        char db[24];
        snprintf(db, sizeof(db), "DUR: %s", DURATIONS[sel_dur_idx].label);
        lv_label_set_text(jam_dur_lbl, db);
    }
    if (jam_toggle_lbl) {
        lv_label_set_text(jam_toggle_lbl, active ? "STOP JAM" : "START JAM");
    }
    if (jam_toggle_btn) {
        lv_obj_set_style_bg_color(jam_toggle_btn, active ? R : BG, 0);
        lv_obj_set_style_border_color(jam_toggle_btn, active ? R : G, 0);
        if (jam_toggle_lbl) lv_obj_set_style_text_color(jam_toggle_lbl, active ? BG : G, 0);
    }
    if (jam_stat_lbl) {
        char sb[150];
        if (rf_tesla_is_sending()) {
            snprintf(sb, sizeof(sb), "TESLA 433\nTRANSMITTING...\n433.92 MHz OOK");
        } else if (active) {
            uint32_t el = (millis() - jam_start_ms) / 1000;
            uint32_t rem = (el >= jam_duration_secs) ? 0 : (jam_duration_secs - el);
            snprintf(sb, sizeof(sb),
                     "STATUS: JAMMING!\n"
                     "FREQ: %.2f MHz\n"
                     "SW: %s\n"
                     "REM: %lus\n"
                     "SPAN: ±1.0 MHz",
                     active_freq_mhz, ant_band_str(active_freq_mhz), (unsigned long)rem);
        } else {
            snprintf(sb, sizeof(sb),
                     "STATUS: STANDBY\n"
                     "FREQ: %.2f MHz\n"
                     "SW: %s\n"
                     "DUR: %s\n"
                     "CC1101: +10 dBm",
                     active_freq_mhz, ant_band_str(active_freq_mhz), DURATIONS[sel_dur_idx].label);
        }
        lv_label_set_text(jam_stat_lbl, sb);
    }
}

static void open_tx_jam(void) {
    close_sub_modal(nullptr);

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ RF TX / JAM ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_tx); refresh_main_ui();
    });

    lv_obj_t *left = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 146, 142);
    lv_obj_set_pos(left, 4, 24);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(left, 2, 0);
    lv_obj_set_style_pad_row(left, 5, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bf = tembed_make_btn(left, 142, 30, "FREQ: 433.9M", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_jammer_is_active()) return;
        sel_freq_idx = (sel_freq_idx + 1) % RF_FREQ_OPT_COUNT;
        active_freq_mhz = RF_FREQ_OPTS[sel_freq_idx].mhz;
        active_freq_hz = RF_FREQ_OPTS[sel_freq_idx].hz;
        update_jam_modal_ui();
    });
    jam_freq_lbl = lv_obj_get_child(bf, 0);

    lv_obj_t *bd = tembed_make_btn(left, 142, 30, "DUR: 30s", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_jammer_is_active()) return;
        sel_dur_idx = (sel_dur_idx + 1) % DURATION_COUNT;
        update_jam_modal_ui();
    });
    jam_dur_lbl = lv_obj_get_child(bd, 0);

    jam_toggle_btn = tembed_make_btn(left, 142, 34, "START JAM", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_jammer_is_active()) {
            rf_jammer_stop();
            strcpy(last_rf_event, "JAM STOP");
        } else {
            jam_duration_secs = DURATIONS[sel_dur_idx].secs;
            jam_start_ms = millis();
            rf_jammer_start(active_freq_hz);
            strcpy(last_rf_event, "JAM ACTIVE");
        }
        update_jam_modal_ui();
    });
    jam_toggle_lbl = lv_obj_get_child(jam_toggle_btn, 0);

    tembed_make_btn(left, 142, 30, "TESLA 433", [](lv_event_t *e) {
        (void)e; haptic_click();
        rf_tesla_send();
        strcpy(last_rf_event, "TESLA TX");
        update_jam_modal_ui();
    });

    jam_stat_lbl = make_tbox(sub_modal, 154, 26, 160, 138, "");
    update_jam_modal_ui();
    tembed_focus_obj(jam_toggle_btn);
}

// =========================================================================
// SUB-SCREEN 5: PROTOPIRATE (DECODE + EMULATE + SAVE)
// =========================================================================
static void update_pp_ui(void) {
    if (pp_rec_lbl) {
        lv_label_set_text(pp_rec_lbl, rf_proto_rx_is_active() ? "STOP RX" : "REC RX");
    }
    if (pp_preset_lbl) {
        char b[24];
        snprintf(b, sizeof(b), "MOD: %s", PP_PRESETS[pp_preset_idx].short_lbl);
        lv_label_set_text(pp_preset_lbl, b);
    }
    if (pp_cnt_lbl) {
        lv_label_set_text(pp_cnt_lbl, pp_inc_cnt ? "CNT: +1" : "CNT: HOLD");
    }
    if (pp_btn_lbl) {
        char b[20];
        if (pp_btn_override < 0) strcpy(b, "BTN: AUTO");
        else snprintf(b, sizeof(b), "BTN: %d", pp_btn_override);
        lv_label_set_text(pp_btn_lbl, b);
    }
    if (!pp_stat_lbl) return;

    char buf[640];
    if (rf_proto_rx_is_active()) {
        float rssi = rf_proto_rx_rssi();
        snprintf(buf, sizeof(buf),
                 "LISTENING %.2f MHz\nMOD: %s\nRSSI: %.0f dBm\nPULSES: %u\n\n[%s]",
                 active_freq_mhz, PP_PRESETS[pp_preset_idx].short_lbl,
                 rssi, (unsigned)rf_proto_rx_count(), pp_last_msg);
    } else if (pp_proto[0]) {
        snprintf(buf, sizeof(buf),
                 "PROTO: %s\nENC: %s\n%s\n[%s]",
                 pp_proto, pp_has_encoder ? "YES (EMULATE)" : "NO (RAW)",
                 pp_text[0] ? pp_text : "NO DETAILS", pp_last_msg);
    } else {
        snprintf(buf, sizeof(buf),
                 "PROTOPIRATE READY\nFREQ: %.2f MHz\nMOD: %s\n\nPRESS REC RX OR\nLOAD .sub TO DECODE\n\n[%s]",
                 active_freq_mhz, PP_PRESETS[pp_preset_idx].short_lbl, pp_last_msg);
    }
    lv_label_set_text(pp_stat_lbl, buf);
}

static void pp_load_latest_sub(void) {
    if (!tembed_sd_is_mounted()) {
        strcpy(pp_last_msg, "NO SD CARD");
        return;
    }
    char picked[64] = "";
    if (current_sub_path[0]) {
        strncpy(picked, current_sub_path, sizeof(picked) - 1);
    } else if (instance.lockSPI(pdMS_TO_TICKS(500))) {
        File dir = SD.open("/subghz");
        if (dir && dir.isDirectory()) {
            File f = dir.openNextFile();
            while (f) {
                if (!f.isDirectory()) {
                    const char *nm = f.name();
                    size_t len = strlen(nm);
                    if (len > 4 && strcasecmp(nm + len - 4, ".sub") == 0) {
                        const char *base = strrchr(nm, '/');
                        base = base ? (base + 1) : nm;
                        snprintf(picked, sizeof(picked), "/subghz/%s", base);
                    }
                }
                f = dir.openNextFile();
            }
            dir.close();
        }
        instance.unlockSPI();
    }
    if (!picked[0]) {
        strcpy(pp_last_msg, "NO .sub ON SD");
        return;
    }
    if (rf_proto_decode_file(picked, pp_proto, sizeof(pp_proto),
                             pp_text, sizeof(pp_text),
                             pp_sub_data, sizeof(pp_sub_data), &pp_has_encoder)) {
        snprintf(pp_last_msg, sizeof(pp_last_msg), "LOADED %s", pp_proto);
    } else {
        pp_proto[0] = '\0';
        pp_sub_data[0] = '\0';
        pp_has_encoder = false;
        strcpy(pp_last_msg, "DECODE FAIL");
    }
}

static void open_protopirate(void) {
    close_sub_modal(nullptr);
    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ PROTOPIRATE ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_pp);
    });

    lv_obj_t *left = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 134, 144);
    lv_obj_set_pos(left, 4, 22);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(left, 1, 0);
    lv_obj_set_style_pad_row(left, 3, 0);
    lv_obj_set_scrollbar_mode(left, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *b_rec = tembed_make_btn(left, 130, 21, "REC RX", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_proto_rx_is_active()) {
            rf_proto_rx_stop();
            if (rf_proto_decode_capture(pp_proto, sizeof(pp_proto),
                                        pp_text, sizeof(pp_text),
                                        pp_sub_data, sizeof(pp_sub_data),
                                        &pp_has_encoder)) {
                snprintf(pp_last_msg, sizeof(pp_last_msg), "DECODED %s", pp_proto);
                strcpy(last_rf_event, pp_proto);
            } else {
                strcpy(pp_last_msg, "NO FRAME");
            }
        } else {
            pp_proto[0] = '\0';
            pp_text[0] = '\0';
            pp_sub_data[0] = '\0';
            pp_has_encoder = false;
            if (rf_proto_rx_start(active_freq_mhz, PP_PRESETS[pp_preset_idx].preset)) {
                strcpy(pp_last_msg, "CAPTURING...");
            } else {
                strcpy(pp_last_msg, "RX ERR");
            }
        }
        update_pp_ui();
    });
    pp_rec_lbl = lv_obj_get_child(b_rec, 0);

    lv_obj_t *b_emu = tembed_make_btn(left, 130, 21, "EMULATE TX", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_proto_rx_is_active()) rf_proto_rx_stop();
        if (pp_has_encoder && pp_sub_data[0]) {
            char err[48] = "";
            if (rf_proto_emulate(pp_sub_data, 3, pp_inc_cnt, pp_btn_override,
                                 pp_sub_data, sizeof(pp_sub_data),
                                 pp_text, sizeof(pp_text), err, sizeof(err))) {
                strcpy(pp_last_msg, "EMULATE TX OK");
                strcpy(last_rf_event, "PP EMULATE");
            } else {
                snprintf(pp_last_msg, sizeof(pp_last_msg), "ERR: %s", err);
            }
        } else if (rf_proto_replay_raw_capture()) {
            strcpy(pp_last_msg, "RAW REPLAY OK");
            strcpy(last_rf_event, "PP RAW TX");
        } else {
            strcpy(pp_last_msg, "NO ENCODER/RAW");
        }
        update_pp_ui();
    });
    lv_obj_set_style_border_color(b_emu, YEL, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b_emu, 0), YEL, 0);

    lv_obj_t *b_mod = tembed_make_btn(left, 130, 21, "MOD: AM650", [](lv_event_t *e) {
        (void)e; haptic_click();
        pp_preset_idx = (pp_preset_idx + 1) % PP_PRESET_COUNT;
        if (rf_proto_rx_is_active()) {
            rf_proto_rx_start(active_freq_mhz, PP_PRESETS[pp_preset_idx].preset);
        }
        update_pp_ui();
    });
    pp_preset_lbl = lv_obj_get_child(b_mod, 0);

    lv_obj_t *b_cnt = tembed_make_btn(left, 130, 21, "CNT: +1", [](lv_event_t *e) {
        (void)e; haptic_click();
        pp_inc_cnt = !pp_inc_cnt;
        update_pp_ui();
    });
    pp_cnt_lbl = lv_obj_get_child(b_cnt, 0);

    lv_obj_t *b_btn = tembed_make_btn(left, 130, 21, "BTN: AUTO", [](lv_event_t *e) {
        (void)e; haptic_click();
        pp_btn_override++;
        if (pp_btn_override > 3) pp_btn_override = -1;
        update_pp_ui();
    });
    pp_btn_lbl = lv_obj_get_child(b_btn, 0);

    tembed_make_btn(left, 130, 21, "LOAD .sub", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rf_proto_rx_is_active()) rf_proto_rx_stop();
        pp_load_latest_sub();
        update_pp_ui();
    });

    tembed_make_btn(left, 130, 21, "SAVE .sub", [](lv_event_t *e) {
        (void)e; haptic_click();
        char p[64] = "";
        if (pp_sub_data[0] && rf_proto_save_sub(pp_sub_data, p, sizeof(p))) {
            snprintf(pp_last_msg, sizeof(pp_last_msg), "SAVED %s", p + 8);
        } else {
            strcpy(pp_last_msg, "SAVE FAIL");
        }
        update_pp_ui();
    });

    pp_stat_lbl = make_tbox(sub_modal, 142, 24, 172, 140, "");
    pp_timer = lv_timer_create([](lv_timer_t *t) {
        (void)t;
        if (!pp_stat_lbl) return;
        if (rf_proto_rx_is_active() && rf_proto_rx_count() >= 48) {
            if (rf_proto_decode_capture(pp_proto, sizeof(pp_proto),
                                        pp_text, sizeof(pp_text),
                                        pp_sub_data, sizeof(pp_sub_data),
                                        &pp_has_encoder)) {
                rf_proto_rx_stop();
                haptic_click();
                snprintf(pp_last_msg, sizeof(pp_last_msg), "AUTO %s", pp_proto);
                strcpy(last_rf_event, pp_proto);
            }
        }
        update_pp_ui();
    }, 220, nullptr);

    update_pp_ui();
    tembed_focus_obj(b_rec);
}

// =========================================================================
// MAIN RF APP ENTRY
// =========================================================================
void rf_app_create(lv_obj_t *parent) {
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(scr, 0, 0);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    tembed_make_topbar(scr, "[ RF SUB-GHZ ]", &lbl_top_stat);

    lv_obj_t *left = lv_obj_create(scr);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 122, 144);
    lv_obj_set_pos(left, 4, 22);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(left, 2, 0);
    lv_obj_set_style_pad_row(left, 3, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);

    btn_main_an = tembed_make_btn(left, 118, 21, "ANALYZER", [](lv_event_t *e) {
        (void)e; haptic_click(); open_analyzer();
    });
    btn_main_rx = tembed_make_btn(left, 118, 21, "READ RAW", [](lv_event_t *e) {
        (void)e; haptic_click(); open_read_raw();
    });
    btn_main_pp = tembed_make_btn(left, 118, 21, "PROTOPIRATE", [](lv_event_t *e) {
        (void)e; haptic_click(); open_protopirate();
    });
    lv_obj_set_style_border_color(btn_main_pp, YEL, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_main_pp, 0), YEL, 0);
    btn_main_sd = tembed_make_btn(left, 118, 21, "SAVED .sub", [](lv_event_t *e) {
        (void)e; haptic_click(); open_saved_sub();
    });
    btn_main_tx = tembed_make_btn(left, 118, 21, "TX / JAM", [](lv_event_t *e) {
        (void)e; haptic_click(); open_tx_jam();
    });
    lv_obj_set_style_border_color(btn_main_tx, R, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_main_tx, 0), R, 0);

    lv_obj_t *btn_f = tembed_make_btn(left, 118, 21, "F: 433.9M", [](lv_event_t *e) {
        (void)e; haptic_click();
        sel_freq_idx = (sel_freq_idx + 1) % RF_FREQ_OPT_COUNT;
        active_freq_mhz = RF_FREQ_OPTS[sel_freq_idx].mhz;
        active_freq_hz = RF_FREQ_OPTS[sel_freq_idx].hz;
        last_rssi_poll_ms = 0;
        refresh_main_ui();
    });
    lbl_main_freq_btn = lv_obj_get_child(btn_f, 0);

    lbl_main_info = make_tbox(scr, 130, 24, 184, 114, "");
    bar_main_rssi = lv_bar_create(scr);
    lv_obj_set_size(bar_main_rssi, 184, 18);
    lv_obj_set_pos(bar_main_rssi, 130, 144);
    style_rssi_bar(bar_main_rssi);

    last_rssi_poll_ms = 0;
    refresh_main_ui();
    tembed_focus_obj(btn_main_an);
}

void rf_app_update(void) {
    if (!scr) return;

    if (rf_jammer_is_active()) {
        uint32_t el = (millis() - jam_start_ms) / 1000;
        if (el >= jam_duration_secs) {
            rf_jammer_stop();
            strcpy(last_rf_event, "JAM DONE");
        }
        if (jam_stat_lbl) update_jam_modal_ui();
        refresh_main_ui();
        return;
    }

    if (sub_modal) {
        if (jam_stat_lbl) update_jam_modal_ui();
        return;
    }

    uint32_t now = millis();
    if (rf_cc1101_is_ready() && (now - last_rssi_poll_ms >= 350)) {
        last_rssi_poll_ms = now;
        last_main_rssi = rf_cc1101_read_rssi(active_freq_mhz);
        refresh_main_ui();
    }
}

void rf_app_destroy(void) {
    close_sub_modal(nullptr);
    if (last_cap.pulses) {
        free(last_cap.pulses);
        last_cap.pulses = nullptr;
        last_cap.count = 0;
    }
    has_cap = false;
    rf_radio_sleep();

    lbl_top_stat = nullptr;
    lbl_main_info = nullptr;
    bar_main_rssi = nullptr;
    lbl_main_freq_btn = nullptr;
    btn_main_an = nullptr;
    btn_main_rx = nullptr;
    btn_main_pp = nullptr;
    btn_main_sd = nullptr;
    btn_main_tx = nullptr;
    scr = nullptr;
}

#else

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define R  lv_color_hex(0xFF3B3B)
#define BG lv_color_hex(PIPBOY_BG)

static lv_obj_t *scr               = nullptr;
static lv_obj_t *lbl_jammer        = nullptr;
static lv_obj_t *lbl_lora_hid      = nullptr;
static lv_obj_t *lbl_last_cmd      = nullptr;
static lv_obj_t *btn_jam_stop      = nullptr;
static lv_obj_t *btn_hid_toggle    = nullptr;

static uint32_t selected_freq = 433920000;

struct DurationPreset { const char *label; uint32_t secs; };
static const DurationPreset DURATIONS[] = {
    { "10s", 10 },
    { "20s", 20 },
    { "30s", 30 },
    { "1m",  60 },
    { "3m",  180 },
    { "5m",  300 }
};
static const int DURATION_COUNT = sizeof(DURATIONS) / sizeof(DurationPreset);
static int selected_duration_idx = -1;
static uint32_t jam_start_ms = 0;
static uint32_t jam_duration_secs = 0;

static lv_obj_t *dur_btns[6] = {};

struct FreqPreset { const char *label; uint32_t freq_hz; };
static const FreqPreset FREQS[] = {
    { "315",  315000000 },
    { "433",  433920000 },
    { "868",  868000000 },
    { "915",  915000000 },
    { "438",  438900000 },
};
static const int FREQ_COUNT = sizeof(FREQS) / sizeof(FreqPreset);

static lv_obj_t *freq_btns[5] = {};

static lv_obj_t* make_btn(lv_obj_t *par, int x, int y, int w, int h,
                           const char *txt, lv_event_cb_t cb, void *user = nullptr) {
    lv_obj_t *btn = lv_button_create(par);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, BG, 0);
    lv_obj_set_style_border_color(btn, G, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    style_button_by_position(btn, y, h);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_set_style_bg_color(btn, G, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, 40, LV_STATE_PRESSED);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user);
    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, G, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_18, 0);
    lv_obj_center(l);
    return btn;
}

static void freq_btn_cb(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= FREQ_COUNT) return;
    if (rf_jammer_is_active()) return;

    selected_freq = FREQS[idx].freq_hz;
    haptic_click();

    for (int i = 0; i < FREQ_COUNT; i++) {
        if (!freq_btns[i]) continue;
        lv_obj_set_style_border_color(freq_btns[i], (i == idx) ? G : D, 0);
        lv_obj_t *lbl = lv_obj_get_child(freq_btns[i], 0);
        if (lbl) lv_obj_set_style_text_color(lbl, (i == idx) ? G : D, 0);
    }
}

static void dur_btn_cb(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= DURATION_COUNT) return;
    if (rf_jammer_is_active()) return;

    selected_duration_idx = idx;
    haptic_click();

    for (int i = 0; i < DURATION_COUNT; i++) {
        if (!dur_btns[i]) continue;
        lv_obj_set_style_border_color(dur_btns[i], (i == idx) ? G : D, 0);
        lv_obj_t *lbl = lv_obj_get_child(dur_btns[i], 0);
        if (lbl) lv_obj_set_style_text_color(lbl, (i == idx) ? G : D, 0);
    }
}

static void jammer_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (rf_jammer_is_active()) {
        rf_jammer_stop();
    } else {
        if (selected_duration_idx == -1) {
            if (lbl_jammer) {
                lv_label_set_text(lbl_jammer, "ERROR: CHOOSE DURATION");
                lv_obj_set_style_text_color(lbl_jammer, lv_color_hex(0xFF3B3B), 0);
            }
            return;
        }
        jam_duration_secs = DURATIONS[selected_duration_idx].secs;
        jam_start_ms = millis();
        rf_jammer_start(selected_freq);
    }
}

static void lora_hid_toggle_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    bool enabled = lora_svc_is_hid_trigger_enabled();
    bool next_state = !enabled;
    lora_svc_set_hid_trigger_enabled(next_state);
    if (next_state) {
        if (!lora_svc_is_running() || lora_svc_get_mode() != MODE_MESHTASTIC) {
            lora_svc_start(MODE_MESHTASTIC);
        }
    } else {
        lora_svc_stop();
    }
}

void rf_app_create(lv_obj_t *parent) {
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

    int x = SAFE_LEFT + 5;
    int y = SAFE_TOP;

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "[ RF TOOLS ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, y);
    y += 30;

    lv_obj_t *sec1 = lv_label_create(scr);
    lv_label_set_text(sec1, LV_SYMBOL_VOLUME_MAX "  RF JAMMER");
    lv_obj_set_style_text_color(sec1, D, 0);
    lv_obj_set_style_text_font(sec1, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(sec1, x, y);
    y += 22;

    const int FBW = 66;
    const int FBH = 44;
    const int FGAP = 5;
    int fx = x;
    for (int i = 0; i < FREQ_COUNT; i++) {
        char lbl[12];
        snprintf(lbl, sizeof(lbl), "%s\nMHz", FREQS[i].label);
        freq_btns[i] = make_btn(scr, fx, y, FBW, FBH, lbl,
                                freq_btn_cb, (void *)(intptr_t)i);
        if (i == 1) {
            lv_obj_set_style_border_color(freq_btns[i], G, 0);
        } else {
            lv_obj_set_style_border_color(freq_btns[i], D, 0);
            lv_obj_t *l = lv_obj_get_child(freq_btns[i], 0);
            if (l) lv_obj_set_style_text_color(l, D, 0);
        }
        fx += FBW + FGAP;
    }
    y += FBH + 8;

    lv_obj_t *lbl_dur_title = lv_label_create(scr);
    lv_label_set_text(lbl_dur_title, "CHOOSE DURATION:");
    lv_obj_set_style_text_color(lbl_dur_title, D, 0);
    lv_obj_set_style_text_font(lbl_dur_title, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(lbl_dur_title, x, y);
    y += 18;

    const int DBW = 54;
    const int DBH = 38;
    const int DGAP = 6;
    int dx = x;
    for (int i = 0; i < DURATION_COUNT; i++) {
        dur_btns[i] = make_btn(scr, dx, y, DBW, DBH, DURATIONS[i].label,
                               dur_btn_cb, (void *)(intptr_t)i);
        lv_obj_set_style_border_color(dur_btns[i], D, 0);
        lv_obj_t *l = lv_obj_get_child(dur_btns[i], 0);
        if (l) lv_obj_set_style_text_color(l, D, 0);
        dx += DBW + DGAP;
    }
    y += DBH + 10;

    lbl_jammer = lv_label_create(scr);
    lv_label_set_text(lbl_jammer, "JAMMER: OFF");
    lv_obj_set_style_text_color(lbl_jammer, D, 0);
    lv_obj_set_style_text_font(lbl_jammer, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_jammer, x, y);

    btn_jam_stop = make_btn(scr, x + 200, y - 5, 140, 44,
                            LV_SYMBOL_PLAY "  JAM / STOP", jammer_cb);
    y += 48;

    lv_obj_t *line = lv_obj_create(scr);
    lv_obj_remove_style_all(line);
    lv_obj_set_size(line, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 1);
    lv_obj_set_style_bg_color(line, D, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_pos(line, x, y);
    y += 12;

    lv_obj_t *sec2 = lv_label_create(scr);
    lv_label_set_text(sec2, LV_SYMBOL_WIFI "  BADLoRa REMOTE HID");
    lv_obj_set_style_text_color(sec2, D, 0);
    lv_obj_set_style_text_font(sec2, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(sec2, x, y);
    y += 22;

    lv_obj_t *hid_info = lv_label_create(scr);
    char info_buf[64];
    snprintf(info_buf, sizeof(info_buf), "869.525 MHz  |  DM ONLY  |  PIN: %s", lora_svc_get_hid_pin());
    lv_label_set_text(hid_info, info_buf);
    lv_obj_set_style_text_color(hid_info, D, 0);
    lv_obj_set_style_text_font(hid_info, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(hid_info, x, y);
    y += 20;

    btn_hid_toggle = make_btn(scr, x, y, 340, 46,
                              LV_SYMBOL_SETTINGS "  TOGGLE BADLoRa TRIGGER", lora_hid_toggle_cb);
    y += 54;

    lbl_lora_hid = lv_label_create(scr);
    lv_label_set_text(lbl_lora_hid, "Status: LISTENING (DM ONLY)");
    lv_obj_set_style_text_color(lbl_lora_hid, G, 0);
    lv_obj_set_style_text_font(lbl_lora_hid, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(lbl_lora_hid, x, y);
    y += 22;

    lbl_last_cmd = lv_label_create(scr);
    char last_buf[128];
    snprintf(last_buf, sizeof(last_buf), "Last: %s", lora_svc_get_last_hid_cmd());
    lv_label_set_text(lbl_last_cmd, last_buf);
    lv_obj_set_style_text_color(lbl_last_cmd, D, 0);
    lv_obj_set_style_text_font(lbl_last_cmd, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(lbl_last_cmd, x, y);
}

void rf_app_update(void) {
    if (!scr) return;

    if (lbl_jammer) {
        if (rf_jammer_is_active()) {
            uint32_t elapsed_ms = millis() - jam_start_ms;
            uint32_t elapsed_secs = elapsed_ms / 1000;
            if (elapsed_secs >= jam_duration_secs) {
                rf_jammer_stop();
                lv_label_set_text(lbl_jammer, "JAMMER: OFF");
                lv_obj_set_style_text_color(lbl_jammer, D, 0);
            } else {
                uint32_t remaining = jam_duration_secs - elapsed_secs;
                char buf[48];
                snprintf(buf, sizeof(buf), "JAMMING: %ds (%.1f MHz)",
                         remaining, (float)rf_jammer_get_freq() / 1000000.0f);
                lv_label_set_text(lbl_jammer, buf);
                lv_obj_set_style_text_color(lbl_jammer, lv_color_hex(0xFF3B3B), 0);
            }
        } else {
            const char* current_txt = lv_label_get_text(lbl_jammer);
            if (strstr(current_txt, "JAMMING") != nullptr || strstr(current_txt, "ERROR") != nullptr) {
                lv_label_set_text(lbl_jammer, "JAMMER: OFF");
                lv_obj_set_style_text_color(lbl_jammer, D, 0);
            }
        }
    }

    if (lbl_lora_hid) {
        bool active = lora_svc_is_hid_trigger_enabled();
        if (active) {
            lv_label_set_text(lbl_lora_hid, "Status: LISTENING (DM ONLY)");
            lv_obj_set_style_text_color(lbl_lora_hid, G, 0);
        } else {
            lv_label_set_text(lbl_lora_hid, "Status: TRIGGER DISABLED");
            lv_obj_set_style_text_color(lbl_lora_hid, R, 0);
        }
    }

    if (lbl_last_cmd) {
        char last_buf[128];
        snprintf(last_buf, sizeof(last_buf), "Last: %s", lora_svc_get_last_hid_cmd());
        lv_label_set_text(lbl_last_cmd, last_buf);
    }
}

void rf_app_destroy(void) {
    if (!lora_svc_is_hid_trigger_enabled()) {
        rf_radio_sleep();
    }

    for (int i = 0; i < FREQ_COUNT; i++) freq_btns[i] = nullptr;
    for (int i = 0; i < DURATION_COUNT; i++) dur_btns[i] = nullptr;
    lbl_jammer     = nullptr;
    lbl_lora_hid   = nullptr;
    lbl_last_cmd   = nullptr;
    btn_jam_stop   = nullptr;
    btn_hid_toggle = nullptr;
    selected_duration_idx = -1;

    scr = nullptr;
}
#endif
