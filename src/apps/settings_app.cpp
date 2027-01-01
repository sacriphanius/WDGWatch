#include "settings_app.h"
#include <WiFi.h>
#include <LilyGoLib.h>
#include <cstdio>
#include <sys/time.h>
#include <time.h>
#include <Preferences.h>
#include "../config.h"
#include "../app_manager.h"
#include "../hal/haptic.h"
#include "../hal/sound_settings.h"
#include "../hal/time_sync.h"
#include "../hal/power_hal.h"
#ifdef ARDUINO_T_EMBED_CC1101
#include "../hal/tembed_periph.h"
#endif
#include "app_common.h"
#include "../ui/theme.h"
#include "../ui/watchface.h"

static lv_obj_t *scr = nullptr;
static lv_obj_t *info_label = nullptr;
static lv_timer_t *refresh_timer = nullptr;
static lv_obj_t *manual_modal = nullptr;
static lv_obj_t *lbl_manual_hr = nullptr;
static lv_obj_t *lbl_manual_min = nullptr;
static int manual_hr = 12;
static int manual_min = 0;
static uint32_t last_brightness_change = 0;
static uint32_t boot_time_ms = 0;
static uint8_t current_brightness = 128;

#define G   lv_color_hex(PIPBOY_GREEN)
#define D   lv_color_hex(PIPBOY_GREEN_DIM)
#define DK  lv_color_hex(PIPBOY_GREEN_DARK)
#define BG  lv_color_hex(PIPBOY_BG)

#define CX      SAFE_LEFT
#define CY      SAFE_TOP
#define CW      (SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT)
#define CH      (SCREEN_HEIGHT - SAFE_TOP - SAFE_BOTTOM)

static void brightness_cb(lv_event_t *e) {
    uint32_t now = millis();
    if (now - last_brightness_change < 50) return;
    last_brightness_change = now;

    lv_obj_t *slider = (lv_obj_t *)lv_event_get_target(e);
    int val = lv_slider_get_value(slider);
    current_brightness = val;
    instance.setBrightness(val);
}

static void volume_cb(lv_event_t *e) {
    lv_obj_t *slider = (lv_obj_t *)lv_event_get_target(e);
    int val = lv_slider_get_value(slider);
    sound_set_volume(val);
}

static void haptic_toggle_cb(lv_event_t *e) {
    lv_obj_t *sw = (lv_obj_t *)lv_event_get_target(e);
    bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    haptic_set_enabled(on);
    if (on) haptic_click();
}

static void manual_update_labels() {
    if (lbl_manual_hr) {
        char buf[4];
        snprintf(buf, sizeof(buf), "%02d", manual_hr);
        lv_label_set_text(lbl_manual_hr, buf);
    }
    if (lbl_manual_min) {
        char buf[4];
        snprintf(buf, sizeof(buf), "%02d", manual_min);
        lv_label_set_text(lbl_manual_min, buf);
    }
}

static void manual_hr_adj_cb(lv_event_t *e) {
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    manual_hr = (manual_hr + delta + 24) % 24;
    manual_update_labels();
}

static void manual_min_adj_cb(lv_event_t *e) {
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    manual_min = (manual_min + delta + 60) % 60;
    manual_update_labels();
}

static void manual_cancel_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (manual_modal) {
        lv_obj_del(manual_modal);
        manual_modal = nullptr;
        lbl_manual_hr = nullptr;
        lbl_manual_min = nullptr;
    }
}

static void manual_ok_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    t.tm_hour = manual_hr;
    t.tm_min = manual_min;
    t.tm_sec = 0;
    time_t new_t = mktime(&t);
    struct timeval tv = { .tv_sec = new_t, .tv_usec = 0 };
    settimeofday(&tv, nullptr);
    instance.rtc.hwClockWrite();

    if (manual_modal) {
        lv_obj_del(manual_modal);
        manual_modal = nullptr;
        lbl_manual_hr = nullptr;
        lbl_manual_min = nullptr;
    }
}

static void manual_c_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (manual_modal) return;

    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    manual_hr = t.tm_hour;
    manual_min = t.tm_min;

    manual_modal = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(manual_modal, 244, 154);
    lv_obj_center(manual_modal);
    lv_obj_set_style_bg_color(manual_modal, lv_color_hex(0x050A05), 0);
    lv_obj_set_style_bg_opa(manual_modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(manual_modal, G, 0);
    lv_obj_set_style_border_width(manual_modal, 2, 0);
    lv_obj_set_style_radius(manual_modal, 6, 0);
    lv_obj_set_style_pad_all(manual_modal, 6, 0);
    lv_obj_clear_flag(manual_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(manual_modal);
    lv_label_set_text(title, "[ MANUAL TIME ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t *b_hr_up = tembed_make_btn(manual_modal, 48, 24, LV_SYMBOL_UP, manual_hr_adj_cb, (void*)(intptr_t)1);
    lv_obj_align(b_hr_up, LV_ALIGN_TOP_MID, -40, 22);
    lv_obj_t *b_mn_up = tembed_make_btn(manual_modal, 48, 24, LV_SYMBOL_UP, manual_min_adj_cb, (void*)(intptr_t)1);
    lv_obj_align(b_mn_up, LV_ALIGN_TOP_MID, 40, 22);

    lbl_manual_hr = lv_label_create(manual_modal);
    lv_obj_set_style_text_color(lbl_manual_hr, G, 0);
    lv_obj_set_style_text_font(lbl_manual_hr, &lv_font_montserrat_22, 0);
    lv_obj_align(lbl_manual_hr, LV_ALIGN_TOP_MID, -40, 52);

    lv_obj_t *colon = lv_label_create(manual_modal);
    lv_label_set_text(colon, ":");
    lv_obj_set_style_text_color(colon, G, 0);
    lv_obj_set_style_text_font(colon, &lv_font_montserrat_22, 0);
    lv_obj_align(colon, LV_ALIGN_TOP_MID, 0, 52);

    lbl_manual_min = lv_label_create(manual_modal);
    lv_obj_set_style_text_color(lbl_manual_min, G, 0);
    lv_obj_set_style_text_font(lbl_manual_min, &lv_font_montserrat_22, 0);
    lv_obj_align(lbl_manual_min, LV_ALIGN_TOP_MID, 40, 52);

    manual_update_labels();

    lv_obj_t *b_hr_dn = tembed_make_btn(manual_modal, 48, 24, LV_SYMBOL_DOWN, manual_hr_adj_cb, (void*)(intptr_t)-1);
    lv_obj_align(b_hr_dn, LV_ALIGN_TOP_MID, -40, 82);
    lv_obj_t *b_mn_dn = tembed_make_btn(manual_modal, 48, 24, LV_SYMBOL_DOWN, manual_min_adj_cb, (void*)(intptr_t)-1);
    lv_obj_align(b_mn_dn, LV_ALIGN_TOP_MID, 40, 82);

    lv_obj_t *btn_cancel = tembed_make_btn(manual_modal, 92, 26, "CANCEL", manual_cancel_cb);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 8, -2);
    lv_obj_t *btn_ok = tembed_make_btn(manual_modal, 92, 26, "OK", manual_ok_cb);
    lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_RIGHT, -8, -2);
    lv_obj_set_style_border_color(btn_ok, G, 0);

    tembed_focus_obj(b_hr_up);
#else
    lv_obj_set_size(manual_modal, 250, 220);
    lv_obj_center(manual_modal);
    lv_obj_set_style_bg_color(manual_modal, lv_color_hex(0x050A05), 0);
    lv_obj_set_style_bg_opa(manual_modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(manual_modal, G, 0);
    lv_obj_set_style_border_width(manual_modal, 2, 0);
    lv_obj_set_style_radius(manual_modal, 8, 0);
    lv_obj_set_style_pad_all(manual_modal, 10, 0);
    lv_obj_clear_flag(manual_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(manual_modal);
    lv_label_set_text(title, "MANUAL TIME");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    auto make_arrow_btn = [&](const char *txt, int x, int y, lv_event_cb_t cb, int delta) {
        lv_obj_t *b = lv_button_create(manual_modal);
        lv_obj_set_size(b, 64, 34);
        lv_obj_align(b, LV_ALIGN_TOP_MID, x, y);
        lv_obj_set_style_bg_color(b, DK, 0);
        lv_obj_set_style_border_color(b, G, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void*)(intptr_t)delta);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_color(l, G, 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
        lv_obj_center(l);
    };

    make_arrow_btn(LV_SYMBOL_UP, -45, 28, manual_hr_adj_cb, 1);
    make_arrow_btn(LV_SYMBOL_UP,  45, 28, manual_min_adj_cb, 1);

    lbl_manual_hr = lv_label_create(manual_modal);
    lv_obj_set_style_text_color(lbl_manual_hr, G, 0);
    lv_obj_set_style_text_font(lbl_manual_hr, &lv_font_montserrat_24, 0);
    lv_obj_align(lbl_manual_hr, LV_ALIGN_TOP_MID, -45, 72);

    lv_obj_t *colon = lv_label_create(manual_modal);
    lv_label_set_text(colon, ":");
    lv_obj_set_style_text_color(colon, G, 0);
    lv_obj_set_style_text_font(colon, &lv_font_montserrat_24, 0);
    lv_obj_align(colon, LV_ALIGN_TOP_MID, 0, 72);

    lbl_manual_min = lv_label_create(manual_modal);
    lv_obj_set_style_text_color(lbl_manual_min, G, 0);
    lv_obj_set_style_text_font(lbl_manual_min, &lv_font_montserrat_24, 0);
    lv_obj_align(lbl_manual_min, LV_ALIGN_TOP_MID, 45, 72);

    manual_update_labels();

    make_arrow_btn(LV_SYMBOL_DOWN, -45, 110, manual_hr_adj_cb, -1);
    make_arrow_btn(LV_SYMBOL_DOWN,  45, 110, manual_min_adj_cb, -1);

    lv_obj_t *btn_ok = lv_button_create(manual_modal);
    lv_obj_set_size(btn_ok, 130, 36);
    lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(btn_ok, DK, 0);
    lv_obj_set_style_border_color(btn_ok, G, 0);
    lv_obj_set_style_border_width(btn_ok, 1, 0);
    lv_obj_set_style_radius(btn_ok, 6, 0);
    lv_obj_add_event_cb(btn_ok, manual_ok_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lok = lv_label_create(btn_ok);
    lv_label_set_text(lok, "OK");
    lv_obj_set_style_text_color(lok, G, 0);
    lv_obj_set_style_text_font(lok, &lv_font_montserrat_16, 0);
    lv_obj_center(lok);
#endif
}

static void time_adj_btn_cb(lv_event_t *e) {
    int adj = (int)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    time_sync_adjust_offset(adj);

    lv_obj_t *parent = lv_obj_get_parent(scr);
    settings_app_destroy();
#ifdef ARDUINO_T_EMBED_CC1101
    if (lv_group_t *g = lv_group_get_default()) lv_group_remove_all_objs(g);
#endif
    settings_app_create(parent);
}

static void color_btn_cb(lv_event_t *e) {
    uint8_t idx = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    theme_color_set_idx(idx);

    lv_obj_t *parent = lv_obj_get_parent(scr);
    settings_app_destroy();
#ifdef ARDUINO_T_EMBED_CC1101
    if (lv_group_t *g = lv_group_get_default()) lv_group_remove_all_objs(g);
#endif
    settings_app_create(parent);
}

static void format_uptime(uint32_t ms, char *buf, size_t len) {
    uint32_t secs = ms / 1000;
    uint32_t mins = secs / 60;
    uint32_t hrs  = mins / 60;
    secs %= 60;
    mins %= 60;
    snprintf(buf, len, "%luh %lum %lus", (unsigned long)hrs,
             (unsigned long)mins, (unsigned long)secs);
}

static void refresh_info_cb(lv_timer_t *t) {
    (void)t;
    if (!info_label) return;

    char uptime_str[32];
    format_uptime(millis() - boot_time_ms, uptime_str, sizeof(uptime_str));

    float batt_v = power_hal_battery_voltage();
    int batt_pct = power_hal_battery_percent();

    char info[320];
#ifdef ARDUINO_T_EMBED_CC1101
    bool chg = power_hal_is_charging();
    if (tembed_sd_is_mounted()) {
        snprintf(info, sizeof(info),
            "Heap: %d KB free\n"
            "PSRAM: %d / %d KB\n"
            "Battery: %.2fV (%d%% %s)\n"
            "SD: OK (%lu MB) | Up: %s",
            ESP.getFreeHeap() / 1024,
            ESP.getFreePsram() / 1024,
            ESP.getPsramSize() / 1024,
            batt_v, batt_pct, chg ? "CHG" : "BAT",
            (unsigned long)tembed_sd_size_mb(),
            uptime_str
        );
    } else {
        snprintf(info, sizeof(info),
            "Heap: %d KB free\n"
            "PSRAM: %d / %d KB\n"
            "Battery: %.2fV (%d%% %s)\n"
            "SD: NO CARD | Up: %s",
            ESP.getFreeHeap() / 1024,
            ESP.getFreePsram() / 1024,
            ESP.getPsramSize() / 1024,
            batt_v, batt_pct, chg ? "CHG" : "BAT",
            uptime_str
        );
    }
#else
    snprintf(info, sizeof(info),
        "Heap: %d KB free\n"
        "PSRAM: %d / %d KB\n"
        "Battery: %.2fV (%d%%)\n"
        "Uptime: %s",
        ESP.getFreeHeap() / 1024,
        ESP.getFreePsram() / 1024,
        ESP.getPsramSize() / 1024,
        batt_v, batt_pct,
        uptime_str
    );
#endif
    lv_label_set_text(info_label, info);
}

static lv_obj_t *make_section_label(lv_obj_t *parent, const char *text,
                                     lv_coord_t x, lv_coord_t y) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, D, 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl, x, y);
    return lbl;
}

static lv_obj_t *make_body_label(lv_obj_t *parent, const char *text,
                                  lv_coord_t x, lv_coord_t y, lv_coord_t w) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, G, 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl, x, y);
    lv_obj_set_width(lbl, w);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    return lbl;
}

void settings_app_create(lv_obj_t *parent) {
    if (boot_time_ms == 0) boot_time_ms = millis();

    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

#ifdef ARDUINO_T_EMBED_CC1101
    tembed_make_topbar(scr, "[ SETTINGS ]");

    lv_obj_t *cont = lv_obj_create(scr);
    lv_obj_remove_style_all(cont);
    lv_obj_set_size(cont, 312, 144);
    lv_obj_set_pos(cont, 4, 22);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(cont, 4, 0);
    lv_obj_set_style_pad_row(cont, 6, 0);
    lv_obj_set_scroll_dir(cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(cont, LV_SCROLLBAR_MODE_AUTO);

    Preferences prefs;
    prefs.begin("settings", true);
    current_brightness = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();

    lv_obj_t *b_row = lv_obj_create(cont);
    lv_obj_remove_style_all(b_row);
    lv_obj_set_size(b_row, 296, 22);
    lv_obj_t *bl = lv_label_create(b_row);
    lv_label_set_text(bl, "BRIGHT");
    lv_obj_set_style_text_color(bl, D, 0);
    lv_obj_set_style_text_font(bl, &tembed_font_bold_14, 0);
    lv_obj_align(bl, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *slider = lv_slider_create(b_row);
    lv_obj_set_size(slider, 210, 12);
    lv_obj_align(slider, LV_ALIGN_RIGHT_MID, -6, 0);
    lv_slider_set_range(slider, 10, 255);
    lv_slider_set_value(slider, current_brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, DK, 0);
    lv_obj_set_style_bg_color(slider, G, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, G, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 3, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, brightness_cb, LV_EVENT_VALUE_CHANGED, nullptr);
    tembed_style_focus(slider);

    lv_obj_t *v_row = lv_obj_create(cont);
    lv_obj_remove_style_all(v_row);
    lv_obj_set_size(v_row, 296, 22);
    lv_obj_t *vl = lv_label_create(v_row);
    lv_label_set_text(vl, "VOLUME");
    lv_obj_set_style_text_color(vl, D, 0);
    lv_obj_set_style_text_font(vl, &tembed_font_bold_14, 0);
    lv_obj_align(vl, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *vol_slider = lv_slider_create(v_row);
    lv_obj_set_size(vol_slider, 210, 12);
    lv_obj_align(vol_slider, LV_ALIGN_RIGHT_MID, -6, 0);
    lv_slider_set_range(vol_slider, 0, 100);
    lv_slider_set_value(vol_slider, sound_get_volume(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(vol_slider, DK, 0);
    lv_obj_set_style_bg_color(vol_slider, G, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(vol_slider, G, LV_PART_KNOB);
    lv_obj_set_style_pad_all(vol_slider, 3, LV_PART_KNOB);
    lv_obj_add_event_cb(vol_slider, volume_cb, LV_EVENT_VALUE_CHANGED, nullptr);
    tembed_style_focus(vol_slider);

    lv_obj_t *color_row = lv_obj_create(cont);
    lv_obj_remove_style_all(color_row);
    lv_obj_set_size(color_row, 296, 26);
    lv_obj_set_flex_flow(color_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(color_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    static const uint32_t t_colors[] = {0x00E5FF, 0x00FF66, 0xFF9F00, 0xFF3333, 0x3399FF};
    static const char *t_names[] = {"CYN", "GRN", "AMB", "RED", "BLU"};
    for (int i = 0; i < 5; i++) {
        lv_obj_t *btn = tembed_make_btn(color_row, 54, 22, t_names[i], color_btn_cb, (void*)(intptr_t)i);
        lv_obj_set_style_bg_color(btn, lv_color_hex(t_colors[i]), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), BG, 0);
        if (theme_color_get_idx() == i) {
            lv_obj_set_style_border_color(btn, lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_border_width(btn, 2, 0);
        }
    }

    lv_obj_t *time_hdr = lv_obj_create(cont);
    lv_obj_remove_style_all(time_hdr);
    lv_obj_set_size(time_hdr, 296, 16);
    lv_obj_set_flex_flow(time_hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *tl = lv_label_create(time_hdr);
    lv_label_set_text(tl, "TIME CALIBRATE");
    lv_obj_set_style_text_color(tl, D, 0);
    lv_obj_set_style_text_font(tl, &tembed_font_bold_12, 0);
    lv_obj_t *lbl_tz = lv_label_create(time_hdr);
    lv_label_set_text(lbl_tz, time_sync_get_timezone().c_str());
    lv_obj_set_style_text_color(lbl_tz, G, 0);
    lv_obj_set_style_text_font(lbl_tz, &tembed_font_bold_12, 0);

    lv_obj_t *time_row = lv_obj_create(cont);
    lv_obj_remove_style_all(time_row);
    lv_obj_set_size(time_row, 296, 26);
    lv_obj_set_flex_flow(time_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    tembed_make_btn(time_row, 92, 24, "-1 HOUR", time_adj_btn_cb, (void*)(intptr_t)-1);
    tembed_make_btn(time_row, 92, 24, "+1 HOUR", time_adj_btn_cb, (void*)(intptr_t)1);
    tembed_make_btn(time_row, 92, 24, "MANUAL", manual_c_btn_cb, nullptr);

    static const uint32_t sleep_opts[] = {10000, 15000, 30000, 60000, 0};
    static const char *sleep_lbls[] = {
        "SCREEN OFF: 10s", "SCREEN OFF: 15s", "SCREEN OFF: 30s",
        "SCREEN OFF: 60s", "SCREEN OFF: NEVER"
    };
    static int sleep_idx = 1;
    uint32_t cur_sleep = power_hal_get_sleep_timeout_ms();
    sleep_idx = 1;
    for (int i = 0; i < 5; i++) {
        if (sleep_opts[i] == cur_sleep) { sleep_idx = i; break; }
    }
    lv_obj_t *btn_sleep = tembed_make_btn(cont, 296, 24, sleep_lbls[sleep_idx], [](lv_event_t *e){
        haptic_click();
        lv_obj_t *btn = (lv_obj_t *)lv_event_get_target(e);
        sleep_idx = (sleep_idx + 1) % 5;
        power_hal_set_sleep_timeout_ms(sleep_opts[sleep_idx]);
        lv_label_set_text(lv_obj_get_child(btn, 0), sleep_lbls[sleep_idx]);
        Preferences p;
        p.begin("settings", false);
        p.putUInt("sleep_ms", sleep_opts[sleep_idx]);
        p.end();
    });
    (void)btn_sleep;

    lv_obj_t *btn_save = tembed_make_btn(cont, 296, 26, "SAVE & QUIT", [](lv_event_t *e){
        (void)e;
        haptic_click();
        Preferences p;
        p.begin("settings", false);
        p.putUChar("brightness", current_brightness);
        p.putBool("haptic", haptic_is_enabled());
        p.putUInt("sleep_ms", power_hal_get_sleep_timeout_ms());
        p.end();
        watchface_save_style();
        app_manager_show(APP_WATCHFACE);
    });
    lv_obj_set_style_bg_color(btn_save, DK, 0);
    lv_obj_set_style_border_color(btn_save, G, 0);

    info_label = lv_label_create(cont);
    lv_obj_set_style_text_color(info_label, D, 0);
    lv_obj_set_style_text_font(info_label, &tembed_font_bold_12, 0);
    lv_obj_set_width(info_label, 296);
    lv_label_set_long_mode(info_label, LV_LABEL_LONG_WRAP);

    refresh_info_cb(nullptr);
    refresh_timer = lv_timer_create(refresh_info_cb, 2000, nullptr);
    tembed_focus_obj(slider);
#else
    lv_obj_t *cont = lv_obj_create(scr);
    lv_obj_remove_style_all(cont);
    lv_obj_set_size(cont, CW, CH);
    lv_obj_set_pos(cont, CX, CY);
    lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(cont, 4, 0);
    lv_obj_set_scroll_dir(cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(cont, LV_SCROLLBAR_MODE_AUTO);

    Preferences prefs;
    prefs.begin("settings", true);
    current_brightness = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();

    lv_obj_t *btn_save = lv_button_create(cont);
    lv_obj_set_size(btn_save, CW - 10, 40);
    lv_obj_t *lbl_save = lv_label_create(btn_save);
    lv_label_set_text(lbl_save, "SAVE & QUIT");
    lv_obj_set_style_text_color(lbl_save, G, 0);
    lv_obj_set_style_text_font(lbl_save, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_save);
    lv_obj_set_style_bg_color(btn_save, DK, 0);
    lv_obj_set_style_border_color(btn_save, G, 0);
    lv_obj_set_style_border_width(btn_save, 1, 0);
    lv_obj_set_style_radius(btn_save, 6, 0);
    lv_obj_add_event_cb(btn_save, [](lv_event_t *e) {
        (void)e;
        haptic_click();
        Preferences p;
        p.begin("settings", false);
        p.putUChar("brightness", current_brightness);
        p.putBool("haptic", haptic_is_enabled());
        p.end();
        watchface_save_style();
        app_manager_show(APP_WATCHFACE);
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_style_pad_bottom(btn_save, 6, 0);

    make_section_label(cont, "BRIGHTNESS", 0, 0);

    lv_obj_t *slider = lv_slider_create(cont);
    lv_obj_set_size(slider, CW - 10, 22);
    lv_slider_set_range(slider, 10, 255);
    lv_slider_set_value(slider, current_brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, DK, 0);
    lv_obj_set_style_bg_color(slider, G, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, G, LV_PART_KNOB);
    lv_obj_set_style_radius(slider, 11, 0);
    lv_obj_set_style_radius(slider, 11, LV_PART_INDICATOR);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 4, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, brightness_cb, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_set_style_pad_bottom(slider, 6, 0);

    make_section_label(cont, "VOLUME", 0, 0);

    lv_obj_t *vol_slider = lv_slider_create(cont);
    lv_obj_set_size(vol_slider, CW - 10, 22);
    lv_slider_set_range(vol_slider, 0, 100);
    lv_slider_set_value(vol_slider, sound_get_volume(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(vol_slider, DK, 0);
    lv_obj_set_style_bg_color(vol_slider, G, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(vol_slider, G, LV_PART_KNOB);
    lv_obj_set_style_radius(vol_slider, 11, 0);
    lv_obj_set_style_radius(vol_slider, 11, LV_PART_INDICATOR);
    lv_obj_set_style_radius(vol_slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(vol_slider, 4, LV_PART_KNOB);
    lv_obj_add_event_cb(vol_slider, volume_cb, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_set_style_pad_bottom(vol_slider, 6, 0);

    lv_obj_t *haptic_row = lv_obj_create(cont);
    lv_obj_remove_style_all(haptic_row);
    lv_obj_set_size(haptic_row, CW, 30);
    lv_obj_set_style_bg_opa(haptic_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_bottom(haptic_row, 6, 0);

    lv_obj_t *haptic_lbl = lv_label_create(haptic_row);
    lv_label_set_text(haptic_lbl, "HAPTIC FEEDBACK");
    lv_obj_set_style_text_color(haptic_lbl, D, 0);
    lv_obj_set_style_text_font(haptic_lbl, &lv_font_montserrat_18, 0);
    lv_obj_align(haptic_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *sw = lv_switch_create(haptic_row);
    lv_obj_set_size(sw, 50, 24);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, 0, 0);

    lv_obj_set_style_bg_color(sw, DK, 0);
    lv_obj_set_style_bg_color(sw, G, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, DK, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sw, G, LV_PART_KNOB);
    lv_obj_set_style_radius(sw, 12, 0);
    lv_obj_set_style_radius(sw, 12, LV_PART_INDICATOR);
    lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    if (haptic_is_enabled()) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(sw, haptic_toggle_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    make_section_label(cont, "THEME COLOR", 0, 0);

    lv_obj_t *color_row = lv_obj_create(cont);
    lv_obj_remove_style_all(color_row);
    lv_obj_set_size(color_row, CW, 36);
    lv_obj_set_style_bg_opa(color_row, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(color_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(color_row, LV_FLEX_ALIGN_SPACE_EVENLY,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_bottom(color_row, 6, 0);

    static const uint32_t colors[] = {0x00E5FF, 0x00FF66, 0xFF9F00, 0xFF3333, 0x3399FF};
    for (int i = 0; i < 5; i++) {
        lv_obj_t *btn = lv_button_create(color_row);
        lv_obj_set_size(btn, 32, 32);
        lv_obj_set_style_bg_color(btn, lv_color_hex(colors[i]), 0);
        lv_obj_set_style_radius(btn, 6, 0);
        if (theme_color_get_idx() == i) {
            lv_obj_set_style_border_color(btn, lv_color_hex(0xFFFFFFFF), 0);
            lv_obj_set_style_border_width(btn, 2, 0);
        } else {
            lv_obj_set_style_border_color(btn, lv_color_hex(0x333333), 0);
            lv_obj_set_style_border_width(btn, 1, 0);
        }
        lv_obj_add_event_cb(btn, color_btn_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }

    lv_obj_t *time_hdr = lv_obj_create(cont);
    lv_obj_remove_style_all(time_hdr);
    lv_obj_set_size(time_hdr, CW, 22);
    lv_obj_set_style_bg_opa(time_hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(time_hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_hdr, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_section_label(time_hdr, "TIME CALIBRATE", 0, 0);

    lv_obj_t *lbl_tz = lv_label_create(time_hdr);
    String current_tz = time_sync_get_timezone();
    lv_label_set_text(lbl_tz, current_tz.c_str());
    lv_obj_set_style_text_color(lbl_tz, G, 0);
    lv_obj_set_style_text_font(lbl_tz, &lv_font_montserrat_14, 0);

    lv_obj_t *time_row = lv_obj_create(cont);
    lv_obj_remove_style_all(time_row);
    lv_obj_set_size(time_row, CW, 50);
    lv_obj_set_style_bg_opa(time_row, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(time_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_row, LV_FLEX_ALIGN_SPACE_EVENLY,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_bottom(time_row, 6, 0);

    lv_obj_t *btn_minus = lv_button_create(time_row);
    lv_obj_set_size(btn_minus, 76, 38);
    lv_obj_set_style_bg_color(btn_minus, DK, 0);
    lv_obj_set_style_border_color(btn_minus, G, 0);
    lv_obj_set_style_border_width(btn_minus, 1, 0);
    lv_obj_set_style_radius(btn_minus, 6, 0);
    lv_obj_add_event_cb(btn_minus, time_adj_btn_cb, LV_EVENT_CLICKED, (void*)(intptr_t)-1);
    lv_obj_t *lbl_minus = lv_label_create(btn_minus);
    lv_label_set_text(lbl_minus, "-1 HOUR");
    lv_obj_set_style_text_color(lbl_minus, G, 0);
    lv_obj_set_style_text_font(lbl_minus, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_minus);

    lv_obj_t *btn_plus = lv_button_create(time_row);
    lv_obj_set_size(btn_plus, 76, 38);
    lv_obj_set_style_bg_color(btn_plus, DK, 0);
    lv_obj_set_style_border_color(btn_plus, G, 0);
    lv_obj_set_style_border_width(btn_plus, 1, 0);
    lv_obj_set_style_radius(btn_plus, 6, 0);
    lv_obj_add_event_cb(btn_plus, time_adj_btn_cb, LV_EVENT_CLICKED, (void*)(intptr_t)1);
    lv_obj_t *lbl_plus = lv_label_create(btn_plus);
    lv_label_set_text(lbl_plus, "+1 HOUR");
    lv_obj_set_style_text_color(lbl_plus, G, 0);
    lv_obj_set_style_text_font(lbl_plus, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_plus);

    lv_obj_t *btn_manual = lv_button_create(time_row);
    lv_obj_set_size(btn_manual, 76, 38);
    lv_obj_set_style_bg_color(btn_manual, DK, 0);
    lv_obj_set_style_border_color(btn_manual, G, 0);
    lv_obj_set_style_border_width(btn_manual, 1, 0);
    lv_obj_set_style_radius(btn_manual, 6, 0);
    lv_obj_add_event_cb(btn_manual, manual_c_btn_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_manual = lv_label_create(btn_manual);
    lv_label_set_text(lbl_manual, "Manual C");
    lv_obj_set_style_text_color(lbl_manual, G, 0);
    lv_obj_set_style_text_font(lbl_manual, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_manual);

    make_section_label(cont, "SYSTEM INFO", 0, 0);

    info_label = make_body_label(cont, "", 0, 0, CW);

    refresh_info_cb(nullptr);
    refresh_timer = lv_timer_create(refresh_info_cb, 2000, nullptr);
#endif
}

void settings_app_destroy(void) {
    if (refresh_timer) {
        lv_timer_delete(refresh_timer);
        refresh_timer = nullptr;
    }
    info_label = nullptr;
    scr = nullptr;
}

