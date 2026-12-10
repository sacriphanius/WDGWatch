#include "lora_app.h"
#include <LilyGoLib.h>
#include <cstdio>
#include "../config.h"
#include "../hal/haptic.h"
#include "../hal/lora_service.h"
#include "app_common.h"

static lv_obj_t *scr = nullptr;
static lv_obj_t *lbl_status = nullptr;
static lv_obj_t *lbl_msgs = nullptr;
static char msg_buf[1200] = "";

static lv_obj_t *lora_kbd_container = nullptr;
static lv_obj_t *ta_message = nullptr;
static lv_obj_t *kb_message = nullptr;
static lv_obj_t *btn_send = nullptr;
static lv_obj_t *btn_m = nullptr;
static lv_obj_t *btn_t = nullptr;
static lv_obj_t *btn_o = nullptr;
static lv_obj_t *btn_name = nullptr;
static lv_obj_t *name_kbd_container = nullptr;
static lv_obj_t *ta_name = nullptr;
static lv_obj_t *kb_name = nullptr;

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)

struct FreqPreset {
    float freq;
    const char *label;
};

static const FreqPreset meshcore_freqs[] = {
    { 869.525f, "869.525 MHz (EU)" },
    { 910.525f, "910.525 MHz (US)" },
    { 915.075f, "915.075 MHz (AU-Mid)" },
    { 915.800f, "915.800 MHz (AU-Wide)" },
    { 916.575f, "916.575 MHz (AU-East)" },
    { 923.125f, "923.125 MHz (AU/AS)" },
};
static const int meshcore_freq_count = sizeof(meshcore_freqs) / sizeof(meshcore_freqs[0]);

static const FreqPreset meshtastic_freqs[] = {
    { 869.525f, "869.525 MHz (EU)" },
    { 906.875f, "906.875 MHz (US)" },
    { 915.000f, "915.000 MHz (AU/NZ)" },
    { 923.000f, "923.000 MHz (AS/JP)" },
    { 433.875f, "433.875 MHz (EU433)" },
};
static const int meshtastic_freq_count = sizeof(meshtastic_freqs) / sizeof(meshtastic_freqs[0]);

static lv_obj_t *freq_modal = nullptr;
static lv_obj_t *lbl_freq_val = nullptr;
static LoraMode freq_modal_mode = MODE_MESHCORE;
static int freq_modal_idx = 0;

static void freq_modal_update_label(void) {
    if (!lbl_freq_val) return;
    if (freq_modal_mode == MODE_MESHCORE) {
        lv_label_set_text(lbl_freq_val, meshcore_freqs[freq_modal_idx].label);
    } else {
        lv_label_set_text(lbl_freq_val, meshtastic_freqs[freq_modal_idx].label);
    }
}

static void freq_modal_adj_cb(lv_event_t *e) {
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    int count = (freq_modal_mode == MODE_MESHCORE) ? meshcore_freq_count : meshtastic_freq_count;
    freq_modal_idx = (freq_modal_idx + delta + count) % count;
    freq_modal_update_label();
}

static void freq_modal_ok_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    float chosen_freq = (freq_modal_mode == MODE_MESHCORE)
        ? meshcore_freqs[freq_modal_idx].freq
        : meshtastic_freqs[freq_modal_idx].freq;

    if (freq_modal) {
        lv_obj_del(freq_modal);
        freq_modal = nullptr;
        lbl_freq_val = nullptr;
    }

    lora_svc_set_freq(chosen_freq);
    lora_svc_start(freq_modal_mode);
}

static void open_freq_modal(LoraMode mode) {
    if (freq_modal) return;
    freq_modal_mode = mode;
    freq_modal_idx = 0;

    freq_modal = lv_obj_create(lv_scr_act());
    lv_obj_set_size(freq_modal, 310, 280);
    lv_obj_center(freq_modal);
    lv_obj_set_style_bg_color(freq_modal, BG, 0);
    lv_obj_set_style_bg_opa(freq_modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(freq_modal, G, 0);
    lv_obj_set_style_border_width(freq_modal, 2, 0);
    lv_obj_set_style_radius(freq_modal, 12, 0);
    lv_obj_set_style_pad_all(freq_modal, 14, 0);
    lv_obj_clear_flag(freq_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(freq_modal);
    lv_label_set_text(title, (mode == MODE_MESHCORE) ? "MESHCORE FREQ" : "MESHTASTIC FREQ");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t *btn_up = lv_button_create(freq_modal);
    lv_obj_set_size(btn_up, 100, 44);
    lv_obj_align(btn_up, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_bg_color(btn_up, BG, 0);
    lv_obj_set_style_border_color(btn_up, G, 0);
    lv_obj_set_style_border_width(btn_up, 1, 0);
    lv_obj_set_style_radius(btn_up, 8, 0);
    lv_obj_add_event_cb(btn_up, freq_modal_adj_cb, LV_EVENT_CLICKED, (void*)(intptr_t)1);
    lv_obj_t *lbl_up = lv_label_create(btn_up);
    lv_label_set_text(lbl_up, LV_SYMBOL_UP);
    lv_obj_set_style_text_color(lbl_up, G, 0);
    lv_obj_set_style_text_font(lbl_up, &lv_font_montserrat_20, 0);
    lv_obj_center(lbl_up);

    lbl_freq_val = lv_label_create(freq_modal);
    lv_obj_set_style_text_color(lbl_freq_val, G, 0);
    lv_obj_set_style_text_font(lbl_freq_val, &lv_font_montserrat_20, 0);
    lv_obj_align(lbl_freq_val, LV_ALIGN_CENTER, 0, -6);
    freq_modal_update_label();

    lv_obj_t *btn_dn = lv_button_create(freq_modal);
    lv_obj_set_size(btn_dn, 100, 44);
    lv_obj_align(btn_dn, LV_ALIGN_TOP_MID, 0, 148);
    lv_obj_set_style_bg_color(btn_dn, BG, 0);
    lv_obj_set_style_border_color(btn_dn, G, 0);
    lv_obj_set_style_border_width(btn_dn, 1, 0);
    lv_obj_set_style_radius(btn_dn, 8, 0);
    lv_obj_add_event_cb(btn_dn, freq_modal_adj_cb, LV_EVENT_CLICKED, (void*)(intptr_t)-1);
    lv_obj_t *lbl_dn = lv_label_create(btn_dn);
    lv_label_set_text(lbl_dn, LV_SYMBOL_DOWN);
    lv_obj_set_style_text_color(lbl_dn, G, 0);
    lv_obj_set_style_text_font(lbl_dn, &lv_font_montserrat_20, 0);
    lv_obj_center(lbl_dn);

    lv_obj_t *btn_ok = lv_button_create(freq_modal);
    lv_obj_set_size(btn_ok, 160, 44);
    lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(btn_ok, BG, 0);
    lv_obj_set_style_border_color(btn_ok, G, 0);
    lv_obj_set_style_border_width(btn_ok, 1, 0);
    lv_obj_set_style_radius(btn_ok, 8, 0);
    lv_obj_add_event_cb(btn_ok, freq_modal_ok_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_ok = lv_label_create(btn_ok);
    lv_label_set_text(lbl_ok, "OK");
    lv_obj_set_style_text_color(lbl_ok, G, 0);
    lv_obj_set_style_text_font(lbl_ok, &lv_font_montserrat_20, 0);
    lv_obj_center(lbl_ok);
}

static void toggle_meshcore_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (lora_svc_is_running() && lora_svc_get_mode() == MODE_MESHCORE) lora_svc_stop();
    else open_freq_modal(MODE_MESHCORE);
}

static void toggle_meshtastic_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (lora_svc_is_running() && lora_svc_get_mode() == MODE_MESHTASTIC) lora_svc_stop();
    else open_freq_modal(MODE_MESHTASTIC);
}

static LoraMode last_session_mode = (LoraMode)-1;

static void check_session_divider(void) {
    if (!lbl_msgs) return;
    LoraMode current_mode = lora_svc_get_mode();
    if (current_mode != last_session_mode) {
        last_session_mode = current_mode;

        int len = strlen(msg_buf);
        if (len > 900) {
            char *nl = strchr(msg_buf + 200, '\n');
            if (nl) { memmove(msg_buf, nl+1, strlen(nl)); len = strlen(msg_buf); }
        }

        const char *session_name = "UNKNOWN";
        if (current_mode == MODE_MESHCORE) session_name = "MESHCORE";
        else if (current_mode == MODE_MESHTASTIC) session_name = "MESHTASTIC";
        else if (current_mode == MODE_POCSAG) session_name = "POCSAG PAGER";
        else if (current_mode == MODE_BRUCE) session_name = "BRUCE CHAT";

        snprintf(msg_buf + len, sizeof(msg_buf) - len, "\n#ffb300 [%s SESSION]#\n", session_name);
        lv_label_set_text(lbl_msgs, msg_buf);
    }
}

static lv_obj_t *popup_win = nullptr;
static lv_obj_t *mode_select_btn[2] = {nullptr};
static lv_obj_t *opt_container = nullptr;
static LoraMode popup_selected_mode = MODE_POCSAG;
static float popup_selected_freq = 466.0250f;
static uint32_t popup_selected_ric = 1234567;
static uint8_t popup_selected_func = 3;
static bool popup_selected_invert = false;

static float pocsag_freqs[] = {
    466.0250f,
    466.0500f,
    466.0750f,
    466.1750f,
    466.20625f,
    466.23125f,
    439.9875f,
    433.9200f,
    868.0000f,
    915.0000f
};
static const int POCSAG_FREQ_COUNT = sizeof(pocsag_freqs) / sizeof(pocsag_freqs[0]);
static int pocsag_freq_idx = 0;

static float bruce_freqs[] = {868.000f, 433.920f, 915.000f};
static const int BRUCE_FREQ_COUNT = sizeof(bruce_freqs) / sizeof(bruce_freqs[0]);
static int bruce_freq_idx = 0;

static lv_obj_t *ric_ta = nullptr;
static lv_obj_t *ric_kb = nullptr;

static void refresh_popup_opts(void);

static void format_freq_display(char *buf, size_t sz, float freq) {
    if (fabsf(freq - 466.20625f) < 0.00001f) {
        snprintf(buf, sz, "466.20625 MHz");
    } else if (fabsf(freq - 466.23125f) < 0.00001f) {
        snprintf(buf, sz, "466.23125 MHz");
    } else if (fabsf(freq - 439.9875f) < 0.00001f) {
        snprintf(buf, sz, "439.9875 MHz");
    } else {
        snprintf(buf, sz, "%.4f MHz", freq);
    }
}

static void mode_btn_cb(lv_event_t *e) {
    int mode_idx = (int)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    if (mode_idx == 0) {
        popup_selected_mode = MODE_POCSAG;
        popup_selected_freq = pocsag_freqs[pocsag_freq_idx];
    } else if (mode_idx == 1) {
        popup_selected_mode = MODE_BRUCE;
        popup_selected_freq = bruce_freqs[bruce_freq_idx];
    }

    for (int i = 0; i < 2; i++) {
        if (i == mode_idx) {
            lv_obj_set_style_bg_color(mode_select_btn[i], D, 0);
            lv_obj_set_style_bg_opa(mode_select_btn[i], LV_OPA_COVER, 0);
        } else {
            lv_obj_set_style_bg_color(mode_select_btn[i], BG, 0);
            lv_obj_set_style_bg_opa(mode_select_btn[i], LV_OPA_TRANSP, 0);
        }
    }

    refresh_popup_opts();
}

static void freq_prev_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (popup_selected_mode == MODE_POCSAG) {
        pocsag_freq_idx = (pocsag_freq_idx - 1 + POCSAG_FREQ_COUNT) % POCSAG_FREQ_COUNT;
        popup_selected_freq = pocsag_freqs[pocsag_freq_idx];
    } else if (popup_selected_mode == MODE_BRUCE) {
        bruce_freq_idx = (bruce_freq_idx - 1 + BRUCE_FREQ_COUNT) % BRUCE_FREQ_COUNT;
        popup_selected_freq = bruce_freqs[bruce_freq_idx];
    }
    refresh_popup_opts();
}

static void freq_next_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (popup_selected_mode == MODE_POCSAG) {
        pocsag_freq_idx = (pocsag_freq_idx + 1) % POCSAG_FREQ_COUNT;
        popup_selected_freq = pocsag_freqs[pocsag_freq_idx];
    } else if (popup_selected_mode == MODE_BRUCE) {
        bruce_freq_idx = (bruce_freq_idx + 1) % BRUCE_FREQ_COUNT;
        popup_selected_freq = bruce_freqs[bruce_freq_idx];
    }
    refresh_popup_opts();
}

static void func_prev_cb(lv_event_t *e) {
    (void)e; haptic_click();
    popup_selected_func = (popup_selected_func - 1 + 4) % 4;
    refresh_popup_opts();
}

static void func_next_cb(lv_event_t *e) {
    (void)e; haptic_click();
    popup_selected_func = (popup_selected_func + 1) % 4;
    refresh_popup_opts();
}

static void invert_toggle_cb(lv_event_t *e) {
    (void)e; haptic_click();
    popup_selected_invert = !popup_selected_invert;
    refresh_popup_opts();
}

static void ric_kb_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        haptic_click();
        if (code == LV_EVENT_READY) {
            popup_selected_ric = strtoul(lv_textarea_get_text(ric_ta), nullptr, 10);
        }
        lv_obj_delete(ric_kb); ric_kb = nullptr;
        lv_obj_delete(ric_ta); ric_ta = nullptr;
        refresh_popup_opts();
    }
}

static void ric_click_cb(lv_event_t *e) {
    (void)e; haptic_click();
    ric_ta = lv_textarea_create(popup_win);
    lv_textarea_set_one_line(ric_ta, true);
    lv_textarea_set_accepted_chars(ric_ta, "0123456789");
    lv_obj_set_size(ric_ta, 280, 45);
    lv_obj_align(ric_ta, LV_ALIGN_TOP_MID, 0, 60);
    char buf[16]; snprintf(buf, sizeof(buf), "%lu", (unsigned long)popup_selected_ric);
    lv_textarea_set_text(ric_ta, buf);

    ric_kb = lv_keyboard_create(popup_win);
    lv_keyboard_set_mode(ric_kb, LV_KEYBOARD_MODE_NUMBER);
    lv_keyboard_set_textarea(ric_kb, ric_ta);
    lv_obj_set_size(ric_kb, 360, 240);
    lv_obj_align(ric_kb, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_add_event_cb(ric_kb, ric_kb_event_cb, LV_EVENT_ALL, nullptr);

    style_pipboy_keyboard(ric_kb, ric_ta);
    lv_obj_set_style_text_font(ric_kb, &lv_font_montserrat_20, LV_PART_ITEMS);
}

static void refresh_popup_opts(void) {
    if (!opt_container) return;
    lv_obj_clean(opt_container);

    if (popup_selected_mode == MODE_POCSAG) {
        lv_obj_add_flag(opt_container, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(opt_container, LV_DIR_VER);
    } else {
        lv_obj_clear_flag(opt_container, LV_OBJ_FLAG_SCROLLABLE);
    }

    int y = 5;
    if (popup_selected_mode == MODE_POCSAG) {
        lv_obj_t *lbl_ric = lv_label_create(opt_container);
        lv_label_set_text(lbl_ric, "RIC CODE (Tap to edit):");
        lv_obj_set_style_text_color(lbl_ric, G, 0);
        lv_obj_set_style_text_font(lbl_ric, &lv_font_montserrat_14, 0);
        lv_obj_align(lbl_ric, LV_ALIGN_TOP_MID, 0, y);

        y += 22;
        lv_obj_t *btn_ric = lv_button_create(opt_container);
        lv_obj_set_size(btn_ric, 200, 42);
        lv_obj_align(btn_ric, LV_ALIGN_TOP_MID, 0, y);
        lv_obj_set_style_bg_color(btn_ric, BG, 0);
        lv_obj_set_style_border_color(btn_ric, G, 0);
        lv_obj_set_style_border_width(btn_ric, 1, 0);
        lv_obj_set_style_radius(btn_ric, 8, 0);
        lv_obj_add_event_cb(btn_ric, ric_click_cb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t *lbl_ric_val = lv_label_create(btn_ric);
        char buf[32]; snprintf(buf, sizeof(buf), "%lu", (unsigned long)popup_selected_ric);
        lv_label_set_text(lbl_ric_val, buf);
        lv_obj_set_style_text_color(lbl_ric_val, G, 0);
        lv_obj_center(lbl_ric_val);

        y += 48;
    }

    lv_obj_t *lbl_title = lv_label_create(opt_container);
    lv_label_set_text(lbl_title, popup_selected_mode == MODE_POCSAG ? "POCSAG FREQUENCY:" : "BRUCE FREQUENCY:");
    lv_obj_set_style_text_color(lbl_title, G, 0);
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, y);

    y += 24;
    lv_obj_t *btn_prev = lv_button_create(opt_container);
    lv_obj_set_size(btn_prev, 44, 44);
    lv_obj_align(btn_prev, LV_ALIGN_TOP_MID, -110, y);
    lv_obj_set_style_bg_color(btn_prev, BG, 0);
    lv_obj_set_style_border_color(btn_prev, G, 0);
    lv_obj_set_style_border_width(btn_prev, 1, 0);
    lv_obj_set_style_radius(btn_prev, 8, 0);
    lv_obj_add_event_cb(btn_prev, freq_prev_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_prev = lv_label_create(btn_prev);
    lv_label_set_text(lbl_prev, "<");
    lv_obj_set_style_text_color(lbl_prev, G, 0);
    lv_obj_center(lbl_prev);

    lv_obj_t *lbl_val = lv_label_create(opt_container);
    char fbuf[48];
    format_freq_display(fbuf, sizeof(fbuf), popup_selected_freq);
    lv_label_set_text(lbl_val, fbuf);
    lv_obj_set_style_text_color(lbl_val, G, 0);
    lv_obj_set_style_text_font(lbl_val, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_val, LV_ALIGN_TOP_MID, 0, y + 12);

    lv_obj_t *btn_next = lv_button_create(opt_container);
    lv_obj_set_size(btn_next, 44, 44);
    lv_obj_align(btn_next, LV_ALIGN_TOP_MID, 110, y);
    lv_obj_set_style_bg_color(btn_next, BG, 0);
    lv_obj_set_style_border_color(btn_next, G, 0);
    lv_obj_set_style_border_width(btn_next, 1, 0);
    lv_obj_set_style_radius(btn_next, 8, 0);
    lv_obj_add_event_cb(btn_next, freq_next_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_next = lv_label_create(btn_next);
    lv_label_set_text(lbl_next, ">");
    lv_obj_set_style_text_color(lbl_next, G, 0);
    lv_obj_center(lbl_next);

    if (popup_selected_mode == MODE_POCSAG) {
        y += 48;
        lv_obj_t *lbl_func_title = lv_label_create(opt_container);
        lv_label_set_text(lbl_func_title, "POCSAG FUNCTION BITS:");
        lv_obj_set_style_text_color(lbl_func_title, G, 0);
        lv_obj_set_style_text_font(lbl_func_title, &lv_font_montserrat_14, 0);
        lv_obj_align(lbl_func_title, LV_ALIGN_TOP_MID, 0, y);

        y += 24;
        lv_obj_t *btn_func_prev = lv_button_create(opt_container);
        lv_obj_set_size(btn_func_prev, 44, 44);
        lv_obj_align(btn_func_prev, LV_ALIGN_TOP_MID, -110, y);
        lv_obj_set_style_bg_color(btn_func_prev, BG, 0);
        lv_obj_set_style_border_color(btn_func_prev, G, 0);
        lv_obj_set_style_border_width(btn_func_prev, 1, 0);
        lv_obj_set_style_radius(btn_func_prev, 8, 0);
        lv_obj_add_event_cb(btn_func_prev, func_prev_cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lbl_func_prev = lv_label_create(btn_func_prev);
        lv_label_set_text(lbl_func_prev, "<");
        lv_obj_set_style_text_color(lbl_func_prev, G, 0);
        lv_obj_center(lbl_func_prev);

        lv_obj_t *lbl_func_val = lv_label_create(opt_container);
        char func_buf[32];
        const char *bin_strs[] = {"00", "01", "10", "11"};
        snprintf(func_buf, sizeof(func_buf), "Func %d (0b%s)", popup_selected_func + 1, bin_strs[popup_selected_func]);
        lv_label_set_text(lbl_func_val, func_buf);
        lv_obj_set_style_text_color(lbl_func_val, G, 0);
        lv_obj_set_style_text_font(lbl_func_val, &lv_font_montserrat_16, 0);
        lv_obj_align(lbl_func_val, LV_ALIGN_TOP_MID, 0, y + 12);

        lv_obj_t *btn_func_next = lv_button_create(opt_container);
        lv_obj_set_size(btn_func_next, 44, 44);
        lv_obj_align(btn_func_next, LV_ALIGN_TOP_MID, 110, y);
        lv_obj_set_style_bg_color(btn_func_next, BG, 0);
        lv_obj_set_style_border_color(btn_func_next, G, 0);
        lv_obj_set_style_border_width(btn_func_next, 1, 0);
        lv_obj_set_style_radius(btn_func_next, 8, 0);
        lv_obj_add_event_cb(btn_func_next, func_next_cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lbl_func_next = lv_label_create(btn_func_next);
        lv_label_set_text(lbl_func_next, ">");
        lv_obj_set_style_text_color(lbl_func_next, G, 0);
        lv_obj_center(lbl_func_next);

        y += 48;
        lv_obj_t *lbl_inv_title = lv_label_create(opt_container);
        lv_label_set_text(lbl_inv_title, "FREQUENCY INVERSION:");
        lv_obj_set_style_text_color(lbl_inv_title, G, 0);
        lv_obj_set_style_text_font(lbl_inv_title, &lv_font_montserrat_14, 0);
        lv_obj_align(lbl_inv_title, LV_ALIGN_TOP_MID, 0, y);

        y += 24;
        lv_obj_t *btn_inv = lv_button_create(opt_container);
        lv_obj_set_size(btn_inv, 200, 42);
        lv_obj_align(btn_inv, LV_ALIGN_TOP_MID, 0, y);
        lv_obj_set_style_bg_color(btn_inv, BG, 0);
        lv_obj_set_style_border_color(btn_inv, G, 0);
        lv_obj_set_style_border_width(btn_inv, 1, 0);
        lv_obj_set_style_radius(btn_inv, 8, 0);
        lv_obj_add_event_cb(btn_inv, invert_toggle_cb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t *lbl_inv_val = lv_label_create(btn_inv);
        lv_label_set_text(lbl_inv_val, popup_selected_invert ? "INVERTED (ON)" : "NORMAL (OFF)");
        lv_obj_set_style_text_color(lbl_inv_val, G, 0);
        lv_obj_center(lbl_inv_val);
    }
}

static void save_and_start_cb(lv_event_t *e) {
    (void)e; haptic_click();
    lora_svc_set_ric(popup_selected_ric);
    lora_svc_set_freq(popup_selected_freq);
    lora_svc_set_pocsag_function(popup_selected_func);
    lora_svc_set_pocsag_invert(popup_selected_invert);
    lora_svc_start(popup_selected_mode);

    if (popup_win) {
        lv_obj_delete(popup_win);
        popup_win = nullptr;
        opt_container = nullptr;
        for (int i = 0; i < 2; i++) mode_select_btn[i] = nullptr;
    }
}

static void stop_and_close_cb(lv_event_t *e) {
    (void)e; haptic_click();
    lora_svc_stop();

    if (popup_win) {
        lv_obj_delete(popup_win);
        popup_win = nullptr;
        opt_container = nullptr;
        for (int i = 0; i < 2; i++) mode_select_btn[i] = nullptr;
    }
}

static void popup_cancel_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (popup_win) {
        lv_obj_delete(popup_win);
        popup_win = nullptr;
        opt_container = nullptr;
        for (int i = 0; i < 2; i++) mode_select_btn[i] = nullptr;
    }
}

static void toggle_other_devices_cb(lv_event_t *e) {
    (void)e; haptic_click();

    if (lora_svc_is_running()) {
        LoraMode m = lora_svc_get_mode();
        if (m == MODE_BRUCE) {
            popup_selected_mode = MODE_BRUCE;
            float cur_f = lora_svc_get_freq();
            for (int i = 0; i < BRUCE_FREQ_COUNT; i++) {
                if (fabsf(bruce_freqs[i] - cur_f) < 0.01f) {
                    bruce_freq_idx = i; break;
                }
            }
            popup_selected_freq = bruce_freqs[bruce_freq_idx];
        } else if (m == MODE_POCSAG) {
            popup_selected_mode = MODE_POCSAG;
            float cur_f = lora_svc_get_freq();
            for (int i = 0; i < POCSAG_FREQ_COUNT; i++) {
                if (fabsf(pocsag_freqs[i] - cur_f) < 0.001f) {
                    pocsag_freq_idx = i; break;
                }
            }
            popup_selected_freq = pocsag_freqs[pocsag_freq_idx];
            popup_selected_ric = lora_svc_get_ric();
            popup_selected_func = lora_svc_get_pocsag_function();
            popup_selected_invert = lora_svc_get_pocsag_invert();
        } else {
            popup_selected_mode = MODE_POCSAG;
            popup_selected_freq = pocsag_freqs[pocsag_freq_idx];
            popup_selected_ric = lora_svc_get_ric();
            popup_selected_func = lora_svc_get_pocsag_function();
            popup_selected_invert = lora_svc_get_pocsag_invert();
        }
    } else {
        popup_selected_mode = MODE_POCSAG;
        popup_selected_freq = pocsag_freqs[pocsag_freq_idx];
        popup_selected_ric = lora_svc_get_ric();
        popup_selected_func = lora_svc_get_pocsag_function();
        popup_selected_invert = lora_svc_get_pocsag_invert();
    }

    popup_win = lv_obj_create(scr);
    lv_obj_set_size(popup_win, 380, 440);
    lv_obj_center(popup_win);
    lv_obj_set_style_bg_color(popup_win, BG, 0);
    lv_obj_set_style_border_color(popup_win, G, 0);
    lv_obj_set_style_border_width(popup_win, 2, 0);
    lv_obj_set_style_radius(popup_win, 20, 0);
    lv_obj_clear_flag(popup_win, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(popup_win);
    lv_label_set_text(title, "OTHER DEVICES CFG");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t *btn_x = lv_button_create(popup_win);
    lv_obj_set_size(btn_x, 36, 36);
    lv_obj_align(btn_x, LV_ALIGN_TOP_RIGHT, -6, 6);
    lv_obj_set_style_bg_color(btn_x, BG, 0);
    lv_obj_set_style_border_color(btn_x, D, 0);
    lv_obj_set_style_border_width(btn_x, 1, 0);
    lv_obj_set_style_radius(btn_x, 8, 0);
    lv_obj_add_event_cb(btn_x, popup_cancel_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_x = lv_label_create(btn_x);
    lv_label_set_text(lbl_x, "X");
    lv_obj_set_style_text_color(lbl_x, D, 0);
    lv_obj_center(lbl_x);

    const char *modes_str[] = {"Pocsag", "Bruce"};
    for (int i = 0; i < 2; i++) {
        mode_select_btn[i] = lv_button_create(popup_win);
        lv_obj_set_size(mode_select_btn[i], 110, 46);
        lv_obj_align(mode_select_btn[i], LV_ALIGN_TOP_MID, (i == 0) ? -65 : 65, 45);
        lv_obj_set_style_bg_color(mode_select_btn[i], BG, 0);
        lv_obj_set_style_border_color(mode_select_btn[i], G, 0);
        lv_obj_set_style_border_width(mode_select_btn[i], 1, 0);
        lv_obj_set_style_radius(mode_select_btn[i], 12, 0);
        lv_obj_add_event_cb(mode_select_btn[i], mode_btn_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t *lbl = lv_label_create(mode_select_btn[i]);
        lv_label_set_text(lbl, modes_str[i]);
        lv_obj_set_style_text_color(lbl, G, 0);
        lv_obj_center(lbl);
    }

    int active_idx = (popup_selected_mode == MODE_BRUCE) ? 1 : 0;
    for (int i = 0; i < 2; i++) {
        if (i == active_idx) {
            lv_obj_set_style_bg_color(mode_select_btn[i], D, 0);
            lv_obj_set_style_bg_opa(mode_select_btn[i], LV_OPA_COVER, 0);
        } else {
            lv_obj_set_style_bg_color(mode_select_btn[i], BG, 0);
            lv_obj_set_style_bg_opa(mode_select_btn[i], LV_OPA_TRANSP, 0);
        }
    }

    opt_container = lv_obj_create(popup_win);
    lv_obj_set_size(opt_container, 340, 240);
    lv_obj_align(opt_container, LV_ALIGN_TOP_MID, 0, 95);
    lv_obj_set_style_bg_opa(opt_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(opt_container, 0, 0);
    if (popup_selected_mode == MODE_POCSAG) {
        lv_obj_add_flag(opt_container, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(opt_container, LV_DIR_VER);
    } else {
        lv_obj_clear_flag(opt_container, LV_OBJ_FLAG_SCROLLABLE);
    }

    lv_obj_t *btn_start = lv_button_create(popup_win);
    lv_obj_set_size(btn_start, 150, 44);
    lv_obj_align(btn_start, LV_ALIGN_BOTTOM_MID, -80, -12);
    lv_obj_set_style_bg_color(btn_start, BG, 0);
    lv_obj_set_style_border_color(btn_start, G, 0);
    lv_obj_set_style_border_width(btn_start, 1, 0);
    lv_obj_set_style_radius(btn_start, 10, 0);
    lv_obj_add_event_cb(btn_start, save_and_start_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl_start = lv_label_create(btn_start);
    lv_label_set_text(lbl_start, "START");
    lv_obj_set_style_text_color(lbl_start, G, 0);
    lv_obj_set_style_text_font(lbl_start, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_start);

    lv_obj_t *btn_stop = lv_button_create(popup_win);
    lv_obj_set_size(btn_stop, 150, 44);
    lv_obj_align(btn_stop, LV_ALIGN_BOTTOM_MID, 80, -12);
    lv_obj_set_style_bg_color(btn_stop, BG, 0);
    lv_obj_set_style_border_color(btn_stop, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_stop, 1, 0);
    lv_obj_set_style_radius(btn_stop, 10, 0);
    lv_obj_add_event_cb(btn_stop, stop_and_close_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl_stop = lv_label_create(btn_stop);
    lv_label_set_text(lbl_stop, "STOP / CLOSE");
    lv_obj_set_style_text_color(lbl_stop, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lbl_stop, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_stop);

    refresh_popup_opts();
}

static void kb_msg_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        haptic_click();
        if (ta_message) {
            const char *msg_txt = lv_textarea_get_text(ta_message);
            if (msg_txt && strlen(msg_txt) > 0) {
                lora_svc_send_message(msg_txt);

                int len = strlen(msg_buf);
                if (len > 900) {
                    char *nl = strchr(msg_buf + 200, '\n');
                    if (nl) {
                        memmove(msg_buf, nl+1, strlen(nl));
                        len = strlen(msg_buf);
                    }
                }
                snprintf(msg_buf + len, sizeof(msg_buf) - len, "[local] %s\n", msg_txt);
                if (lbl_msgs) {
                    lv_label_set_text(lbl_msgs, msg_buf);
                }
            }
        }

        if (lora_kbd_container) {
            lv_obj_delete(lora_kbd_container);
            lora_kbd_container = nullptr;
            ta_message = nullptr;
            kb_message = nullptr;
        }

    } else if (code == LV_EVENT_CANCEL) {
        haptic_click();
        if (lora_kbd_container) {
            lv_obj_delete(lora_kbd_container);
            lora_kbd_container = nullptr;
            ta_message = nullptr;
            kb_message = nullptr;
        }
    }
}

static void show_message_keyboard(void) {
    lora_kbd_container = lv_obj_create(scr);
    lv_obj_set_size(lora_kbd_container, 410, 502);
    lv_obj_set_pos(lora_kbd_container, 0, 0);
    lv_obj_set_style_bg_color(lora_kbd_container, BG, 0);
    lv_obj_set_style_bg_opa(lora_kbd_container, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(lora_kbd_container, 10, 0);
    lv_obj_clear_flag(lora_kbd_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(lora_kbd_container);
    LoraMode mode = lora_svc_get_mode();
    if (mode == MODE_MESHTASTIC) {
        lv_label_set_text(title, "Send Meshtastic:");
    } else if (mode == MODE_POCSAG) {
        lv_label_set_text(title, "Send Pocsag Pager:");
    } else if (mode == MODE_BRUCE) {
        lv_label_set_text(title, "Send Bruce Chat:");
    } else {
        lv_label_set_text(title, "Send MeshCore Msg:");
    }
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 10);

    ta_message = lv_textarea_create(lora_kbd_container);
    lv_textarea_set_password_mode(ta_message, false);
    lv_textarea_set_one_line(ta_message, true);
    lv_obj_set_size(ta_message, 410 - 40, 50);
    lv_obj_align(ta_message, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 75);

    kb_message = lv_keyboard_create(lora_kbd_container);
    lv_keyboard_set_textarea(kb_message, ta_message);
    lv_obj_set_size(kb_message, 410 - 20, 260);
    lv_obj_align(kb_message, LV_ALIGN_BOTTOM_MID, 0, -SAFE_BOTTOM);
    lv_obj_add_event_cb(kb_message, kb_msg_event_cb, LV_EVENT_ALL, nullptr);

    style_pipboy_keyboard(kb_message, ta_message);
}

static void send_msg_btn_cb(lv_event_t *e) {
    (void)e; haptic_click();
    show_message_keyboard();
}

static void kb_name_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        haptic_click();
        if (ta_name) {
            const char *name_txt = lv_textarea_get_text(ta_name);
            if (name_txt && strlen(name_txt) > 0) {
                lora_svc_set_node_name(name_txt);
            }
        }
        if (name_kbd_container) {
            lv_obj_delete(name_kbd_container);
            name_kbd_container = nullptr;
            ta_name = nullptr;
            kb_name = nullptr;
        }
    } else if (code == LV_EVENT_CANCEL) {
        haptic_click();
        if (name_kbd_container) {
            lv_obj_delete(name_kbd_container);
            name_kbd_container = nullptr;
            ta_name = nullptr;
            kb_name = nullptr;
        }
    }
}

static void show_name_keyboard(void) {
    name_kbd_container = lv_obj_create(scr);
    lv_obj_set_size(name_kbd_container, 410, 502);
    lv_obj_set_pos(name_kbd_container, 0, 0);
    lv_obj_set_style_bg_color(name_kbd_container, BG, 0);
    lv_obj_set_style_bg_opa(name_kbd_container, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(name_kbd_container, 10, 0);
    lv_obj_clear_flag(name_kbd_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(name_kbd_container);
    lv_label_set_text(title, "Set Mesh Nickname:");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 10);

    ta_name = lv_textarea_create(name_kbd_container);
    lv_textarea_set_password_mode(ta_name, false);
    lv_textarea_set_one_line(ta_name, true);
    lv_textarea_set_max_length(ta_name, 4);
    lv_obj_set_size(ta_name, 410 - 40, 50);
    lv_obj_align(ta_name, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 75);

    const char *curr_name = lora_svc_get_node_name();
    if (curr_name) {
        lv_textarea_set_text(ta_name, curr_name);
    }

    kb_name = lv_keyboard_create(name_kbd_container);
    lv_keyboard_set_textarea(kb_name, ta_name);
    lv_obj_set_size(kb_name, 410 - 20, 260);
    lv_obj_align(kb_name, LV_ALIGN_BOTTOM_MID, 0, -SAFE_BOTTOM);
    lv_obj_add_event_cb(kb_name, kb_name_event_cb, LV_EVENT_ALL, nullptr);

    style_pipboy_keyboard(kb_name, ta_name);
}

static void name_btn_cb(lv_event_t *e) {
    (void)e; haptic_click();
    show_name_keyboard();
}

void lora_app_create(lv_obj_t *parent) {
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, 410, 502);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

    int x = SAFE_LEFT + 10, y = SAFE_TOP;

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "[ RADIO CHAT ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, y);

    y += 25;
    lbl_status = lv_label_create(scr);
    lv_obj_set_style_text_color(lbl_status, D, 0);
    lv_obj_set_style_text_font(lbl_status, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_status, x, y);

    y += 22;
    btn_m = lv_button_create(scr);
    lv_obj_set_size(btn_m, 340, 44); lv_obj_set_pos(btn_m, x, y);
    lv_obj_set_style_bg_color(btn_m, BG, 0);
    lv_obj_set_style_border_color(btn_m, G, 0);
    lv_obj_set_style_border_width(btn_m, 1, 0);
    style_button_by_position(btn_m, y, 44);
    lv_obj_add_event_cb(btn_m, toggle_meshcore_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *bl_m = lv_label_create(btn_m);
    lv_label_set_text(bl_m, "MESHCORE");
    lv_obj_set_style_text_color(bl_m, G, 0); lv_obj_center(bl_m);

    y += 48;
    btn_t = lv_button_create(scr);
    lv_obj_set_size(btn_t, 340, 44); lv_obj_set_pos(btn_t, x, y);
    lv_obj_set_style_bg_color(btn_t, BG, 0);
    lv_obj_set_style_border_color(btn_t, G, 0);
    lv_obj_set_style_border_width(btn_t, 1, 0);
    style_button_by_position(btn_t, y, 44);
    lv_obj_add_event_cb(btn_t, toggle_meshtastic_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *bl_t = lv_label_create(btn_t);
    lv_label_set_text(bl_t, "MESHTASTIC");
    lv_obj_set_style_text_color(bl_t, G, 0); lv_obj_center(bl_t);

    y += 48;
    btn_o = lv_button_create(scr);
    lv_obj_set_size(btn_o, 220, 44); lv_obj_set_pos(btn_o, x, y);
    lv_obj_set_style_bg_color(btn_o, BG, 0);
    lv_obj_set_style_border_color(btn_o, G, 0);
    lv_obj_set_style_border_width(btn_o, 1, 0);
    style_button_by_position(btn_o, y, 44);
    lv_obj_add_event_cb(btn_o, toggle_other_devices_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *bl_o = lv_label_create(btn_o);
    lv_label_set_text(bl_o, "OTHER DEVICES");
    lv_obj_set_style_text_color(bl_o, G, 0); lv_obj_center(bl_o);

    btn_name = lv_button_create(scr);
    lv_obj_set_size(btn_name, 110, 44); lv_obj_set_pos(btn_name, x + 230, y);
    lv_obj_set_style_bg_color(btn_name, BG, 0);
    lv_obj_set_style_border_color(btn_name, G, 0);
    lv_obj_set_style_border_width(btn_name, 1, 0);
    style_button_by_position(btn_name, y, 44);
    lv_obj_add_event_cb(btn_name, name_btn_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *bl_n = lv_label_create(btn_name);
    lv_label_set_text(bl_n, "NAME");
    lv_obj_set_style_text_color(bl_n, G, 0); lv_obj_center(bl_n);

    y += 50;
    lv_obj_t *ml = lv_label_create(scr);
    lv_label_set_text(ml, "MESSAGES:");
    lv_obj_set_style_text_color(ml, D, 0);
    lv_obj_set_style_text_font(ml, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(ml, x, y);

    y += 18;
    lv_obj_t *terminal_box = lv_obj_create(scr);
    lv_obj_set_size(terminal_box, 340, 150);
    lv_obj_set_pos(terminal_box, x, y);
    lv_obj_set_style_bg_color(terminal_box, BG, 0);
    lv_obj_set_style_border_color(terminal_box, G, 0);
    lv_obj_set_style_border_width(terminal_box, 1, 0);
    lv_obj_set_style_radius(terminal_box, 0, 0);
    lv_obj_set_scroll_dir(terminal_box, LV_DIR_ALL);
    lv_obj_set_style_pad_all(terminal_box, 5, 0);

    lbl_msgs = lv_label_create(terminal_box);
    lv_label_set_text(lbl_msgs, msg_buf[0] ? msg_buf : "No messages\n\nSend via web interface");
    lv_obj_set_style_text_color(lbl_msgs, G, 0);
    lv_obj_set_style_text_font(lbl_msgs, &lv_font_montserrat_16, 0);
    lv_obj_set_width(lbl_msgs, 310);
    lv_label_set_long_mode(lbl_msgs, LV_LABEL_LONG_WRAP);
    lv_label_set_recolor(lbl_msgs, true);
    lv_obj_align(lbl_msgs, LV_ALIGN_TOP_LEFT, 0, 0);

    y += 155;
    btn_send = lv_button_create(scr);
    lv_obj_set_size(btn_send, 340, 44); lv_obj_set_pos(btn_send, x, y);
    lv_obj_set_style_bg_color(btn_send, BG, 0);
    lv_obj_set_style_border_color(btn_send, G, 0);
    lv_obj_set_style_border_width(btn_send, 1, 0);
    style_button_by_position(btn_send, y, 44);
    lv_obj_add_event_cb(btn_send, send_msg_btn_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *bl_send = lv_label_create(btn_send);
    lv_label_set_text(bl_send, "SEND MESSAGE");
    lv_obj_set_style_text_color(bl_send, G, 0); lv_obj_center(bl_send);

    check_session_divider();
}

void lora_app_update(void) {
    if (!scr) return;

    check_session_divider();

    if (lbl_status) {
        if (lora_svc_is_running()) {
            LoraMode m = lora_svc_get_mode();
            char b[64];
            if (m == MODE_MESHCORE) {
                snprintf(b, sizeof(b), "MESHCORE | Nodes:%d Msgs:%d", lora_svc_node_count(), lora_svc_message_count());
            } else if (m == MODE_MESHTASTIC) {
                snprintf(b, sizeof(b), "MESHTASTIC | Nodes:%d Msgs:%d", lora_svc_node_count(), lora_svc_message_count());
            } else if (m == MODE_POCSAG) {
                snprintf(b, sizeof(b), "POCSAG | RIC:%lu | %.3fM", (unsigned long)lora_svc_get_ric(), lora_svc_get_freq());
            } else if (m == MODE_BRUCE) {
                snprintf(b, sizeof(b), "BRUCE CHAT | %.3f MHz", lora_svc_get_freq());
            }
            lv_label_set_text(lbl_status, b);
        } else {
            lv_label_set_text(lbl_status, "OFF");
        }
    }

    if (btn_m && btn_t && btn_o) {
        if (lora_svc_is_running()) {
            LoraMode mode = lora_svc_get_mode();
            if (mode == MODE_MESHCORE) {
                lv_obj_set_style_bg_color(btn_m, D, 0);
                lv_obj_set_style_bg_opa(btn_m, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(btn_t, BG, 0);
                lv_obj_set_style_bg_opa(btn_t, LV_OPA_TRANSP, 0);
                lv_obj_set_style_bg_color(btn_o, BG, 0);
                lv_obj_set_style_bg_opa(btn_o, LV_OPA_TRANSP, 0);
            } else if (mode == MODE_MESHTASTIC) {
                lv_obj_set_style_bg_color(btn_t, D, 0);
                lv_obj_set_style_bg_opa(btn_t, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(btn_m, BG, 0);
                lv_obj_set_style_bg_opa(btn_m, LV_OPA_TRANSP, 0);
                lv_obj_set_style_bg_color(btn_o, BG, 0);
                lv_obj_set_style_bg_opa(btn_o, LV_OPA_TRANSP, 0);
            } else {
                lv_obj_set_style_bg_color(btn_o, D, 0);
                lv_obj_set_style_bg_opa(btn_o, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(btn_m, BG, 0);
                lv_obj_set_style_bg_opa(btn_m, LV_OPA_TRANSP, 0);
                lv_obj_set_style_bg_color(btn_t, BG, 0);
                lv_obj_set_style_bg_opa(btn_t, LV_OPA_TRANSP, 0);
            }
        } else {
            lv_obj_set_style_bg_color(btn_m, BG, 0);
            lv_obj_set_style_bg_opa(btn_m, LV_OPA_TRANSP, 0);
            lv_obj_set_style_bg_color(btn_t, BG, 0);
            lv_obj_set_style_bg_opa(btn_t, LV_OPA_TRANSP, 0);
            lv_obj_set_style_bg_color(btn_o, BG, 0);
            lv_obj_set_style_bg_opa(btn_o, LV_OPA_TRANSP, 0);
        }
    }

    if (btn_send) {
        if (lora_svc_is_running()) {
            lv_obj_remove_state(btn_send, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(btn_send, LV_STATE_DISABLED);
        }
    }

    if (lora_svc_has_new_message() && lbl_msgs) {
        const MeshMsg *m = lora_svc_last_message();
        if (m) {
            int len = strlen(msg_buf);
            if (len > 900) {
                char *nl = strchr(msg_buf + 200, '\n');
                if (nl) { memmove(msg_buf, nl+1, strlen(nl)); len = strlen(msg_buf); }
            }
            snprintf(msg_buf + len, sizeof(msg_buf) - len, "%s\n", m->text);
            lv_label_set_text(lbl_msgs, msg_buf);

            lv_obj_scroll_to_y(lv_obj_get_parent(lbl_msgs), 9999, LV_ANIM_ON);
        }
    }
}

void lora_app_destroy(void) {
    scr = nullptr;
    lbl_status = lbl_msgs = nullptr;
    lora_kbd_container = nullptr;
    ta_message = nullptr;
    kb_message = nullptr;
    btn_send = nullptr;
    btn_m = btn_t = btn_o = nullptr;
    name_kbd_container = nullptr;
    ta_name = nullptr;
    kb_name = nullptr;

    if (popup_win) {
        lv_obj_delete(popup_win);
        popup_win = nullptr;
    }
    opt_container = nullptr;
    for (int i = 0; i < 2; i++) mode_select_btn[i] = nullptr;
    ric_ta = ric_kb = nullptr;
}

