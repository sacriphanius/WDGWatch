#include "watchface.h"
#include "theme.h"
#include <Preferences.h>
#define RC_G theme_color_recolor_str
#define RC_D theme_color_dim_recolor_str
#include <WiFi.h>
#include <cstdio>
#include <math.h>
#include "../apps/gps_app.h"
#include "../web/web_server.h"
#include "../hal/ble_uart_service.h"
#include "../hal/lora_service.h"
#include "../hal/recon_service.h"
#include <LilyGoLib.h>
#include "../hal/haptic.h"
#include "../hal/power_hal.h"
#include "../app_manager.h"
#include "../hal/audio_record.h"
#include "../hal/sound_settings.h"
#include "../hal/anti_thief_service.h"
#include "../apps/app_common.h"

#define LV_SYMBOL_SMILE "\xEF\x84\x98"
#ifdef LV_SYMBOL_BELL
#undef LV_SYMBOL_BELL
#endif
#define LV_SYMBOL_BELL "\xEF\x83\xA3"

#define G  PIPBOY_GREEN_16
#define D  PIPBOY_GREEN_DIM_16
#define DK PIPBOY_DARK_16
#define BG PIPBOY_BG_16
#define X0 SAFE_LEFT
#define Y0 SAFE_TOP
#define XM (SCREEN_WIDTH - SAFE_RIGHT)
#define YM (SCREEN_HEIGHT - SAFE_BOTTOM)
#define SW (XM - X0)
#define CX (SCREEN_WIDTH / 2)
#define CY (SCREEN_HEIGHT / 2)

static lv_obj_t *scr = nullptr;
static lv_obj_t *parent_scr = nullptr;
static WatchfaceStyle current_style = WF_PIPBOY;

static uint8_t c_hour = 0, c_min = 0, c_sec = 0;
static uint8_t c_day = 1, c_month = 1, c_wday = 0;
static uint8_t c_bat = 0;
static bool c_charging = false;
static bool c_ntp = false, c_wifi = false, c_gps = false;
static uint32_t c_steps = 0;
static uint32_t c_step_goal = 10000;

static bool alarm_enabled = false;
static uint8_t alarm_hour = 12;
static uint8_t alarm_min = 0;
static bool alarm_triggered = false;
static bool alarm_active_ringing = false;

static lv_obj_t *lbl_alarm_bell = nullptr;
static lv_obj_t *alarm_win = nullptr;
static lv_obj_t *lbl_alarm_hour = nullptr;
static lv_obj_t *lbl_alarm_min = nullptr;
static lv_obj_t *btn_alarm_toggle = nullptr;
static lv_obj_t *lbl_alarm_toggle = nullptr;

static lv_obj_t *alarm_ring_win = nullptr;
static lv_obj_t *alarm_ring_bell = nullptr;
static lv_obj_t *ring_btns[3] = {nullptr, nullptr, nullptr};
static bool btn_states[3] = {false, false, false};
static lv_timer_t *alarm_timer = nullptr;
static bool bell_flash_state = false;

static lv_obj_t *lbl_striker_date = nullptr;
static lv_obj_t *lbl_striker_ampm = nullptr;
static lv_obj_t *arc_striker_steps = nullptr;
static lv_obj_t *lbl_striker_steps = nullptr;
static lv_obj_t *lbl_weather_icon = nullptr;
static lv_obj_t *weather_art_obj = nullptr;
static lv_obj_t *weather_circle_obj = nullptr;
static lv_obj_t *charging_container = nullptr;
static lv_obj_t *lbl_striker_usb = nullptr;
static lv_obj_t *btn_striker_stopwatch = nullptr;
static lv_obj_t *btn_striker_alarm = nullptr;
static lv_obj_t *lbl_striker_stopwatch = nullptr;
static lv_obj_t *lbl_striker_alarm = nullptr;
#ifdef ARDUINO_T_EMBED_CC1101
static lv_obj_t *btn_tembed_menu = nullptr;
#endif
static int16_t c_temp = 20;

bool watchface_alarm_is_ringing(void) {
    return alarm_active_ringing;
}

bool watchface_alarm_is_enabled(void) {
    return alarm_enabled;
}

void watchface_alarm_get_time(uint8_t *hour, uint8_t *min) {
    if (hour) *hour = alarm_hour;
    if (min) *min = alarm_min;
}

static void play_alarm_sound(int duration_ms, int freq_start, int freq_end = -1) {
    instance.powerControl(POWER_SPEAK, true);

    #if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5,0,0)
    instance.player.configureTX(44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    const int sample_rate = 44100;
    #else
    const int sample_rate = 160000;
    #endif

    int total_samples = (sample_rate * duration_ms) / 1000;
    const int chunk_size = 512;
    int16_t *buf = (int16_t*)malloc(chunk_size * 2 * sizeof(int16_t));
    if (!buf) {
        instance.powerControl(POWER_SPEAK, false);
        return;
    }

    float f_s = (float)freq_start;
    float f_e = (freq_end >= 0) ? (float)freq_end : f_s;
    float T   = (float)duration_ms / 1000.0f;
    const float pi = 3.14159265f;

    int sample_idx = 0;
    int samples_written = 0;
    while (samples_written < total_samples) {
        int to_write = total_samples - samples_written;
        if (to_write > chunk_size) to_write = chunk_size;
        float vol_factor = (float)sound_get_volume() / 100.0f;
        for (int i = 0; i < to_write; i++) {
            float t = (float)sample_idx / sample_rate;
            float phase = (T > 0.0f)
                ? 2.0f * pi * (f_s * t + 0.5f * (f_e - f_s) * t * t / T)
                : 2.0f * pi * f_s * t;
            float s = sinf(phase);
            int16_t val = (int16_t)((s >= 0.0f ? 1.0f : -1.0f) * 32000.0f * vol_factor);
            buf[i * 2]     = val;
            buf[i * 2 + 1] = val;
            sample_idx++;
        }
        #if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5,0,0)
        instance.player.write(reinterpret_cast<const uint8_t*>(buf), to_write * 2 * sizeof(int16_t));
        #else
        instance.player.write(buf, to_write * 2 * sizeof(int16_t));
        #endif
        samples_written += to_write;
    }
    free(buf);
    instance.powerControl(POWER_SPEAK, false);
}

static void dismiss_alarm_cb(lv_event_t *e) {
    alarm_active_ringing = false;
    instance.rtc.hwClockRead();
    if (alarm_ring_win) {
        lv_obj_delete(alarm_ring_win);
        alarm_ring_win = nullptr;
    }
    if (alarm_timer) {
        lv_timer_delete(alarm_timer);
        alarm_timer = nullptr;
    }
    haptic_success();
    app_manager_show(APP_WATCHFACE);
}

static int biohazard_phase = 0;

static void alarm_timer_cb(lv_timer_t *t) {
    if (!alarm_active_ringing) return;
    haptic_alarm();
    switch (biohazard_phase % 4) {
        case 0: play_alarm_sound(300, 800, 300); break;
        case 1: play_alarm_sound(200, 300);      break;
        case 2: play_alarm_sound(300, 300, 800); break;
        case 3: play_alarm_sound(200, 800);      break;
    }
    biohazard_phase++;

    bell_flash_state = !bell_flash_state;
    if (alarm_ring_bell) {
        lv_obj_set_style_text_color(alarm_ring_bell, bell_flash_state ? G : DK, 0);
    }
}

static void ring_btn_click_cb(lv_event_t *e) {
    lv_obj_t *btn = (lv_obj_t*)lv_event_get_target(e);
    int idx = -1;
    for (int i = 0; i < 3; i++) {
        if (ring_btns[i] == btn) {
            idx = i;
            break;
        }
    }
    if (idx == -1) return;

    btn_states[idx] = !btn_states[idx];
    haptic_click();

    if (btn_states[idx]) {
        lv_obj_set_style_bg_color(btn, G, 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    } else {
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    }

    if (btn_states[0] && btn_states[1] && btn_states[2]) {
        dismiss_alarm_cb(nullptr);
    }
}

static void trigger_alarm(void) {
    if (power_hal_screen_is_off()) {
        power_hal_screen_toggle();
    }

    haptic_alarm();
    alarm_active_ringing = true;
    bell_flash_state = true;
    for (int i = 0; i < 3; i++) btn_states[i] = false;

    alarm_ring_win = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(alarm_ring_win);
    lv_obj_set_size(alarm_ring_win, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(alarm_ring_win, BG, 0);
    lv_obj_set_style_bg_opa(alarm_ring_win, LV_OPA_COVER, 0);
    lv_obj_center(alarm_ring_win);

    lv_obj_add_flag(alarm_ring_win, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(alarm_ring_win, LV_OBJ_FLAG_SCROLLABLE);

#ifdef ARDUINO_T_EMBED_CC1101
    alarm_ring_bell = lv_label_create(alarm_ring_win);
    lv_label_set_text(alarm_ring_bell, "WAKE UP!");
    lv_obj_set_style_text_color(alarm_ring_bell, G, 0);
    lv_obj_set_style_text_font(alarm_ring_bell, &lv_font_montserrat_24, 0);
    lv_obj_align(alarm_ring_bell, LV_ALIGN_CENTER, 0, -45);

    lv_obj_t *lbl_title = lv_label_create(alarm_ring_win);
    lv_label_set_text(lbl_title, "DEACTIVATE PROTOCOL");
    lv_obj_set_style_text_color(lbl_title, G, 0);
    lv_obj_set_style_text_font(lbl_title, &tembed_font_bold_14, 0);
    lv_obj_align(lbl_title, LV_ALIGN_CENTER, 0, -14);

    for (int i = 0; i < 3; i++) {
        ring_btns[i] = lv_button_create(alarm_ring_win);
        lv_obj_set_size(ring_btns[i], 54, 38);
        lv_obj_set_pos(ring_btns[i], 68 + (i * 65), 106);
        lv_obj_set_style_bg_color(ring_btns[i], BG, 0);
        lv_obj_set_style_bg_opa(ring_btns[i], LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(ring_btns[i], G, 0);
        lv_obj_set_style_border_width(ring_btns[i], 2, 0);
        style_button_by_position(ring_btns[i], 106, 38);
        lv_obj_add_event_cb(ring_btns[i], ring_btn_click_cb, LV_EVENT_CLICKED, nullptr);
        tembed_style_focus(ring_btns[i]);
    }
    tembed_focus_obj(ring_btns[0]);
#else
    alarm_ring_bell = lv_label_create(alarm_ring_win);
    lv_label_set_text(alarm_ring_bell, "WAKE UP!");
    lv_obj_set_style_text_color(alarm_ring_bell, G, 0);
    lv_obj_set_style_text_font(alarm_ring_bell, &lv_font_montserrat_48, 0);
    lv_obj_align(alarm_ring_bell, LV_ALIGN_CENTER, 0, -80);

    lv_obj_t *lbl_title = lv_label_create(alarm_ring_win);
    lv_label_set_text(lbl_title, "DEACTIVATE PROTOCOL");
    lv_obj_set_style_text_color(lbl_title, G, 0);
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_18, 0);
    lv_obj_align(lbl_title, LV_ALIGN_CENTER, 0, 10);

    int start_x = CX - 85;
    for (int i = 0; i < 3; i++) {
        ring_btns[i] = lv_button_create(alarm_ring_win);
        lv_obj_set_size(ring_btns[i], 50, 50);
        lv_obj_set_pos(ring_btns[i], start_x + (i * 60), 310);
        lv_obj_set_style_bg_color(ring_btns[i], BG, 0);
        lv_obj_set_style_bg_opa(ring_btns[i], LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(ring_btns[i], G, 0);
        lv_obj_set_style_border_width(ring_btns[i], 2, 0);
        style_button_by_position(ring_btns[i], 310, 50);
        lv_obj_add_event_cb(ring_btns[i], ring_btn_click_cb, LV_EVENT_CLICKED, nullptr);
    }
#endif

    biohazard_phase = 0;
    alarm_timer = lv_timer_create(alarm_timer_cb, 250, nullptr);
}

static void hour_up_cb(lv_event_t *e) {
    alarm_hour = (alarm_hour + 1) % 24;
    char buf[4]; snprintf(buf, sizeof(buf), "%02d", alarm_hour);
    lv_label_set_text(lbl_alarm_hour, buf);
    haptic_click();
}

static void hour_down_cb(lv_event_t *e) {
    alarm_hour = (alarm_hour + 23) % 24;
    char buf[4]; snprintf(buf, sizeof(buf), "%02d", alarm_hour);
    lv_label_set_text(lbl_alarm_hour, buf);
    haptic_click();
}

static void min_up_cb(lv_event_t *e) {
    alarm_min = (alarm_min + 1) % 60;
    char buf[4]; snprintf(buf, sizeof(buf), "%02d", alarm_min);
    lv_label_set_text(lbl_alarm_min, buf);
    haptic_click();
}

static void min_down_cb(lv_event_t *e) {
    alarm_min = (alarm_min + 59) % 60;
    char buf[4]; snprintf(buf, sizeof(buf), "%02d", alarm_min);
    lv_label_set_text(lbl_alarm_min, buf);
    haptic_click();
}

static void update_striker_alarm_style(void) {
    if (btn_striker_alarm && lbl_striker_alarm) {
        if (alarm_enabled) {
            lv_obj_set_style_border_color(btn_striker_alarm, G, 0);
            lv_obj_set_style_text_color(lbl_striker_alarm, G, 0);
        } else {
            lv_obj_set_style_border_color(btn_striker_alarm, D, 0);
            lv_obj_set_style_text_color(lbl_striker_alarm, D, 0);
        }
    }
}

static void update_toggle_button_style(void) {
    if (!btn_alarm_toggle || !lbl_alarm_toggle) return;
    if (alarm_enabled) {
        lv_label_set_text(lbl_alarm_toggle, "ALARM: ON");
        lv_obj_set_style_bg_color(btn_alarm_toggle, G, 0);
        lv_obj_set_style_bg_opa(btn_alarm_toggle, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(lbl_alarm_toggle, BG, 0);
    } else {
        lv_label_set_text(lbl_alarm_toggle, "ALARM: OFF");
        lv_obj_set_style_bg_color(btn_alarm_toggle, BG, 0);
        lv_obj_set_style_bg_opa(btn_alarm_toggle, LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(lbl_alarm_toggle, D, 0);
        lv_obj_set_style_border_color(btn_alarm_toggle, D, 0);
    }
}

static void alarm_toggle_cb(lv_event_t *e) {
    alarm_enabled = !alarm_enabled;
    update_toggle_button_style();
    if (lbl_alarm_bell) {
        lv_obj_set_style_text_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
        lv_obj_set_style_border_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
    }
    update_striker_alarm_style();
    haptic_click();
}

static void alarm_close_cb(lv_event_t *e) {
    if (alarm_win) {
        lv_obj_delete(alarm_win);
        alarm_win = nullptr;
    }
#ifdef ARDUINO_T_EMBED_CC1101
    if (btn_striker_alarm) {
        tembed_focus_obj(btn_striker_alarm);
    } else if (btn_tembed_menu) {
        tembed_focus_obj(btn_tembed_menu);
    }
#endif
    haptic_click();
}

static lv_obj_t* make_adjust_btn(lv_obj_t *par, int x, int y, const char *txt, lv_event_cb_t cb) {
    lv_obj_t *btn = lv_button_create(par);
    lv_obj_set_size(btn, 60, 40);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, BG, 0);
    lv_obj_set_style_border_color(btn, D, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    style_button_by_position(btn, y, 40);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, G, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_18, 0);
    lv_obj_center(l);
    return btn;
}

static void alarm_bell_click_cb(lv_event_t *e) {
    haptic_click();
    if (alarm_win) return;

    alarm_win = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(alarm_win);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(alarm_win, 260, 156);
    lv_obj_set_style_bg_color(alarm_win, BG, 0);
    lv_obj_set_style_bg_opa(alarm_win, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(alarm_win, G, 0);
    lv_obj_set_style_border_width(alarm_win, 2, 0);
    lv_obj_set_style_radius(alarm_win, 8, 0);
    lv_obj_center(alarm_win);

    lv_obj_add_flag(alarm_win, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(alarm_win, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(alarm_win);
    lv_label_set_text(title, "[ ALARM SETTINGS ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 5);

    lv_obj_t *b_hu = tembed_make_btn(alarm_win, 48, 22, LV_SYMBOL_UP, hour_up_cb);
    lv_obj_set_pos(b_hu, 56, 26);

    lbl_alarm_hour = lv_label_create(alarm_win);
    char hbuf[4]; snprintf(hbuf, sizeof(hbuf), "%02d", alarm_hour);
    lv_label_set_text(lbl_alarm_hour, hbuf);
    lv_obj_set_style_text_color(lbl_alarm_hour, G, 0);
    lv_obj_set_style_text_font(lbl_alarm_hour, &lv_font_montserrat_20, 0);
    lv_obj_set_size(lbl_alarm_hour, 48, 24);
    lv_obj_set_style_text_align(lbl_alarm_hour, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_alarm_hour, 56, 54);

    lv_obj_t *b_hd = tembed_make_btn(alarm_win, 48, 22, LV_SYMBOL_DOWN, hour_down_cb);
    lv_obj_set_pos(b_hd, 56, 82);

    lv_obj_t *colon = lv_label_create(alarm_win);
    lv_label_set_text(colon, ":");
    lv_obj_set_style_text_color(colon, G, 0);
    lv_obj_set_style_text_font(colon, &lv_font_montserrat_20, 0);
    lv_obj_set_pos(colon, 126, 54);

    lv_obj_t *b_mu = tembed_make_btn(alarm_win, 48, 22, LV_SYMBOL_UP, min_up_cb);
    lv_obj_set_pos(b_mu, 156, 26);

    lbl_alarm_min = lv_label_create(alarm_win);
    char mbuf[4]; snprintf(mbuf, sizeof(mbuf), "%02d", alarm_min);
    lv_label_set_text(lbl_alarm_min, mbuf);
    lv_obj_set_style_text_color(lbl_alarm_min, G, 0);
    lv_obj_set_style_text_font(lbl_alarm_min, &lv_font_montserrat_20, 0);
    lv_obj_set_size(lbl_alarm_min, 48, 24);
    lv_obj_set_style_text_align(lbl_alarm_min, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_alarm_min, 156, 54);

    lv_obj_t *b_md = tembed_make_btn(alarm_win, 48, 22, LV_SYMBOL_DOWN, min_down_cb);
    lv_obj_set_pos(b_md, 156, 82);

    btn_alarm_toggle = lv_button_create(alarm_win);
    lv_obj_set_size(btn_alarm_toggle, 118, 24);
    lv_obj_set_pos(btn_alarm_toggle, 8, 122);
    lv_obj_set_style_radius(btn_alarm_toggle, 4, 0);
    lv_obj_set_style_border_width(btn_alarm_toggle, 1, 0);
    lv_obj_add_event_cb(btn_alarm_toggle, alarm_toggle_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(btn_alarm_toggle);

    lbl_alarm_toggle = lv_label_create(btn_alarm_toggle);
    lv_obj_center(lbl_alarm_toggle);
    lv_obj_set_style_text_font(lbl_alarm_toggle, &tembed_font_bold_12, 0);
    update_toggle_button_style();

    lv_obj_t *btn_close = tembed_make_btn(alarm_win, 118, 24, "SAVE & CLOSE", alarm_close_cb);
    lv_obj_set_pos(btn_close, 134, 122);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_close, 0), &tembed_font_bold_12, 0);
    tembed_focus_obj(b_hu);
#else
    lv_obj_set_size(alarm_win, 300, 340);
    lv_obj_set_style_bg_color(alarm_win, BG, 0);
    lv_obj_set_style_bg_opa(alarm_win, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(alarm_win, G, 0);
    lv_obj_set_style_border_width(alarm_win, 2, 0);
    lv_obj_set_style_radius(alarm_win, 20, 0);
    lv_obj_center(alarm_win);

    lv_obj_add_flag(alarm_win, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(alarm_win, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(alarm_win);
    lv_label_set_text(title, "[ ALARM SETTINGS ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

    make_adjust_btn(alarm_win, 60, 65, LV_SYMBOL_UP, hour_up_cb);

    lbl_alarm_hour = lv_label_create(alarm_win);
    char hbuf[4]; snprintf(hbuf, sizeof(hbuf), "%02d", alarm_hour);
    lv_label_set_text(lbl_alarm_hour, hbuf);
    lv_obj_set_style_text_color(lbl_alarm_hour, G, 0);
    lv_obj_set_style_text_font(lbl_alarm_hour, &lv_font_montserrat_28, 0);
    lv_obj_set_size(lbl_alarm_hour, 60, 40);
    lv_obj_set_style_text_align(lbl_alarm_hour, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_alarm_hour, 60, 115);

    make_adjust_btn(alarm_win, 60, 165, LV_SYMBOL_DOWN, hour_down_cb);

    lv_obj_t *colon = lv_label_create(alarm_win);
    lv_label_set_text(colon, ":");
    lv_obj_set_style_text_color(colon, G, 0);
    lv_obj_set_style_text_font(colon, &lv_font_montserrat_28, 0);
    lv_obj_set_pos(colon, 145, 115);

    make_adjust_btn(alarm_win, 180, 65, LV_SYMBOL_UP, min_up_cb);

    lbl_alarm_min = lv_label_create(alarm_win);
    char mbuf[4]; snprintf(mbuf, sizeof(mbuf), "%02d", alarm_min);
    lv_label_set_text(lbl_alarm_min, mbuf);
    lv_obj_set_style_text_color(lbl_alarm_min, G, 0);
    lv_obj_set_style_text_font(lbl_alarm_min, &lv_font_montserrat_28, 0);
    lv_obj_set_size(lbl_alarm_min, 60, 40);
    lv_obj_set_style_text_align(lbl_alarm_min, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_alarm_min, 180, 115);

    make_adjust_btn(alarm_win, 180, 165, LV_SYMBOL_DOWN, min_down_cb);

    btn_alarm_toggle = lv_button_create(alarm_win);
    lv_obj_set_size(btn_alarm_toggle, 220, 45);
    lv_obj_set_pos(btn_alarm_toggle, 40, 225);
    style_button_by_position(btn_alarm_toggle, 225, 45);
    lv_obj_set_style_border_width(btn_alarm_toggle, 1, 0);
    lv_obj_add_event_cb(btn_alarm_toggle, alarm_toggle_cb, LV_EVENT_CLICKED, nullptr);

    lbl_alarm_toggle = lv_label_create(btn_alarm_toggle);
    lv_obj_center(lbl_alarm_toggle);
    lv_obj_set_style_text_font(lbl_alarm_toggle, &lv_font_montserrat_16, 0);
    update_toggle_button_style();

    lv_obj_t *btn_close = lv_button_create(alarm_win);
    lv_obj_set_size(btn_close, 220, 40);
    lv_obj_set_pos(btn_close, 40, 280);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_set_style_border_color(btn_close, G, 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    style_button_by_position(btn_close, 280, 40);
    lv_obj_add_event_cb(btn_close, alarm_close_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "SAVE & CLOSE");
    lv_obj_set_style_text_color(lbl_close, G, 0);
    lv_obj_set_style_text_font(lbl_close, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_close);
#endif
}

static lv_obj_t *lbl_time = nullptr;
static lv_obj_t *lbl_seconds = nullptr;
static lv_obj_t *lbl_temp = nullptr;
static lv_obj_t *lbl_month = nullptr;
static lv_obj_t *lbl_date = nullptr;
static lv_obj_t *lbl_sync = nullptr;
static lv_obj_t *bar_battery = nullptr;
static lv_obj_t *lbl_battery = nullptr;
static lv_obj_t *lbl_steps_v = nullptr;
static lv_obj_t *lbl_gps = nullptr;
static lv_obj_t *day_labels[7] = {};
static lv_obj_t *day_boxes[7] = {};

static lv_obj_t *m_time = nullptr;
static lv_obj_t *m_date = nullptr;
static lv_obj_t *m_bat = nullptr;
static lv_obj_t *m_sync = nullptr;

static lv_obj_t *a_canvas = nullptr;
static lv_obj_t *a_time_lbl = nullptr;
static lv_obj_t *a_date_lbl = nullptr;

static lv_obj_t *lbl_analog_steps = nullptr;
static lv_obj_t *lbl_analog_steps_icon = nullptr;
static lv_obj_t *lbl_analog_top_date = nullptr;
static lv_obj_t *date_box_border = nullptr;
static lv_obj_t *lbl_analog_date_num = nullptr;
static lv_obj_t *lbl_analog_battery = nullptr;
static lv_obj_t *lbl_analog_status = nullptr;

static lv_obj_t *line_sub_min = nullptr;
static lv_obj_t *line_sub_sec = nullptr;
static lv_point_precise_t sub_min_pts[2], sub_sec_pts[2];

static lv_obj_t *line_hour_bg = nullptr;
static lv_obj_t *line_hour_fg = nullptr;
static lv_obj_t *line_min_bg = nullptr;
static lv_obj_t *line_min_fg = nullptr;

static const char *day_names[] = {"MO","TU","WE","TH","FR","SA","SU"};
static const char *month_names[] = {"JAN","FEB","MAR","APR","MAY","JUN",
    "JUL","AUG","SEP","OCT","NOV","DEC"};
static const char *month_full[] = {"JANUARY","FEBRUARY","MARCH","APRIL","MAY","JUNE",
    "JULY","AUGUST","SEPTEMBER","OCTOBER","NOVEMBER","DECEMBER"};
static const char *weekday_names[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};

static void create_charging_indicator(lv_obj_t *parent, int y_offset) {
#ifdef ARDUINO_T_EMBED_CC1101
    charging_container = lv_obj_create(parent);
    lv_obj_remove_style_all(charging_container);
    lv_obj_set_size(charging_container, 220, 16);
    lv_obj_align(charging_container, LV_ALIGN_BOTTOM_MID, 0, y_offset);
    lv_obj_clear_flag(charging_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *charging_track = lv_obj_create(charging_container);
    lv_obj_remove_style_all(charging_track);
    lv_obj_set_size(charging_track, 220, 2);
    lv_obj_set_style_bg_color(charging_track, DK, 0);
    lv_obj_set_style_bg_opa(charging_track, LV_OPA_COVER, 0);
    lv_obj_align(charging_track, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *charging_glow = lv_obj_create(charging_container);
    lv_obj_remove_style_all(charging_glow);
    lv_obj_set_size(charging_glow, 48, 2);
    lv_obj_set_style_bg_color(charging_glow, G, 0);
    lv_obj_set_style_bg_opa(charging_glow, LV_OPA_COVER, 0);
    lv_obj_align(charging_glow, LV_ALIGN_LEFT_MID, 0, 0);

    lbl_striker_usb = lv_label_create(charging_container);
    lv_label_set_text(lbl_striker_usb, LV_SYMBOL_USB);
    lv_obj_set_style_text_color(lbl_striker_usb, D, 0);
    lv_obj_set_style_text_font(lbl_striker_usb, &tembed_font_bold_14, 0);
    lv_obj_set_style_bg_color(lbl_striker_usb, BG, 0);
    lv_obj_set_style_bg_opa(lbl_striker_usb, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(lbl_striker_usb, 8, 0);
    lv_obj_align(lbl_striker_usb, LV_ALIGN_CENTER, 0, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, charging_glow);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_x);
    lv_anim_set_values(&a, -48, 220);
    lv_anim_set_duration(&a, 1200);
    lv_anim_set_playback_duration(&a, 0);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_repeat_delay(&a, 2500);
    lv_anim_start(&a);

    bool show_chg = c_charging || instance.pmu.isVbusIn();
    if (show_chg) {
        lv_obj_clear_flag(charging_container, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(charging_container, LV_OBJ_FLAG_HIDDEN);
    }
#else
    charging_container = lv_obj_create(parent);
    lv_obj_remove_style_all(charging_container);
    lv_obj_set_size(charging_container, 200, 16);
    lv_obj_align(charging_container, LV_ALIGN_BOTTOM_MID, 0, y_offset);
    lv_obj_clear_flag(charging_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *charging_track = lv_obj_create(charging_container);
    lv_obj_remove_style_all(charging_track);
    lv_obj_set_size(charging_track, 200, 2);
    lv_obj_set_style_bg_color(charging_track, DK, 0);
    lv_obj_set_style_bg_opa(charging_track, LV_OPA_COVER, 0);
    lv_obj_align(charging_track, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *charging_glow = lv_obj_create(charging_container);
    lv_obj_remove_style_all(charging_glow);
    lv_obj_set_size(charging_glow, 45, 2);
    lv_obj_set_style_bg_color(charging_glow, G, 0);
    lv_obj_set_style_bg_opa(charging_glow, LV_OPA_COVER, 0);
    lv_obj_align(charging_glow, LV_ALIGN_LEFT_MID, 0, 0);

    lbl_striker_usb = lv_label_create(charging_container);
    lv_label_set_text(lbl_striker_usb, LV_SYMBOL_USB);
    lv_obj_set_style_text_color(lbl_striker_usb, D, 0);
    lv_obj_set_style_text_font(lbl_striker_usb, &lv_font_montserrat_16, 0);
    lv_obj_set_style_bg_color(lbl_striker_usb, BG, 0);
    lv_obj_set_style_bg_opa(lbl_striker_usb, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(lbl_striker_usb, 8, 0);
    lv_obj_align(lbl_striker_usb, LV_ALIGN_CENTER, 0, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, charging_glow);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_x);
    lv_anim_set_values(&a, -45, 200);
    lv_anim_set_duration(&a, 1200);
    lv_anim_set_playback_duration(&a, 0);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_repeat_delay(&a, 3000);
    lv_anim_start(&a);

    if (c_charging) {
        lv_obj_clear_flag(charging_container, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(charging_container, LV_OBJ_FLAG_HIDDEN);
    }
#endif
}

static void create_pipboy(void) {

    lbl_month = lv_label_create(scr);
    lv_label_set_text(lbl_month, "MARCH");
    lv_obj_set_style_text_color(lbl_month, D, 0);
    lv_obj_set_style_text_font(lbl_month, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_month, X0 + 50, Y0);

    lbl_date = lv_label_create(scr);
    lv_label_set_text(lbl_date, "03-26");
    lv_obj_set_style_text_color(lbl_date, D, 0);
    lv_obj_set_style_text_font(lbl_date, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_date, XM - 65, Y0);

    int dw = 42, dh = 18, dg = 4;
    int total_w = 7 * dw + 6 * dg;
    int dx0 = X0 + (SW - total_w) / 2;
    for (int i = 0; i < 7; i++) {
        lv_obj_t *b = lv_obj_create(scr); lv_obj_remove_style_all(b);
        lv_obj_set_size(b, dw, dh); lv_obj_set_pos(b, dx0 + i*(dw+dg), Y0+20);
        lv_obj_set_style_border_color(b, D, 0); lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0); lv_obj_set_style_radius(b, 0, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        day_boxes[i] = b;
        lv_obj_t *lb = lv_label_create(b);
        lv_label_set_text(lb, day_names[i]);
        lv_obj_set_style_text_color(lb, D, 0);
        lv_obj_set_style_text_font(lb, &lv_font_montserrat_14, 0);
        lv_obj_center(lb); day_labels[i] = lb;
    }

    bar_battery = lv_bar_create(scr);
    lv_obj_set_size(bar_battery, 100, 10); lv_obj_set_pos(bar_battery, X0+50, Y0+46);
    lv_bar_set_range(bar_battery, 0, 100); lv_bar_set_value(bar_battery, 80, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar_battery, DK, 0); lv_obj_set_style_bg_opa(bar_battery, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar_battery, G, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar_battery, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar_battery, 0, 0);
    lv_obj_set_style_radius(bar_battery, 0, LV_PART_INDICATOR);

    lbl_battery = lv_label_create(scr);
    lv_label_set_text(lbl_battery, "80%");
    lv_obj_set_style_text_color(lbl_battery, D, 0);
    lv_obj_set_style_text_font(lbl_battery, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(lbl_battery, X0 + 155, Y0+44);

    lbl_alarm_bell = lv_label_create(scr);
    lv_label_set_text(lbl_alarm_bell, "ALARM");
    lv_obj_set_style_text_font(lbl_alarm_bell, &lv_font_montserrat_16, 0);
    lv_obj_set_size(lbl_alarm_bell, 85, 30);
    lv_obj_set_style_text_align(lbl_alarm_bell, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_alarm_bell, XM - 120, Y0 + 41);
    lv_obj_add_flag(lbl_alarm_bell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(lbl_alarm_bell, BG, 0);
    lv_obj_set_style_bg_opa(lbl_alarm_bell, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
    lv_obj_set_style_border_width(lbl_alarm_bell, 1, 0);
    lv_obj_set_style_radius(lbl_alarm_bell, 10, 0);
    lv_obj_set_style_pad_top(lbl_alarm_bell, 4, 0);
    lv_obj_set_style_text_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
    lv_obj_add_event_cb(lbl_alarm_bell, alarm_bell_click_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *tc = lv_obj_create(scr); lv_obj_remove_style_all(tc);
    lv_obj_set_size(tc, 360, 160); lv_obj_align(tc, LV_ALIGN_CENTER, 0, -20);
    lv_obj_set_style_bg_opa(tc, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(tc, LV_OBJ_FLAG_SCROLLABLE);

    lbl_time = lv_label_create(tc);
    lv_label_set_text(lbl_time, "00:00");
    lv_obj_set_style_text_color(lbl_time, G, 0);
    lv_obj_set_style_text_font(lbl_time, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_letter_space(lbl_time, 2, 0);
    lv_obj_center(lbl_time);
    lv_obj_set_style_transform_pivot_x(lbl_time, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(lbl_time, LV_PCT(50), 0);
    lv_obj_set_style_transform_scale(lbl_time, 640, 0);

    lbl_seconds = lv_label_create(scr);
    lv_label_set_text(lbl_seconds, ":00");
    lv_obj_set_style_text_color(lbl_seconds, D, 0);
    lv_obj_set_style_text_font(lbl_seconds, &lv_font_montserrat_22, 0);
    lv_obj_align(lbl_seconds, LV_ALIGN_CENTER, 70, 55);

    lbl_temp = lv_label_create(scr);
    lv_label_set_text(lbl_temp, "--°C");
    lv_obj_set_style_text_color(lbl_temp, D, 0);
    lv_obj_set_style_text_font(lbl_temp, &lv_font_montserrat_22, 0);
    lv_obj_align(lbl_temp, LV_ALIGN_CENTER, -70, 55);

    lbl_steps_v = lv_label_create(scr);
    lv_label_set_text(lbl_steps_v, "STEPS: 0");
    lv_obj_set_style_text_color(lbl_steps_v, D, 0);
    lv_obj_set_style_text_font(lbl_steps_v, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(lbl_steps_v, X0+30, YM-80);

    lbl_gps = lv_label_create(scr);
    lv_label_set_text(lbl_gps, LV_SYMBOL_GPS " NO FIX");
    lv_obj_set_style_text_color(lbl_gps, D, 0);
    lv_obj_set_style_text_font(lbl_gps, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_gps, LV_ALIGN_BOTTOM_RIGHT, -SAFE_RIGHT, -80);

    lbl_sync = lv_label_create(scr);
    lv_label_set_recolor(lbl_sync, true);
    lv_label_set_text(lbl_sync, "");
    lv_obj_set_style_text_font(lbl_sync, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_sync, LV_ALIGN_BOTTOM_MID, 0, -(SAFE_BOTTOM+5));

    create_charging_indicator(scr, -60);
}

static void create_minimal(void) {

    m_time = lv_label_create(scr);
    lv_label_set_text(m_time, "00:00");
    lv_obj_set_style_text_color(m_time, G, 0);
    lv_obj_set_style_text_font(m_time, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_letter_space(m_time, 4, 0);
    lv_obj_align(m_time, LV_ALIGN_CENTER, 0, -40);
    lv_obj_set_style_transform_pivot_x(m_time, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(m_time, LV_PCT(50), 0);
    lv_obj_set_style_transform_scale(m_time, 640, 0);

    m_date = lv_label_create(scr);
    lv_label_set_text(m_date, "THURSDAY, MARCH 26");
    lv_obj_set_style_text_color(m_date, D, 0);
    lv_obj_set_style_text_font(m_date, &lv_font_montserrat_20, 0);
    lv_obj_align(m_date, LV_ALIGN_CENTER, 0, 40);

    lbl_temp = lv_label_create(scr);
    lv_label_set_text(lbl_temp, "--°C");
    lv_obj_set_style_text_color(lbl_temp, D, 0);
    lv_obj_set_style_text_font(lbl_temp, &lv_font_montserrat_18, 0);
    lv_obj_align(lbl_temp, LV_ALIGN_TOP_LEFT, SAFE_LEFT+5, Y0+40);

    m_bat = lv_label_create(scr);
    lv_label_set_text(m_bat, "80%");
    lv_obj_set_style_text_color(m_bat, D, 0);
    lv_obj_set_style_text_font(m_bat, &lv_font_montserrat_18, 0);
    lv_obj_align(m_bat, LV_ALIGN_TOP_RIGHT, -SAFE_RIGHT-5, Y0);

    lbl_alarm_bell = lv_label_create(scr);
    lv_label_set_text(lbl_alarm_bell, "ALARM");
    lv_obj_set_style_text_font(lbl_alarm_bell, &lv_font_montserrat_16, 0);
    lv_obj_set_size(lbl_alarm_bell, 85, 30);
    lv_obj_set_style_text_align(lbl_alarm_bell, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_alarm_bell, X0 + 5, Y0 + 9);
    lv_obj_add_flag(lbl_alarm_bell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(lbl_alarm_bell, BG, 0);
    lv_obj_set_style_bg_opa(lbl_alarm_bell, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
    lv_obj_set_style_border_width(lbl_alarm_bell, 1, 0);
    lv_obj_set_style_radius(lbl_alarm_bell, 10, 0);
    lv_obj_set_style_pad_top(lbl_alarm_bell, 4, 0);
    lv_obj_set_style_text_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
    lv_obj_add_event_cb(lbl_alarm_bell, alarm_bell_click_cb, LV_EVENT_CLICKED, nullptr);

    m_sync = lv_label_create(scr);
    lv_label_set_text(m_sync, "");
    lv_obj_set_style_text_color(m_sync, D, 0);
    lv_obj_set_style_text_font(m_sync, &lv_font_montserrat_16, 0);
    lv_obj_align(m_sync, LV_ALIGN_BOTTOM_MID, 0, -(SAFE_BOTTOM+5));

    create_charging_indicator(scr, -60);
}

static lv_point_precise_t hour_pts[2], min_pts[2], sec_pts[2];
static lv_obj_t *line_hour = nullptr, *line_min = nullptr, *line_sec = nullptr;

static void draw_hand(lv_obj_t **line_obj, lv_point_precise_t *pts,
                      float angle_deg, int len, int width, lv_color_t color) {
    float rad = (angle_deg - 90.0f) * 3.14159f / 180.0f;
    pts[0].x = CX; pts[0].y = CY;
    pts[1].x = CX + (int)(cosf(rad) * len);
    pts[1].y = CY + (int)(sinf(rad) * len);

    if (!*line_obj) {
        *line_obj = lv_line_create(scr);
        lv_obj_set_style_line_rounded(*line_obj, true, 0);
    }
    lv_line_set_points(*line_obj, pts, 2);
    lv_obj_set_style_line_width(*line_obj, width, 0);
    lv_obj_set_style_line_color(*line_obj, color, 0);
}

static void draw_hand_at(lv_obj_t **line_obj, lv_point_precise_t *pts,
                         int cx, int cy, float angle_deg, int len, int width, lv_color_t color) {
    float rad = (angle_deg - 90.0f) * 3.14159f / 180.0f;
    pts[0].x = cx; pts[0].y = cy;
    pts[1].x = cx + (int)(cosf(rad) * len);
    pts[1].y = cy + (int)(sinf(rad) * len);

    if (!*line_obj) {
        *line_obj = lv_line_create(scr);
        lv_obj_set_style_line_rounded(*line_obj, true, 0);
    }
    lv_line_set_points(*line_obj, pts, 2);
    lv_obj_set_style_line_width(*line_obj, width, 0);
    lv_obj_set_style_line_color(*line_obj, color, 0);
}

static void draw_bordered_hand(lv_obj_t **line_bg, lv_obj_t **line_fg, lv_point_precise_t *pts,
                               float angle_deg, int len, int bg_width, int fg_width,
                               lv_color_t bg_color, lv_color_t fg_color) {
    float rad = (angle_deg - 90.0f) * 3.14159f / 180.0f;
    pts[0].x = CX; pts[0].y = CY;
    pts[1].x = CX + (int)(cosf(rad) * len);
    pts[1].y = CY + (int)(sinf(rad) * len);

    if (!*line_bg) {
        *line_bg = lv_line_create(scr);
        lv_obj_set_style_line_rounded(*line_bg, true, 0);
    }
    lv_line_set_points(*line_bg, pts, 2);
    lv_obj_set_style_line_width(*line_bg, bg_width, 0);
    lv_obj_set_style_line_color(*line_bg, bg_color, 0);

    if (!*line_fg) {
        *line_fg = lv_line_create(scr);
        lv_obj_set_style_line_rounded(*line_fg, true, 0);
    }
    lv_line_set_points(*line_fg, pts, 2);
    lv_obj_set_style_line_width(*line_fg, fg_width, 0);
    lv_obj_set_style_line_color(*line_fg, fg_color, 0);
}

static void create_analog(void) {

    for (int i = 0; i < 60; i++) {
        float rad = (i * 6.0f - 90.0f) * 3.14159f / 180.0f;
        int r1 = 170;
        int r2 = 164;
        int w = 1;
        lv_color_t c = D;

        if (i % 5 == 0) {
            r2 = 158;
            w = 2;
            c = G;
        }

        lv_point_precise_t pts[2];
        pts[0].x = CX + (int)(cosf(rad)*r1); pts[0].y = CY + (int)(sinf(rad)*r1);
        pts[1].x = CX + (int)(cosf(rad)*r2); pts[1].y = CY + (int)(sinf(rad)*r2);

        static lv_point_precise_t marker_pts[60][2];
        marker_pts[i][0] = pts[0]; marker_pts[i][1] = pts[1];
        lv_obj_t *l = lv_line_create(scr);
        lv_line_set_points(l, marker_pts[i], 2);
        lv_obj_set_style_line_width(l, w, 0);
        lv_obj_set_style_line_color(l, c, 0);
    }

    for (int i = 1; i <= 12; i++) {
        float rad = (i * 30.0f - 90.0f) * 3.14159f / 180.0f;
        int r_num = 138;

        char num_str[4];
        snprintf(num_str, sizeof(num_str), "%d", i);

        lv_obj_t *nl = lv_label_create(scr);
        lv_label_set_text(nl, num_str);
        lv_obj_set_style_text_font(nl, &lv_font_montserrat_18, 0);
        lv_obj_set_style_text_color(nl, (i % 3 == 0) ? G : D, 0);
        lv_obj_align(nl, LV_ALIGN_CENTER, (int)(cosf(rad) * r_num), (int)(sinf(rad) * r_num));
    }

    int CY_top = 160;
    lv_obj_t *top_ring = lv_arc_create(scr);
    lv_obj_remove_style_all(top_ring);
    lv_arc_set_bg_angles(top_ring, 0, 360);
    lv_obj_set_size(top_ring, 64, 64);
    lv_obj_set_style_arc_width(top_ring, 1, LV_PART_MAIN);
    lv_obj_set_style_arc_color(top_ring, D, LV_PART_MAIN);
    lv_obj_set_pos(top_ring, CX - 32, CY_top - 32);
    lv_obj_clear_flag(top_ring, LV_OBJ_FLAG_CLICKABLE);

    for (int s = 0; s < 6; s++) {
        float s_rad = (s * 60.0f - 90.0f) * 3.14159f / 180.0f;
        int sr1 = 32, sr2 = 28;
        lv_point_precise_t spts[2];
        spts[0].x = CX + (int)(cosf(s_rad)*sr1); spts[0].y = CY_top + (int)(sinf(s_rad)*sr1);
        spts[1].x = CX + (int)(cosf(s_rad)*sr2); spts[1].y = CY_top + (int)(sinf(s_rad)*sr2);

        static lv_point_precise_t top_sub_pts[6][2];
        top_sub_pts[s][0] = spts[0]; top_sub_pts[s][1] = spts[1];
        lv_obj_t *sl = lv_line_create(scr);
        lv_line_set_points(sl, top_sub_pts[s], 2);
        lv_obj_set_style_line_width(sl, 1, 0);
        lv_obj_set_style_line_color(sl, D, 0);
    }

    lv_obj_t *lbl_t30 = lv_label_create(scr);
    lv_label_set_text(lbl_t30, "30");
    lv_obj_set_style_text_font(lbl_t30, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lbl_t30, D, 0);
    lv_obj_align(lbl_t30, LV_ALIGN_CENTER, 0, (CY_top - CY) - 19);

    lv_obj_t *lbl_t15 = lv_label_create(scr);
    lv_label_set_text(lbl_t15, "15");
    lv_obj_set_style_text_font(lbl_t15, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lbl_t15, D, 0);
    lv_obj_align(lbl_t15, LV_ALIGN_CENTER, 0, (CY_top - CY) + 19);

    int CY_bot = 342;
    lv_obj_t *bot_ring = lv_arc_create(scr);
    lv_obj_remove_style_all(bot_ring);
    lv_arc_set_bg_angles(bot_ring, 0, 360);
    lv_obj_set_size(bot_ring, 64, 64);
    lv_obj_set_style_arc_width(bot_ring, 1, LV_PART_MAIN);
    lv_obj_set_style_arc_color(bot_ring, D, LV_PART_MAIN);
    lv_obj_set_pos(bot_ring, CX - 32, CY_bot - 32);
    lv_obj_clear_flag(bot_ring, LV_OBJ_FLAG_CLICKABLE);

    for (int s = 0; s < 4; s++) {
        float s_rad = (s * 90.0f - 90.0f) * 3.14159f / 180.0f;
        int sr1 = 32, sr2 = 28;
        lv_point_precise_t spts[2];
        spts[0].x = CX + (int)(cosf(s_rad)*sr1); spts[0].y = CY_bot + (int)(sinf(s_rad)*sr1);
        spts[1].x = CX + (int)(cosf(s_rad)*sr2); spts[1].y = CY_bot + (int)(sinf(s_rad)*sr2);

        static lv_point_precise_t bot_sub_pts[4][2];
        bot_sub_pts[s][0] = spts[0]; bot_sub_pts[s][1] = spts[1];
        lv_obj_t *sl = lv_line_create(scr);
        lv_line_set_points(sl, bot_sub_pts[s], 2);
        lv_obj_set_style_line_width(sl, 1, 0);
        lv_obj_set_style_line_color(sl, D, 0);
    }

    lv_obj_t *lbl_b60 = lv_label_create(scr);
    lv_label_set_text(lbl_b60, "60");
    lv_obj_set_style_text_font(lbl_b60, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lbl_b60, D, 0);
    lv_obj_align(lbl_b60, LV_ALIGN_CENTER, 0, (CY_bot - CY) - 19);

    lv_obj_t *lbl_b30 = lv_label_create(scr);
    lv_label_set_text(lbl_b30, "30");
    lv_obj_set_style_text_font(lbl_b30, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(lbl_b30, D, 0);
    lv_obj_align(lbl_b30, LV_ALIGN_CENTER, 0, (CY_bot - CY) + 19);

    lv_obj_t *dot = lv_obj_create(scr); lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 10, 10); lv_obj_set_pos(dot, CX-5, CY-5);
    lv_obj_set_style_bg_color(dot, G, 0); lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);

    date_box_border = lv_obj_create(scr);
    lv_obj_remove_style_all(date_box_border);
    lv_obj_set_size(date_box_border, 38, 26);
    lv_obj_set_pos(date_box_border, CX + 73, CY - 13);
    lv_obj_set_style_bg_color(date_box_border, DK, 0);
    lv_obj_set_style_bg_opa(date_box_border, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(date_box_border, D, 0);
    lv_obj_set_style_border_width(date_box_border, 1, 0);
    lv_obj_set_style_radius(date_box_border, 4, 0);

    lbl_analog_date_num = lv_label_create(date_box_border);
    char day_buf[4]; snprintf(day_buf, sizeof(day_buf), "%02d", c_day);
    lv_label_set_text(lbl_analog_date_num, day_buf);
    lv_obj_set_style_text_font(lbl_analog_date_num, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(lbl_analog_date_num, G, 0);
    lv_obj_center(lbl_analog_date_num);

    lv_obj_t *temp_box_border = lv_obj_create(scr);
    lv_obj_remove_style_all(temp_box_border);
    lv_obj_set_size(temp_box_border, 38, 26);
    lv_obj_set_pos(temp_box_border, CX - 111, CY - 13);
    lv_obj_set_style_bg_color(temp_box_border, DK, 0);
    lv_obj_set_style_bg_opa(temp_box_border, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(temp_box_border, D, 0);
    lv_obj_set_style_border_width(temp_box_border, 1, 0);
    lv_obj_set_style_radius(temp_box_border, 4, 0);

    lbl_temp = lv_label_create(temp_box_border);
    char temp_buf[16]; snprintf(temp_buf, sizeof(temp_buf), "%d°C", c_temp);
    lv_label_set_text(lbl_temp, temp_buf);
    lv_obj_set_style_text_font(lbl_temp, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(lbl_temp, G, 0);
    lv_obj_center(lbl_temp);

    lbl_analog_top_date = lv_label_create(scr);
    int year = 2026;
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 0)) {
        year = timeinfo.tm_year + 1900;
    } else {
        year = instance.rtc.getDateTime().getYear();
    }
    if (c_month >= 1 && c_month <= 12 && c_wday < 7) {
        char top_date_buf[64];
        snprintf(top_date_buf, sizeof(top_date_buf), "%s %s %d", weekday_names[c_wday], month_full[c_month-1], year);
        lv_label_set_text(lbl_analog_top_date, top_date_buf);
    } else {
        lv_label_set_text(lbl_analog_top_date, "");
    }
    lv_obj_set_style_text_font(lbl_analog_top_date, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(lbl_analog_top_date, G, 0);
    lv_obj_align(lbl_analog_top_date, LV_ALIGN_TOP_MID, 0, Y0 + 13);

    lbl_analog_steps_icon = lv_label_create(scr);
    lv_label_set_text(lbl_analog_steps_icon, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_color(lbl_analog_steps_icon, G, 0);
    lv_obj_set_style_text_font(lbl_analog_steps_icon, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(lbl_analog_steps_icon, X0 + 5, Y0 + 12);

    lbl_analog_steps = lv_label_create(scr);
    char steps_buf[16]; snprintf(steps_buf, sizeof(steps_buf), "%lu", (unsigned long)c_steps);
    lv_label_set_text(lbl_analog_steps, steps_buf);
    lv_obj_set_style_text_color(lbl_analog_steps, D, 0);
    lv_obj_set_style_text_font(lbl_analog_steps, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(lbl_analog_steps, X0 + 22, Y0 + 12);

    lbl_alarm_bell = lv_label_create(scr);
    lv_label_set_text(lbl_alarm_bell, "ALARM");
    lv_obj_set_style_text_font(lbl_alarm_bell, &lv_font_montserrat_16, 0);
    lv_obj_set_size(lbl_alarm_bell, 95, 30);
    lv_obj_set_style_text_align(lbl_alarm_bell, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_alarm_bell, XM - 100, Y0 + 10);
    lv_obj_add_flag(lbl_alarm_bell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(lbl_alarm_bell, BG, 0);
    lv_obj_set_style_bg_opa(lbl_alarm_bell, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
    lv_obj_set_style_border_width(lbl_alarm_bell, 1, 0);
    lv_obj_set_style_radius(lbl_alarm_bell, 10, 0);
    lv_obj_set_style_pad_top(lbl_alarm_bell, 4, 0);
    lv_obj_set_style_text_color(lbl_alarm_bell, alarm_enabled ? G : D, 0);
    lv_obj_add_event_cb(lbl_alarm_bell, alarm_bell_click_cb, LV_EVENT_CLICKED, nullptr);

    lbl_analog_battery = lv_label_create(scr);
    char bat_str[16];
    snprintf(bat_str, sizeof(bat_str), "%s%d%%", c_charging ? LV_SYMBOL_CHARGE : LV_SYMBOL_BATTERY_FULL " ", c_bat);
    lv_label_set_text(lbl_analog_battery, bat_str);
    lv_obj_set_style_text_font(lbl_analog_battery, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(lbl_analog_battery, G, 0);
    lv_obj_set_pos(lbl_analog_battery, X0 + 10, YM - 50);

    lbl_analog_status = lv_label_create(scr);
    lv_obj_set_style_text_font(lbl_analog_status, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_analog_status, XM - 32, YM - 50);

    bool ws = web_server_is_active();
    bool wdg = ble_uart_is_active();
    bool mc = lora_svc_is_running();
    bool bg = recon_is_bitgotchi_active();
    bool rec = audio_rec_is_recording();

    if (rec) {
        lv_label_set_text(lbl_analog_status, LV_SYMBOL_AUDIO);
        lv_obj_set_style_text_color(lbl_analog_status, lv_color_hex(0xFF3333), 0);
    } else if (bg) {
        lv_label_set_text(lbl_analog_status, LV_SYMBOL_EYE_OPEN);
        lv_obj_set_style_text_color(lbl_analog_status, G, 0);
    } else if (c_wifi) {
        lv_label_set_text(lbl_analog_status, LV_SYMBOL_WIFI);
        lv_obj_set_style_text_color(lbl_analog_status, G, 0);
    } else if (c_gps) {
        lv_label_set_text(lbl_analog_status, LV_SYMBOL_GPS);
        lv_obj_set_style_text_color(lbl_analog_status, G, 0);
    } else if (wdg) {
        lv_label_set_text(lbl_analog_status, LV_SYMBOL_BLUETOOTH);
        lv_obj_set_style_text_color(lbl_analog_status, G, 0);
    } else if (mc) {
        lv_label_set_text(lbl_analog_status, LV_SYMBOL_BULLET);
        lv_obj_set_style_text_color(lbl_analog_status, G, 0);
    } else {
        lv_label_set_text(lbl_analog_status, "--");
        lv_obj_set_style_text_color(lbl_analog_status, D, 0);
    }

    float h_angle = (c_hour % 12) * 30.0f + c_min * 0.5f;
    float m_angle = c_min * 6.0f;
    float s_angle = c_sec * 6.0f;
    float sub_min_angle = (c_min % 30) * 12.0f;

    draw_bordered_hand(&line_hour_bg, &line_hour_fg, hour_pts, h_angle, 90, 6, 4, DK, G);
    draw_bordered_hand(&line_min_bg, &line_min_fg, min_pts, m_angle, 130, 4, 2, DK, G);
    draw_hand_at(&line_sub_min, sub_min_pts, CX, CY_top, sub_min_angle, 22, 2, G);
    draw_hand_at(&line_sub_sec, sub_sec_pts, CX, CY_bot, s_angle, 22, 2, D);
    draw_hand(&line_sec, sec_pts, s_angle, 155, 1, D);

    create_charging_indicator(scr, -30);
}

static void stopwatch_btn_click_cb(lv_event_t *e) {
    haptic_click();
    app_manager_show(APP_TOOLS);
}

static void create_striker(void) {
    lbl_striker_date = lv_label_create(scr);
    lv_label_set_text(lbl_striker_date, "");
    lv_obj_set_style_text_color(lbl_striker_date, G, 0);
    lv_obj_set_style_text_font(lbl_striker_date, &lv_font_montserrat_20, 0);
    lv_obj_align(lbl_striker_date, LV_ALIGN_TOP_MID, 0, Y0);

    bar_battery = lv_bar_create(scr);
    lv_obj_set_size(bar_battery, 155, 24);
    lv_obj_set_pos(bar_battery, X0, Y0 + 43);
    lv_bar_set_range(bar_battery, 0, 100);
    lv_bar_set_value(bar_battery, c_bat, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar_battery, DK, 0);
    lv_obj_set_style_bg_opa(bar_battery, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar_battery, G, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar_battery, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar_battery, 4, 0);
    lv_obj_set_style_radius(bar_battery, 4, LV_PART_INDICATOR);

    lbl_battery = lv_label_create(scr);
    char bat_buf[16];
    snprintf(bat_buf, sizeof(bat_buf), "%d%%", c_bat);
    lv_label_set_text(lbl_battery, bat_buf);
    lv_obj_set_style_text_color(lbl_battery, BG, 0);
    lv_obj_set_style_text_font(lbl_battery, &lv_font_montserrat_14, 0);
    lv_obj_align_to(lbl_battery, bar_battery, LV_ALIGN_CENTER, 0, 0);

    arc_striker_steps = lv_arc_create(scr);
    lv_obj_set_size(arc_striker_steps, 80, 80);
    lv_obj_set_pos(arc_striker_steps, 295, Y0 + 15);
    lv_arc_set_rotation(arc_striker_steps, 270);
    lv_arc_set_bg_angles(arc_striker_steps, 0, 360);
    lv_obj_set_style_arc_color(arc_striker_steps, DK, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc_striker_steps, G, LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(arc_striker_steps, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc_striker_steps, 8, LV_PART_INDICATOR);
    lv_obj_remove_style(arc_striker_steps, nullptr, LV_PART_KNOB);
    lv_arc_set_value(arc_striker_steps, 0);

    lbl_striker_steps = lv_label_create(scr);
    lv_label_set_text(lbl_striker_steps, "0\nSTEPS");
    lv_obj_set_style_text_color(lbl_striker_steps, G, 0);
    lv_obj_set_style_text_font(lbl_striker_steps, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_align(lbl_striker_steps, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(lbl_striker_steps, arc_striker_steps, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *tc = lv_obj_create(scr);
    lv_obj_remove_style_all(tc);
    lv_obj_set_size(tc, 360, 160);
    lv_obj_align(tc, LV_ALIGN_CENTER, -25, -20);
    lv_obj_clear_flag(tc, LV_OBJ_FLAG_SCROLLABLE);

    lbl_time = lv_label_create(tc);
    lv_label_set_text(lbl_time, "00:00");
    lv_obj_set_style_text_color(lbl_time, G, 0);
    lv_obj_set_style_text_font(lbl_time, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_letter_space(lbl_time, 2, 0);
    lv_obj_center(lbl_time);
    lv_obj_set_style_transform_pivot_x(lbl_time, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(lbl_time, LV_PCT(50), 0);
    lv_obj_set_style_transform_scale(lbl_time, 540, 0);

    lbl_seconds = lv_label_create(scr);
    lv_label_set_text(lbl_seconds, "00");
    lv_obj_set_style_text_color(lbl_seconds, G, 0);
    lv_obj_set_style_text_font(lbl_seconds, &lv_font_montserrat_22, 0);
    lv_obj_align(lbl_seconds, LV_ALIGN_CENTER, 135, -25);

    lbl_striker_ampm = lv_label_create(scr);
    lv_label_set_text(lbl_striker_ampm, "AM");
    lv_obj_set_style_text_color(lbl_striker_ampm, G, 0);
    lv_obj_set_style_text_font(lbl_striker_ampm, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_striker_ampm, LV_ALIGN_CENTER, 135, 5);

    weather_circle_obj = lv_obj_create(scr);
    lv_obj_remove_style_all(weather_circle_obj);
    lv_obj_set_size(weather_circle_obj, 100, 100);
    lv_obj_set_pos(weather_circle_obj, 188, Y0 + 20);
    lv_obj_set_style_border_color(weather_circle_obj, DK, 0);
    lv_obj_set_style_border_width(weather_circle_obj, 2, 0);
    lv_obj_set_style_radius(weather_circle_obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(weather_circle_obj, LV_OBJ_FLAG_SCROLLABLE);

    lbl_temp = lv_label_create(weather_circle_obj);
    lv_label_set_text(lbl_temp, "--°C");
    lv_obj_set_style_text_color(lbl_temp, G, 0);
    lv_obj_set_style_text_font(lbl_temp, &lv_font_montserrat_20, 0);
    lv_obj_align(lbl_temp, LV_ALIGN_BOTTOM_MID, 0, -10);

    lbl_sync = lv_label_create(scr);
    lv_label_set_recolor(lbl_sync, true);
    lv_label_set_text(lbl_sync, "");
    lv_obj_set_style_text_font(lbl_sync, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_sync, LV_ALIGN_BOTTOM_MID, 0, -125);
    lv_obj_set_style_text_align(lbl_sync, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *line_top = lv_obj_create(scr);
    lv_obj_remove_style_all(line_top);
    lv_obj_set_size(line_top, 360, 2);
    lv_obj_set_style_bg_color(line_top, D, 0);
    lv_obj_set_style_bg_opa(line_top, LV_OPA_COVER, 0);
    lv_obj_align_to(line_top, lbl_sync, LV_ALIGN_OUT_TOP_MID, 0, -8);

    lv_obj_t *line_bottom = lv_obj_create(scr);
    lv_obj_remove_style_all(line_bottom);
    lv_obj_set_size(line_bottom, 360, 2);
    lv_obj_set_style_bg_color(line_bottom, D, 0);
    lv_obj_set_style_bg_opa(line_bottom, LV_OPA_COVER, 0);
    lv_obj_align_to(line_bottom, lbl_sync, LV_ALIGN_OUT_BOTTOM_MID, 0, 8);

    btn_striker_stopwatch = lv_button_create(scr);
    lv_obj_set_size(btn_striker_stopwatch, 160, 45);
    lv_obj_set_pos(btn_striker_stopwatch, X0, YM - 60);
    style_button_by_position(btn_striker_stopwatch, YM - 60, 45);
    lv_obj_set_style_radius(btn_striker_stopwatch, 22, 0);
    lv_obj_set_style_border_color(btn_striker_stopwatch, D, 0);
    lv_obj_set_style_border_width(btn_striker_stopwatch, 1, 0);
    lv_obj_set_style_bg_color(btn_striker_stopwatch, BG, 0);
    lv_obj_set_style_bg_opa(btn_striker_stopwatch, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(btn_striker_stopwatch, stopwatch_btn_click_cb, LV_EVENT_CLICKED, nullptr);

    lbl_striker_stopwatch = lv_label_create(btn_striker_stopwatch);
    lv_label_set_text(lbl_striker_stopwatch, "TOOLS");
    lv_obj_set_style_text_color(lbl_striker_stopwatch, D, 0);
    lv_obj_set_style_text_font(lbl_striker_stopwatch, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_striker_stopwatch);

    btn_striker_alarm = lv_button_create(scr);
    lv_obj_set_size(btn_striker_alarm, 160, 45);
    lv_obj_set_pos(btn_striker_alarm, XM - 160, YM - 60);
    style_button_by_position(btn_striker_alarm, YM - 60, 45);
    lv_obj_set_style_radius(btn_striker_alarm, 22, 0);
    lv_obj_set_style_border_color(btn_striker_alarm, D, 0);
    lv_obj_set_style_border_width(btn_striker_alarm, 1, 0);
    lv_obj_set_style_bg_color(btn_striker_alarm, BG, 0);
    lv_obj_set_style_bg_opa(btn_striker_alarm, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(btn_striker_alarm, alarm_bell_click_cb, LV_EVENT_CLICKED, nullptr);

    lbl_striker_alarm = lv_label_create(btn_striker_alarm);
    lv_label_set_text(lbl_striker_alarm, "ALARM");
    lv_obj_set_style_text_color(lbl_striker_alarm, D, 0);
    lv_obj_set_style_text_font(lbl_striker_alarm, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_striker_alarm);

    update_striker_alarm_style();

    create_charging_indicator(scr, -22);

    if (c_month >= 1 && c_month <= 12 && c_wday < 7) {
        char date_buf[64];
        snprintf(date_buf, sizeof(date_buf), "%s, %s %d", weekday_names[c_wday], month_full[c_month-1], c_day);
        lv_label_set_text(lbl_striker_date, date_buf);
    }

    char time_buf[8];
    snprintf(time_buf, sizeof(time_buf), "%02d:%02d", c_hour, c_min);
    lv_label_set_text(lbl_time, time_buf);

    char sec_buf[8];
    snprintf(sec_buf, sizeof(sec_buf), "%02d", c_sec);
    lv_label_set_text(lbl_seconds, sec_buf);

    lv_label_set_text(lbl_striker_ampm, (c_hour >= 12) ? "PM" : "AM");

    watchface_set_temperature(c_temp);
    watchface_set_sync_status(c_wifi, c_ntp, c_gps);
}

#ifdef ARDUINO_T_EMBED_CC1101
static void create_tembed_pipboy(void) {
    lv_obj_t *top = lv_obj_create(scr);
    lv_obj_remove_style_all(top);
    lv_obj_set_size(top, SCREEN_WIDTH, 22);
    lv_obj_set_pos(top, 0, 0);
    lv_obj_set_style_bg_color(top, DK, 0);
    lv_obj_set_style_bg_opa(top, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(top, D, 0);
    lv_obj_set_style_border_width(top, 1, 0);
    lv_obj_set_style_border_side(top, LV_BORDER_SIDE_BOTTOM, 0);

    lv_obj_t *brand = lv_label_create(top);
    lv_label_set_text(brand, "SCR-TERMINAL  |  CC1101");
    lv_obj_set_style_text_color(brand, G, 0);
    lv_obj_set_style_text_font(brand, &tembed_font_bold_14, 0);
    lv_obj_align(brand, LV_ALIGN_LEFT_MID, 6, 0);

    lbl_battery = lv_label_create(top);
    lv_label_set_text(lbl_battery, "100%");
    lv_obj_set_style_text_color(lbl_battery, G, 0);
    lv_obj_set_style_text_font(lbl_battery, &tembed_font_bold_12, 0);
    lv_obj_align(lbl_battery, LV_ALIGN_RIGHT_MID, -6, 0);

    bar_battery = lv_bar_create(top);
    lv_obj_set_size(bar_battery, 34, 8);
    lv_bar_set_range(bar_battery, 0, 100);
    lv_bar_set_value(bar_battery, c_bat, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar_battery, BG, 0);
    lv_obj_set_style_bg_color(bar_battery, G, LV_PART_INDICATOR);
    lv_obj_set_style_border_color(bar_battery, D, 0);
    lv_obj_set_style_border_width(bar_battery, 1, 0);
    lv_obj_set_style_radius(bar_battery, 1, 0);
    lv_obj_align(bar_battery, LV_ALIGN_RIGHT_MID, -54, 0);

    int dw = 32, dh = 17, dg = 3, dx0 = 6;
    for (int i = 0; i < 7; i++) {
        lv_obj_t *b = lv_obj_create(scr);
        lv_obj_remove_style_all(b);
        lv_obj_set_size(b, dw, dh);
        lv_obj_set_pos(b, dx0 + i * (dw + dg), 25);
        lv_obj_set_style_border_color(b, D, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_set_style_radius(b, 2, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        day_boxes[i] = b;

        lv_obj_t *lb = lv_label_create(b);
        lv_label_set_text(lb, day_names[i]);
        lv_obj_set_style_text_color(lb, D, 0);
        lv_obj_set_style_text_font(lb, &tembed_font_bold_12, 0);
        lv_obj_center(lb);
        day_labels[i] = lb;
    }

    lbl_temp = lv_label_create(scr);
    lv_label_set_text(lbl_temp, "--°C");
    lv_obj_set_style_text_color(lbl_temp, G, 0);
    lv_obj_set_style_text_font(lbl_temp, &tembed_font_bold_14, 0);
    lv_obj_align(lbl_temp, LV_ALIGN_TOP_RIGHT, -6, 26);

    lbl_time = lv_label_create(scr);
    lv_label_set_text(lbl_time, "00:00");
    lv_obj_set_style_text_color(lbl_time, G, 0);
    lv_obj_set_style_text_font(lbl_time, &lv_font_montserrat_48, 0);
    lv_obj_align(lbl_time, LV_ALIGN_TOP_MID, -56, 48);

    lbl_seconds = lv_label_create(scr);
    lv_label_set_text(lbl_seconds, ":00");
    lv_obj_set_style_text_color(lbl_seconds, D, 0);
    lv_obj_set_style_text_font(lbl_seconds, &lv_font_montserrat_22, 0);
    lv_obj_align_to(lbl_seconds, lbl_time, LV_ALIGN_OUT_RIGHT_BOTTOM, 4, -8);

    lbl_date = lv_label_create(scr);
    lv_label_set_text(lbl_date, "01-01");
    lv_obj_set_style_text_color(lbl_date, D, 0);
    lv_obj_set_style_text_font(lbl_date, &tembed_font_bold_14, 0);
    lv_obj_align(lbl_date, LV_ALIGN_TOP_MID, -40, 105);

    btn_tembed_menu = lv_button_create(scr);
    lv_obj_set_size(btn_tembed_menu, 78, 34);
    lv_obj_set_pos(btn_tembed_menu, 236, 48);
    lv_obj_set_style_bg_color(btn_tembed_menu, DK, 0);
    lv_obj_set_style_bg_opa(btn_tembed_menu, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_tembed_menu, G, 0);
    lv_obj_set_style_border_width(btn_tembed_menu, 2, 0);
    lv_obj_set_style_radius(btn_tembed_menu, 6, 0);
    lv_obj_set_style_pad_all(btn_tembed_menu, 0, 0);
    lv_obj_add_event_cb(btn_tembed_menu, [](lv_event_t *e) {
        (void)e;
        app_manager_show(APP_MENU);
    }, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(btn_tembed_menu);

    lv_obj_t *lbl_m = lv_label_create(btn_tembed_menu);
    lv_label_set_text(lbl_m, LV_SYMBOL_LIST " MENU");
    lv_obj_set_style_text_color(lbl_m, G, 0);
    lv_obj_set_style_text_font(lbl_m, &tembed_font_bold_14, 0);
    lv_obj_center(lbl_m);

    btn_striker_alarm = lv_button_create(scr);
    lv_obj_set_size(btn_striker_alarm, 78, 30);
    lv_obj_set_pos(btn_striker_alarm, 236, 87);
    lv_obj_set_style_bg_color(btn_striker_alarm, BG, 0);
    lv_obj_set_style_bg_opa(btn_striker_alarm, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_striker_alarm, D, 0);
    lv_obj_set_style_border_width(btn_striker_alarm, 1, 0);
    lv_obj_set_style_radius(btn_striker_alarm, 6, 0);
    lv_obj_set_style_pad_all(btn_striker_alarm, 0, 0);
    lv_obj_add_event_cb(btn_striker_alarm, alarm_bell_click_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(btn_striker_alarm);

    lbl_striker_alarm = lv_label_create(btn_striker_alarm);
    lv_label_set_text(lbl_striker_alarm, "ALARM");
    lv_obj_set_style_text_color(lbl_striker_alarm, D, 0);
    lv_obj_set_style_text_font(lbl_striker_alarm, &tembed_font_bold_14, 0);
    lv_obj_center(lbl_striker_alarm);

    update_striker_alarm_style();

    create_charging_indicator(scr, -25);

    lv_obj_t *bot = lv_obj_create(scr);
    lv_obj_remove_style_all(bot);
    lv_obj_set_size(bot, SCREEN_WIDTH, 22);
    lv_obj_align(bot, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(bot, BG, 0);
    lv_obj_set_style_border_color(bot, D, 0);
    lv_obj_set_style_border_width(bot, 1, 0);
    lv_obj_set_style_border_side(bot, LV_BORDER_SIDE_TOP, 0);

    lbl_sync = lv_label_create(bot);
    lv_label_set_recolor(lbl_sync, true);
    lv_label_set_text(lbl_sync, "");
    lv_obj_set_style_text_color(lbl_sync, D, 0);
    lv_obj_set_style_text_font(lbl_sync, &tembed_font_bold_12, 0);
    lv_obj_align(lbl_sync, LV_ALIGN_CENTER, 0, 0);

    char tbuf[8];
    snprintf(tbuf, sizeof(tbuf), "%02d:%02d", c_hour, c_min);
    lv_label_set_text(lbl_time, tbuf);
    char sbuf[8];
    snprintf(sbuf, sizeof(sbuf), ":%02d", c_sec);
    lv_label_set_text(lbl_seconds, sbuf);
    lv_obj_align_to(lbl_seconds, lbl_time, LV_ALIGN_OUT_RIGHT_BOTTOM, 4, -8);

    watchface_set_date(c_day, c_month, c_wday, 0);
    watchface_set_temperature(c_temp);
    watchface_set_battery(c_bat, c_charging);
    watchface_set_sync_status(c_wifi, c_ntp, c_gps);
    tembed_focus_obj(btn_tembed_menu);
}
#endif

static void rebuild_face(void) {
    if (scr) { lv_obj_delete(scr); scr = nullptr; }

    lbl_time = lbl_seconds = lbl_temp = lbl_month = lbl_date = lbl_sync = nullptr;
    bar_battery = lbl_battery = lbl_steps_v = lbl_gps = nullptr;
    m_time = m_date = m_bat = m_sync = nullptr;
    a_time_lbl = a_date_lbl = nullptr;
    line_hour = line_min = line_sec = nullptr;
    lbl_alarm_bell = nullptr;
    lbl_analog_steps = lbl_analog_steps_icon = lbl_analog_top_date = nullptr;
    date_box_border = lbl_analog_date_num = lbl_analog_battery = lbl_analog_status = nullptr;
    line_sub_min = line_sub_sec = nullptr;
    line_hour_bg = line_hour_fg = line_min_bg = line_min_fg = nullptr;
    lbl_striker_date = lbl_striker_ampm = nullptr;
    arc_striker_steps = lbl_striker_steps = lbl_weather_icon = weather_art_obj = weather_circle_obj = charging_container = lbl_striker_usb = btn_striker_stopwatch = btn_striker_alarm = lbl_striker_stopwatch = lbl_striker_alarm = nullptr;
#ifdef ARDUINO_T_EMBED_CC1101
    btn_tembed_menu = nullptr;
#endif
    for (int i = 0; i < 7; i++) { day_labels[i] = nullptr; day_boxes[i] = nullptr; }

    scr = lv_obj_create(parent_scr);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

#ifdef ARDUINO_T_EMBED_CC1101
    create_tembed_pipboy();
#else
    switch (current_style) {
        case WF_PIPBOY:  create_pipboy(); break;
        case WF_MINIMAL: create_minimal(); break;
        case WF_ANALOG:  create_analog(); break;
        case WF_STRIKER: create_striker(); break;
        default: create_pipboy(); break;
    }
#endif

    watchface_set_time(c_hour, c_min);
    watchface_set_seconds(c_sec);
    watchface_set_date(c_day, c_month, c_wday, 0);
    watchface_set_battery(c_bat, c_charging);
    watchface_set_steps(c_steps, c_step_goal);
    watchface_set_sync_status(c_wifi, c_ntp, c_gps);
}

static bool style_loaded_from_nvs = false;

void watchface_save_style(void) {
    Preferences p;
    p.begin("settings", false);
    p.putUChar("wf_style", (uint8_t)current_style);
    p.end();
}

void watchface_load_style(void) {
    if (style_loaded_from_nvs) return;
    Preferences p;
    p.begin("settings", true);
    uint8_t saved = p.getUChar("wf_style", 0);
    p.end();
    if (saved < WF_COUNT) {
        current_style = (WatchfaceStyle)saved;
    }
    style_loaded_from_nvs = true;
}

void watchface_create(lv_obj_t *parent) {
    watchface_load_style();
    parent_scr = parent;
    rebuild_face();
}

void watchface_next(void) {
    current_style = (WatchfaceStyle)((current_style + 1) % WF_COUNT);
    watchface_save_style();
    rebuild_face();
}

void watchface_prev(void) {
    current_style = (WatchfaceStyle)((current_style + WF_COUNT - 1) % WF_COUNT);
    watchface_save_style();
    rebuild_face();
}

WatchfaceStyle watchface_get_style(void) {
    watchface_load_style();
    return current_style;
}

void watchface_set_time(uint8_t hour, uint8_t min) {
    c_hour = hour; c_min = min;

    if (!power_hal_screen_is_off()) {
        char b[8]; snprintf(b, sizeof(b), "%02d:%02d", hour, min);

        if (lbl_time) lv_label_set_text(lbl_time, b);
        if (m_time) lv_label_set_text(m_time, b);
        if (lbl_striker_ampm) {
            lv_label_set_text(lbl_striker_ampm, (hour >= 12) ? "PM" : "AM");
        }
        if (lbl_weather_icon) {
            watchface_set_temperature(c_temp);
        }

        if (line_hour) {
            float h_angle = (hour % 12) * 30.0f + min * 0.5f;
            float m_angle = min * 6.0f;
            draw_hand(&line_hour, hour_pts, h_angle, 100, 5, G);
            draw_hand(&line_min, min_pts, m_angle, 140, 3, G);
        }
        if (line_hour_fg) {
            float h_angle = (hour % 12) * 30.0f + min * 0.5f;
            float m_angle = min * 6.0f;
            float sub_min_angle = (min % 30) * 12.0f;
            draw_bordered_hand(&line_hour_bg, &line_hour_fg, hour_pts, h_angle, 90, 6, 4, DK, G);
            draw_bordered_hand(&line_min_bg, &line_min_fg, min_pts, m_angle, 130, 4, 2, DK, G);
            draw_hand_at(&line_sub_min, sub_min_pts, CX, 160, sub_min_angle, 22, 2, G);
        }
        if (a_time_lbl) {
            char tb[12]; snprintf(tb, sizeof(tb), "%02d:%02d:%02d", hour, min, c_sec);
            lv_label_set_text(a_time_lbl, tb);
        }
    }

    if (alarm_enabled && hour == alarm_hour && min == alarm_min) {
        if (!alarm_triggered && !alarm_active_ringing) {
            alarm_triggered = true;
            trigger_alarm();
        }
    } else {
        alarm_triggered = false;
    }
}

static lv_obj_t *lbl_at_status = nullptr;

static void update_at_indicator(void) {
    if (!scr) return;

    bool at_active = anti_thief_is_armed();
    if (at_active) {
        if (!lbl_at_status) {
            lbl_at_status = lv_label_create(scr);
            lv_label_set_text(lbl_at_status, "[AT-ARMED]");
            lv_obj_set_style_text_color(lbl_at_status, lv_color_hex(0xEE0000), 0);
            lv_obj_set_style_text_font(lbl_at_status, &lv_font_montserrat_12, 0);
        }
        if (lbl_at_status) {
            lv_obj_clear_flag(lbl_at_status, LV_OBJ_FLAG_HIDDEN);
            if (current_style == WF_PIPBOY) {
                lv_obj_align(lbl_at_status, LV_ALIGN_CENTER, 0, 32);
            } else if (current_style == WF_MINIMAL) {
                lv_obj_align(lbl_at_status, LV_ALIGN_CENTER, 0, 0);
            } else if (current_style == WF_ANALOG) {
                lv_obj_align(lbl_at_status, LV_ALIGN_CENTER, 0, 75);
            } else if (current_style == WF_STRIKER) {
                lv_obj_align(lbl_at_status, LV_ALIGN_CENTER, 0, 45);
            }
        }
    } else {
        if (lbl_at_status) {
            lv_obj_add_flag(lbl_at_status, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void watchface_set_seconds(uint8_t sec) {
    c_sec = sec;
    update_at_indicator();
    if (lbl_seconds) {
        char b[8];
        if (current_style == WF_STRIKER) {
            snprintf(b, sizeof(b), "%02d", sec);
        } else {
            snprintf(b, sizeof(b), ":%02d", sec);
        }
        lv_label_set_text(lbl_seconds, b);
    }
    if (line_sec) {
        float s_angle = sec * 6.0f;
        draw_hand(&line_sec, sec_pts, s_angle, 155, 1, D);
    }
    if (line_sub_sec) {
        float s_angle = sec * 6.0f;
        draw_hand_at(&line_sub_sec, sub_sec_pts, CX, 342, s_angle, 22, 2, D);
    }
    if (a_time_lbl) {
        char b[12]; snprintf(b, sizeof(b), "%02d:%02d:%02d", c_hour, c_min, sec);
        lv_label_set_text(a_time_lbl, b);
    }
}

void watchface_set_date(uint8_t day, uint8_t month, uint8_t weekday, uint8_t week_num) {
    (void)week_num;
    c_day = day; c_month = month; c_wday = weekday;

    if (lbl_month && month >= 1 && month <= 12)
        lv_label_set_text(lbl_month, month_full[month-1]);
    if (lbl_date) {
        char b[12]; snprintf(b, sizeof(b), "%02d-%02d", month, day);
        lv_label_set_text(lbl_date, b);
    }
    int wd = (weekday == 0) ? 6 : weekday - 1;
    for (int i = 0; i < 7; i++) {
        if (!day_labels[i] || !day_boxes[i]) continue;
        if (i == wd) {
            lv_obj_set_style_text_color(day_labels[i], BG, 0);
            lv_obj_set_style_bg_color(day_boxes[i], G, 0);
            lv_obj_set_style_bg_opa(day_boxes[i], LV_OPA_COVER, 0);
        } else {
            lv_obj_set_style_text_color(day_labels[i], D, 0);
            lv_obj_set_style_bg_opa(day_boxes[i], LV_OPA_TRANSP, 0);
        }
    }

    if (m_date && weekday < 7 && month >= 1 && month <= 12) {
        char b[32]; snprintf(b, sizeof(b), "%s, %s %d",
            weekday_names[weekday], month_full[month-1], day);
        lv_label_set_text(m_date, b);
    }
    if (lbl_striker_date && weekday < 7 && month >= 1 && month <= 12) {
        char b[64]; snprintf(b, sizeof(b), "%s, %s %d",
            weekday_names[weekday], month_full[month-1], day);
        lv_label_set_text(lbl_striker_date, b);
    }

    if (a_date_lbl && month >= 1 && month <= 12) {
        char b[12]; snprintf(b, sizeof(b), "%s %d", month_names[month-1], day);
        lv_label_set_text(a_date_lbl, b);
    }
    if (lbl_analog_top_date && month >= 1 && month <= 12 && weekday < 7) {
        int year = 2026;
        struct tm timeinfo;
        if (getLocalTime(&timeinfo, 0)) {
            year = timeinfo.tm_year + 1900;
        } else {
            year = instance.rtc.getDateTime().getYear();
        }
        char b[64]; snprintf(b, sizeof(b), "%s %s %d", weekday_names[weekday], month_full[month-1], year);
        lv_label_set_text(lbl_analog_top_date, b);
    }
    if (lbl_analog_date_num) {
        char b[4]; snprintf(b, sizeof(b), "%02d", day);
        lv_label_set_text(lbl_analog_date_num, b);
    }
}

void watchface_set_battery(uint8_t pct, bool charging) {
    c_bat = pct; c_charging = charging;
    if (bar_battery) lv_bar_set_value(bar_battery, pct, LV_ANIM_ON);
    if (lbl_battery) {
#ifdef ARDUINO_T_EMBED_CC1101
        bool show_chg = charging || instance.pmu.isVbusIn();
        char b[16]; snprintf(b, sizeof(b), "%s%d%%", show_chg ? LV_SYMBOL_CHARGE : "", pct);
#else
        char b[8]; snprintf(b, sizeof(b), "%d%%", pct);
#endif
        lv_label_set_text(lbl_battery, b);
    }
    if (m_bat) {
        char b[12]; snprintf(b, sizeof(b), "%s%d%%", charging?LV_SYMBOL_CHARGE:"", pct);
        lv_label_set_text(m_bat, b);
    }
    if (charging_container) {
#ifdef ARDUINO_T_EMBED_CC1101
        bool show_chg = charging || instance.pmu.isVbusIn();
        if (show_chg) {
#else
        if (charging) {
#endif
            lv_obj_clear_flag(charging_container, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(charging_container, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (lbl_analog_battery) {
        char b[16];
        snprintf(b, sizeof(b), "%s%d%%", charging ? LV_SYMBOL_CHARGE : LV_SYMBOL_BATTERY_FULL " ", pct);
        lv_label_set_text(lbl_analog_battery, b);
    }
}

void watchface_set_steps(uint32_t steps, uint32_t goal) {
    c_steps = steps; c_step_goal = goal;
    bool at_active = anti_thief_is_armed();

    if (lbl_steps_v) {
        char b[32];
        snprintf(b, sizeof(b), "STEPS: %lu", (unsigned long)steps);
        lv_label_set_text(lbl_steps_v, b);
        lv_obj_set_style_text_color(lbl_steps_v, D, 0);
    }
    if (arc_striker_steps) {
        uint32_t val = (goal > 0) ? (steps * 100 / goal) : 0;
        if (val > 100) val = 100;
        lv_arc_set_value(arc_striker_steps, val);
    }
    if (lbl_striker_steps) {
        char b[32];
        snprintf(b, sizeof(b), "%lu\nSTEPS", (unsigned long)steps);
        lv_label_set_text(lbl_striker_steps, b);
    }
    if (lbl_analog_steps) {
        char b[32];
        snprintf(b, sizeof(b), "%lu", (unsigned long)steps);
        lv_label_set_text(lbl_analog_steps, b);
    }

    if (lbl_sync) {
        if (at_active) {
            lv_label_set_text(lbl_sync, "[ ANTI-THIEF: ACTIVE ]");
            lv_obj_set_style_text_color(lbl_sync, lv_color_hex(0xEE0000), 0);
        }
    }
    if (m_sync) {
        if (at_active) {
            lv_label_set_text(m_sync, "[ ANTI-THIEF: ACTIVE ]");
            lv_obj_set_style_text_color(m_sync, lv_color_hex(0xEE0000), 0);
        }
    }
}

void watchface_set_distance(float km) { (void)km; }

void watchface_set_gps(float lat, float lon, float alt) {
    if (lbl_gps) {
        bool wd = gps_app_is_wardriving_active();
        bool gps_on = gps_app_is_enabled();

        if (!gps_on) {
            lv_label_set_text(lbl_gps, LV_SYMBOL_GPS " OFF");
            lv_obj_set_style_text_color(lbl_gps, D, 0);
            return;
        }

        if (wd) {
            lv_label_set_text(lbl_gps, "wardriving");
            if (isnan(lat) || isnan(lon)) {
                lv_obj_set_style_text_color(lbl_gps, D, 0);
            } else {
                lv_obj_set_style_text_color(lbl_gps, G, 0);
            }
            return;
        }

        char b[64];
        if (isnan(lat) || isnan(lon)) {
            snprintf(b, sizeof(b), LV_SYMBOL_GPS " NO FIX");
            lv_obj_set_style_text_color(lbl_gps, D, 0);
        } else {
            snprintf(b, sizeof(b), LV_SYMBOL_GPS " %.4f,%.4f", lat, lon);
            lv_obj_set_style_text_color(lbl_gps, G, 0);
        }
        lv_label_set_text(lbl_gps, b);
    }
}

void watchface_set_temperature(int16_t temp_c) {
    c_temp = temp_c;
    if (lbl_temp) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d°C", temp_c);
        lv_label_set_text(lbl_temp, buf);
    }

    bool is_night = (c_hour >= 20 || c_hour < 6);

    if (lbl_weather_icon) {
        if (temp_c < 10) {
            lv_label_set_text(lbl_weather_icon, "RAINY");
        } else if (temp_c >= 10 && temp_c < 22) {
            lv_label_set_text(lbl_weather_icon, "CLOUDY");
        } else {
            if (is_night) {
                lv_label_set_text(lbl_weather_icon, "MOON");
            } else {
                lv_label_set_text(lbl_weather_icon, "SUNNY");
            }
        }
    }

    if (weather_circle_obj) {
        if (weather_art_obj) {
            lv_obj_delete(weather_art_obj);
            weather_art_obj = nullptr;
        }

        weather_art_obj = lv_obj_create(weather_circle_obj);
        lv_obj_remove_style_all(weather_art_obj);
        lv_obj_set_size(weather_art_obj, 36, 36);
        lv_obj_align(weather_art_obj, LV_ALIGN_CENTER, 0, -10);
        lv_obj_clear_flag(weather_art_obj, LV_OBJ_FLAG_SCROLLABLE);

        if (is_night) {
            lv_obj_t *moon_base = lv_obj_create(weather_art_obj);
            lv_obj_remove_style_all(moon_base);
            lv_obj_set_size(moon_base, 24, 24);
            lv_obj_set_style_bg_color(moon_base, G, 0);
            lv_obj_set_style_bg_opa(moon_base, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(moon_base, LV_RADIUS_CIRCLE, 0);
            lv_obj_align(moon_base, LV_ALIGN_CENTER, 0, 0);

            lv_obj_t *moon_mask = lv_obj_create(weather_art_obj);
            lv_obj_remove_style_all(moon_mask);
            lv_obj_set_size(moon_mask, 24, 24);
            lv_obj_set_style_bg_color(moon_mask, BG, 0);
            lv_obj_set_style_bg_opa(moon_mask, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(moon_mask, LV_RADIUS_CIRCLE, 0);
            lv_obj_align(moon_mask, LV_ALIGN_CENTER, 6, -3);
        } else {
            lv_obj_t *sun_ring = lv_obj_create(weather_art_obj);
            lv_obj_remove_style_all(sun_ring);
            lv_obj_set_size(sun_ring, 26, 26);
            lv_obj_set_style_border_color(sun_ring, D, 0);
            lv_obj_set_style_border_width(sun_ring, 1, 0);
            lv_obj_set_style_radius(sun_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_align(sun_ring, LV_ALIGN_CENTER, 0, 0);

            lv_obj_t *sun_core = lv_obj_create(weather_art_obj);
            lv_obj_remove_style_all(sun_core);
            lv_obj_set_size(sun_core, 16, 16);
            lv_obj_set_style_bg_color(sun_core, G, 0);
            lv_obj_set_style_bg_opa(sun_core, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(sun_core, LV_RADIUS_CIRCLE, 0);
            lv_obj_align(sun_core, LV_ALIGN_CENTER, 0, 0);
        }
    }
}

void watchface_set_sync_status(bool wifi, bool ntp_ok, bool gps_fix) {
    c_ntp = ntp_ok; c_wifi = wifi; c_gps = gps_fix;
    char b[192];
    bool ws = web_server_is_active();
    bool wdg = ble_uart_is_active();
    bool mc = lora_svc_is_running();
    bool bg = recon_is_bitgotchi_active();
    bool rec = audio_rec_is_recording();

    AppId current_app = app_manager_current();

    bool wifi_glow = wifi || (WiFi.getMode() != WIFI_OFF) || (current_app == APP_WIFI);
    bool gps_glow = gps_fix || gps_app_is_enabled() || (current_app == APP_GPS);
    bool ws_glow = ws || (current_app == APP_HID);
    bool wdg_glow = wdg || (current_app == APP_RECON) || (current_app == APP_RF);
    bool mc_glow = mc || (current_app == APP_LORA);
    bool bg_glow = bg || (current_app == APP_PET);
    bool rec_glow = rec || (current_app == APP_AUDIO);

    snprintf(b, sizeof(b),
        "#%s " LV_SYMBOL_WIFI " %s#  #%s " LV_SYMBOL_GPS " %s#  #%s " LV_SYMBOL_KEYBOARD " %s#  #%s " LV_SYMBOL_BLUETOOTH " %s#  #%s " LV_SYMBOL_BULLET " %s#  #%s " LV_SYMBOL_EYE_OPEN " %s#  #%s " LV_SYMBOL_BULLET " REC#",
        wifi_glow ? RC_G : RC_D, wifi ? "ON" : "--",
        gps_glow ? RC_G : RC_D, gps_fix ? "FIX" : "--",
        ws_glow ? RC_G : RC_D, ws ? "ON" : "--",
        wdg_glow ? RC_G : RC_D, wdg ? "ON" : "--",
        mc_glow ? RC_G : RC_D, mc ? "ON" : "--",
        bg_glow ? RC_G : RC_D, bg ? "ON" : "--",
        rec_glow ? "FF3333" : RC_D);

    if (lbl_sync) {
        lv_label_set_text(lbl_sync, b);
    }
    if (m_sync) {
        lv_label_set_text(m_sync, ntp_ok ? "NTP OK" : "");
        lv_obj_set_style_text_color(m_sync, ntp_ok ? G : D, 0);
    }
    if (lbl_analog_status) {
        if (rec_glow) {
            lv_label_set_text(lbl_analog_status, LV_SYMBOL_AUDIO);
            lv_obj_set_style_text_color(lbl_analog_status, lv_color_hex(0xFF3333), 0);
        } else if (bg_glow) {
            lv_label_set_text(lbl_analog_status, LV_SYMBOL_EYE_OPEN);
            lv_obj_set_style_text_color(lbl_analog_status, G, 0);
        } else if (wifi_glow) {
            lv_label_set_text(lbl_analog_status, LV_SYMBOL_WIFI);
            lv_obj_set_style_text_color(lbl_analog_status, G, 0);
        } else if (gps_glow) {
            lv_label_set_text(lbl_analog_status, LV_SYMBOL_GPS);
            lv_obj_set_style_text_color(lbl_analog_status, G, 0);
        } else if (wdg_glow) {
            lv_label_set_text(lbl_analog_status, LV_SYMBOL_BLUETOOTH);
            lv_obj_set_style_text_color(lbl_analog_status, G, 0);
        } else if (mc_glow) {
            lv_label_set_text(lbl_analog_status, LV_SYMBOL_BULLET);
            lv_obj_set_style_text_color(lbl_analog_status, G, 0);
        } else {
            lv_label_set_text(lbl_analog_status, "--");
            lv_obj_set_style_text_color(lbl_analog_status, D, 0);
        }
    }
}

void watchface_update(void) {}
void watchface_destroy(void) {
    if (scr) {
        lv_obj_delete(scr);
        scr = nullptr;
    }
    lbl_at_status = nullptr;
    lbl_time = lbl_seconds = lbl_temp = lbl_month = lbl_date = lbl_sync = nullptr;
    bar_battery = lbl_battery = lbl_steps_v = lbl_gps = nullptr;
    m_time = m_date = m_bat = m_sync = nullptr;
    a_time_lbl = a_date_lbl = nullptr;
    line_hour = line_min = line_sec = nullptr;
    lbl_alarm_bell = nullptr;
    lbl_analog_steps = lbl_analog_steps_icon = lbl_analog_top_date = nullptr;
    date_box_border = lbl_analog_date_num = lbl_analog_battery = lbl_analog_status = nullptr;
    line_sub_min = line_sub_sec = nullptr;
    line_hour_bg = line_hour_fg = line_min_bg = line_min_fg = nullptr;
    lbl_striker_date = lbl_striker_ampm = nullptr;
    arc_striker_steps = lbl_striker_steps = lbl_weather_icon = weather_art_obj = weather_circle_obj = charging_container = lbl_striker_usb = btn_striker_stopwatch = btn_striker_alarm = lbl_striker_stopwatch = lbl_striker_alarm = nullptr;
    for (int i = 0; i < 7; i++) {
        day_labels[i] = nullptr;
        day_boxes[i] = nullptr;
    }
}

