#pragma once
#include <lvgl.h>

#include "../config.h"

#define APP_GREEN lv_color_hex(PIPBOY_GREEN)
#define APP_DIM   lv_color_hex(PIPBOY_GREEN_DIM)
#define APP_DARK  lv_color_hex(PIPBOY_GREEN_DARK)
#define APP_BG    lv_color_hex(PIPBOY_BG)

static inline void app_back_click_cb(lv_event_t *e) {
    extern void app_manager_back(void);
    app_manager_back();
}

static inline void app_add_back_button(lv_obj_t *scr) {
    lv_obj_t *btn = lv_button_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(btn, 36, 22);
    lv_obj_set_pos(btn, 4, 2);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_border_color(btn, APP_GREEN, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUSED);
#else
    lv_obj_set_size(btn, 50, 35);
    lv_obj_set_pos(btn, 10, 10);
    lv_obj_set_style_radius(btn, 17, 0);
#endif
    lv_obj_set_style_bg_color(btn, APP_BG, 0);
    lv_obj_set_style_border_color(btn, APP_DIM, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_add_event_cb(btn, app_back_click_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(lbl, APP_GREEN, 0);
    lv_obj_center(lbl);
}

static inline void style_button_by_position(lv_obj_t *btn, int y, int h) {
    (void)y; (void)h;
    lv_obj_set_style_radius(btn, 8, 0);
}

static inline void style_pipboy_textarea(lv_obj_t *ta) {
    if (!ta) return;
    lv_obj_set_style_bg_color(ta, APP_BG, 0);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(ta, APP_DIM, 0);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_text_color(ta, APP_GREEN, 0);
    lv_obj_set_style_radius(ta, 0, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(ta, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(ta, 2, 0);
#else
    lv_obj_set_style_text_font(ta, &lv_font_montserrat_16, 0);
#endif
    lv_obj_set_style_text_color(ta, APP_DIM, LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(ta, APP_GREEN, LV_PART_CURSOR);
    lv_obj_set_style_bg_color(ta, APP_GREEN, LV_PART_CURSOR);
    lv_obj_set_style_border_color(ta, APP_GREEN, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(ta, 2, LV_STATE_FOCUSED);
}

static inline void style_pipboy_keyboard(lv_obj_t *kb, lv_obj_t *ta = nullptr) {
    if (ta) {
        style_pipboy_textarea(ta);
    }

    if (!kb) return;

#ifdef ARDUINO_T_EMBED_CC1101
    const lv_font_t *kb_font = &tembed_font_bold_12;
#else
    const lv_font_t *kb_font = &lv_font_montserrat_18;
#endif

    lv_obj_set_style_bg_color(kb, APP_BG, 0);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(kb, 1, 0);
    lv_obj_set_style_pad_row(kb, 1, 0);
    lv_obj_set_style_pad_column(kb, 1, 0);

    lv_obj_set_style_bg_color(kb, APP_BG, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, APP_DIM, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, APP_GREEN, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb, kb_font, LV_PART_ITEMS);

    lv_style_selector_t sel_checked = (lv_style_selector_t)((uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(kb, APP_DARK, sel_checked);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, sel_checked);
    lv_obj_set_style_border_color(kb, APP_GREEN, sel_checked);
    lv_obj_set_style_border_width(kb, 1, sel_checked);
    lv_obj_set_style_text_color(kb, APP_GREEN, sel_checked);
    lv_obj_set_style_text_font(kb, kb_font, sel_checked);

    lv_style_selector_t sel_pressed = (lv_style_selector_t)((uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(kb, APP_GREEN, sel_pressed);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, sel_pressed);
    lv_obj_set_style_border_color(kb, APP_GREEN, sel_pressed);
    lv_obj_set_style_text_color(kb, APP_BG, sel_pressed);
    lv_obj_set_style_text_font(kb, kb_font, sel_pressed);

#ifdef ARDUINO_T_EMBED_CC1101
    if (ta) {
        lv_group_remove_obj(ta);
    }

    lv_obj_clear_flag(kb, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_pad_row(kb, 2, 0);

    lv_obj_set_style_bg_color(kb, APP_BG, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(kb, APP_GREEN, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(kb, 1, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_bg_color(kb, APP_BG, LV_PART_MAIN | LV_STATE_EDITED);
    lv_obj_set_style_border_color(kb, lv_color_hex(0xFFCC00), LV_PART_MAIN | LV_STATE_EDITED);
    lv_obj_set_style_border_width(kb, 2, LV_PART_MAIN | LV_STATE_EDITED);
    lv_obj_set_style_bg_color(kb, APP_BG, LV_PART_MAIN | LV_STATE_PRESSED);

    lv_style_selector_t sel_item_foc = (lv_style_selector_t)((uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_FOCUSED);
    lv_obj_set_style_bg_color(kb, APP_GREEN, sel_item_foc);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, sel_item_foc);
    lv_obj_set_style_border_color(kb, lv_color_hex(0xFFFFFF), sel_item_foc);
    lv_obj_set_style_border_width(kb, 2, sel_item_foc);
    lv_obj_set_style_text_color(kb, APP_BG, sel_item_foc);

    lv_style_selector_t sel_item_edit = (lv_style_selector_t)((uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_EDITED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(0xFFCC00), sel_item_edit);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, sel_item_edit);
    lv_obj_set_style_border_color(kb, lv_color_hex(0xFFFFFF), sel_item_edit);
    lv_obj_set_style_border_width(kb, 2, sel_item_edit);
    lv_obj_set_style_text_color(kb, lv_color_hex(0x000000), sel_item_edit);

    lv_style_selector_t sel_item_prs = (lv_style_selector_t)((uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(0xFFFFFF), sel_item_prs);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, sel_item_prs);
    lv_obj_set_style_text_color(kb, lv_color_hex(0x000000), sel_item_prs);

    if (lv_group_t *g = lv_group_get_default()) {
        lv_group_add_obj(g, kb);
    }
    lv_obj_add_event_cb(kb, [](lv_event_t *e) {
        lv_obj_t *k = lv_event_get_target_obj(e);
        lv_group_t *g = lv_obj_get_group(k);
        if (k && g && lv_group_get_editing(g)) {
            if (lv_buttonmatrix_get_selected_button(k) == LV_BUTTONMATRIX_BUTTON_NONE) {
                lv_buttonmatrix_set_selected_button(k, 1);
            }
            lv_obj_invalidate(k);
        }
    }, LV_EVENT_FOCUSED, nullptr);
#endif
}

#ifdef ARDUINO_T_EMBED_CC1101
static inline void tembed_focus_keyboard(lv_obj_t *kb, bool enter_edit = true) {
    if (!kb) return;
    lv_group_t *g = lv_group_get_default();
    if (!g) return;
    lv_group_add_obj(g, kb);
    lv_group_focus_obj(kb);
    if (enter_edit) {
        lv_group_set_editing(g, true);
        lv_buttonmatrix_set_selected_button(kb, 1);
        lv_obj_invalidate(kb);
    }
}

static inline void tembed_focus_scroll_cb(lv_event_t *e) {
    lv_obj_t *target = lv_event_get_target_obj(e);
    if (target) lv_obj_scroll_to_view_recursive(target, LV_ANIM_ON);
}

static inline void tembed_style_focus(lv_obj_t *obj) {
    if (!obj) return;
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_add_obj(g, obj);
    lv_obj_set_style_bg_color(obj, APP_DARK, LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xFFFFFF), LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(obj, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xFFCC00), LV_STATE_EDITED);
    lv_obj_set_style_border_width(obj, 2, LV_STATE_EDITED);
    lv_obj_set_style_bg_color(obj, APP_GREEN, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_text_color(obj, APP_BG, LV_STATE_PRESSED);
    lv_obj_add_event_cb(obj, tembed_focus_scroll_cb, LV_EVENT_FOCUSED, nullptr);
}

static inline void tembed_focus_obj(lv_obj_t *obj) {
    if (!obj) return;
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_focus_obj(obj);
    lv_obj_scroll_to_view_recursive(obj, LV_ANIM_OFF);
}

static inline lv_obj_t* tembed_make_topbar(lv_obj_t *scr, const char *title, lv_obj_t **right_lbl_out = nullptr) {
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, SCREEN_WIDTH, 20);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, APP_DARK, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(bar, APP_DIM, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_bk = lv_button_create(bar);
    lv_obj_set_size(btn_bk, 24, 16);
    lv_obj_set_pos(btn_bk, 3, 2);
    lv_obj_set_style_bg_color(btn_bk, APP_BG, 0);
    lv_obj_set_style_border_color(btn_bk, APP_DIM, 0);
    lv_obj_set_style_border_width(btn_bk, 1, 0);
    lv_obj_set_style_radius(btn_bk, 3, 0);
    lv_obj_set_style_pad_all(btn_bk, 0, 0);
    lv_obj_add_event_cb(btn_bk, app_back_click_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(btn_bk);
    lv_obj_t *lb = lv_label_create(btn_bk);
    lv_label_set_text(lb, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(lb, APP_GREEN, 0);
    lv_obj_set_style_text_font(lb, &tembed_font_bold_12, 0);
    lv_obj_center(lb);

    lv_obj_t *t = lv_label_create(bar);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_color(t, APP_GREEN, 0);
    lv_obj_set_style_text_font(t, &tembed_font_bold_14, 0);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 31, 0);

    if (right_lbl_out) {
        lv_obj_t *rl = lv_label_create(bar);
        lv_label_set_text(rl, "");
        lv_obj_set_style_text_color(rl, APP_GREEN, 0);
        lv_obj_set_style_text_font(rl, &tembed_font_bold_12, 0);
        lv_obj_align(rl, LV_ALIGN_RIGHT_MID, -5, 0);
        *right_lbl_out = rl;
    }
    return bar;
}

static inline lv_obj_t* tembed_make_btn(lv_obj_t *par, int w, int h, const char *txt, lv_event_cb_t cb, void *user = nullptr) {
    lv_obj_t *btn = lv_button_create(par);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_bg_color(btn, APP_BG, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn, APP_DIM, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_radius(btn, 4, 0);
    lv_obj_set_style_pad_all(btn, 1, 0);
    if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user);
    tembed_style_focus(btn);

    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, APP_GREEN, 0);
    const lv_font_t *f = (h >= 24 && w >= 72) ? &tembed_font_bold_14 : &tembed_font_bold_12;
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_center(l);
    return btn;
}
#endif

