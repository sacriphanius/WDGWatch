#include "anti_thief_service.h"
#include <LilyGoLib.h>
#include <lvgl.h>
#include <cstdio>
#include <cmath>
#include <bosch/bhy2_parse.h>

#include "../config.h"
#include "../app_manager.h"
#include "../hal/haptic.h"
#include "../hal/power_hal.h"
#include "../hal/sound_settings.h"
#include "../ui/watchface.h"

#define ANTI_THIEF_DIM_BRIGHTNESS 5

static anti_thief_state_t current_state = ANTI_THIEF_STATE_IDLE;

static float ref_roll = 0.0f;
static float ref_pitch = 0.0f;
static float ref_yaw = 0.0f;

static float cur_roll = 0.0f;
static float cur_pitch = 0.0f;
static float cur_yaw = 0.0f;

static bool imu_subscribed = false;

static lv_obj_t *countdown_win = nullptr;
static lv_obj_t *lbl_countdown_num = nullptr;
static lv_timer_t *countdown_timer = nullptr;
static int countdown_secs = 5;

static lv_obj_t *alarm_win = nullptr;
static lv_obj_t *lbl_alarm_msg = nullptr;
static lv_timer_t *alarm_flash_timer = nullptr;
static bool flash_state = false;

static lv_obj_t *taunt_win = nullptr;
static lv_timer_t *taunt_timer = nullptr;

static void imu_callback(uint8_t sensor_id, uint8_t *data_ptr, uint32_t len, uint64_t *timestamp, void *user_data) {
    (void)sensor_id; (void)len; (void)timestamp; (void)user_data;
    float r, p, y;
    bhy2_quaternion_to_euler(data_ptr, &r, &p, &y);
    cur_roll = r;
    cur_pitch = p;
    cur_yaw = y;
}

static void start_imu_sensor(void) {
    if (!imu_subscribed) {
        instance.sensor.configure(SensorBHI260AP::GAME_ROTATION_VECTOR, 100.0f, 0);
        instance.sensor.onResultEvent(SensorBHI260AP::GAME_ROTATION_VECTOR, imu_callback);
        imu_subscribed = true;
    }
}

static void stop_imu_sensor(void) {
    if (imu_subscribed) {
        instance.sensor.configure(SensorBHI260AP::GAME_ROTATION_VECTOR, 0, 0);
        imu_subscribed = false;
    }
}

static void play_siren_sound(int duration_ms, int freq_start, int freq_end) {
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
    float f_e = (float)freq_end;
    float T   = (float)duration_ms / 1000.0f;
    const float pi = 3.14159265f;

    int sample_idx = 0;
    int samples_written = 0;
    while (samples_written < total_samples) {
        int to_write = total_samples - samples_written;
        if (to_write > chunk_size) to_write = chunk_size;
        float vol_factor = (float)sound_get_volume() / 100.0f;
        if (vol_factor < 0.3f) vol_factor = 0.8f;
        for (int i = 0; i < to_write; i++) {
            float t = (float)sample_idx / sample_rate;
            float phase = 2.0f * pi * (f_s * t + 0.5f * (f_e - f_s) * t * t / T);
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

static void destroy_countdown_ui(void) {
    if (countdown_timer) {
        lv_timer_delete(countdown_timer);
        countdown_timer = nullptr;
    }
    if (countdown_win) {
        lv_obj_delete(countdown_win);
        countdown_win = nullptr;
    }
    lbl_countdown_num = nullptr;
}

static void destroy_alarm_ui(void) {
    instance.rtc.hwClockRead();
    if (alarm_flash_timer) {
        lv_timer_delete(alarm_flash_timer);
        alarm_flash_timer = nullptr;
    }
    if (alarm_win) {
        lv_obj_delete(alarm_win);
        alarm_win = nullptr;
    }
    lbl_alarm_msg = nullptr;
}

static void destroy_taunt_ui(void) {
    if (taunt_timer) {
        lv_timer_delete(taunt_timer);
        taunt_timer = nullptr;
    }
    if (taunt_win) {
        lv_obj_delete(taunt_win);
        taunt_win = nullptr;
    }
}

static void show_taunt_ui(void) {
    destroy_taunt_ui();

    instance.setBrightness(PIPBOY_DEFAULT_BRIGHTNESS);

    taunt_win = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(taunt_win);
    lv_obj_set_size(taunt_win, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_center(taunt_win);
    lv_obj_set_style_bg_color(taunt_win, lv_color_hex(PIPBOY_BG), 0);
    lv_obj_set_style_bg_opa(taunt_win, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(taunt_win, lv_color_hex(PIPBOY_GREEN), 0);
    lv_obj_set_style_border_width(taunt_win, 4, 0);
    lv_obj_clear_flag(taunt_win, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lbl_hdr = lv_label_create(taunt_win);
    lv_label_set_text(lbl_hdr, "[ SECURITY SYSTEM ]");
    lv_obj_set_style_text_color(lbl_hdr, lv_color_hex(PIPBOY_GREEN_DIM), 0);
    lv_obj_set_style_text_font(lbl_hdr, &lv_font_montserrat_16, 0);
    lv_obj_align(lbl_hdr, LV_ALIGN_TOP_MID, 0, 45);

    lv_obj_t *lbl_t = lv_label_create(taunt_win);
    lv_label_set_text(lbl_t, "NOW GET OUT!!");
    lv_obj_set_style_text_color(lbl_t, lv_color_hex(PIPBOY_GREEN), 0);
    lv_obj_set_style_text_font(lbl_t, &lv_font_montserrat_28, 0);
    lv_obj_align(lbl_t, LV_ALIGN_CENTER, 0, 0);

    taunt_timer = lv_timer_create([](lv_timer_t *t) {
        (void)t;
        destroy_taunt_ui();
        if (current_state == ANTI_THIEF_STATE_ARMED) {
            instance.setBrightness(ANTI_THIEF_DIM_BRIGHTNESS);
        }
    }, 3000, nullptr);
    lv_timer_set_repeat_count(taunt_timer, 1);
}

static void countdown_timer_cb(lv_timer_t *t) {
    (void)t;
    countdown_secs--;
    haptic_click();

    if (countdown_secs > 0) {
        if (lbl_countdown_num) {
            char buf[8];
            snprintf(buf, sizeof(buf), "%d", countdown_secs);
            lv_label_set_text(lbl_countdown_num, buf);
        }
    } else {
        ref_roll = cur_roll;
        ref_pitch = cur_pitch;
        ref_yaw = cur_yaw;

        destroy_countdown_ui();
        haptic_success();

        current_state = ANTI_THIEF_STATE_ARMED;
        instance.setBrightness(ANTI_THIEF_DIM_BRIGHTNESS);
        app_manager_show(APP_WATCHFACE);
    }
}

static void alarm_flash_timer_cb(lv_timer_t *t) {
    (void)t;
    if (current_state != ANTI_THIEF_STATE_TRIGGERED) return;

    flash_state = !flash_state;
    power_hal_reset_activity();

    if (alarm_win) {
        lv_color_t bg = flash_state ? lv_color_hex(0xEE0000) : lv_color_hex(0x000000);
        lv_color_t txt_c = flash_state ? lv_color_hex(0x000000) : lv_color_hex(0xEE0000);
        lv_color_t border_c = flash_state ? lv_color_hex(0x000000) : lv_color_hex(0xEE0000);

        lv_obj_set_style_bg_color(alarm_win, bg, 0);
        lv_obj_set_style_border_color(alarm_win, border_c, 0);

        if (lbl_alarm_msg) {
            lv_obj_set_style_text_color(lbl_alarm_msg, txt_c, 0);
        }
    }

    haptic_alarm();
    static int siren_step = 0;
    if (siren_step % 2 == 0) {
        play_siren_sound(120, 1200, 400);
    } else {
        play_siren_sound(120, 400, 1400);
    }
    siren_step++;
}

static void create_alarm_ui(void) {
    if (alarm_win) return;

    destroy_taunt_ui();

    if (power_hal_screen_is_off()) {
        power_hal_screen_toggle();
    }

    instance.setBrightness(PIPBOY_MAX_BRIGHTNESS);

    alarm_win = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(alarm_win);
    lv_obj_set_size(alarm_win, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_center(alarm_win);
    lv_obj_set_style_bg_color(alarm_win, lv_color_hex(0xEE0000), 0);
    lv_obj_set_style_bg_opa(alarm_win, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(alarm_win, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(alarm_win, 6, 0);
    lv_obj_clear_flag(alarm_win, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(alarm_win, LV_OBJ_FLAG_CLICKABLE);

    lbl_alarm_msg = lv_label_create(alarm_win);
    lv_label_set_text(lbl_alarm_msg, "DROP THE WATCH!!");
    lv_obj_set_style_text_color(lbl_alarm_msg, lv_color_hex(0x000000), 0);
    lv_obj_set_style_text_font(lbl_alarm_msg, &lv_font_montserrat_28, 0);
    lv_obj_align(lbl_alarm_msg, LV_ALIGN_CENTER, 0, 0);

    lv_obj_add_event_cb(alarm_win, [](lv_event_t *e) {
        (void)e;
        lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_active());
        if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
            anti_thief_disarm();
        }
    }, LV_EVENT_GESTURE, nullptr);

    flash_state = true;
    alarm_flash_timer = lv_timer_create(alarm_flash_timer_cb, 180, nullptr);
}

void anti_thief_init(void) {
    current_state = ANTI_THIEF_STATE_IDLE;
    destroy_countdown_ui();
    destroy_alarm_ui();
    destroy_taunt_ui();
}

void anti_thief_start_countdown(void) {
    if (current_state != ANTI_THIEF_STATE_IDLE) {
        anti_thief_disarm();
        return;
    }

    start_imu_sensor();
    current_state = ANTI_THIEF_STATE_COUNTDOWN;
    countdown_secs = 5;

    countdown_win = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(countdown_win);
    lv_obj_set_size(countdown_win, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_center(countdown_win);
    lv_obj_set_style_bg_color(countdown_win, lv_color_hex(PIPBOY_BG), 0);
    lv_obj_set_style_bg_opa(countdown_win, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(countdown_win, lv_color_hex(PIPBOY_GREEN), 0);
    lv_obj_set_style_border_width(countdown_win, 2, 0);
    lv_obj_clear_flag(countdown_win, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(countdown_win);
    lv_label_set_text(title, "[ ANTI-THIEF ALARM ]");
    lv_obj_set_style_text_color(title, lv_color_hex(PIPBOY_GREEN), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_22, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t *hint = lv_label_create(countdown_win);
    lv_label_set_text(hint, "PLACE WATCH ON FLAT SURFACE");
    lv_obj_set_style_text_color(hint, lv_color_hex(PIPBOY_GREEN_DIM), 0);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_16, 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 80);

    lbl_countdown_num = lv_label_create(countdown_win);
    lv_label_set_text(lbl_countdown_num, "5");
    lv_obj_set_style_text_color(lbl_countdown_num, lv_color_hex(PIPBOY_GREEN), 0);
    lv_obj_set_style_text_font(lbl_countdown_num, &lv_font_montserrat_48, 0);
    lv_obj_align(lbl_countdown_num, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *sub = lv_label_create(countdown_win);
    lv_label_set_text(sub, "Calibrating baseline position...");
    lv_obj_set_style_text_color(sub, lv_color_hex(PIPBOY_GREEN_DIM), 0);
    lv_obj_set_style_text_font(sub, &lv_font_montserrat_14, 0);
    lv_obj_align(sub, LV_ALIGN_BOTTOM_MID, 0, -60);

    lv_obj_t *btn_cancel = lv_button_create(countdown_win);
    lv_obj_set_size(btn_cancel, 160, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_MID, 0, -15);
    lv_obj_set_style_bg_color(btn_cancel, lv_color_hex(PIPBOY_BG), 0);
    lv_obj_set_style_border_color(btn_cancel, lv_color_hex(PIPBOY_GREEN), 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t *e) {
        (void)e;
        anti_thief_disarm();
    }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *cl = lv_label_create(btn_cancel);
    lv_label_set_text(cl, "CANCEL");
    lv_obj_set_style_text_color(cl, lv_color_hex(PIPBOY_GREEN), 0);
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_14, 0);
    lv_obj_center(cl);

    haptic_click();
    countdown_timer = lv_timer_create(countdown_timer_cb, 1000, nullptr);
}

void anti_thief_arm(void) {
    start_imu_sensor();
    ref_roll = cur_roll;
    ref_pitch = cur_pitch;
    ref_yaw = cur_yaw;
    current_state = ANTI_THIEF_STATE_ARMED;
    instance.setBrightness(ANTI_THIEF_DIM_BRIGHTNESS);
}

void anti_thief_disarm(void) {
    current_state = ANTI_THIEF_STATE_IDLE;
    destroy_countdown_ui();
    destroy_alarm_ui();
    destroy_taunt_ui();
    stop_imu_sensor();
    instance.setBrightness(PIPBOY_DEFAULT_BRIGHTNESS);
    haptic_click();
    app_manager_show(APP_WATCHFACE);
}

bool anti_thief_is_armed(void) {
    return (current_state == ANTI_THIEF_STATE_ARMED || current_state == ANTI_THIEF_STATE_TRIGGERED);
}

bool anti_thief_is_triggered(void) {
    return (current_state == ANTI_THIEF_STATE_TRIGGERED);
}

bool anti_thief_is_countdown(void) {
    return (current_state == ANTI_THIEF_STATE_COUNTDOWN);
}

anti_thief_state_t anti_thief_get_state(void) {
    return current_state;
}

void anti_thief_loop(void) {
    if (current_state == ANTI_THIEF_STATE_IDLE || current_state == ANTI_THIEF_STATE_COUNTDOWN) {
        return;
    }

    float delta_r = fabsf(cur_roll - ref_roll);
    float delta_p = fabsf(cur_pitch - ref_pitch);
    float delta_y = fabsf(cur_yaw - ref_yaw);

    if (current_state == ANTI_THIEF_STATE_ARMED) {
        if (delta_r > 14.0f || delta_p > 14.0f || delta_y > 18.0f) {
            current_state = ANTI_THIEF_STATE_TRIGGERED;
            create_alarm_ui();
        }
    } else if (current_state == ANTI_THIEF_STATE_TRIGGERED) {
        power_hal_reset_activity();

        if (delta_r <= 10.0f && delta_p <= 10.0f && delta_y <= 12.0f) {
            destroy_alarm_ui();
            current_state = ANTI_THIEF_STATE_ARMED;
            show_taunt_ui();
        }
    }
}
