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

// Colors matching the Pip-Boy aesthetic
#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)

static lv_obj_t *scr = nullptr;
static lv_obj_t *view_input = nullptr;
static lv_obj_t *view_qr = nullptr;
static lv_obj_t *view_history = nullptr;

// Input view elements
static lv_obj_t *ta_input = nullptr;
static lv_obj_t *kb_input = nullptr;

// QR view elements
static lv_obj_t *qr_container = nullptr;
static lv_obj_t *qr_code_obj = nullptr;
static lv_obj_t *lbl_status = nullptr;
static bool high_contrast_mode = false;
static String current_text = "";

// History view elements
static lv_obj_t *list_history = nullptr;

// Forward declarations
static void show_input_view(void);
static void show_qr_view(void);
static void show_history_view(void);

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

static void style_keyboard_pipboy(lv_obj_t *kb, lv_obj_t *ta) {
    lv_obj_set_style_bg_color(ta, BG, 0);
    lv_obj_set_style_border_color(ta, G, 0);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_text_color(ta, G, 0);
    lv_obj_set_style_radius(ta, 4, 0);
    lv_obj_set_style_text_font(ta, &lv_font_montserrat_16, 0);

    lv_obj_set_style_bg_color(kb, BG, 0);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(kb, BG, LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, D, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, G, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 4, LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_14, LV_PART_ITEMS);
}

static void https_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (!ta_input) return;
    const char* txt = lv_textarea_get_text(ta_input);
    if (txt && strncmp(txt, "https://", 8) != 0 && strncmp(txt, "http://", 7) != 0) {
        String new_txt = "https://" + String(txt);
        lv_textarea_set_text(ta_input, new_txt.c_str());
    }
}

static void wifi_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (!ta_input) return;
    lv_textarea_set_text(ta_input, "WIFI:S:SSID;T:WPA;P:PASSWORD;;");
    lv_textarea_set_cursor_pos(ta_input, 7);
}

static void clear_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (ta_input) {
        lv_textarea_set_text(ta_input, "");
    }
}

static void save_qr_to_sd(void) {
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
    int idx = 0;
    char path[32];
    while (idx < 1000) {
        snprintf(path, sizeof(path), "/qr/qr_%d.txt", idx);
        if (!SD.exists(path)) {
            break;
        }
        idx++;
    }
    File f = SD.open(path, FILE_WRITE);
    if (!f) {
        if (lbl_status) lv_label_set_text(lbl_status, "ERROR: WRITE FAILED");
        haptic_buzz();
        return;
    }
    f.print(current_text.c_str());
    f.close();
    if (lbl_status) {
        char msg[48];
        snprintf(msg, sizeof(msg), "SAVED AS qr_%d.txt", idx);
        lv_label_set_text(lbl_status, msg);
    }
    haptic_success();
}

static void show_input_view(void) {
    if (view_qr) { lv_obj_delete(view_qr); view_qr = nullptr; }
    if (view_history) { lv_obj_delete(view_history); view_history = nullptr; }
    if (view_input) return;

    // Restore brightness
    Preferences prefs;
    prefs.begin("settings", true);
    uint8_t restore_val = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();
    instance.setBrightness(restore_val);

    view_input = lv_obj_create(scr);
    lv_obj_remove_style_all(view_input);
    lv_obj_set_size(view_input, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, SCREEN_HEIGHT - SAFE_TOP - SAFE_BOTTOM);
    lv_obj_set_pos(view_input, SAFE_LEFT, SAFE_TOP);
    lv_obj_clear_flag(view_input, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(view_input);
    lv_label_set_text(title, "[ ENTER QR DATA ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    ta_input = lv_textarea_create(view_input);
    lv_textarea_set_one_line(ta_input, false);
    lv_obj_set_size(ta_input, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 70);
    lv_obj_align(ta_input, LV_ALIGN_TOP_MID, 0, 25);
    lv_textarea_set_text(ta_input, current_text.c_str());

    // Presets Row
    int btn_w = 85;
    int btn_h = 32;
    int gap = 6;
    int y_preset = 100;

    auto make_preset_btn = [](lv_obj_t *par, int x, int y, int w, int h, const char *txt, lv_event_cb_t cb) {
        lv_obj_t *btn = lv_button_create(par);
        lv_obj_set_size(btn, w, h);
        lv_obj_set_pos(btn, x, y);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_border_color(btn, G, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 4, 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *l = lv_label_create(btn);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_color(l, G, 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
        lv_obj_center(l);
        return btn;
    };

    make_preset_btn(view_input, 0, y_preset, btn_w, btn_h, "HTTPS://", https_btn_cb);
    make_preset_btn(view_input, btn_w + gap, y_preset, btn_w, btn_h, "WIFI", wifi_btn_cb);
    make_preset_btn(view_input, 2 * (btn_w + gap), y_preset, btn_w, btn_h, "CLEAR", clear_btn_cb);
    make_preset_btn(view_input, 3 * (btn_w + gap), y_preset, btn_w, btn_h, "SAVED", [](lv_event_t *e) {
        (void)e;
        haptic_click();
        if (ta_input) current_text = lv_textarea_get_text(ta_input);
        show_history_view();
    });

    // Keyboard
    kb_input = lv_keyboard_create(view_input);
    lv_keyboard_set_textarea(kb_input, ta_input);
    lv_obj_set_size(kb_input, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 220);
    lv_obj_align(kb_input, LV_ALIGN_BOTTOM_MID, 0, 0);
    style_keyboard_pipboy(kb_input, ta_input);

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
}

static void toggle_theme_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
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
}

static void save_btn_cb(lv_event_t *e) {
    (void)e;
    save_qr_to_sd();
}

static void nfc_share_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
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

    nfc_app_set_initial_tab(2); // index 2 is EMUL tab
    app_manager_show(APP_NFC);
}

static void show_qr_view(void) {
    if (view_input) { lv_obj_delete(view_input); view_input = nullptr; }
    if (view_history) { lv_obj_delete(view_history); view_history = nullptr; }
    if (view_qr) return;

    instance.setBrightness(255);

    view_qr = lv_obj_create(scr);
    lv_obj_remove_style_all(view_qr);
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

    lbl_status = lv_label_create(view_qr);
    lv_label_set_text(lbl_status, "QR CODE READY");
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
        lv_obj_set_style_radius(btn, 6, 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *l = lv_label_create(btn);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_color(l, G, 0);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_center(l);
        return btn;
    };

    make_action_btn(view_qr, 0, y_btn, btn_w, btn_h, "EDIT", [](lv_event_t *e) {
        (void)e;
        haptic_click();
        show_input_view();
    });
    make_action_btn(view_qr, btn_w + gap, y_btn, btn_w, btn_h, "SAVE", save_btn_cb);
    make_action_btn(view_qr, 2 * (btn_w + gap), y_btn, btn_w, btn_h, "NFC", nfc_share_btn_cb);
    make_action_btn(view_qr, 3 * (btn_w + gap), y_btn, btn_w, btn_h, "C / T", toggle_theme_cb);
}

static void history_item_cb(lv_event_t *e) {
    lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
    lv_obj_t* label = lv_obj_get_child(btn, 0);
    if (!label) return;
    const char* filename = lv_label_get_text(label);
    if (!filename) return;

    haptic_click();

    char path[64];
    snprintf(path, sizeof(path), "/qr/%s", filename);
    File f = SD.open(path, FILE_READ);
    if (f) {
        String s = "";
        while (f.available()) {
            s += (char)f.read();
        }
        f.close();
        current_text = s;
        show_qr_view();
    }
}

static void show_history_view(void) {
    if (view_input) { lv_obj_delete(view_input); view_input = nullptr; }
    if (view_qr) { lv_obj_delete(view_qr); view_qr = nullptr; }
    if (view_history) return;

    Preferences prefs;
    prefs.begin("settings", true);
    uint8_t restore_val = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();
    instance.setBrightness(restore_val);

    view_history = lv_obj_create(scr);
    lv_obj_remove_style_all(view_history);
    lv_obj_set_size(view_history, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, SCREEN_HEIGHT - SAFE_TOP - SAFE_BOTTOM);
    lv_obj_set_pos(view_history, SAFE_LEFT, SAFE_TOP);
    lv_obj_clear_flag(view_history, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(view_history);
    lv_label_set_text(title, "[ SAVED CODES ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    list_history = lv_list_create(view_history);
    lv_obj_set_size(list_history, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 300);
    lv_obj_set_pos(list_history, 0, 25);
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

                    if (strstr(displayName, ".txt") != nullptr) {
                        lv_obj_t * btn = lv_list_add_button(list_history, LV_SYMBOL_FILE, displayName);
                        lv_obj_set_style_bg_color(btn, BG, 0);
                        lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), G, 0);
                        lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_14, 0);
                        lv_obj_add_event_cb(btn, history_item_cb, LV_EVENT_CLICKED, nullptr);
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
    lv_obj_set_size(btn_back, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, 36);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(btn_back, BG, 0);
    lv_obj_set_style_border_color(btn_back, G, 0);
    lv_obj_set_style_border_width(btn_back, 1, 0);
    lv_obj_set_style_radius(btn_back, 6, 0);
    lv_obj_add_event_cb(btn_back, [](lv_event_t *e) {
        (void)e;
        haptic_click();
        show_input_view();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_back = lv_label_create(btn_back);
    lv_label_set_text(lbl_back, "BACK");
    lv_obj_set_style_text_color(lbl_back, G, 0);
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_back);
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
