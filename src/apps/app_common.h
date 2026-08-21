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
    lv_obj_set_size(btn, 50, 35);
    lv_obj_set_pos(btn, 10, 10);
    lv_obj_set_style_bg_color(btn, APP_BG, 0);
    lv_obj_set_style_border_color(btn, APP_DIM, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_radius(btn, 17, 0);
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
    lv_obj_set_style_text_font(ta, &lv_font_montserrat_16, 0);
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

    // Keyboard container & grid spacing (Zero gap, 1px separator grid)
    lv_obj_set_style_bg_color(kb, APP_BG, 0);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(kb, 1, 0);
    lv_obj_set_style_pad_row(kb, 1, 0);
    lv_obj_set_style_pad_column(kb, 1, 0);

    // 1. Regular keys (Seamless Grid, Black BG, 1px Dim Border, Theme Primary Text, Large 18px Font)
    lv_obj_set_style_bg_color(kb, APP_BG, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, APP_DIM, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, APP_GREEN, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_18, LV_PART_ITEMS);

    // 2. Control / Special keys (Enter, Backspace, Shift, 123/ABC - Theme Dark BG, Theme Primary Border & Text)
    lv_style_selector_t sel_checked = (lv_style_selector_t)((uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(kb, APP_DARK, sel_checked);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, sel_checked);
    lv_obj_set_style_border_color(kb, APP_GREEN, sel_checked);
    lv_obj_set_style_border_width(kb, 1, sel_checked);
    lv_obj_set_style_text_color(kb, APP_GREEN, sel_checked);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_18, sel_checked);

    // 3. Pressed state (Visual tactile feedback on touch)
    lv_style_selector_t sel_pressed = (lv_style_selector_t)((uint32_t)LV_PART_ITEMS | (uint32_t)LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(kb, APP_GREEN, sel_pressed);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, sel_pressed);
    lv_obj_set_style_border_color(kb, APP_GREEN, sel_pressed);
    lv_obj_set_style_text_color(kb, APP_BG, sel_pressed);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_18, sel_pressed);
}

