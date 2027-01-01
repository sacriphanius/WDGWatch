#include "qr_app.h"
#include <LilyGoLib.h>
#include <SD.h>
#include <cstdio>
#include <Preferences.h>
#include "../config.h"
#include "../app_manager.h"
#include "../hal/haptic.h"
#include "../hal/nfc_service.h"
#include "nfc_app.h"
#include "app_common.h"

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)

static lv_obj_t *scr = nullptr;
static lv_obj_t *view_input = nullptr;
static lv_obj_t *view_qr = nullptr;
static lv_obj_t *view_history = nullptr;
static lv_obj_t *modal_builder = nullptr;

static lv_obj_t *ta_input = nullptr;
static lv_obj_t *kb_input = nullptr;

static lv_obj_t *qr_container = nullptr;
static lv_obj_t *qr_code_obj = nullptr;
static lv_obj_t *lbl_status = nullptr;
static bool high_contrast_mode = false;
static bool fullscreen_qr = false;
static String current_text = "";

static lv_obj_t *list_history = nullptr;

static void show_input_view(void);
static void show_qr_view(void);
static void show_history_view(void);
static void close_builder_modal(void);

static lv_obj_t* create_bracket(lv_obj_t *parent, int x, int y, int w, int h, int border_side) {
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, w, h);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style_border_color(b, G, 0);
    lv_obj_set_style_border_width(b, 3, 0);
    lv_obj_set_style_border_side(b, (lv_border_side_t)border_side, 0);
    return b;
}

static void save_qr_file_by_name(const char* raw_filename) {
    if (SD.cardType() == CARD_NONE) {
        if (lbl_status) lv_label_set_text(lbl_status, "ERROR: NO SD CARD");
        haptic_buzz();
        return;
    }
    if (!SD.exists("/qr")) {
        if (!SD.mkdir("/qr")) {
            if (lbl_status) lv_label_set_text(lbl_status, "ERROR: MKDIR FAILED");
            haptic_buzz();
            return;
        }
    }

    String fn = raw_filename ? String(raw_filename) : "";
    fn.trim();
    if (fn.length() == 0) {
        fn = "qr_saved";
    }

    if (!fn.endsWith(".txt") && !fn.endsWith(".TXT")) {
        fn += ".txt";
    }

    char path[96];
    snprintf(path, sizeof(path), "/qr/%s", fn.c_str());

    File f = SD.open(path, FILE_WRITE);
    if (!f) {
        if (lbl_status) lv_label_set_text(lbl_status, "ERROR: WRITE FAILED");
        haptic_buzz();
        return;
    }
    f.print(current_text.c_str());
    f.close();
    if (lbl_status) {
        char msg[80];
        snprintf(msg, sizeof(msg), "SAVED AS %s", fn.c_str());
        lv_label_set_text(lbl_status, msg);
    }
    haptic_success();
}

static void close_builder_modal(void) {
    if (modal_builder) {
        lv_obj_delete(modal_builder);
        modal_builder = nullptr;
    }
}

static lv_obj_t* create_base_modal(const char* title_text) {
    close_builder_modal();

    modal_builder = lv_obj_create(scr);
    lv_obj_remove_style_all(modal_builder);
    lv_obj_set_size(modal_builder, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(modal_builder, 0, 0);
    lv_obj_set_style_bg_color(modal_builder, BG, 0);
    lv_obj_set_style_bg_opa(modal_builder, LV_OPA_COVER, 0);
    lv_obj_clear_flag(modal_builder, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(modal_builder);
    lv_label_set_text(title, title_text);
    lv_obj_set_style_text_color(title, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(title, &tembed_font_bold_12, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 4, 4);
#else
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 5);
#endif

    return modal_builder;
}

static void show_save_modal(void) {
    if (current_text.length() == 0) {
        if (lbl_status) lv_label_set_text(lbl_status, "ERROR: NO DATA TO SAVE");
        haptic_buzz();
        return;
    }

    lv_obj_t *mod = create_base_modal("[ SAVE QR CODE ]");

    lv_obj_t *ta_name = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_name, true);
    lv_textarea_set_placeholder_text(ta_name, "Filename (e.g. wifi_home)");
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(ta_name, 312, 22);
    lv_obj_set_pos(ta_name, 4, 22);
#else
    lv_obj_set_size(ta_name, SCREEN_WIDTH - 40, 44);
    lv_obj_align(ta_name, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 40);
#endif
    style_pipboy_textarea(ta_name);

    String suggested = "qr_code";
    if (current_text.startsWith("WIFI:")) {
        int s_idx = current_text.indexOf("S:");
        if (s_idx != -1) {
            int semi = current_text.indexOf(';', s_idx);
            if (semi != -1) {
                suggested = "wifi_" + current_text.substring(s_idx + 2, semi);
            }
        }
    } else if (current_text.startsWith("BEGIN:VCARD")) {
        int n_idx = current_text.indexOf("FN:");
        if (n_idx != -1) {
            int nl = current_text.indexOf('\n', n_idx);
            if (nl != -1) {
                suggested = "vcard_" + current_text.substring(n_idx + 3, nl);
            }
        }
    } else if (current_text.startsWith("SMSTO:")) {
        suggested = "sms_qr";
    } else if (current_text.startsWith("tel:")) {
        suggested = "tel_qr";
    } else if (current_text.startsWith("geo:")) {
        suggested = "geo_qr";
    } else if (current_text.startsWith("http://") || current_text.startsWith("https://")) {
        suggested = "web_link";
    }
    suggested.replace(" ", "_");
    suggested.replace("/", "_");
    suggested.replace(":", "_");
    suggested.replace(";", "_");
    suggested.replace("\r", "");
    suggested.replace("\n", "");
    lv_textarea_set_text(ta_name, suggested.c_str());

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_name);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(kb, 312, 108);
    lv_obj_set_pos(kb, 4, 46);
    style_pipboy_keyboard(kb, ta_name);

    lv_obj_t *btn_cancel = tembed_make_btn(mod, 58, 18, "CANCEL", [](lv_event_t *e){
        (void)e; haptic_click(); close_builder_modal();
    });
    lv_obj_align(btn_cancel, LV_ALIGN_TOP_RIGHT, -66, 1);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_cancel, 0), &tembed_font_bold_12, 0);
    lv_obj_t *btn_save = tembed_make_btn(mod, 60, 18, "SAVE", [](lv_event_t *e){
        haptic_click();
        lv_obj_t *ta = (lv_obj_t*)lv_event_get_user_data(e);
        const char *fname = ta ? lv_textarea_get_text(ta) : "";
        save_qr_file_by_name(fname);
        close_builder_modal();
    }, ta_name);
    lv_obj_align(btn_save, LV_ALIGN_TOP_RIGHT, -4, 1);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_save, 0), &tembed_font_bold_12, 0);
    lv_obj_add_event_cb(kb, [](lv_event_t *e){
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY) {
            haptic_click();
            lv_obj_t *ta = (lv_obj_t*)lv_event_get_user_data(e);
            save_qr_file_by_name(ta ? lv_textarea_get_text(ta) : "");
            close_builder_modal();
        } else if (code == LV_EVENT_CANCEL) {
            haptic_click();
            close_builder_modal();
        }
    }, LV_EVENT_ALL, ta_name);
    tembed_focus_keyboard(kb, true);
#else
    lv_obj_set_size(kb, SCREEN_WIDTH - 20, 235);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -45);
    style_pipboy_keyboard(kb, ta_name);

    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 170, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 15, -SAFE_BOTTOM);
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, D, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t *e) {
        (void)e; haptic_click(); close_builder_modal();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l_c = lv_label_create(btn_cancel);
    lv_label_set_text(l_c, "CANCEL");
    lv_obj_set_style_text_color(l_c, D, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(l_c, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_c);

    lv_obj_t *btn_save = lv_button_create(mod);
    lv_obj_set_size(btn_save, 170, 36);
    lv_obj_align(btn_save, LV_ALIGN_BOTTOM_RIGHT, -15, -SAFE_BOTTOM);
    lv_obj_set_style_bg_color(btn_save, BG, 0);
    lv_obj_set_style_border_color(btn_save, G, 0);
    lv_obj_set_style_border_width(btn_save, 1, 0);
    lv_obj_set_style_radius(btn_save, 0, 0);

    lv_obj_add_event_cb(btn_save, [](lv_event_t *e) {
        haptic_click();
        lv_obj_t *ta = (lv_obj_t*)lv_event_get_user_data(e);
        const char *fname = ta ? lv_textarea_get_text(ta) : "";
        save_qr_file_by_name(fname);
        close_builder_modal();
    }, LV_EVENT_CLICKED, ta_name);

    lv_obj_t *l_s = lv_label_create(btn_save);
    lv_label_set_text(l_s, "SAVE");
    lv_obj_set_style_text_color(l_s, G, 0);
    lv_obj_center(l_s);
#endif
}

#ifdef ARDUINO_T_EMBED_CC1101
static void qr_set_active_ta(lv_obj_t *kb, lv_obj_t *tas[], int count, int active_idx) {
    for (int i = 0; i < count; i++) {
        if (!tas[i]) continue;
        lv_obj_set_style_border_color(tas[i], (i == active_idx) ? lv_color_hex(0xFFCC00) : D, 0);
        lv_obj_set_style_border_width(tas[i], (i == active_idx) ? 2 : 1, 0);
    }
    if (kb && active_idx >= 0 && active_idx < count && tas[active_idx]) {
        lv_keyboard_set_textarea(kb, tas[active_idx]);
    }
}

struct QrKbStepCtx {
    lv_obj_t *tas[3];
    int count;
    int idx;
    lv_obj_t *btn_ok;
    lv_obj_t *btn_cancel;
};

static void qr_kb_step_attach(lv_obj_t *kb, lv_obj_t *t0, lv_obj_t *t1, lv_obj_t *t2,
                              int count, lv_obj_t *btn_ok, lv_obj_t *btn_cancel) {
    QrKbStepCtx *ctx = new QrKbStepCtx{{t0, t1, t2}, count, 0, btn_ok, btn_cancel};
    for (int i = 0; i < count; i++) {
        if (ctx->tas[i]) lv_group_remove_obj(ctx->tas[i]);
    }
    qr_set_active_ta(kb, ctx->tas, ctx->count, 0);
    lv_obj_add_event_cb(kb, [](lv_event_t *e) {
        lv_event_code_t code = lv_event_get_code(e);
        QrKbStepCtx *c = (QrKbStepCtx*)lv_event_get_user_data(e);
        lv_obj_t *k = lv_event_get_target_obj(e);
        if (code == LV_EVENT_DELETE) {
            delete c;
        } else if (code == LV_EVENT_READY) {
            haptic_click();
            if (c->idx + 1 < c->count) {
                c->idx++;
                qr_set_active_ta(k, c->tas, c->count, c->idx);
            } else {
                if (lv_group_t *g = lv_group_get_default()) {
                    lv_group_set_editing(g, false);
                    if (c->btn_ok) lv_group_focus_obj(c->btn_ok);
                }
            }
        } else if (code == LV_EVENT_CANCEL) {
            haptic_click();
            if (lv_group_t *g = lv_group_get_default()) {
                lv_group_set_editing(g, false);
                if (c->btn_cancel) lv_group_focus_obj(c->btn_cancel);
            }
        }
    }, LV_EVENT_ALL, ctx);
    tembed_focus_keyboard(kb, true);
}
#endif

static void show_vcard_builder(void) {
    lv_obj_t *mod = create_base_modal("[ VCARD BUILDER ]");

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *ta_name = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_name, true);
    lv_textarea_set_placeholder_text(ta_name, "Name");
    lv_obj_set_size(ta_name, 102, 22);
    lv_obj_set_pos(ta_name, 4, 22);
    style_pipboy_textarea(ta_name);

    lv_obj_t *ta_phone = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_phone, true);
    lv_textarea_set_placeholder_text(ta_phone, "Phone");
    lv_obj_set_size(ta_phone, 102, 22);
    lv_obj_set_pos(ta_phone, 109, 22);
    style_pipboy_textarea(ta_phone);

    lv_obj_t *ta_email = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_email, true);
    lv_textarea_set_placeholder_text(ta_email, "Email");
    lv_obj_set_size(ta_email, 102, 22);
    lv_obj_set_pos(ta_email, 214, 22);
    style_pipboy_textarea(ta_email);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_name);
    lv_obj_set_size(kb, 312, 108);
    lv_obj_set_pos(kb, 4, 46);
    style_pipboy_keyboard(kb, ta_name);
#else
    lv_obj_t *ta_name = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_name, true);
    lv_textarea_set_placeholder_text(ta_name, "Name (e.g. John Doe)");
    lv_obj_set_size(ta_name, SCREEN_WIDTH - 40, 42);
    lv_obj_align(ta_name, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 35);
    style_pipboy_textarea(ta_name);

    lv_obj_t *ta_phone = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_phone, true);
    lv_textarea_set_placeholder_text(ta_phone, "Phone (e.g. +905551234567)");
    lv_obj_set_size(ta_phone, SCREEN_WIDTH - 40, 42);
    lv_obj_align(ta_phone, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 82);
    style_pipboy_textarea(ta_phone);

    lv_obj_t *ta_email = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_email, true);
    lv_textarea_set_placeholder_text(ta_email, "Email (e.g. mail@domain.com)");
    lv_obj_set_size(ta_email, SCREEN_WIDTH - 40, 42);
    lv_obj_align(ta_email, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 129);
    style_pipboy_textarea(ta_email);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_name);
    lv_obj_set_size(kb, SCREEN_WIDTH - 20, 235);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -45);
    style_pipboy_keyboard(kb, ta_name);
#endif

    auto ta_focus_cb = [](lv_event_t *e) {
        lv_obj_t *ta = (lv_obj_t*)lv_event_get_target(e);
        lv_obj_t *k = (lv_obj_t*)lv_event_get_user_data(e);
        if (k && ta) {
            lv_keyboard_set_textarea(k, ta);
        }
    };
    lv_obj_add_event_cb(ta_name, ta_focus_cb, LV_EVENT_FOCUSED, kb);
    lv_obj_add_event_cb(ta_phone, ta_focus_cb, LV_EVENT_FOCUSED, kb);
    lv_obj_add_event_cb(ta_email, ta_focus_cb, LV_EVENT_FOCUSED, kb);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 58, 18);
    lv_obj_align(btn_cancel, LV_ALIGN_TOP_RIGHT, -66, 1);
    lv_obj_set_style_pad_all(btn_cancel, 0, 0);
    tembed_style_focus(btn_cancel);
#else
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 170, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, D, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t *e) {
        (void)e; haptic_click(); close_builder_modal();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l_c = lv_label_create(btn_cancel);
    lv_label_set_text(l_c, "CANCEL");
    lv_obj_set_style_text_color(l_c, D, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(l_c, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_c);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 60, 18);
    lv_obj_align(btn_gen, LV_ALIGN_TOP_RIGHT, -4, 1);
    lv_obj_set_style_pad_all(btn_gen, 0, 0);
    tembed_style_focus(btn_gen);
#else
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 170, 36);
    lv_obj_align(btn_gen, LV_ALIGN_BOTTOM_RIGHT, -15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_gen, BG, 0);
    lv_obj_set_style_border_color(btn_gen, G, 0);
    lv_obj_set_style_border_width(btn_gen, 1, 0);
    lv_obj_set_style_radius(btn_gen, 0, 0);

    struct VCardContext { lv_obj_t *n; lv_obj_t *p; lv_obj_t *m; };
    VCardContext *ctx = new VCardContext{ ta_name, ta_phone, ta_email };

    lv_obj_add_event_cb(btn_gen, [](lv_event_t *e) {
        haptic_click();
        VCardContext *c = (VCardContext*)lv_event_get_user_data(e);
        const char* name = c->n ? lv_textarea_get_text(c->n) : "";
        const char* phone = c->p ? lv_textarea_get_text(c->p) : "";
        const char* email = c->m ? lv_textarea_get_text(c->m) : "";

        String vcard = "BEGIN:VCARD\nVERSION:3.0\n";
        if (strlen(name) > 0) { vcard += "N:" + String(name) + "\nFN:" + String(name) + "\n"; }
        if (strlen(phone) > 0) { vcard += "TEL:" + String(phone) + "\n"; }
        if (strlen(email) > 0) { vcard += "EMAIL:" + String(email) + "\n"; }
        vcard += "END:VCARD";

        delete c;
        current_text = vcard;
        close_builder_modal();
        show_qr_view();
    }, LV_EVENT_CLICKED, ctx);

    lv_obj_t *l_g = lv_label_create(btn_gen);
    lv_label_set_text(l_g, "GENERATE");
    lv_obj_set_style_text_color(l_g, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(l_g, "GEN");
    lv_obj_set_style_text_font(l_g, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_g);
#ifdef ARDUINO_T_EMBED_CC1101
    qr_kb_step_attach(kb, ta_name, ta_phone, ta_email, 3, btn_gen, btn_cancel);
#endif
}

static void show_wifi_builder(void) {
    lv_obj_t *mod = create_base_modal("[ WIFI BUILDER ]");

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *ta_ssid = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_ssid, true);
    lv_textarea_set_placeholder_text(ta_ssid, "SSID");
    lv_obj_set_size(ta_ssid, 154, 22);
    lv_obj_set_pos(ta_ssid, 4, 22);
    style_pipboy_textarea(ta_ssid);

    lv_obj_t *ta_pwd = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_pwd, true);
    lv_textarea_set_placeholder_text(ta_pwd, "Password");
    lv_obj_set_size(ta_pwd, 154, 22);
    lv_obj_set_pos(ta_pwd, 162, 22);
    style_pipboy_textarea(ta_pwd);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_ssid);
    lv_obj_set_size(kb, 312, 108);
    lv_obj_set_pos(kb, 4, 46);
    style_pipboy_keyboard(kb, ta_ssid);
#else
    lv_obj_t *ta_ssid = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_ssid, true);
    lv_textarea_set_placeholder_text(ta_ssid, "SSID (Network Name)");
    lv_obj_set_size(ta_ssid, SCREEN_WIDTH - 40, 44);
    lv_obj_align(ta_ssid, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 40);
    style_pipboy_textarea(ta_ssid);

    lv_obj_t *ta_pwd = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_pwd, true);
    lv_textarea_set_placeholder_text(ta_pwd, "Password (WPA2/WPA3)");
    lv_obj_set_size(ta_pwd, SCREEN_WIDTH - 40, 44);
    lv_obj_align(ta_pwd, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 95);
    style_pipboy_textarea(ta_pwd);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_ssid);
    lv_obj_set_size(kb, SCREEN_WIDTH - 20, 240);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -45);
    style_pipboy_keyboard(kb, ta_ssid);
#endif

    auto ta_focus_cb = [](lv_event_t *e) {
        lv_obj_t *ta = (lv_obj_t*)lv_event_get_target(e);
        lv_obj_t *k = (lv_obj_t*)lv_event_get_user_data(e);
        if (k && ta) { lv_keyboard_set_textarea(k, ta); }
    };
    lv_obj_add_event_cb(ta_ssid, ta_focus_cb, LV_EVENT_FOCUSED, kb);
    lv_obj_add_event_cb(ta_pwd, ta_focus_cb, LV_EVENT_FOCUSED, kb);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 58, 18);
    lv_obj_align(btn_cancel, LV_ALIGN_TOP_RIGHT, -66, 1);
    lv_obj_set_style_pad_all(btn_cancel, 0, 0);
    tembed_style_focus(btn_cancel);
#else
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 170, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, D, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t *e) {
        (void)e; haptic_click(); close_builder_modal();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l_c = lv_label_create(btn_cancel);
    lv_label_set_text(l_c, "CANCEL");
    lv_obj_set_style_text_color(l_c, D, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(l_c, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_c);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 60, 18);
    lv_obj_align(btn_gen, LV_ALIGN_TOP_RIGHT, -4, 1);
    lv_obj_set_style_pad_all(btn_gen, 0, 0);
    tembed_style_focus(btn_gen);
#else
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 170, 36);
    lv_obj_align(btn_gen, LV_ALIGN_BOTTOM_RIGHT, -15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_gen, BG, 0);
    lv_obj_set_style_border_color(btn_gen, G, 0);
    lv_obj_set_style_border_width(btn_gen, 1, 0);
    lv_obj_set_style_radius(btn_gen, 0, 0);

    struct WiFiContext { lv_obj_t *s; lv_obj_t *p; };
    WiFiContext *ctx = new WiFiContext{ ta_ssid, ta_pwd };

    lv_obj_add_event_cb(btn_gen, [](lv_event_t *e) {
        haptic_click();
        WiFiContext *c = (WiFiContext*)lv_event_get_user_data(e);
        const char* ssid = c->s ? lv_textarea_get_text(c->s) : "";
        const char* pwd = c->p ? lv_textarea_get_text(c->p) : "";

        String wifi_str = "WIFI:S:" + String(ssid) + ";T:WPA;P:" + String(pwd) + ";;";
        delete c;
        current_text = wifi_str;
        close_builder_modal();
        show_qr_view();
    }, LV_EVENT_CLICKED, ctx);

    lv_obj_t *l_g = lv_label_create(btn_gen);
    lv_label_set_text(l_g, "GENERATE");
    lv_obj_set_style_text_color(l_g, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(l_g, "GEN");
    lv_obj_set_style_text_font(l_g, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_g);
#ifdef ARDUINO_T_EMBED_CC1101
    qr_kb_step_attach(kb, ta_ssid, ta_pwd, nullptr, 2, btn_gen, btn_cancel);
#endif
}

static void show_sms_builder(void) {
    lv_obj_t *mod = create_base_modal("[ SMS BUILDER ]");

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *ta_phone = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_phone, true);
    lv_textarea_set_placeholder_text(ta_phone, "Phone");
    lv_obj_set_size(ta_phone, 120, 22);
    lv_obj_set_pos(ta_phone, 4, 22);
    style_pipboy_textarea(ta_phone);

    lv_obj_t *ta_msg = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_msg, true);
    lv_textarea_set_placeholder_text(ta_msg, "Message...");
    lv_obj_set_size(ta_msg, 188, 22);
    lv_obj_set_pos(ta_msg, 128, 22);
    style_pipboy_textarea(ta_msg);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_phone);
    lv_obj_set_size(kb, 312, 108);
    lv_obj_set_pos(kb, 4, 46);
    style_pipboy_keyboard(kb, ta_phone);
#else
    lv_obj_t *ta_phone = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_phone, true);
    lv_textarea_set_placeholder_text(ta_phone, "Recipient (e.g. +905551234567)");
    lv_obj_set_size(ta_phone, SCREEN_WIDTH - 40, 42);
    lv_obj_align(ta_phone, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 35);
    style_pipboy_textarea(ta_phone);

    lv_obj_t *ta_msg = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_msg, false);
    lv_textarea_set_placeholder_text(ta_msg, "Message text...");
    lv_obj_set_size(ta_msg, SCREEN_WIDTH - 40, 60);
    lv_obj_align(ta_msg, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 82);
    style_pipboy_textarea(ta_msg);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_phone);
    lv_obj_set_size(kb, SCREEN_WIDTH - 20, 240);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -45);
    style_pipboy_keyboard(kb, ta_phone);
#endif

    auto ta_focus_cb = [](lv_event_t *e) {
        lv_obj_t *ta = (lv_obj_t*)lv_event_get_target(e);
        lv_obj_t *k = (lv_obj_t*)lv_event_get_user_data(e);
        if (k && ta) { lv_keyboard_set_textarea(k, ta); }
    };
    lv_obj_add_event_cb(ta_phone, ta_focus_cb, LV_EVENT_FOCUSED, kb);
    lv_obj_add_event_cb(ta_msg, ta_focus_cb, LV_EVENT_FOCUSED, kb);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 58, 18);
    lv_obj_align(btn_cancel, LV_ALIGN_TOP_RIGHT, -66, 1);
    lv_obj_set_style_pad_all(btn_cancel, 0, 0);
    tembed_style_focus(btn_cancel);
#else
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 170, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, D, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t *e) {
        (void)e; haptic_click(); close_builder_modal();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l_c = lv_label_create(btn_cancel);
    lv_label_set_text(l_c, "CANCEL");
    lv_obj_set_style_text_color(l_c, D, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(l_c, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_c);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 60, 18);
    lv_obj_align(btn_gen, LV_ALIGN_TOP_RIGHT, -4, 1);
    lv_obj_set_style_pad_all(btn_gen, 0, 0);
    tembed_style_focus(btn_gen);
#else
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 170, 36);
    lv_obj_align(btn_gen, LV_ALIGN_BOTTOM_RIGHT, -15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_gen, BG, 0);
    lv_obj_set_style_border_color(btn_gen, G, 0);
    lv_obj_set_style_border_width(btn_gen, 1, 0);
    lv_obj_set_style_radius(btn_gen, 0, 0);

    struct SMSContext { lv_obj_t *p; lv_obj_t *m; };
    SMSContext *ctx = new SMSContext{ ta_phone, ta_msg };

    lv_obj_add_event_cb(btn_gen, [](lv_event_t *e) {
        haptic_click();
        SMSContext *c = (SMSContext*)lv_event_get_user_data(e);
        const char* phone = c->p ? lv_textarea_get_text(c->p) : "";
        const char* msg = c->m ? lv_textarea_get_text(c->m) : "";

        String sms_str = "SMSTO:" + String(phone) + ":" + String(msg);
        delete c;
        current_text = sms_str;
        close_builder_modal();
        show_qr_view();
    }, LV_EVENT_CLICKED, ctx);

    lv_obj_t *l_g = lv_label_create(btn_gen);
    lv_label_set_text(l_g, "GENERATE");
    lv_obj_set_style_text_color(l_g, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(l_g, "GEN");
    lv_obj_set_style_text_font(l_g, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_g);
#ifdef ARDUINO_T_EMBED_CC1101
    qr_kb_step_attach(kb, ta_phone, ta_msg, nullptr, 2, btn_gen, btn_cancel);
#endif
}

static void show_tel_builder(void) {
    lv_obj_t *mod = create_base_modal("[ PHONE CALL BUILDER ]");

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *ta_phone = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_phone, true);
    lv_textarea_set_placeholder_text(ta_phone, "Phone Number");
    lv_obj_set_size(ta_phone, 312, 22);
    lv_obj_set_pos(ta_phone, 4, 22);
    style_pipboy_textarea(ta_phone);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_phone);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
    lv_obj_set_size(kb, 312, 108);
    lv_obj_set_pos(kb, 4, 46);
    style_pipboy_keyboard(kb, ta_phone);
#else
    lv_obj_t *ta_phone = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_phone, true);
    lv_textarea_set_placeholder_text(ta_phone, "Phone Number (e.g. +90555...)");
    lv_obj_set_size(ta_phone, SCREEN_WIDTH - 40, 48);
    lv_obj_align(ta_phone, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 50);
    style_pipboy_textarea(ta_phone);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_phone);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
    lv_obj_set_size(kb, SCREEN_WIDTH - 20, 240);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -45);
    style_pipboy_keyboard(kb, ta_phone);
#endif

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 58, 18);
    lv_obj_align(btn_cancel, LV_ALIGN_TOP_RIGHT, -66, 1);
    lv_obj_set_style_pad_all(btn_cancel, 0, 0);
    tembed_style_focus(btn_cancel);
#else
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 170, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, D, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t *e) {
        (void)e; haptic_click(); close_builder_modal();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l_c = lv_label_create(btn_cancel);
    lv_label_set_text(l_c, "CANCEL");
    lv_obj_set_style_text_color(l_c, D, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(l_c, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_c);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 60, 18);
    lv_obj_align(btn_gen, LV_ALIGN_TOP_RIGHT, -4, 1);
    lv_obj_set_style_pad_all(btn_gen, 0, 0);
    tembed_style_focus(btn_gen);
#else
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 170, 36);
    lv_obj_align(btn_gen, LV_ALIGN_BOTTOM_RIGHT, -15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_gen, BG, 0);
    lv_obj_set_style_border_color(btn_gen, G, 0);
    lv_obj_set_style_border_width(btn_gen, 1, 0);
    lv_obj_set_style_radius(btn_gen, 0, 0);

    lv_obj_add_event_cb(btn_gen, [](lv_event_t *e) {
        haptic_click();
        lv_obj_t *ta = (lv_obj_t*)lv_event_get_user_data(e);
        const char* phone = ta ? lv_textarea_get_text(ta) : "";
        String tel_str = "tel:" + String(phone);
        current_text = tel_str;
        close_builder_modal();
        show_qr_view();
    }, LV_EVENT_CLICKED, ta_phone);

    lv_obj_t *l_g = lv_label_create(btn_gen);
    lv_label_set_text(l_g, "GENERATE");
    lv_obj_set_style_text_color(l_g, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(l_g, "GEN");
    lv_obj_set_style_text_font(l_g, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_g);
#ifdef ARDUINO_T_EMBED_CC1101
    qr_kb_step_attach(kb, ta_phone, nullptr, nullptr, 1, btn_gen, btn_cancel);
#endif
}

static void show_geo_builder(void) {
    lv_obj_t *mod = create_base_modal("[ GEO LOCATION BUILDER ]");

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *ta_lat = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_lat, true);
    lv_textarea_set_placeholder_text(ta_lat, "Lat");
    lv_obj_set_size(ta_lat, 120, 22);
    lv_obj_set_pos(ta_lat, 4, 22);
    style_pipboy_textarea(ta_lat);

    lv_obj_t *ta_lon = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_lon, true);
    lv_textarea_set_placeholder_text(ta_lon, "Lon");
    lv_obj_set_size(ta_lon, 120, 22);
    lv_obj_set_pos(ta_lon, 128, 22);
    style_pipboy_textarea(ta_lon);

    lv_obj_t *btn_gps = lv_button_create(mod);
    lv_obj_set_size(btn_gps, 64, 22);
    lv_obj_set_pos(btn_gps, 252, 22);
    lv_obj_set_style_bg_color(btn_gps, BG, 0);
    lv_obj_set_style_border_color(btn_gps, G, 0);
    lv_obj_set_style_border_width(btn_gps, 1, 0);
    lv_obj_set_style_radius(btn_gps, 0, 0);
    tembed_style_focus(btn_gps);
#else
    lv_obj_t *ta_lat = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_lat, true);
    lv_textarea_set_placeholder_text(ta_lat, "Latitude (e.g. 41.0082)");
    lv_obj_set_size(ta_lat, SCREEN_WIDTH - 40, 42);
    lv_obj_align(ta_lat, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 35);
    style_pipboy_textarea(ta_lat);

    lv_obj_t *ta_lon = lv_textarea_create(mod);
    lv_textarea_set_one_line(ta_lon, true);
    lv_textarea_set_placeholder_text(ta_lon, "Longitude (e.g. 28.9784)");
    lv_obj_set_size(ta_lon, SCREEN_WIDTH - 40, 42);
    lv_obj_align(ta_lon, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 82);
    style_pipboy_textarea(ta_lon);

    lv_obj_t *btn_gps = lv_button_create(mod);
    lv_obj_set_size(btn_gps, SCREEN_WIDTH - 40, 32);
    lv_obj_align(btn_gps, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 129);
    lv_obj_set_style_bg_color(btn_gps, BG, 0);
    lv_obj_set_style_border_color(btn_gps, G, 0);
    lv_obj_set_style_border_width(btn_gps, 1, 0);
    lv_obj_set_style_radius(btn_gps, 0, 0);
#endif

    struct GeoContext { lv_obj_t *lat; lv_obj_t *lon; };
    GeoContext *ctx = new GeoContext{ ta_lat, ta_lon };

    lv_obj_add_event_cb(btn_gps, [](lv_event_t *e) {
        haptic_click();
        GeoContext *c = (GeoContext*)lv_event_get_user_data(e);
        if (instance.gps.location.isValid()) {
            char buf[32];
            snprintf(buf, sizeof(buf), "%.6f", instance.gps.location.lat());
            if (c->lat) lv_textarea_set_text(c->lat, buf);
            snprintf(buf, sizeof(buf), "%.6f", instance.gps.location.lng());
            if (c->lon) lv_textarea_set_text(c->lon, buf);
        } else {
            haptic_buzz();
        }
    }, LV_EVENT_CLICKED, ctx);

    lv_obj_t *l_gps = lv_label_create(btn_gps);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(l_gps, "GPS");
    lv_obj_set_style_text_font(l_gps, &tembed_font_bold_12, 0);
#else
    lv_label_set_text(l_gps, instance.gps.location.isValid() ? "USE CURRENT GPS COORDS" : "USE GPS (NO 3D FIX)");
#endif
    lv_obj_set_style_text_color(l_gps, G, 0);
    lv_obj_center(l_gps);

    lv_obj_t *kb = lv_keyboard_create(mod);
    lv_keyboard_set_textarea(kb, ta_lat);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(kb, 312, 108);
    lv_obj_set_pos(kb, 4, 46);
    style_pipboy_keyboard(kb, ta_lat);
#else
    lv_obj_set_size(kb, SCREEN_WIDTH - 20, 230);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -45);
    style_pipboy_keyboard(kb, ta_lat);
#endif

    auto ta_focus_cb = [](lv_event_t *e) {
        lv_obj_t *ta = (lv_obj_t*)lv_event_get_target(e);
        lv_obj_t *k = (lv_obj_t*)lv_event_get_user_data(e);
        if (k && ta) { lv_keyboard_set_textarea(k, ta); }
    };
    lv_obj_add_event_cb(ta_lat, ta_focus_cb, LV_EVENT_FOCUSED, kb);
    lv_obj_add_event_cb(ta_lon, ta_focus_cb, LV_EVENT_FOCUSED, kb);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 58, 18);
    lv_obj_align(btn_cancel, LV_ALIGN_TOP_RIGHT, -66, 1);
    lv_obj_set_style_pad_all(btn_cancel, 0, 0);
    tembed_style_focus(btn_cancel);
#else
    lv_obj_t *btn_cancel = lv_button_create(mod);
    lv_obj_set_size(btn_cancel, 170, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_LEFT, 15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, D, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t *e) {
        (void)e; haptic_click(); close_builder_modal();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l_c = lv_label_create(btn_cancel);
    lv_label_set_text(l_c, "CANCEL");
    lv_obj_set_style_text_color(l_c, D, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(l_c, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_c);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 60, 18);
    lv_obj_align(btn_gen, LV_ALIGN_TOP_RIGHT, -4, 1);
    lv_obj_set_style_pad_all(btn_gen, 0, 0);
    tembed_style_focus(btn_gen);
#else
    lv_obj_t *btn_gen = lv_button_create(mod);
    lv_obj_set_size(btn_gen, 170, 36);
    lv_obj_align(btn_gen, LV_ALIGN_BOTTOM_RIGHT, -15, -SAFE_BOTTOM);
#endif
    lv_obj_set_style_bg_color(btn_gen, BG, 0);
    lv_obj_set_style_border_color(btn_gen, G, 0);
    lv_obj_set_style_border_width(btn_gen, 1, 0);
    lv_obj_set_style_radius(btn_gen, 0, 0);

    lv_obj_add_event_cb(btn_gen, [](lv_event_t *e) {
        haptic_click();
        GeoContext *c = (GeoContext*)lv_event_get_user_data(e);
        const char* lat = c->lat ? lv_textarea_get_text(c->lat) : "";
        const char* lon = c->lon ? lv_textarea_get_text(c->lon) : "";

        String geo_str = "geo:" + String(lat) + "," + String(lon);
        delete c;
        current_text = geo_str;
        close_builder_modal();
        show_qr_view();
    }, LV_EVENT_CLICKED, ctx);

    lv_obj_t *l_g = lv_label_create(btn_gen);
    lv_label_set_text(l_g, "GENERATE");
    lv_obj_set_style_text_color(l_g, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(l_g, "GEN");
    lv_obj_set_style_text_font(l_g, &tembed_font_bold_12, 0);
#endif
    lv_obj_center(l_g);
#ifdef ARDUINO_T_EMBED_CC1101
    qr_kb_step_attach(kb, ta_lat, ta_lon, nullptr, 2, btn_gen, btn_cancel);
#endif
}

static void show_input_view(void) {
    if (view_qr) { lv_obj_delete(view_qr); view_qr = nullptr; }
    if (view_history) { lv_obj_delete(view_history); view_history = nullptr; }
    close_builder_modal();
    if (view_input) return;

    Preferences prefs;
    prefs.begin("settings", true);
    uint8_t restore_val = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();
    instance.setBrightness(restore_val);

    view_input = lv_obj_create(scr);
    lv_obj_remove_style_all(view_input);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(view_input, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(view_input, 0, 0);
    lv_obj_clear_flag(view_input, LV_OBJ_FLAG_SCROLLABLE);

    tembed_make_topbar(view_input, "[ QR GEN ]");

    lv_obj_t *preset_row = lv_obj_create(view_input);
    lv_obj_remove_style_all(preset_row);
    lv_obj_set_size(preset_row, 312, 20);
    lv_obj_set_pos(preset_row, 4, 21);
    lv_obj_set_flex_flow(preset_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(preset_row, 3, 0);
    lv_obj_set_scroll_dir(preset_row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(preset_row, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *b_gen = tembed_make_btn(preset_row, 46, 18, "GEN", [](lv_event_t *e){
        (void)e; haptic_click();
        if (ta_input) {
            current_text = lv_textarea_get_text(ta_input);
            if (current_text.length() > 0) show_qr_view();
        }
    });
    tembed_make_btn(preset_row, 54, 18, "VCARD", [](lv_event_t *e){ (void)e; haptic_click(); show_vcard_builder(); });
    tembed_make_btn(preset_row, 44, 18, "WIFI", [](lv_event_t *e){ (void)e; haptic_click(); show_wifi_builder(); });
    tembed_make_btn(preset_row, 42, 18, "SMS", [](lv_event_t *e){ (void)e; haptic_click(); show_sms_builder(); });
    tembed_make_btn(preset_row, 46, 18, "CALL", [](lv_event_t *e){ (void)e; haptic_click(); show_tel_builder(); });
    tembed_make_btn(preset_row, 44, 18, "GEO", [](lv_event_t *e){ (void)e; haptic_click(); show_geo_builder(); });
    tembed_make_btn(preset_row, 52, 18, "SAVED", [](lv_event_t *e){
        (void)e; haptic_click();
        if (ta_input) current_text = lv_textarea_get_text(ta_input);
        show_history_view();
    });
    tembed_make_btn(preset_row, 42, 18, "CLR", [](lv_event_t *e){
        (void)e; haptic_click();
        if (ta_input) lv_textarea_set_text(ta_input, "");
    });

    ta_input = lv_textarea_create(view_input);
    lv_textarea_set_one_line(ta_input, true);
    lv_textarea_set_placeholder_text(ta_input, "Text / URL...");
    lv_obj_set_size(ta_input, 312, 22);
    lv_obj_set_pos(ta_input, 4, 43);
    lv_textarea_set_text(ta_input, current_text.c_str());
    style_pipboy_textarea(ta_input);

    kb_input = lv_keyboard_create(view_input);
    lv_keyboard_set_textarea(kb_input, ta_input);
    lv_obj_set_size(kb_input, 312, 90);
    lv_obj_set_pos(kb_input, 4, 67);
    style_pipboy_keyboard(kb_input, ta_input);

    lv_obj_add_event_cb(kb_input, [](lv_event_t *e) {
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY) {
            haptic_click();
            if (ta_input) {
                current_text = lv_textarea_get_text(ta_input);
                if (current_text.length() > 0) show_qr_view();
            }
        } else if (code == LV_EVENT_CANCEL) {
            haptic_click();
            app_manager_back();
        }
    }, LV_EVENT_ALL, nullptr);

    tembed_focus_keyboard(kb_input, false);
#else
    lv_obj_set_size(view_input, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, SCREEN_HEIGHT - SAFE_TOP - SAFE_BOTTOM);
    lv_obj_set_pos(view_input, SAFE_LEFT, SAFE_TOP);
    lv_obj_clear_flag(view_input, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(view_input);
    lv_label_set_text(title, "[ QR GENERATOR ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    ta_input = lv_textarea_create(view_input);
    lv_textarea_set_one_line(ta_input, false);
    lv_textarea_set_placeholder_text(ta_input, "Enter custom text or choose preset...");
    lv_obj_set_size(ta_input, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 58);
    lv_obj_align(ta_input, LV_ALIGN_TOP_MID, 0, 24);
    lv_textarea_set_text(ta_input, current_text.c_str());
    style_pipboy_textarea(ta_input);

    auto make_preset_btn = [](lv_obj_t *par, int x, int y, int w, int h, const char *txt, lv_event_cb_t cb) {
        lv_obj_t *btn = lv_button_create(par);
        lv_obj_set_size(btn, w, h);
        lv_obj_set_pos(btn, x, y);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_border_color(btn, G, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 0, 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *l = lv_label_create(btn);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_color(l, G, 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
        lv_obj_center(l);
        return btn;
    };

    int btn_w = 86;
    int btn_h = 28;
    int gap = 5;
    int y_row1 = 86;
    int y_row2 = 118;

    make_preset_btn(view_input, 0, y_row1, btn_w, btn_h, "VCARD", [](lv_event_t *e){ (void)e; haptic_click(); show_vcard_builder(); });
    make_preset_btn(view_input, btn_w + gap, y_row1, btn_w, btn_h, "WIFI", [](lv_event_t *e){ (void)e; haptic_click(); show_wifi_builder(); });
    make_preset_btn(view_input, 2 * (btn_w + gap), y_row1, btn_w, btn_h, "SMS", [](lv_event_t *e){ (void)e; haptic_click(); show_sms_builder(); });
    make_preset_btn(view_input, 3 * (btn_w + gap), y_row1, btn_w, btn_h, "CALL", [](lv_event_t *e){ (void)e; haptic_click(); show_tel_builder(); });

    make_preset_btn(view_input, 0, y_row2, btn_w, btn_h, "GEO/MAP", [](lv_event_t *e){ (void)e; haptic_click(); show_geo_builder(); });
    make_preset_btn(view_input, btn_w + gap, y_row2, btn_w, btn_h, "HTTPS://", [](lv_event_t *e){
        (void)e; haptic_click();
        if (!ta_input) return;
        const char* txt = lv_textarea_get_text(ta_input);
        if (txt && strncmp(txt, "https://", 8) != 0 && strncmp(txt, "http://", 7) != 0) {
            String new_txt = "https://" + String(txt);
            lv_textarea_set_text(ta_input, new_txt.c_str());
        }
    });
    make_preset_btn(view_input, 2 * (btn_w + gap), y_row2, btn_w, btn_h, "SAVED", [](lv_event_t *e){
        (void)e; haptic_click();
        if (ta_input) current_text = lv_textarea_get_text(ta_input);
        show_history_view();
    });
    make_preset_btn(view_input, 3 * (btn_w + gap), y_row2, btn_w, btn_h, "CLEAR", [](lv_event_t *e){
        (void)e; haptic_click();
        if (ta_input) lv_textarea_set_text(ta_input, "");
    });

    kb_input = lv_keyboard_create(view_input);
    lv_keyboard_set_textarea(kb_input, ta_input);
    lv_obj_set_size(kb_input, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 255);
    lv_obj_align(kb_input, LV_ALIGN_BOTTOM_MID, 0, 0);
    style_pipboy_keyboard(kb_input, ta_input);

    lv_obj_add_event_cb(kb_input, [](lv_event_t *e) {
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY) {
            haptic_click();
            if (ta_input) {
                current_text = lv_textarea_get_text(ta_input);
                if (current_text.length() > 0) {
                    show_qr_view();
                }
            }
        } else if (code == LV_EVENT_CANCEL) {
            haptic_click();
            app_manager_back();
        }
    }, LV_EVENT_ALL, nullptr);
#endif
}

static void toggle_fullscreen_qr(void) {
    if (!view_qr || !qr_container || !qr_code_obj) return;
    fullscreen_qr = !fullscreen_qr;
    haptic_click();

    if (fullscreen_qr) {
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_size(qr_container, 156, 156);
        lv_obj_align(qr_container, LV_ALIGN_CENTER, 0, 0);
        lv_qrcode_set_size(qr_code_obj, 144);
        lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());
        if (lbl_status) lv_label_set_text(lbl_status, "FULLSCREEN");
#else
        lv_obj_set_size(qr_container, 320, 320);
        lv_obj_align(qr_container, LV_ALIGN_CENTER, 0, 0);
        lv_qrcode_set_size(qr_code_obj, 300);
        lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());
        if (lbl_status) lv_label_set_text(lbl_status, "[ FULLSCREEN - TAP TO EXIT ]");
#endif
    } else {
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_size(qr_container, 140, 140);
        lv_obj_set_pos(qr_container, 6, 24);
        lv_qrcode_set_size(qr_code_obj, 124);
        lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());
        if (lbl_status) lv_label_set_text(lbl_status, "QR READY");
#else
        lv_obj_set_size(qr_container, 230, 230);
        lv_obj_align(qr_container, LV_ALIGN_CENTER, 0, -25);
        lv_qrcode_set_size(qr_code_obj, 200);
        lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());
        if (lbl_status) lv_label_set_text(lbl_status, "QR READY - TAP TO ENLARGE");
#endif
    }
}

static void show_qr_view(void) {
    if (view_input) { lv_obj_delete(view_input); view_input = nullptr; }
    if (view_history) { lv_obj_delete(view_history); view_history = nullptr; }
    close_builder_modal();
    if (view_qr) return;

    fullscreen_qr = false;
    instance.setBrightness(255);

    view_qr = lv_obj_create(scr);
    lv_obj_remove_style_all(view_qr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(view_qr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(view_qr, 0, 0);
    lv_obj_clear_flag(view_qr, LV_OBJ_FLAG_SCROLLABLE);

    tembed_make_topbar(view_qr, "[ QR TX ]", &lbl_status);
    if (lbl_status) lv_label_set_text(lbl_status, "QR READY");

    qr_container = lv_obj_create(view_qr);
    lv_obj_remove_style_all(qr_container);
    lv_obj_set_size(qr_container, 140, 140);
    lv_obj_set_pos(qr_container, 6, 24);
    lv_obj_set_style_bg_color(qr_container, high_contrast_mode ? lv_color_hex(0xFFFFFF) : BG, 0);
    lv_obj_set_style_bg_opa(qr_container, LV_OPA_COVER, 0);

    qr_code_obj = lv_qrcode_create(qr_container);
    lv_qrcode_set_size(qr_code_obj, 124);
    lv_obj_center(qr_code_obj);
    if (high_contrast_mode) {
        lv_qrcode_set_dark_color(qr_code_obj, lv_color_hex(0x000000));
        lv_qrcode_set_light_color(qr_code_obj, lv_color_hex(0xFFFFFF));
    } else {
        lv_qrcode_set_dark_color(qr_code_obj, G);
        lv_qrcode_set_light_color(qr_code_obj, BG);
    }
    lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());

    lv_obj_t *acts = lv_obj_create(view_qr);
    lv_obj_remove_style_all(acts);
    lv_obj_set_size(acts, 160, 140);
    lv_obj_set_pos(acts, 154, 24);
    lv_obj_set_flex_flow(acts, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(acts, 2, 0);
    lv_obj_set_style_pad_row(acts, 6, 0);
    lv_obj_set_style_pad_column(acts, 6, 0);
    lv_obj_clear_flag(acts, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *b_edit = tembed_make_btn(acts, 74, 28, "EDIT", [](lv_event_t *e){
        (void)e; haptic_click(); show_input_view();
    });
    tembed_make_btn(acts, 74, 28, "SAVE", [](lv_event_t *e){
        (void)e; haptic_click(); show_save_modal();
    });
    tembed_make_btn(acts, 74, 28, "NFC", [](lv_event_t *e){
        (void)e; haptic_click();
        if (current_text.length() == 0) return;
        nfc_svc_request_stop();
        delay(50);
        nfc_svc_add_ndef_tag("QR_Share", current_text.c_str());
        int cnt = nfc_svc_saved_count();
        int target_idx = -1;
        for (int i = 0; i < cnt; i++) {
            if (strcmp(nfc_svc_tag_name(i), "QR_Share") == 0) { target_idx = i; break; }
        }
        if (target_idx != -1) { nfc_svc_set_selected(target_idx); nfc_svc_request_emulate(); }
        nfc_app_set_initial_tab(2);
        app_manager_show(APP_NFC);
    });
    tembed_make_btn(acts, 74, 28, "C / T", [](lv_event_t *e){
        (void)e; haptic_click();
        high_contrast_mode = !high_contrast_mode;
        if (qr_code_obj) {
            if (high_contrast_mode) {
                lv_qrcode_set_dark_color(qr_code_obj, lv_color_hex(0x000000));
                lv_qrcode_set_light_color(qr_code_obj, lv_color_hex(0xFFFFFF));
            } else {
                lv_qrcode_set_dark_color(qr_code_obj, G);
                lv_qrcode_set_light_color(qr_code_obj, BG);
            }
            lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());
        }
    });
    tembed_make_btn(acts, 74, 28, "FULL", [](lv_event_t *e){
        (void)e; toggle_fullscreen_qr();
    });
    tembed_make_btn(acts, 74, 28, "BACK", [](lv_event_t *e){
        (void)e; haptic_click(); app_manager_back();
    });

    tembed_focus_obj(b_edit);
#else
    lv_obj_set_size(view_qr, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, SCREEN_HEIGHT - SAFE_TOP - SAFE_BOTTOM);
    lv_obj_set_pos(view_qr, SAFE_LEFT, SAFE_TOP);
    lv_obj_clear_flag(view_qr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(view_qr);
    lv_label_set_text(title, "[ QR TRANSMITTER ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    qr_container = lv_obj_create(view_qr);
    lv_obj_remove_style_all(qr_container);
    lv_obj_set_size(qr_container, 230, 230);
    lv_obj_align(qr_container, LV_ALIGN_CENTER, 0, -25);
    lv_obj_add_flag(qr_container, LV_OBJ_FLAG_CLICKABLE);

    create_bracket(qr_container, 0, 0, 20, 20, LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_LEFT);
    create_bracket(qr_container, 210, 0, 20, 20, LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_RIGHT);
    create_bracket(qr_container, 0, 210, 20, 20, LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_LEFT);
    create_bracket(qr_container, 210, 210, 20, 20, LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_RIGHT);

    qr_code_obj = lv_qrcode_create(qr_container);
    lv_qrcode_set_size(qr_code_obj, 200);
    lv_obj_center(qr_code_obj);

    if (high_contrast_mode) {
        lv_qrcode_set_dark_color(qr_code_obj, lv_color_hex(0x000000));
        lv_qrcode_set_light_color(qr_code_obj, lv_color_hex(0xFFFFFF));
    } else {
        lv_qrcode_set_dark_color(qr_code_obj, G);
        lv_qrcode_set_light_color(qr_code_obj, BG);
    }
    lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());

    lv_obj_add_event_cb(qr_container, [](lv_event_t *e) {
        (void)e;
        toggle_fullscreen_qr();
    }, LV_EVENT_CLICKED, nullptr);

    lbl_status = lv_label_create(view_qr);
    lv_label_set_text(lbl_status, "QR READY - TAP TO ENLARGE");
    lv_obj_set_style_text_color(lbl_status, D, 0);
    lv_obj_set_style_text_font(lbl_status, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_status, LV_ALIGN_CENTER, 0, 110);

    int btn_w = 85;
    int btn_h = 36;
    int gap = 6;
    int y_btn = 370 - btn_h;

    auto make_action_btn = [](lv_obj_t *par, int x, int y, int w, int h, const char *txt, lv_event_cb_t cb) {
        lv_obj_t *btn = lv_button_create(par);
        lv_obj_set_size(btn, w, h);
        lv_obj_set_pos(btn, x, y);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_border_color(btn, G, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 0, 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *l = lv_label_create(btn);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_color(l, G, 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_center(l);
        return btn;
    };

    make_action_btn(view_qr, 0, y_btn, btn_w, btn_h, "EDIT", [](lv_event_t *e) {
        (void)e; haptic_click(); show_input_view();
    });
    make_action_btn(view_qr, btn_w + gap, y_btn, btn_w, btn_h, "SAVE", [](lv_event_t *e) {
        (void)e; haptic_click(); show_save_modal();
    });
    make_action_btn(view_qr, 2 * (btn_w + gap), y_btn, btn_w, btn_h, "NFC", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (current_text.length() == 0) return;

        nfc_svc_request_stop();
        delay(50);
        nfc_svc_add_ndef_tag("QR_Share", current_text.c_str());

        int cnt = nfc_svc_saved_count();
        int target_idx = -1;
        for (int i = 0; i < cnt; i++) {
            if (strcmp(nfc_svc_tag_name(i), "QR_Share") == 0) {
                target_idx = i;
                break;
            }
        }
        if (target_idx != -1) {
            nfc_svc_set_selected(target_idx);
            nfc_svc_request_emulate();
        }
        nfc_app_set_initial_tab(2);
        app_manager_show(APP_NFC);
    });
    make_action_btn(view_qr, 3 * (btn_w + gap), y_btn, btn_w, btn_h, "C / T", [](lv_event_t *e) {
        (void)e; haptic_click();
        high_contrast_mode = !high_contrast_mode;
        if (qr_code_obj) {
            if (high_contrast_mode) {
                lv_qrcode_set_dark_color(qr_code_obj, lv_color_hex(0x000000));
                lv_qrcode_set_light_color(qr_code_obj, lv_color_hex(0xFFFFFF));
            } else {
                lv_qrcode_set_dark_color(qr_code_obj, G);
                lv_qrcode_set_light_color(qr_code_obj, BG);
            }
            lv_qrcode_update(qr_code_obj, current_text.c_str(), current_text.length());
        }
    });
#endif
}

static void show_history_view(void) {
    if (view_input) { lv_obj_delete(view_input); view_input = nullptr; }
    if (view_qr) { lv_obj_delete(view_qr); view_qr = nullptr; }
    close_builder_modal();
    if (view_history) return;

    Preferences prefs;
    prefs.begin("settings", true);
    uint8_t restore_val = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();
    instance.setBrightness(restore_val);

    view_history = lv_obj_create(scr);
    lv_obj_remove_style_all(view_history);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(view_history, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(view_history, 0, 0);
    lv_obj_clear_flag(view_history, LV_OBJ_FLAG_SCROLLABLE);

    tembed_make_topbar(view_history, "[ SAVED QR ]");

    list_history = lv_list_create(view_history);
    lv_obj_set_size(list_history, 312, 114);
    lv_obj_set_pos(list_history, 4, 24);
#else
    lv_obj_set_size(view_history, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, SCREEN_HEIGHT - SAFE_TOP - SAFE_BOTTOM);
    lv_obj_set_pos(view_history, SAFE_LEFT, SAFE_TOP);
    lv_obj_clear_flag(view_history, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(view_history);
    lv_label_set_text(title, "[ SAVED QR CODES ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    list_history = lv_list_create(view_history);
    lv_obj_set_size(list_history, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 300);
    lv_obj_set_pos(list_history, 0, 25);
#endif
    lv_obj_set_style_bg_color(list_history, BG, 0);
    lv_obj_set_style_border_color(list_history, D, 0);
    lv_obj_set_style_border_width(list_history, 1, 0);

    bool sd_ok = false;
    if (SD.cardType() != CARD_NONE) {
        if (!SD.exists("/qr")) {
            SD.mkdir("/qr");
        }
        File dir = SD.open("/qr");
        if (dir && dir.isDirectory()) {
            sd_ok = true;
            File file = dir.openNextFile();
            int count = 0;
            while (file) {
                if (!file.isDirectory()) {
                    const char* fname = file.name();
                    const char* slash = strrchr(fname, '/');
                    const char* displayName = slash ? slash + 1 : fname;

                    if (displayName[0] != '.' && displayName[0] != '\0') {
                        char full_path[96];
                        snprintf(full_path, sizeof(full_path), "/qr/%s", displayName);
                        String preview = "";
                        File f_read = SD.open(full_path, FILE_READ);
                        if (f_read) {
                            while (f_read.available() && preview.length() < 24) {
                                char c = (char)f_read.read();
                                if (c == '\n' || c == '\r') c = ' ';
                                preview += c;
                            }
                            f_read.close();
                        }

                        char item_text[96];
                        snprintf(item_text, sizeof(item_text), "%s: %s", displayName, preview.c_str());

                        lv_obj_t *btn = lv_list_add_button(list_history, LV_SYMBOL_FILE, item_text);
                        lv_obj_set_style_bg_color(btn, BG, 0);
                        lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
                        lv_obj_set_height(btn, 26);
                        lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &tembed_font_bold_12, 0);
                        tembed_style_focus(btn);
#else
                        lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_14, 0);
#endif

                        char *fn_copy = strdup(displayName);
                        lv_obj_add_event_cb(btn, [](lv_event_t *e) {
                            char *fn = (char*)lv_event_get_user_data(e);
                            if (!fn) return;
                            haptic_click();
                            char p[96]; snprintf(p, sizeof(p), "/qr/%s", fn);
                            File f = SD.open(p, FILE_READ);
                            if (f) {
                                String s = "";
                                while (f.available()) { s += (char)f.read(); }
                                f.close();
                                current_text = s;
                                show_qr_view();
                            }
                        }, LV_EVENT_CLICKED, fn_copy);

                        count++;
                    }
                }
                file = dir.openNextFile();
            }
            dir.close();

            if (count == 0) {
                lv_list_add_text(list_history, "No saved codes found");
            }
        }
    }

    if (!sd_ok) {
        lv_list_add_text(list_history, "SD card not available");
    }

    lv_obj_t *btn_back = lv_button_create(view_history);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(btn_back, 312, 24);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_MID, 0, -4);
    tembed_style_focus(btn_back);
#else
    lv_obj_set_size(btn_back, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 36);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_MID, 0, 0);
#endif
    lv_obj_set_style_bg_color(btn_back, BG, 0);
    lv_obj_set_style_border_color(btn_back, G, 0);
    lv_obj_set_style_border_width(btn_back, 1, 0);
    lv_obj_set_style_radius(btn_back, 0, 0);
    lv_obj_add_event_cb(btn_back, [](lv_event_t *e) {
        (void)e; haptic_click(); show_input_view();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_back = lv_label_create(btn_back);
    lv_label_set_text(lbl_back, "BACK");
    lv_obj_set_style_text_color(lbl_back, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(lbl_back, &tembed_font_bold_12, 0);
    lv_obj_center(lbl_back);
    tembed_focus_obj(btn_back);
#else
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_back);
#endif
}

void qr_app_create(lv_obj_t *parent) {
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

    show_input_view();
}

void qr_app_destroy(void) {
    Preferences prefs;
    prefs.begin("settings", true);
    uint8_t restore_val = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();
    instance.setBrightness(restore_val);

    close_builder_modal();
    if (view_input)   { lv_obj_delete(view_input);   view_input   = nullptr; }
    if (view_qr)      { lv_obj_delete(view_qr);      view_qr      = nullptr; }
    if (view_history) { lv_obj_delete(view_history); view_history = nullptr; }

    ta_input = nullptr;
    kb_input = nullptr;
    qr_container = nullptr;
    qr_code_obj = nullptr;
    lbl_status = nullptr;
    list_history = nullptr;
    scr = nullptr;
}
