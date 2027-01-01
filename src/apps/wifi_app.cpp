#include "wifi_app.h"
#include <WiFi.h>
#include <NimBLEDevice.h>
#include <LilyGoLib.h>
#include <cstdio>
#include "../config.h"
#include "../hal/haptic.h"
#include "../hal/time_sync.h"
#include "../web/web_server.h"
#include "../hal/ble_uart_service.h"
#include "app_common.h"
#ifdef ARDUINO_T_EMBED_CC1101
#include "../hal/wars_sync_service.h"
#include "../hal/power_hal.h"
#include "../hal/tembed_periph.h"
#endif

extern "C" int ieee80211_raw_frame_sanity_check(int32_t arg, int32_t arg2, int32_t arg3) {
    if (arg == 31337) return 1;
    else return 0;
}

#if __has_include("../wifi_config.h")
#include "../wifi_config.h"
#else
static const WiFiNetwork wifi_networks[] = {
    {"", "", false},
};
#endif

static lv_obj_t *scr = nullptr;
static lv_obj_t *lbl_status = nullptr;
static lv_obj_t *lbl_ip = nullptr;
static lv_obj_t *lbl_clients = nullptr;

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)

static lv_obj_t* make_btn(lv_obj_t *par, int x, int y, int w, int h, const char *txt, lv_event_cb_t cb) {
    lv_obj_t *btn = lv_button_create(par);
    lv_obj_set_size(btn, w, h); lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, BG, 0);
    lv_obj_set_style_border_color(btn, G, 0);
    lv_obj_set_style_border_color(btn, D, LV_STATE_DISABLED);
    lv_obj_set_style_border_width(btn, 1, 0);
    style_button_by_position(btn, y, h);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, G, 0);
    lv_obj_set_style_text_color(l, D, LV_STATE_DISABLED);
    lv_obj_center(l);
    return btn;
}

static volatile bool web_toggle_requested = false;
static volatile bool ble_toggle_requested = false;
static lv_obj_t *lbl_ble_status = nullptr;

static lv_obj_t *wifi_scan_list = nullptr;
static lv_obj_t *wifi_kbd_container = nullptr;
static lv_obj_t *ta_password = nullptr;
static lv_obj_t *kb_password = nullptr;
static char selected_ssid[64] = "";

#ifdef ARDUINO_T_EMBED_CC1101
enum WardrivePhase { WD_IDLE = 0, WD_WIFI_WAIT, WD_BLE_SCAN };
static WardrivePhase wd_phase = WD_IDLE;
static lv_obj_t *btn_wardrive = nullptr;
static lv_obj_t *lbl_wd_status = nullptr;
static uint32_t wd_wifi_logged = 0;
static uint32_t wd_ble_logged = 0;
static uint32_t wd_passes = 0;
static char wd_last_hit[48] = "READY";
static char wd_seen_macs[192][18];
static int wd_seen_count = 0;
static int wd_seen_head = 0;

static bool wd_mark_seen(const char *mac) {
    if (!mac || !mac[0]) return false;
    for (int i = 0; i < wd_seen_count; i++) {
        if (strcasecmp(wd_seen_macs[i], mac) == 0) return false;
    }
    strncpy(wd_seen_macs[wd_seen_head], mac, 17);
    wd_seen_macs[wd_seen_head][17] = '\0';
    wd_seen_head = (wd_seen_head + 1) % 192;
    if (wd_seen_count < 192) wd_seen_count++;
    return true;
}

static const char *wd_auth_str(wifi_auth_mode_t m) {
    switch (m) {
        case WIFI_AUTH_OPEN: return "OPEN";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA";
        case WIFI_AUTH_WPA2_PSK: return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
        case WIFI_AUTH_WPA3_PSK: return "WPA3";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "EAP";
        default: return "WPA2";
    }
}

static void wd_update_ui(void) {
    if (btn_wardrive) {
        lv_obj_t *l = lv_obj_get_child(btn_wardrive, 0);
        if (wd_phase == WD_IDLE) {
            if (l) lv_label_set_text(l, "WARDRIVING");
            lv_obj_set_style_border_color(btn_wardrive, G, 0);
        } else {
            if (l) lv_label_set_text(l, "STOP WARDRIV");
            lv_obj_set_style_border_color(btn_wardrive, lv_color_hex(0xFF3B30), 0);
        }
    }
    if (lbl_wd_status) {
        char buf[128];
        if (wd_phase == WD_IDLE) {
            snprintf(buf, sizeof(buf), "WDGWars: W:%lu B:%lu\n%s",
                     (unsigned long)wd_wifi_logged, (unsigned long)wd_ble_logged, wd_last_hit);
        } else {
            snprintf(buf, sizeof(buf), "WD #%lu | W:+%lu B:+%lu\n%s",
                     (unsigned long)wd_passes, (unsigned long)wd_wifi_logged,
                     (unsigned long)wd_ble_logged, wd_last_hit);
        }
        lv_label_set_text(lbl_wd_status, buf);
    }
}

static void wd_stop(void) {
    if (wd_phase == WD_IDLE) return;
    WiFi.scanDelete();
    if (NimBLEDevice::isInitialized() && NimBLEDevice::getScan()->isScanning()) {
        NimBLEDevice::getScan()->stop();
    }
    if (WiFi.status() != WL_CONNECTED && !web_server_is_active()) {
        WiFi.mode(WIFI_OFF);
    }
    wd_phase = WD_IDLE;
    wd_update_ui();
}

static void wd_start(void) {
    if (web_server_is_active()) web_server_stop();
    if (ble_uart_is_active()) ble_uart_stop();
    if (!tembed_sd_is_mounted()) {
        strcpy(wd_last_hit, "NO SD CARD!");
        wd_update_ui();
        return;
    }
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false);
    wd_wifi_logged = 0;
    wd_ble_logged = 0;
    wd_passes = 0;
    wd_seen_count = 0;
    wd_seen_head = 0;
    strcpy(wd_last_hit, "SCANNING WIFI+BLE...");
    WiFi.scanNetworks(true, true);
    wd_phase = WD_WIFI_WAIT;
    wd_update_ui();
}

static void toggle_wardrive_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (wd_phase == WD_IDLE) wd_start();
    else wd_stop();
}
#endif
static char scan_ssids[32][64];

static lv_obj_t *btn_clock = nullptr;
static lv_obj_t *clock_city_list = nullptr;

struct TimezoneMapping {
    const char *name;
    const char *tz_str;
};

static const TimezoneMapping timezoneMappings[] = {
    {"UTC-12 (Baker Island)", "GMT+12"},
    {"UTC-11 (Niue, Pago Pago)", "GMT+11"},
    {"UTC-10 (Honolulu, Papeete)", "GMT+10"},
    {"UTC-9 (Anchorage, Gambell)", "GMT+9"},
    {"UTC-9.5 (Marquesas Islands)", "GMT+9:30"},
    {"UTC-8 (Los Angeles, Vancouver)", "GMT+8"},
    {"UTC-7 (Denver, Edmonton)", "GMT+7"},
    {"UTC-6 (Mexico City, Chicago)", "GMT+6"},
    {"UTC-5 (New York, Toronto)", "GMT+5"},
    {"UTC-4 (Caracas, La Paz)", "GMT+4"},
    {"UTC-3 (Brasilia, Sao Paulo)", "GMT+3"},
    {"UTC-2 (South Georgia)", "GMT+2"},
    {"UTC-1 (Azores, Cape Verde)", "GMT+1"},
    {"UTC+0 (London, Lisbon)", "GMT0"},
    {"UTC+0.5 (Tehran)", "GMT-0:30"},
    {"UTC+1 (Berlin, Paris, Rome)", "GMT-1"},
    {"UTC+2 (Cairo, Athens, Joburg)", "GMT-2"},
    {"UTC+3 (Moscow, Istanbul)", "GMT-3"},
    {"UTC+3.5 (Tehran)", "GMT-3:30"},
    {"UTC+4 (Dubai, Baku)", "GST-4"},
    {"UTC+4.5 (Kabul)", "GMT-4:30"},
    {"UTC+5 (Karachi, Tashkent)", "GMT-5"},
    {"UTC+5.5 (New Delhi, Mumbai)", "GMT-5:30"},
    {"UTC+5.75 (Kathmandu)", "GMT-5:45"},
    {"UTC+6 (Dhaka, Almaty)", "GMT-6"},
    {"UTC+6.5 (Yangon)", "GMT-6:30"},
    {"UTC+7 (Bangkok, Jakarta)", "GMT-7"},
    {"UTC+8 (Beijing, Singapore)", "GMT-8"},
    {"UTC+8.75 (Eucla)", "GMT-8:45"},
    {"UTC+9 (Tokyo, Seoul)", "GMT-9"},
    {"UTC+9.5 (Adelaide, Darwin)", "GMT-9:30"},
    {"UTC+10 (Sydney, Vladivostok)", "GMT-10"},
    {"UTC+10.5 (Lord Howe Island)", "GMT-10:30"},
    {"UTC+11 (Solomon Islands)", "GMT-11"},
    {"UTC+12 (Auckland, Fiji)", "GMT-12"},
    {"UTC+12.75 (Chatham Islands)", "GMT-12:45"},
    {"UTC+13 (Tonga)", "GMT-13"},
    {"UTC+14 (Kiritimati)", "GMT-14"}
};

static void toggle_web_cb(lv_event_t *e) {
    (void)e; haptic_click();
    web_toggle_requested = true;
}

static void toggle_ble_cb(lv_event_t *e) {
    (void)e; haptic_click();
    ble_toggle_requested = true;
}

static void ntp_cb(lv_event_t *e) {
    (void)e; haptic_click();
    time_sync_force_retry();
    if (lbl_status) lv_label_set_text(lbl_status, "NTP SYNC REQUESTED...");
}

enum WifiConnectState {
    WIFI_CONN_IDLE,
    WIFI_CONN_START,
    WIFI_CONN_WAITING
};
static WifiConnectState conn_state = WIFI_CONN_IDLE;
static String connect_ssid = "";
static String connect_password = "";
static uint32_t conn_start_time = 0;
static bool conn_ble_was_adv = false;

static void wifi_connect_attempt(const char* ssid, const char* password) {
    connect_ssid = ssid;
    connect_password = password;
    conn_state = WIFI_CONN_START;

    if (lbl_status) lv_label_set_text(lbl_status, "WIFI CONNECTING...");
    if (lbl_ip) {
        char b[128];
        snprintf(b, sizeof(b), "SSID: %s\nConnecting...", ssid);
        lv_label_set_text(lbl_ip, b);
    }
}

static void scan_list_close_cb(lv_event_t *e) {
    haptic_click();
    if (wifi_scan_list) {
        lv_obj_delete(wifi_scan_list);
        wifi_scan_list = nullptr;
    }
    if (lbl_status) lv_label_set_text(lbl_status, "WIFI OFF");
    if (lbl_ip) lv_label_set_text(lbl_ip, "");
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

static void show_password_keyboard(void);

static void network_select_cb(lv_event_t *e) {
    haptic_click();
    const char *ssid = (const char *)lv_event_get_user_data(e);
    strncpy(selected_ssid, ssid, sizeof(selected_ssid)-1);
    selected_ssid[sizeof(selected_ssid)-1] = '\0';

    if (wifi_scan_list) {
        lv_obj_delete(wifi_scan_list);
        wifi_scan_list = nullptr;
    }

    show_password_keyboard();
}

static void show_scan_results(int n) {
    if (wifi_scan_list) {
        lv_obj_delete(wifi_scan_list);
        wifi_scan_list = nullptr;
    }

    wifi_scan_list = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(wifi_scan_list, 308, 158);
    lv_obj_center(wifi_scan_list);
    lv_obj_set_style_bg_color(wifi_scan_list, lv_color_hex(0x001010), 0);
    lv_obj_set_style_border_color(wifi_scan_list, G, 0);
    lv_obj_set_style_border_width(wifi_scan_list, 1, 0);
    lv_obj_set_style_radius(wifi_scan_list, 6, 0);
    lv_obj_set_scrollbar_mode(wifi_scan_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(wifi_scan_list, LV_DIR_VER);
    lv_obj_set_flex_flow(wifi_scan_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(wifi_scan_list, 4, 0);
    lv_obj_set_style_pad_row(wifi_scan_list, 3, 0);

    lv_obj_t *title = lv_label_create(wifi_scan_list);
    lv_label_set_text(title, "[ SELECT NETWORK ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);

    lv_obj_t *first_net = nullptr;
    int count = 0;
    for (int i = 0; i < n && count < 32; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;

        strncpy(scan_ssids[count], ssid.c_str(), sizeof(scan_ssids[count])-1);
        scan_ssids[count][sizeof(scan_ssids[count])-1] = '\0';

        lv_obj_t *btn = lv_button_create(wifi_scan_list);
        lv_obj_set_size(btn, LV_PCT(100), 26);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, D, 0);
        lv_obj_set_style_radius(btn, 4, 0);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_pad_all(btn, 2, 0);
        tembed_style_focus(btn);
        lv_obj_add_event_cb(btn, network_select_cb, LV_EVENT_CLICKED, (void*)scan_ssids[count]);

        lv_obj_t *lbl = lv_label_create(btn);
        char btn_text[80];
        snprintf(btn_text, sizeof(btn_text), "%s (%d dBm)", scan_ssids[count], WiFi.RSSI(i));
        lv_label_set_text(lbl, btn_text);
        lv_obj_set_style_text_font(lbl, &tembed_font_bold_12, 0);
        lv_obj_set_style_text_color(lbl, G, 0);
        lv_obj_center(lbl);
        if (!first_net) first_net = btn;
        count++;
    }

    lv_obj_t *btn_close = lv_button_create(wifi_scan_list);
    lv_obj_set_size(btn_close, LV_PCT(100), 24);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_set_style_radius(btn_close, 4, 0);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_set_style_pad_all(btn_close, 2, 0);
    tembed_style_focus(btn_close);
    lv_obj_add_event_cb(btn_close, scan_list_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "CANCEL");
    lv_obj_set_style_text_font(lbl_close, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(lbl_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_center(lbl_close);

    tembed_focus_obj(first_net ? first_net : btn_close);
#else
    lv_obj_set_size(wifi_scan_list, 410 - SAFE_LEFT * 2, 502 - SAFE_TOP - SAFE_BOTTOM - 60);
    lv_obj_set_pos(wifi_scan_list, SAFE_LEFT, SAFE_TOP + 55);
    lv_obj_set_style_bg_color(wifi_scan_list, lv_color_hex(0x001010), 0);
    lv_obj_set_style_border_color(wifi_scan_list, G, 0);
    lv_obj_set_style_border_width(wifi_scan_list, 1, 0);
    lv_obj_set_style_radius(wifi_scan_list, 20, 0);
    lv_obj_set_scrollbar_mode(wifi_scan_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(wifi_scan_list, LV_DIR_VER);
    lv_obj_set_flex_flow(wifi_scan_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(wifi_scan_list, 10, 0);

    lv_obj_t *title = lv_label_create(wifi_scan_list);
    lv_label_set_text(title, "SELECT NETWORK");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);

    lv_obj_t *btn_close = lv_button_create(wifi_scan_list);
    lv_obj_set_size(btn_close, LV_PCT(100), 48);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_set_style_radius(btn_close, 12, 0);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_add_event_cb(btn_close, scan_list_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "CANCEL");
    lv_obj_set_style_text_color(lbl_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_center(lbl_close);

    int count = 0;
    for (int i = 0; i < n && count < 32; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;

        strncpy(scan_ssids[count], ssid.c_str(), sizeof(scan_ssids[count])-1);
        scan_ssids[count][sizeof(scan_ssids[count])-1] = '\0';

        lv_obj_t *btn = lv_button_create(wifi_scan_list);
        lv_obj_set_size(btn, LV_PCT(100), 48);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, D, 0);
        lv_obj_set_style_radius(btn, 0, 0);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_add_event_cb(btn, network_select_cb, LV_EVENT_CLICKED, (void*)scan_ssids[count]);

        lv_obj_t *lbl = lv_label_create(btn);
        char btn_text[80];
        snprintf(btn_text, sizeof(btn_text), "%s (%d dBm)", scan_ssids[count], WiFi.RSSI(i));
        lv_label_set_text(lbl, btn_text);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(lbl, G, 0);
        lv_obj_center(lbl);

        count++;
    }
#endif
}

static void kb_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        haptic_click();
        String pwd = "";
        if (ta_password) {
            pwd = lv_textarea_get_text(ta_password);
        }

        if (wifi_kbd_container) {
            lv_obj_delete(wifi_kbd_container);
            wifi_kbd_container = nullptr;
            ta_password = nullptr;
            kb_password = nullptr;
        }

        if (scr) {
            lv_obj_invalidate(scr);
        }

        wifi_connect_attempt(selected_ssid, pwd.c_str());

    } else if (code == LV_EVENT_CANCEL) {
        haptic_click();
        if (wifi_kbd_container) {
            lv_obj_delete(wifi_kbd_container);
            wifi_kbd_container = nullptr;
            ta_password = nullptr;
            kb_password = nullptr;
        }
        if (lbl_status) lv_label_set_text(lbl_status, "WIFI OFF");
        if (lbl_ip) lv_label_set_text(lbl_ip, "");
        if (scr) {
            lv_obj_invalidate(scr);
        }
    }
}

static void show_password_keyboard(void) {
    wifi_kbd_container = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(wifi_kbd_container);
    lv_obj_set_size(wifi_kbd_container, 320, 170);
    lv_obj_set_pos(wifi_kbd_container, 0, 0);
    lv_obj_set_style_bg_color(wifi_kbd_container, BG, 0);
    lv_obj_set_style_bg_opa(wifi_kbd_container, LV_OPA_COVER, 0);
    lv_obj_clear_flag(wifi_kbd_container, LV_OBJ_FLAG_SCROLLABLE);

    ta_password = lv_textarea_create(wifi_kbd_container);
    lv_textarea_set_password_mode(ta_password, true);
    lv_textarea_set_one_line(ta_password, true);
    lv_textarea_set_placeholder_text(ta_password, selected_ssid);
    lv_obj_set_size(ta_password, 244, 22);
    lv_obj_set_pos(ta_password, 4, 2);

    lv_obj_t *btn_cancel = tembed_make_btn(wifi_kbd_container, 64, 22, "CANCEL", [](lv_event_t *e){
        (void)e;
        if (wifi_kbd_container) {
            lv_obj_delete(wifi_kbd_container);
            wifi_kbd_container = nullptr;
            ta_password = nullptr;
            kb_password = nullptr;
        }
        if (lbl_status) lv_label_set_text(lbl_status, "WIFI OFF");
        if (lbl_ip) lv_label_set_text(lbl_ip, "");
        if (scr) lv_obj_invalidate(scr);
    });
    lv_obj_set_pos(btn_cancel, 252, 2);

    kb_password = lv_keyboard_create(wifi_kbd_container);
    lv_keyboard_set_textarea(kb_password, ta_password);
    lv_obj_set_size(kb_password, 312, 126);
    lv_obj_set_pos(kb_password, 4, 28);
    lv_obj_add_event_cb(kb_password, kb_event_cb, LV_EVENT_ALL, nullptr);

    style_pipboy_keyboard(kb_password, ta_password);
    tembed_focus_keyboard(kb_password, true);
#else
    lv_obj_set_size(wifi_kbd_container, 410, 502);
    lv_obj_set_pos(wifi_kbd_container, 0, 0);
    lv_obj_set_style_bg_color(wifi_kbd_container, BG, 0);
    lv_obj_set_style_bg_opa(wifi_kbd_container, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(wifi_kbd_container, 10, 0);
    lv_obj_clear_flag(wifi_kbd_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(wifi_kbd_container);
    char title_text[128];
    snprintf(title_text, sizeof(title_text), "Password for:\n%s", selected_ssid);
    lv_label_set_text(title, title_text);
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 10);

    ta_password = lv_textarea_create(wifi_kbd_container);
    lv_textarea_set_password_mode(ta_password, true);
    lv_textarea_set_one_line(ta_password, true);
    lv_obj_set_size(ta_password, 410 - 40, 50);
    lv_obj_align(ta_password, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 75);

    kb_password = lv_keyboard_create(wifi_kbd_container);
    lv_keyboard_set_textarea(kb_password, ta_password);
    lv_obj_set_size(kb_password, 410 - 20, 260);
    lv_obj_align(kb_password, LV_ALIGN_BOTTOM_MID, 0, -SAFE_BOTTOM);
    lv_obj_add_event_cb(kb_password, kb_event_cb, LV_EVENT_ALL, nullptr);

    style_pipboy_keyboard(kb_password, ta_password);
#endif
}

static void toggle_wifi_cb(lv_event_t *e) {
    (void)e; haptic_click();

    if (WiFi.status() == WL_CONNECTED || WiFi.getMode() != WIFI_OFF) {
        WiFi.disconnect(false);
        WiFi.mode(WIFI_OFF);
        if (lbl_status) lv_label_set_text(lbl_status, "WIFI OFF");
        if (lbl_ip) lv_label_set_text(lbl_ip, "");
    } else {
        if (lbl_status) lv_label_set_text(lbl_status, "WIFI SCANNING...");
        if (lbl_ip) lv_label_set_text(lbl_ip, "Searching networks...");
        for (int i = 0; i < 10; i++) {
            instance.loop();
            lv_timer_handler();
            delay(20);
        }

        bool ble_was_adv = false;
        if (NimBLEDevice::isInitialized() && NimBLEDevice::getAdvertising()->isAdvertising()) {
            NimBLEDevice::getAdvertising()->stop();
            ble_was_adv = true;
        }

        WiFi.mode(WIFI_STA);
        int n = WiFi.scanNetworks();

        if (ble_was_adv && NimBLEDevice::isInitialized()) {
            NimBLEDevice::getAdvertising()->start();
        }

        if (n <= 0) {
            if (lbl_status) lv_label_set_text(lbl_status, "SCAN FAILED");
            if (lbl_ip) lv_label_set_text(lbl_ip, "No networks found");
            WiFi.mode(WIFI_OFF);
            return;
        }

        bool found_saved = false;
        String saved_ssid, saved_password;

        time_sync_load_networks();
        int saved_count = time_sync_get_saved_network_count();

        for (int i = 0; i < n; i++) {
            String s = WiFi.SSID(i);
            for (int j = 0; j < saved_count; j++) {
                String s_ssid, s_pwd;
                bool s_hidden;
                if (time_sync_get_saved_network(j, s_ssid, s_pwd, s_hidden)) {
                    if (s == s_ssid && s_ssid.length() > 0) {
                        found_saved = true;
                        saved_ssid = s_ssid;
                        saved_password = s_pwd;
                        break;
                    }
                }
            }
            if (found_saved) break;
        }

        if (found_saved) {
            wifi_connect_attempt(saved_ssid.c_str(), saved_password.c_str());
        } else {
            show_scan_results(n);
        }
    }
}

static void city_list_close_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (clock_city_list) {
        lv_obj_delete(clock_city_list);
        clock_city_list = nullptr;
    }
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

static void city_select_cb(lv_event_t *e) {
    haptic_click();
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < (int)(sizeof(timezoneMappings) / sizeof(timezoneMappings[0]))) {
        time_sync_set_timezone(timezoneMappings[idx].tz_str);
        time_sync_force_retry();
        if (lbl_status) {
            char b[128];
            snprintf(b, sizeof(b), "TZ: %s\nNTP RETRYING...", timezoneMappings[idx].name);
            lv_label_set_text(lbl_status, b);
        }
    }
    if (clock_city_list) {
        lv_obj_delete(clock_city_list);
        clock_city_list = nullptr;
    }
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

static void show_city_list(void) {
    if (clock_city_list) {
        lv_obj_delete(clock_city_list);
        clock_city_list = nullptr;
    }

    clock_city_list = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(clock_city_list, 308, 158);
    lv_obj_center(clock_city_list);
    lv_obj_set_style_bg_color(clock_city_list, lv_color_hex(0x001010), 0);
    lv_obj_set_style_border_color(clock_city_list, G, 0);
    lv_obj_set_style_border_width(clock_city_list, 1, 0);
    lv_obj_set_style_radius(clock_city_list, 6, 0);
    lv_obj_set_scrollbar_mode(clock_city_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(clock_city_list, LV_DIR_VER);
    lv_obj_set_flex_flow(clock_city_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(clock_city_list, 4, 0);
    lv_obj_set_style_pad_row(clock_city_list, 3, 0);

    lv_obj_t *title = lv_label_create(clock_city_list);
    lv_label_set_text(title, "[ SELECT TIMEZONE ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);

    lv_obj_t *btn_close = lv_button_create(clock_city_list);
    lv_obj_set_size(btn_close, LV_PCT(100), 24);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_set_style_radius(btn_close, 4, 0);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_set_style_pad_all(btn_close, 2, 0);
    tembed_style_focus(btn_close);
    lv_obj_add_event_cb(btn_close, city_list_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "CANCEL");
    lv_obj_set_style_text_font(lbl_close, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(lbl_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_center(lbl_close);

    int count = sizeof(timezoneMappings) / sizeof(timezoneMappings[0]);
    lv_obj_t *first_tz = nullptr;
    for (int i = 0; i < count; i++) {
        lv_obj_t *btn = lv_button_create(clock_city_list);
        lv_obj_set_size(btn, LV_PCT(100), 26);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, D, 0);
        lv_obj_set_style_radius(btn, 4, 0);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_pad_all(btn, 2, 0);
        tembed_style_focus(btn);
        lv_obj_add_event_cb(btn, city_select_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, timezoneMappings[i].name);
        lv_obj_set_style_text_font(lbl, &tembed_font_bold_12, 0);
        lv_obj_set_style_text_color(lbl, G, 0);
        lv_obj_center(lbl);
        if (!first_tz) first_tz = btn;
    }
    tembed_focus_obj(first_tz ? first_tz : btn_close);
#else
    lv_obj_set_size(clock_city_list, 410 - SAFE_LEFT * 2, 502 - SAFE_TOP - SAFE_BOTTOM - 60);
    lv_obj_set_pos(clock_city_list, SAFE_LEFT, SAFE_TOP + 55);
    lv_obj_set_style_bg_color(clock_city_list, lv_color_hex(0x001010), 0);
    lv_obj_set_style_border_color(clock_city_list, G, 0);
    lv_obj_set_style_border_width(clock_city_list, 1, 0);
    lv_obj_set_style_radius(clock_city_list, 20, 0);
    lv_obj_set_scrollbar_mode(clock_city_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(clock_city_list, LV_DIR_VER);
    lv_obj_set_flex_flow(clock_city_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(clock_city_list, 10, 0);

    lv_obj_t *title = lv_label_create(clock_city_list);
    lv_label_set_text(title, "SELECT TIMEZONE");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);

    lv_obj_t *btn_close = lv_button_create(clock_city_list);
    lv_obj_set_size(btn_close, LV_PCT(100), 48);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_set_style_radius(btn_close, 12, 0);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_add_event_cb(btn_close, city_list_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "CANCEL");
    lv_obj_set_style_text_color(lbl_close, lv_color_hex(0xFF3B30), 0);
    lv_obj_center(lbl_close);

    int count = sizeof(timezoneMappings) / sizeof(timezoneMappings[0]);
    for (int i = 0; i < count; i++) {
        lv_obj_t *btn = lv_button_create(clock_city_list);
        lv_obj_set_size(btn, LV_PCT(100), 48);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, D, 0);
        lv_obj_set_style_radius(btn, 0, 0);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_add_event_cb(btn, city_select_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, timezoneMappings[i].name);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(lbl, G, 0);
        lv_obj_center(lbl);
    }
#endif
}

static void toggle_clock_cb(lv_event_t *e) {
    (void)e; haptic_click();
    show_city_list();
}

void wifi_app_create(lv_obj_t *parent) {
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

#ifdef ARDUINO_T_EMBED_CC1101
    tembed_make_topbar(scr, "[ WiFi / WEB ]", &lbl_status);
    if (lbl_status) {
        if (web_server_is_active()) lv_label_set_text(lbl_status, "WEB ON");
        else if (WiFi.status() == WL_CONNECTED) lv_label_set_text(lbl_status, "CONNECTED");
        else lv_label_set_text(lbl_status, "WIFI OFF");
        lv_obj_set_style_text_color(lbl_status, G, 0);
    }

    lv_obj_t *left = lv_obj_create(scr);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 132, 144);
    lv_obj_set_pos(left, 4, 22);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(left, 3, 0);
    lv_obj_set_style_pad_row(left, 4, 0);
    lv_obj_set_scroll_dir(left, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(left, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *btn_web = tembed_make_btn(left, 124, 25, "WEB ON/OFF", [](lv_event_t *e){
        wd_stop();
        toggle_web_cb(e);
    });
    btn_wardrive = tembed_make_btn(left, 124, 25, "WARDRIVING", toggle_wardrive_cb);
    tembed_make_btn(left, 124, 25, "WIFI SCAN", toggle_wifi_cb);
    tembed_make_btn(left, 124, 25, "NTP SYNC", ntp_cb);
    btn_clock = tembed_make_btn(left, 124, 25, "TIMEZONE", toggle_clock_cb);

    lv_obj_t *right = lv_obj_create(scr);
    lv_obj_remove_style_all(right);
    lv_obj_set_size(right, 176, 144);
    lv_obj_set_pos(right, 140, 22);
    lv_obj_set_style_bg_color(right, APP_DARK, 0);
    lv_obj_set_style_bg_opa(right, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(right, D, 0);
    lv_obj_set_style_border_width(right, 1, 0);
    lv_obj_set_style_pad_all(right, 4, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(right, 3, 0);

    lbl_ip = lv_label_create(right);
    if (web_server_is_active()) {
        char b[64]; snprintf(b, sizeof(b), "AP: SCR Terminal\nIP: %s", web_server_get_ip());
        lv_label_set_text(lbl_ip, b);
    } else if (WiFi.status() == WL_CONNECTED) {
        char b[64]; snprintf(b, sizeof(b), "SSID: %s\nIP: %s", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
        lv_label_set_text(lbl_ip, b);
    } else {
        lv_label_set_text(lbl_ip, "WiFi: Disconnected");
    }
    lv_obj_set_width(lbl_ip, 166);
    lv_label_set_long_mode(lbl_ip, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(lbl_ip, G, 0);
    lv_obj_set_style_text_font(lbl_ip, &tembed_font_bold_14, 0);

    lbl_clients = lv_label_create(right);
    lv_label_set_text(lbl_clients, "");
    lv_obj_set_style_text_color(lbl_clients, D, 0);
    lv_obj_set_style_text_font(lbl_clients, &tembed_font_bold_12, 0);

    lbl_wd_status = lv_label_create(right);
    lv_label_set_text(lbl_wd_status, "WDGWars: READY\nSaved to SD for Sync");
    lv_obj_set_width(lbl_wd_status, 166);
    lv_label_set_long_mode(lbl_wd_status, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(lbl_wd_status, D, 0);
    lv_obj_set_style_text_font(lbl_wd_status, &tembed_font_bold_12, 0);

    lv_obj_t *hint = lv_label_create(right);
    lv_label_set_text(hint, "AP: SCR Terminal\nPass: pip12345\nURL: 192.168.4.1");
    lv_obj_set_style_text_color(hint, D, 0);
    lv_obj_set_style_text_font(hint, &tembed_font_bold_12, 0);

    tembed_focus_obj(btn_web);
#else
    int x = SAFE_LEFT + 10;
    int y = SAFE_TOP;

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "[ WiFi / WEB ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, y);

    y += 25;
    lbl_status = lv_label_create(scr);
    if (web_server_is_active()) {
        lv_label_set_text(lbl_status, "WEB SERVER ON");
    } else if (WiFi.status() == WL_CONNECTED) {
        lv_label_set_text(lbl_status, "CONNECTED");
    } else {
        lv_label_set_text(lbl_status, "WIFI OFF");
    }
    lv_obj_set_style_text_color(lbl_status, G, 0);
    lv_obj_set_style_text_font(lbl_status, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_status, x, y);

    y += 20;
    lbl_ip = lv_label_create(scr);
    if (web_server_is_active()) {
        char b[64]; snprintf(b, sizeof(b), "AP: SCR Terminal\nIP: %s", web_server_get_ip());
        lv_label_set_text(lbl_ip, b);
    } else if (WiFi.status() == WL_CONNECTED) {
        char b[64]; snprintf(b, sizeof(b), "SSID: %s\nIP: %s", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
        lv_label_set_text(lbl_ip, b);
    } else {
        lv_label_set_text(lbl_ip, "");
    }
    lv_obj_set_style_text_color(lbl_ip, D, 0);
    lv_obj_set_style_text_font(lbl_ip, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_ip, x, y);
    lv_obj_set_width(lbl_ip, 340);
    lv_label_set_long_mode(lbl_ip, LV_LABEL_LONG_WRAP);

    y += 34;
    lbl_clients = lv_label_create(scr);
    lv_label_set_text(lbl_clients, "");
    lv_obj_set_style_text_color(lbl_clients, D, 0);
    lv_obj_set_style_text_font(lbl_clients, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(lbl_clients, x, y);

    y += 18;
    int bw = 340, bh = 44;
    make_btn(scr, x, y, bw, bh, LV_SYMBOL_WIFI " WEB SERVER ON / OFF", toggle_web_cb);

    y += bh + 6;
    make_btn(scr, x, y, bw, 44, LV_SYMBOL_BLUETOOTH " Watch Dogs Connect", toggle_ble_cb);

    y += 44 + 6;
    lbl_ble_status = lv_label_create(scr);
    lv_label_set_text(lbl_ble_status, ble_uart_is_connected() ? "BLE: CONNECTED" : "BLE: OFF");
    lv_obj_set_style_text_color(lbl_ble_status, D, 0);
    lv_obj_set_style_text_font(lbl_ble_status, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(lbl_ble_status, x, y);

    y += 18;
    make_btn(scr, x, y, bw, 44, LV_SYMBOL_REFRESH " NTP SYNC", ntp_cb);

    y += 44 + 6;
    make_btn(scr, x, y, 165, 44, "WIFI ON/OFF", toggle_wifi_cb);
    btn_clock = make_btn(scr, x + 175, y, 165, 44, "CLOCK", toggle_clock_cb);

    y += 44 + 6;
    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "1. Tap WEB ON/OFF\n2. Connect phone to\n   WiFi: SCR Terminal\n   Pass: pip12345\n3. Open 192.168.4.1");
    lv_obj_set_style_text_color(hint, D, 0);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(hint, x, y);
    lv_obj_set_width(hint, 340);
#endif
}
void wifi_app_update(void) {
    if (!scr) return;

    if (conn_state == WIFI_CONN_START) {
        conn_ble_was_adv = false;
        if (NimBLEDevice::isInitialized() && NimBLEDevice::getAdvertising()->isAdvertising()) {
            NimBLEDevice::getAdvertising()->stop();
            conn_ble_was_adv = true;
        }

        WiFi.disconnect(false);
        WiFi.mode(WIFI_STA);
        WiFi.begin(connect_ssid.c_str(), connect_password.c_str());
        conn_start_time = millis();
        conn_state = WIFI_CONN_WAITING;
    }
    else if (conn_state == WIFI_CONN_WAITING) {
        if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
            if (lbl_status) lv_label_set_text(lbl_status, "CONNECTED");
            if (lbl_ip) {
                char b[128];
                snprintf(b, sizeof(b), "SSID: %s\nIP: %s", connect_ssid.c_str(), WiFi.localIP().toString().c_str());
                lv_label_set_text(lbl_ip, b);
            }
            time_sync_save_network(connect_ssid.c_str(), connect_password.c_str(), false);

            if (conn_ble_was_adv && NimBLEDevice::isInitialized()) {
                NimBLEDevice::getAdvertising()->start();
            }
            conn_state = WIFI_CONN_IDLE;
        }
        else if (millis() - conn_start_time >= 15000UL) {
            WiFi.disconnect(false);
            WiFi.mode(WIFI_OFF);
            if (lbl_status) lv_label_set_text(lbl_status, "NO CONNECTION");
            if (lbl_ip) lv_label_set_text(lbl_ip, "FAILED");

            if (conn_ble_was_adv && NimBLEDevice::isInitialized()) {
                NimBLEDevice::getAdvertising()->start();
            }
            conn_state = WIFI_CONN_IDLE;
        }
    }

    if (btn_clock) {
        if (WiFi.status() == WL_CONNECTED) {
            lv_obj_remove_state(btn_clock, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(btn_clock, LV_STATE_DISABLED);
        }
    }

    if (web_toggle_requested) {
        web_toggle_requested = false;
        if (web_server_is_active()) {
            web_server_stop();
            if (lbl_status) lv_label_set_text(lbl_status, "WEB SERVER OFF");
            if (lbl_ip) lv_label_set_text(lbl_ip, "");
            if (lbl_clients) lv_label_set_text(lbl_clients, "");
        } else {
            if (ble_uart_is_active()) {
                ble_uart_stop();
            }
            if (lbl_status) lv_label_set_text(lbl_status, "STARTING AP...");
            for (int i = 0; i < 10; i++) {
                instance.loop();
                lv_timer_handler();
                delay(20);
            }
            web_server_init();
            if (lbl_status) lv_label_set_text(lbl_status, "WEB SERVER ON");
            if (lbl_ip) {
                char b[64]; snprintf(b, sizeof(b), "AP: SCR Terminal\nIP: %s", web_server_get_ip());
                lv_label_set_text(lbl_ip, b);
            }
        }
    }

    if (ble_toggle_requested) {
        ble_toggle_requested = false;
        if (ble_uart_is_active()) {
            ble_uart_stop();
        } else {
            if (web_server_is_active()) {
                web_server_stop();
                if (lbl_status) lv_label_set_text(lbl_status, "WEB SERVER OFF");
                if (lbl_ip) lv_label_set_text(lbl_ip, "");
                if (lbl_clients) lv_label_set_text(lbl_clients, "");
            }
            ble_uart_init();
        }
    }

    if (lbl_ble_status) {
        if (!ble_uart_is_active())
            lv_label_set_text(lbl_ble_status, "BLE: OFF");
        else if (ble_uart_is_connected())
            lv_label_set_text(lbl_ble_status, "BLE: CONNECTED");
        else
            lv_label_set_text(lbl_ble_status, "BLE: ADVERTISING...");
    }
    if (lbl_clients && web_server_is_active()) {
        char b[32]; snprintf(b, sizeof(b), "Clients: %d", WiFi.softAPgetStationNum());
        lv_label_set_text(lbl_clients, b);
    }

#ifdef ARDUINO_T_EMBED_CC1101
    if (wd_phase != WD_IDLE) {
        power_hal_reset_activity();
        if (wd_phase == WD_WIFI_WAIT) {
            int n = WiFi.scanComplete();
            if (n >= 0) {
                for (int i = 0; i < n; i++) {
                    String bssid = WiFi.BSSIDstr(i);
                    if (wd_mark_seen(bssid.c_str())) {
                        String ssid = WiFi.SSID(i);
                        if (ssid.isEmpty()) ssid = "<HIDDEN>";
                        wars_sync_log_wifi(bssid.c_str(), ssid.c_str(),
                                           wd_auth_str(WiFi.encryptionType(i)),
                                           WiFi.channel(i), WiFi.RSSI(i));
                        wd_wifi_logged++;
                        snprintf(wd_last_hit, sizeof(wd_last_hit), "W: %s", ssid.c_str());
                    }
                }
                WiFi.scanDelete();
                wd_phase = WD_BLE_SCAN;
                wd_update_ui();
            } else if (n == WIFI_SCAN_FAILED) {
                WiFi.scanDelete();
                wd_phase = WD_BLE_SCAN;
            }
        } else if (wd_phase == WD_BLE_SCAN) {
            if (WiFi.getMode() != WIFI_OFF) {
                WiFi.mode(WIFI_OFF);
                delay(40);
            }
            if (!NimBLEDevice::isInitialized()) {
                NimBLEDevice::init("SCR-Wardrive");
            }
            NimBLEScan *scan = NimBLEDevice::getScan();
            if (scan) {
                if (scan->isScanning()) scan->stop();
                scan->setScanCallbacks(nullptr, false);
                scan->setDuplicateFilter(false);
                scan->setMaxResults(48);
                scan->setActiveScan(true);
                scan->setInterval(100);
                scan->setWindow(99);
                NimBLEScanResults res = scan->getResults(1500, false);
                int cnt = res.getCount();
                for (int i = 0; i < cnt; i++) {
                    const NimBLEAdvertisedDevice *dev = res.getDevice(i);
                    if (!dev) continue;
                    std::string mac = dev->getAddress().toString();
                    if (wd_mark_seen(mac.c_str())) {
                        std::string nm = dev->getName();
                        wars_sync_log_ble(mac.c_str(), nm.empty() ? "Unknown" : nm.c_str(), dev->getRSSI());
                        wd_ble_logged++;
                        snprintf(wd_last_hit, sizeof(wd_last_hit), "B: %s",
                                 nm.empty() ? mac.c_str() : nm.c_str());
                    }
                }
                scan->clearResults();
            }
            wd_passes++;
            tembed_rgb_flash(0, 100, 40, 40);
            wd_update_ui();
            WiFi.mode(WIFI_STA);
            WiFi.scanNetworks(true, true);
            wd_phase = WD_WIFI_WAIT;
        }
    }
#endif
}

void wifi_app_destroy(void) {
#ifdef ARDUINO_T_EMBED_CC1101
    wd_stop();
    btn_wardrive = nullptr;
    lbl_wd_status = nullptr;
#endif
    conn_state = WIFI_CONN_IDLE;
    scr = nullptr;
    wifi_scan_list = nullptr;
    wifi_kbd_container = nullptr;
    ta_password = nullptr;
    kb_password = nullptr;
    btn_clock = nullptr;
    clock_city_list = nullptr;
    lbl_status = nullptr;
    lbl_ip = nullptr;
    lbl_ble_status = nullptr;
    lbl_clients = nullptr;
}

