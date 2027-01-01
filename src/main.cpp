#include <LilyGoLib.h>
#include <WiFi.h>
#include <LV_Helper.h>
#include <Preferences.h>
#include "config.h"
#include "app_manager.h"
#include "ui/watchface.h"
#include "ui/boot_screen.h"
#include "hal/power_hal.h"
#include "hal/time_sync.h"
#include "hal/haptic.h"
#include "web/web_server.h"
#include "hal/nfc_service.h"
#include "hal/lora_service.h"
#include "hal/recon_service.h"
#include "hal/ble_uart_service.h"
#include "api/command_handler.h"
#include "hal/rf_service.h"
#include "hal/hid_service.h"
#include "apps/gps_app.h"
#include "hal/sound_settings.h"
#include "hal/anti_thief_service.h"
#ifdef ARDUINO_T_EMBED_CC1101
#include <mbedtls/platform.h>
#include <esp_heap_caps.h>
static void *tembed_mbedtls_calloc(size_t n, size_t size) {
    if (psramFound()) {
        void *p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (p) return p;
    }
    return calloc(n, size);
}
static void tembed_mbedtls_free(void *ptr) {
    free(ptr);
}
#endif

#include <bosch/BoschSensorDataHelper.hpp>

#if __has_include("wifi_config.h")
#include "wifi_config.h"
#else
static const WiFiNetwork wifi_networks[] = {

    {"", "", false},
};
#endif

static uint32_t last_update_ms = 0;
static const uint32_t UPDATE_INTERVAL = 500;

#define BOOT_BUTTON_PIN 0
static bool boot_btn_last = true;
static SensorStepCounter *step_counter = nullptr;

static void update_watchface_data(void);

void setup() {
    Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
    Serial.setTxTimeoutMs(0);
#endif
    Serial.println("\n=================================");
#ifdef ARDUINO_T_EMBED_CC1101
    Serial.println("  WDGWatch v" FW_VERSION " | T-Embed CC1101");
#else
    Serial.println("  WDGWatch (PipBoy-3000) v" FW_VERSION);
    Serial.println("  T-Watch Ultra | ESP32-S3");
#endif
    Serial.println("=================================\n");

    instance.begin();
#ifdef ARDUINO_T_EMBED_CC1101
    mbedtls_platform_set_calloc_free(tembed_mbedtls_calloc, tembed_mbedtls_free);
#endif

    instance.powerControl(POWER_GPS, false);
    instance.powerControl(POWER_RADIO, false);
    instance.powerControl(POWER_NFC, false);
    WiFi.mode(WIFI_OFF);

#ifndef ARDUINO_T_EMBED_CC1101
    step_counter = new SensorStepCounter(instance.sensor);
    step_counter->enable(1.0f, 0);
#endif

    Serial.println("[INIT] Hardware OK");

    beginLvglHelper(instance);
    lv_indev_t *touch_indev = lv_get_touch_indev();
    if (touch_indev) {
        lv_indev_set_scroll_limit(touch_indev, 25);
    }
    Serial.println("[INIT] LVGL OK");

    lv_obj_t *root_scr = lv_scr_act();
    boot_screen_show(root_scr);
    boot_screen_update_progress("Hardware OK", 5);

    app_manager_init();
    boot_screen_update_progress("App manager OK", 15);

    power_hal_init();
    boot_screen_update_progress("Power HAL OK", 25);

    time_sync_init(wifi_networks, sizeof(wifi_networks) / sizeof(wifi_networks[0]));
    boot_screen_update_progress("Time sync OK", 35);

    Preferences prefs;
    prefs.begin("settings", true);
    uint8_t saved_brightness = prefs.getUChar("brightness", PIPBOY_DEFAULT_BRIGHTNESS);
    prefs.end();
#ifdef ARDUINO_T_EMBED_CC1101
    if (saved_brightness < 25) saved_brightness = PIPBOY_DEFAULT_BRIGHTNESS;
#endif
    instance.setBrightness(saved_brightness);

#ifndef ARDUINO_T_EMBED_CC1101
    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
#endif

    instance.onEvent([](DeviceEvent_t event, void *params, void *user_data) {
        if (event == POWER_EVENT) {
            PMUEventType_t pmu = instance.getPMUEventType(params);
            if (pmu == PMU_EVENT_KEY_CLICKED) {
                if (millis() - power_hal_last_wakeup_time() < 500) {
                    return;
                }
                power_hal_screen_toggle();
            }
        }
    });

    nfc_service_init();
    boot_screen_update_progress("NFC OK", 50);

    lora_service_init();
    boot_screen_update_progress("LoRa OK", 62);

    recon_service_init();
    boot_screen_update_progress("Recon OK", 72);

    rf_service_init();
    boot_screen_update_progress("RF OK", 82);

    api_init();
    boot_screen_update_progress("API OK", 90);

    api_set_event_callback([](const char *json) {
        ble_uart_send(json);
        web_push_log(json);
    });

    haptic_init();
    sound_settings_init();
    anti_thief_init();
    boot_screen_update_progress("System ready", 100);
    delay(600);

    boot_screen_hide();

    haptic_success();
    Serial.println("[INIT] Ready!\n");
}

void loop() {

    instance.loop();

#ifndef ARDUINO_T_EMBED_CC1101
    if (digitalRead(SENSOR_INT) == HIGH) {
        instance.sensor.update();
    }
#endif

    lv_timer_handler();

    uint32_t now = millis();
    if (now - last_update_ms >= UPDATE_INTERVAL) {
        last_update_ms = now;
        update_watchface_data();
    }

    time_sync_loop();

    nfc_service_loop();
    lora_service_loop();
    recon_service_loop();
    rf_service_loop();
    hid_service_loop();
    ble_uart_loop();
    api_loop();

#ifndef ARDUINO_T_EMBED_CC1101
    if (gps_app_is_enabled()) {
        instance.gps.loop();
        gps_app_background_update();
    }
#endif

    anti_thief_loop();

    if (watchface_alarm_is_ringing() || anti_thief_is_triggered() || anti_thief_is_countdown()) {
        power_hal_reset_activity();
    }

    web_server_loop();

    app_manager_update();

    int16_t tx, ty;
    if (instance.getPoint(&tx, &ty, 1) > 0) {
        if (power_hal_screen_is_off()) {
            power_hal_screen_toggle();
        }
        power_hal_reset_activity();
    }

#ifdef ARDUINO_T_EMBED_CC1101
    if (tembed_consume_activity()) {
        if (power_hal_screen_is_off()) {
            power_hal_screen_toggle();
        }
        power_hal_reset_activity();
    }
    static lv_obj_t *poweroff_banner = nullptr;
    static lv_obj_t *poweroff_lbl = nullptr;
    uint32_t bk_held = 0;
    TEmbedBackEvent bk_ev = tembed_poll_back_button(&bk_held);
    if (bk_ev == TEMBED_BK_HOLDING) {
        if (!poweroff_banner) {
            poweroff_banner = lv_obj_create(lv_layer_top());
            lv_obj_set_size(poweroff_banner, 210, 34);
            lv_obj_center(poweroff_banner);
            lv_obj_set_style_bg_color(poweroff_banner, lv_color_hex(0x140000), 0);
            lv_obj_set_style_bg_opa(poweroff_banner, LV_OPA_COVER, 0);
            lv_obj_set_style_border_color(poweroff_banner, lv_color_hex(0xFF3B30), 0);
            lv_obj_set_style_border_width(poweroff_banner, 2, 0);
            lv_obj_set_style_radius(poweroff_banner, 6, 0);
            lv_obj_clear_flag(poweroff_banner, LV_OBJ_FLAG_SCROLLABLE);
            poweroff_lbl = lv_label_create(poweroff_banner);
            lv_obj_set_style_text_color(poweroff_lbl, lv_color_hex(0xFF3B30), 0);
            lv_obj_set_style_text_font(poweroff_lbl, &tembed_font_bold_14, 0);
            lv_obj_center(poweroff_lbl);
        }
        int rem = (int)((5000 - bk_held + 999) / 1000);
        if (rem < 1) rem = 1;
        char pbuf[32];
        snprintf(pbuf, sizeof(pbuf), "POWER OFF IN %ds...", rem);
        lv_label_set_text(poweroff_lbl, pbuf);
        power_hal_reset_activity();
    } else if (bk_ev == TEMBED_BK_LONG_POWEROFF) {
        if (!poweroff_banner) {
            poweroff_banner = lv_obj_create(lv_layer_top());
            lv_obj_set_size(poweroff_banner, 210, 34);
            lv_obj_center(poweroff_banner);
            lv_obj_set_style_bg_color(poweroff_banner, lv_color_hex(0x140000), 0);
            lv_obj_set_style_bg_opa(poweroff_banner, LV_OPA_COVER, 0);
            lv_obj_set_style_border_color(poweroff_banner, lv_color_hex(0xFF3B30), 0);
            lv_obj_set_style_border_width(poweroff_banner, 2, 0);
            lv_obj_set_style_radius(poweroff_banner, 6, 0);
            lv_obj_clear_flag(poweroff_banner, LV_OBJ_FLAG_SCROLLABLE);
            poweroff_lbl = lv_label_create(poweroff_banner);
            lv_obj_set_style_text_color(poweroff_lbl, lv_color_hex(0xFF3B30), 0);
            lv_obj_set_style_text_font(poweroff_lbl, &tembed_font_bold_14, 0);
            lv_obj_center(poweroff_lbl);
        }
        lv_label_set_text(poweroff_lbl, "POWERING OFF...");
        lv_timer_handler();
        delay(60);
        lv_timer_handler();
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        tembed_power_off();
    } else if (bk_ev == TEMBED_BK_SHORT) {
        if (poweroff_banner) {
            lv_obj_delete(poweroff_banner);
            poweroff_banner = nullptr;
            poweroff_lbl = nullptr;
        }
        if (power_hal_screen_is_off()) {
            power_hal_screen_toggle();
        } else {
            lv_group_t *g = tembed_get_group();
            if (g && lv_group_get_editing(g)) {
                lv_group_set_editing(g, false);
            } else if (!watchface_alarm_is_ringing()) {
                app_manager_back();
            }
        }
        power_hal_reset_activity();
    } else {
        if (poweroff_banner) {
            lv_obj_delete(poweroff_banner);
            poweroff_banner = nullptr;
            poweroff_lbl = nullptr;
        }
    }
#else
    bool boot_btn = digitalRead(BOOT_BUTTON_PIN);
    if (!boot_btn && boot_btn_last) {
        if (power_hal_screen_is_off()) {
            power_hal_screen_toggle();
        } else if (!watchface_alarm_is_ringing()) {
            app_manager_back();
        }
        power_hal_reset_activity();
    }
    boot_btn_last = boot_btn;
#endif

    power_hal_check_sleep();

    watchface_set_sync_status(
        time_sync_wifi_connected(),
        time_sync_is_synced(),
        instance.gps.location.isValid()
    );

    delay(5);
}

static void update_watchface_data(void) {

    static uint32_t last_hw_rtc_read = 0;
    uint32_t now_ms = millis();
    if (now_ms - last_hw_rtc_read >= 30000UL) {
        last_hw_rtc_read = now_ms;
        instance.rtc.hwClockRead();
    }

    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 0)) {

        watchface_set_time(timeinfo.tm_hour, timeinfo.tm_min);
        watchface_set_seconds(timeinfo.tm_sec);

        watchface_set_date(timeinfo.tm_mday, timeinfo.tm_mon + 1,
                          timeinfo.tm_wday, 0);
    } else {

        RTC_DateTime dt = instance.rtc.getDateTime();
        watchface_set_time(dt.getHour(), dt.getMinute());
        watchface_set_seconds(dt.getSecond());
        uint8_t wd = instance.rtc.getDayOfWeek(dt.getDay(), dt.getMonth(), dt.getYear());
        watchface_set_date(dt.getDay(), dt.getMonth(), wd, 0);
    }

    uint8_t bat = power_hal_battery_percent();
    bool charging = power_hal_is_charging();
    watchface_set_battery(bat, charging);

    if (instance.gps.location.isValid()) {
        watchface_set_gps(
            instance.gps.location.lat(),
            instance.gps.location.lng(),
            instance.gps.altitude.meters()
        );
    } else {
        watchface_set_gps(NAN, NAN, 0.0f);
    }

    uint32_t steps = 0;
    if (step_counter) {
        steps = step_counter->getStepCount();
    }
    watchface_set_steps(steps, 5000);
    watchface_set_distance((steps * 0.7f) / 1000.0f);

    static uint32_t last_temp_read_ms = 0;
    static int16_t cached_temp = 25;
    static bool first_read = true;
    uint32_t current_ms = millis();

    if (first_read || (current_ms - last_temp_read_ms >= 1800000UL)) {
        first_read = false;
        last_temp_read_ms = current_ms;

        instance.pmu.enableTemperatureMeasure();
        delay(10);
        float t = instance.pmu.getTemperature();
        instance.pmu.disableTemperatureMeasure();
        if (!isnan(t)) {
            cached_temp = (int16_t)(t - 4.5f);
        }
    }
    watchface_set_temperature(cached_temp);
}

