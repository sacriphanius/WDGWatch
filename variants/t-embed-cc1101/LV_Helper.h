#pragma once
#include <lvgl.h>
#include <TFT_eSPI.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include <esp_heap_caps.h>
#include <Wire.h>
#include "LilyGoLib.h"

#ifndef ENCODER_INA
#define ENCODER_INA 4
#endif
#ifndef ENCODER_INB
#define ENCODER_INB 5
#endif
#ifndef ENCODER_KEY
#define ENCODER_KEY 0
#endif
#ifndef BK_BTN
#define BK_BTN 6
#endif
#ifndef CC1101_CS
#define CC1101_CS 12
#endif
#ifndef SDCARD_CS
#define SDCARD_CS 13
#endif
#ifndef NRF24_CS
#define NRF24_CS 44
#endif
#ifndef NRF24_CE
#define NRF24_CE 43
#endif
#ifndef CC1101_SW0_PIN
#define CC1101_SW0_PIN 48
#endif
#ifndef CC1101_SW1_PIN
#define CC1101_SW1_PIN 47
#endif

inline volatile int32_t enc_diff_acc = 0;
inline volatile bool enc_activity_flag = false;
inline uint8_t enc_prev_state = 0;
inline lv_group_t *tembed_default_group = nullptr;
alignas(16) inline uint16_t tembed_lvgl_buf[320 * 20];

static void IRAM_ATTR tembed_enc_isr() {
    uint8_t s = (digitalRead(ENCODER_INA) << 1) | digitalRead(ENCODER_INB);
    static const int8_t tbl[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
    int8_t d = tbl[(enc_prev_state << 2) | s];
    if (d != 0) {
        enc_diff_acc += d;
        enc_activity_flag = true;
    }
    enc_prev_state = s;
}

static void tembed_enc_read(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    noInterrupts();
    int32_t acc = enc_diff_acc;
    int32_t diff = acc / 2;
    if (diff != 0) {
        enc_diff_acc = acc - (diff * 2);
    }
    interrupts();
    data->enc_diff = diff;
    bool pressed = (digitalRead(ENCODER_KEY) == LOW);
    if (pressed) enc_activity_flag = true;
    data->key = LV_KEY_ENTER;
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void tembed_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    static bool logged = false;
    if (!logged) {
        logged = true;
        Serial.printf("[T-EMBED] First flush %lux%lu\n", (unsigned long)w, (unsigned long)h);
    }
    instance.lockSPI(portMAX_DELAY);
    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushColors((uint16_t *)px_map, w * h, true);
    tft.endWrite();
    instance.unlockSPI();
    lv_display_flush_ready(disp);
}

inline void beginLvglHelper(TEmbedInstance&) {
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);
    delay(100);

    // Put all shared SPI bus slaves in unselected/standby state before display init
    pinMode(TFT_CS, OUTPUT);
    digitalWrite(TFT_CS, HIGH);
    pinMode(CC1101_CS, OUTPUT);
    digitalWrite(CC1101_CS, HIGH);
    pinMode(SDCARD_CS, OUTPUT);
    digitalWrite(SDCARD_CS, HIGH);
    pinMode(NRF24_CS, OUTPUT);
    digitalWrite(NRF24_CS, HIGH);
    pinMode(NRF24_CE, OUTPUT);
    digitalWrite(NRF24_CE, LOW);

    pinMode(CC1101_SW0_PIN, OUTPUT);
    pinMode(CC1101_SW1_PIN, OUTPUT);

    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, LOW);

    tft.init();
    tft.setRotation(3);
    tft.fillScreen(TFT_BLACK);

    Wire.begin(SYS_I2C_SDA, SYS_I2C_SCL);
    Wire.setClock(100000);

    tembed_periph_init();

    analogWrite(TFT_BL, 200);

    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return millis(); });
    lv_display_t *disp = lv_display_create(320, 170);
    lv_display_set_flush_cb(disp, tembed_disp_flush);
    lv_display_set_buffers(disp, tembed_lvgl_buf, nullptr, sizeof(tembed_lvgl_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);

    rtc_gpio_deinit(GPIO_NUM_6);
    rtc_gpio_deinit(GPIO_NUM_0);
    pinMode(ENCODER_INA, INPUT_PULLUP);
    pinMode(ENCODER_INB, INPUT_PULLUP);
    pinMode(ENCODER_KEY, INPUT_PULLUP);
    pinMode(BK_BTN, INPUT_PULLUP);
    esp_sleep_wakeup_cause_t wake_cause = esp_sleep_get_wakeup_cause();
    if (wake_cause == ESP_SLEEP_WAKEUP_EXT0 || wake_cause == ESP_SLEEP_WAKEUP_EXT1) {
        uint32_t wait_start = millis();
        while ((digitalRead(BK_BTN) == LOW || digitalRead(ENCODER_KEY) == LOW) &&
               (millis() - wait_start < 2000)) {
            delay(10);
        }
        delay(50);
    }
    Serial.printf("[T-EMBED] Wake=%d BK=%d KEY=%d IntHeap=%u FreeHeap=%u PSRAM=%u\n",
                  (int)wake_cause, digitalRead(BK_BTN), digitalRead(ENCODER_KEY),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)ESP.getFreeHeap(),
                  (unsigned)ESP.getFreePsram());
    enc_prev_state = (digitalRead(ENCODER_INA) << 1) | digitalRead(ENCODER_INB);
    attachInterrupt(digitalPinToInterrupt(ENCODER_INA), tembed_enc_isr, CHANGE);
    attachInterrupt(digitalPinToInterrupt(ENCODER_INB), tembed_enc_isr, CHANGE);

    tembed_default_group = lv_group_create();
    lv_group_set_default(tembed_default_group);
    lv_indev_t *enc_indev = lv_indev_create();
    lv_indev_set_type(enc_indev, LV_INDEV_TYPE_ENCODER);
    lv_indev_set_read_cb(enc_indev, tembed_enc_read);
    lv_indev_set_group(enc_indev, tembed_default_group);
}

inline lv_group_t* tembed_get_group() {
    return tembed_default_group ? tembed_default_group : lv_group_get_default();
}

inline void tembed_reset_group() {
    lv_group_t *g = tembed_get_group();
    if (g) lv_group_remove_all_objs(g);
}

enum TEmbedBackEvent {
    TEMBED_BK_NONE = 0,
    TEMBED_BK_SHORT,
    TEMBED_BK_HOLDING,
    TEMBED_BK_LONG_POWEROFF
};

inline TEmbedBackEvent tembed_poll_back_button(uint32_t *held_ms_out = nullptr) {
    static bool is_down = false;
    static uint32_t down_ms = 0;
    static bool long_fired = false;

    bool low = (digitalRead(BK_BTN) == LOW);
    uint32_t now = millis();

    if (low && !is_down) {
        is_down = true;
        down_ms = now;
        long_fired = false;
        if (held_ms_out) *held_ms_out = 0;
        return TEMBED_BK_NONE;
    }

    if (low && is_down) {
        uint32_t held = now - down_ms;
        if (held_ms_out) *held_ms_out = held;
        if (!long_fired && held >= 5000) {
            long_fired = true;
            return TEMBED_BK_LONG_POWEROFF;
        }
        if (!long_fired && held >= 700) {
            return TEMBED_BK_HOLDING;
        }
        return TEMBED_BK_NONE;
    }

    if (!low && is_down) {
        uint32_t held = now - down_ms;
        is_down = false;
        if (held_ms_out) *held_ms_out = held;
        if (!long_fired && held >= 30 && held < 700) {
            return TEMBED_BK_SHORT;
        }
    }

    return TEMBED_BK_NONE;
}

inline bool tembed_back_pressed() {
    return tembed_poll_back_button(nullptr) == TEMBED_BK_SHORT;
}

inline void tembed_power_off() {
    while (digitalRead(BK_BTN) == LOW) {
        delay(10);
    }
    delay(250);
    tembed_rgb_off();
    analogWrite(TFT_BL, 0);
    delay(20);
    tft.writecommand(0x10);
    delay(120);
    digitalWrite(PIN_POWER_ON, LOW);
    delay(150);
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    rtc_gpio_pullup_en(GPIO_NUM_6);
    rtc_gpio_pulldown_dis(GPIO_NUM_6);
    rtc_gpio_pullup_en(GPIO_NUM_0);
    rtc_gpio_pulldown_dis(GPIO_NUM_0);
    esp_sleep_enable_ext1_wakeup_io((1ULL << GPIO_NUM_6) | (1ULL << GPIO_NUM_0), ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
}

inline bool tembed_consume_activity() {
    if (enc_activity_flag) {
        enc_activity_flag = false;
        return true;
    }
    return false;
}

inline lv_indev_t* lv_get_touch_indev() { return nullptr; }
