#include "relax_app.h"
#include <LilyGoLib.h>
#include <cstdio>
#include "../config.h"
#include "app_common.h"

enum BreathingPhase {
    PHASE_INHALE,
    PHASE_HOLD_FULL,
    PHASE_EXHALE,
    PHASE_HOLD_EMPTY
};

enum BreathingMode {
    MODE_BOX = 0,
    MODE_SLEEP,
    MODE_EQUAL,
    MODE_COUNT
};

struct PhaseConfig {
    BreathingPhase phase;
    uint8_t duration;
};

static const PhaseConfig box_steps[] = {
    {PHASE_INHALE, 4},
    {PHASE_HOLD_FULL, 4},
    {PHASE_EXHALE, 4},
    {PHASE_HOLD_EMPTY, 4}
};

static const PhaseConfig sleep_steps[] = {
    {PHASE_INHALE, 4},
    {PHASE_HOLD_FULL, 7},
    {PHASE_EXHALE, 8}
};

static const PhaseConfig equal_steps[] = {
    {PHASE_INHALE, 5},
    {PHASE_EXHALE, 5}
};

struct ModeConfig {
    const char *name;
    const char *desc;
    const PhaseConfig *steps;
    uint8_t step_count;
};

static const ModeConfig modes[MODE_COUNT] = {
    {"BOX", "4s Inhale - 4s Hold - 4s Exhale - 4s Hold", box_steps, 4},
    {"SLEEP", "4s Inhale - 7s Hold - 8s Exhale", sleep_steps, 3},
    {"EQUAL", "5s Inhale - 5s Exhale", equal_steps, 2}
};

static lv_obj_t *scr = nullptr;
static lv_obj_t *dot = nullptr;
static lv_obj_t *lbl_instruction = nullptr;
static lv_obj_t *lbl_secs = nullptr;
static lv_obj_t *btn_mode = nullptr;
static lv_obj_t *lbl_mode = nullptr;

static lv_timer_t *phase_timer = nullptr;
static BreathingMode current_mode = MODE_BOX;
static int current_step = 0;
static int secs_remaining = 0;

#ifdef ARDUINO_T_EMBED_CC1101
static const int MIN_DOT_SIZE = 34;
static const int MAX_DOT_SIZE = 96;
#else
static const int MIN_DOT_SIZE = 80;
static const int MAX_DOT_SIZE = 220;
#endif

static void set_dot_size_cb(void *var, int32_t v) {
    lv_obj_t *obj = (lv_obj_t *)var;
    if (obj) {
        lv_obj_set_size(obj, v, v);
    }
}

static void start_step(int step_idx) {
    if (!scr) return;
    const ModeConfig &m = modes[current_mode];
    const PhaseConfig &step = m.steps[step_idx];

    secs_remaining = step.duration;

    char buf[16];
    snprintf(buf, sizeof(buf), "%ds", secs_remaining);
    lv_label_set_text(lbl_secs, buf);

    int start_size = MIN_DOT_SIZE;
    int end_size = MIN_DOT_SIZE;

    switch (step.phase) {
        case PHASE_INHALE:
            lv_label_set_text(lbl_instruction, "BREATHE IN");
            lv_obj_set_style_text_color(lbl_instruction, PIPBOY_GREEN_16, 0);
            start_size = MIN_DOT_SIZE;
            end_size = MAX_DOT_SIZE;
            break;
        case PHASE_HOLD_FULL:
            lv_label_set_text(lbl_instruction, "HOLD");
            lv_obj_set_style_text_color(lbl_instruction, PIPBOY_GREEN_DIM_16, 0);
            start_size = MAX_DOT_SIZE;
            end_size = MAX_DOT_SIZE;
            break;
        case PHASE_EXHALE:
            lv_label_set_text(lbl_instruction, "BREATHE OUT");
            lv_obj_set_style_text_color(lbl_instruction, PIPBOY_GREEN_16, 0);
            start_size = MAX_DOT_SIZE;
            end_size = MIN_DOT_SIZE;
            break;
        case PHASE_HOLD_EMPTY:
            lv_label_set_text(lbl_instruction, "HOLD");
            lv_obj_set_style_text_color(lbl_instruction, PIPBOY_GREEN_DIM_16, 0);
            start_size = MIN_DOT_SIZE;
            end_size = MIN_DOT_SIZE;
            break;
    }

    lv_anim_delete(dot, (lv_anim_exec_xcb_t)set_dot_size_cb);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, dot);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)set_dot_size_cb);
    lv_anim_set_values(&a, start_size, end_size);
    lv_anim_set_duration(&a, step.duration * 1000);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

static void phase_timer_cb(lv_timer_t *t) {
    (void)t;
    if (secs_remaining > 0) {
        secs_remaining--;
    }

    char buf[16];
    snprintf(buf, sizeof(buf), "%ds", secs_remaining);
    lv_label_set_text(lbl_secs, buf);

    if (secs_remaining <= 0) {
        const ModeConfig &m = modes[current_mode];
        current_step = (current_step + 1) % m.step_count;
        start_step(current_step);
    }
}

static void mode_btn_cb(lv_event_t *e) {
    (void)e;
    current_mode = (BreathingMode)((current_mode + 1) % MODE_COUNT);
    current_step = 0;

    char buf[64];
    snprintf(buf, sizeof(buf), "MODE: %s", modes[current_mode].name);
    lv_label_set_text(lbl_mode, buf);

    start_step(current_step);
}

void relax_app_create(lv_obj_t *parent) {
#ifdef ARDUINO_T_EMBED_CC1101
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(scr, 0, 0);
    lv_obj_set_style_bg_color(scr, PIPBOY_BG_16, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    tembed_make_topbar(scr, "[ RELAX BREATHE ]");

    dot = lv_obj_create(scr);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, MIN_DOT_SIZE, MIN_DOT_SIZE);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, PIPBOY_GREEN_16, 0);
    lv_obj_set_style_bg_grad_color(dot, PIPBOY_GREEN_DIM_16, 0);
    lv_obj_set_style_bg_grad_dir(dot, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_align(dot, LV_ALIGN_LEFT_MID, 82 - (MIN_DOT_SIZE / 2), 10);

    lv_obj_t *right = lv_obj_create(scr);
    lv_obj_remove_style_all(right);
    lv_obj_set_size(right, 152, 134);
    lv_obj_set_pos(right, 162, 28);
    lv_obj_clear_flag(right, LV_OBJ_FLAG_SCROLLABLE);

    lbl_instruction = lv_label_create(right);
    lv_label_set_text(lbl_instruction, "BREATHE IN");
    lv_obj_set_style_text_color(lbl_instruction, PIPBOY_GREEN_16, 0);
    lv_obj_set_style_text_font(lbl_instruction, &tembed_font_bold_16, 0);
    lv_obj_align(lbl_instruction, LV_ALIGN_TOP_MID, 0, 8);

    lbl_secs = lv_label_create(right);
    lv_label_set_text(lbl_secs, "4s");
    lv_obj_set_style_text_color(lbl_secs, PIPBOY_GREEN_DIM_16, 0);
    lv_obj_set_style_text_font(lbl_secs, &lv_font_montserrat_28, 0);
    lv_obj_align(lbl_secs, LV_ALIGN_TOP_MID, 0, 36);

    char buf[64];
    snprintf(buf, sizeof(buf), "MODE: %s", modes[current_mode].name);
    btn_mode = tembed_make_btn(right, 140, 26, buf, mode_btn_cb);
    lv_obj_align(btn_mode, LV_ALIGN_BOTTOM_MID, 0, -34);
    lbl_mode = lv_obj_get_child(btn_mode, 0);

    lv_obj_t *btn_exit = tembed_make_btn(right, 140, 26, "EXIT", [](lv_event_t *e){
        (void)e; app_back_click_cb(nullptr);
    });
    lv_obj_align(btn_exit, LV_ALIGN_BOTTOM_MID, 0, -2);

    current_step = 0;
    start_step(current_step);
    phase_timer = lv_timer_create(phase_timer_cb, 1000, nullptr);
    tembed_focus_obj(btn_mode);
#else
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, SCREEN_HEIGHT - SAFE_TOP - SAFE_BOTTOM);
    lv_obj_set_pos(scr, SAFE_LEFT, SAFE_TOP);
    lv_obj_set_style_bg_color(scr, PIPBOY_BG_16, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    app_add_back_button(scr);

    dot = lv_obj_create(scr);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, MIN_DOT_SIZE, MIN_DOT_SIZE);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);

    lv_obj_set_style_bg_color(dot, PIPBOY_GREEN_16, 0);
    lv_obj_set_style_bg_grad_color(dot, PIPBOY_GREEN_DIM_16, 0);
    lv_obj_set_style_bg_grad_dir(dot, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

    lv_obj_align(dot, LV_ALIGN_CENTER, 0, -40);

    lbl_instruction = lv_label_create(scr);
    lv_label_set_text(lbl_instruction, "BREATHE IN");
    lv_obj_set_style_text_color(lbl_instruction, PIPBOY_GREEN_16, 0);
    lv_obj_set_style_text_font(lbl_instruction, &lv_font_montserrat_22, 0);
    lv_obj_align(lbl_instruction, LV_ALIGN_CENTER, 0, 100);

    lbl_secs = lv_label_create(scr);
    lv_label_set_text(lbl_secs, "4s");
    lv_obj_set_style_text_color(lbl_secs, PIPBOY_GREEN_DIM_16, 0);
    lv_obj_set_style_text_font(lbl_secs, &lv_font_montserrat_28, 0);
    lv_obj_align(lbl_secs, LV_ALIGN_CENTER, 0, 135);

    btn_mode = lv_button_create(scr);
    lv_obj_set_size(btn_mode, 280, 44);
    lv_obj_align(btn_mode, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_color(btn_mode, PIPBOY_BG_16, 0);
    lv_obj_set_style_border_color(btn_mode, PIPBOY_GREEN_DIM_16, 0);
    lv_obj_set_style_border_width(btn_mode, 1, 0);
    style_button_by_position(btn_mode, 0, 44);
    lv_obj_add_event_cb(btn_mode, mode_btn_cb, LV_EVENT_CLICKED, nullptr);

    lbl_mode = lv_label_create(btn_mode);
    char buf[64];
    snprintf(buf, sizeof(buf), "MODE: %s", modes[current_mode].name);
    lv_label_set_text(lbl_mode, buf);
    lv_obj_set_style_text_color(lbl_mode, PIPBOY_GREEN_16, 0);
    lv_obj_set_style_text_font(lbl_mode, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_mode);

    current_step = 0;
    start_step(current_step);

    phase_timer = lv_timer_create(phase_timer_cb, 1000, nullptr);
#endif
}

void relax_app_destroy(void) {
    if (phase_timer) {
        lv_timer_delete(phase_timer);
        phase_timer = nullptr;
    }
    if (dot) {
        lv_anim_delete(dot, (lv_anim_exec_xcb_t)set_dot_size_cb);
    }
    dot = nullptr;
    lbl_instruction = nullptr;
    lbl_secs = nullptr;
    btn_mode = nullptr;
    lbl_mode = nullptr;
    scr = nullptr;
}
