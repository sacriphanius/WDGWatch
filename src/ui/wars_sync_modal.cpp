#include "wars_sync_modal.h"
#include <LilyGoLib.h>
#include "../config.h"
#include "../ui/theme.h"
#include "../hal/haptic.h"
#include "../hal/wars_sync_service.h"
#include "../apps/app_common.h"

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)

static lv_obj_t *wars_modal = nullptr;
static lv_obj_t *lbl_console = nullptr;
static lv_obj_t *lbl_key_status = nullptr;
static lv_obj_t *btn_sync = nullptr;
static lv_obj_t *btn_profile = nullptr;
static bool sync_in_progress = false;

static String console_log = "";

static void append_console(const char* text) {
    console_log += text;
    console_log += "\n";
    if (lbl_console) {
        lv_label_set_text(lbl_console, console_log.c_str());
        lv_refr_now(nullptr);
    }
}

static void status_callback(const char* msg) {
    char buf[128];
    snprintf(buf, sizeof(buf), "#00E5FF > %s#", msg);
    append_console(buf);
}

static void sync_click_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (sync_in_progress) return;

    sync_in_progress = true;
    console_log = "";
    append_console("#00FF00 === WDGWARS DATA SYNC ===#");

    char key[65] = "";
    if (!wars_sync_read_key(key, sizeof(key))) {
        append_console("#FF3B30 [ERR] SD /wdgwars/key.txt not found!#");
        append_console("#FFCC00 Please create /wdgwars/key.txt with your API key.#");
        sync_in_progress = false;
        return;
    }

    char key_short[16];
    snprintf(key_short, sizeof(key_short), "%.8s...", key);
    char buf[128];
    snprintf(buf, sizeof(buf), "#00FF00 [OK] API Key Verified:# #00E5FF %s#", key_short);
    append_console(buf);
    append_console("#FFCC00 Uploading CSV logs to server...#");

    WarsSyncStats stats = wars_sync_upload_data(status_callback);

    if (stats.success) {
        snprintf(buf, sizeof(buf), "#00FF00 [OK] UPLOAD COMPLETE!#\n -> #00FF00 WiFi APs: %d# | #FFA500 BLE: %d#\n -> #00E5FF Mesh: %d# | #FF00FF Aircraft: %d#",
                 stats.wifi_count, stats.ble_count, stats.mesh_count, stats.aircraft_count);
        append_console(buf);
        snprintf(buf, sizeof(buf), "#00FF00 [OK] SERVER STATUS:# #00FF00 %s#", stats.message);
        append_console(buf);
        haptic_alarm();
    } else {
        snprintf(buf, sizeof(buf), "#FF3B30 [FAIL] SYNC FAILED:# #FFCC00 %s#", stats.message);
        append_console(buf);
    }

    sync_in_progress = false;
}

static void profile_click_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    if (sync_in_progress) return;

    sync_in_progress = true;
    console_log = "";
    append_console("#00FF00 === WDGWARS AGENT PROFILE ===#");

    WarsProfileData profile = wars_sync_fetch_profile();

    if (profile.valid) {
        char buf[256];
        snprintf(buf, sizeof(buf), "Agent: #00FF00 %s# | Gang: #FFA500 %s#\nRank: #00E5FF #%d# | Level: #FFD700 Lv.%d (%s)#\nXP: #FF9900 %lu XP#",
                 profile.username, profile.gang, profile.rank, profile.level, profile.level_title, (unsigned long)profile.xp);
        append_console(buf);
        if (strlen(profile.badges_str) > 0) {
            snprintf(buf, sizeof(buf), "Badges (%d): #FFD700 %s#", profile.badges_count, profile.badges_str);
            append_console(buf);
        }
        haptic_alarm();
    } else {
        append_console("#FF3B30 [FAIL] Profile Fetch Failed!#");
        append_console("#FFCC00 Check Wi-Fi & /wdgwars/key.txt API key.#");
    }

    sync_in_progress = false;
}

static void close_modal_cb(lv_event_t *e) {
    (void)e;
    haptic_click();
    wars_sync_close_modal();
}

void wars_sync_open_modal(void) {
    if (wars_modal) return;

    wars_modal = lv_obj_create(lv_screen_active());
    lv_obj_set_size(wars_modal, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(wars_modal, 0, 0);
    lv_obj_set_style_bg_color(wars_modal, BG, 0);
    lv_obj_set_style_bg_opa(wars_modal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(wars_modal, G, 0);
    lv_obj_set_style_border_width(wars_modal, 1, 0);
    lv_obj_set_style_pad_all(wars_modal, 0, 0);
    lv_obj_clear_flag(wars_modal, LV_OBJ_FLAG_SCROLLABLE);

#ifdef ARDUINO_T_EMBED_CC1101
    lv_obj_t *tbar = lv_obj_create(wars_modal);
    lv_obj_remove_style_all(tbar);
    lv_obj_set_size(tbar, 320, 20);
    lv_obj_set_pos(tbar, 0, 0);
    lv_obj_set_style_bg_color(tbar, APP_DARK, 0);
    lv_obj_set_style_bg_opa(tbar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(tbar, D, 0);
    lv_obj_set_style_border_width(tbar, 1, 0);
    lv_obj_set_style_border_side(tbar, LV_BORDER_SIDE_BOTTOM, 0);

    lv_obj_t *title = lv_label_create(tbar);
    lv_label_set_text(title, "[ WDGWARS SYNC ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &tembed_font_bold_14, 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 6, 0);

    lbl_key_status = lv_label_create(tbar);
    lv_label_set_recolor(lbl_key_status, true);
    lv_label_set_text(lbl_key_status, wars_sync_has_key() ? "#00FF00 KEY OK#" : "#FFCC00 NO KEY#");
    lv_obj_set_style_text_font(lbl_key_status, &tembed_font_bold_12, 0);
    lv_obj_align(lbl_key_status, LV_ALIGN_RIGHT_MID, -6, 0);

    lv_obj_t *log_box = lv_obj_create(wars_modal);
    lv_obj_set_size(log_box, 192, 142);
    lv_obj_set_pos(log_box, 4, 24);
    lv_obj_set_style_bg_color(log_box, BG, 0);
    lv_obj_set_style_bg_opa(log_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(log_box, D, 0);
    lv_obj_set_style_border_width(log_box, 1, 0);
    lv_obj_set_style_pad_all(log_box, 4, 0);
    lv_obj_set_scrollbar_mode(log_box, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(log_box, LV_OBJ_FLAG_SCROLLABLE);

    lbl_console = lv_label_create(log_box);
    lv_label_set_recolor(lbl_console, true);
    console_log = "#00FF00 WDGWARS Ready.#\n#00E5FF Press START SYNC.#";
    lv_label_set_text(lbl_console, console_log.c_str());
    lv_obj_set_style_text_color(lbl_console, D, 0);
    lv_obj_set_style_text_font(lbl_console, &tembed_font_bold_12, 0);
    lv_obj_set_width(lbl_console, lv_pct(100));
    lv_label_set_long_mode(lbl_console, LV_LABEL_LONG_WRAP);

    btn_sync = tembed_make_btn(wars_modal, 114, 30, "START SYNC", sync_click_cb);
    lv_obj_set_pos(btn_sync, 200, 28);

    btn_profile = tembed_make_btn(wars_modal, 114, 30, "MY PROFILE", profile_click_cb);
    lv_obj_set_pos(btn_profile, 200, 68);

    lv_obj_t *btn_close = tembed_make_btn(wars_modal, 114, 30, "CLOSE", close_modal_cb);
    lv_obj_set_pos(btn_close, 200, 108);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_close, 0), D, 0);

    tembed_focus_obj(btn_sync);
#else
    lv_obj_t *title = lv_label_create(wars_modal);
    lv_label_set_text(title, "[ WDGWARS SYNC ]");
    lv_obj_set_style_text_color(title, G, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(title, SAFE_LEFT + 6, SAFE_TOP + 6);

    lv_obj_t *btn_close = lv_button_create(wars_modal);
    lv_obj_set_size(btn_close, 70, 30);
    lv_obj_set_pos(btn_close, SCREEN_WIDTH - SAFE_RIGHT - 75, SAFE_TOP + 2);
    lv_obj_set_style_bg_color(btn_close, BG, 0);
    lv_obj_set_style_border_color(btn_close, D, 0);
    lv_obj_set_style_border_width(btn_close, 1, 0);
    lv_obj_add_event_cb(btn_close, close_modal_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *cl = lv_label_create(btn_close);
    lv_label_set_text(cl, "CLOSE");
    lv_obj_set_style_text_color(cl, D, 0);
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_12, 0);
    lv_obj_center(cl);

    int btn_y = SAFE_TOP + 38;
    int bw = (SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT - 8) / 2;

    btn_sync = lv_button_create(wars_modal);
    lv_obj_set_size(btn_sync, bw, 36);
    lv_obj_set_pos(btn_sync, SAFE_LEFT, btn_y);
    lv_obj_set_style_bg_color(btn_sync, BG, 0);
    lv_obj_set_style_border_color(btn_sync, G, 0);
    lv_obj_set_style_border_width(btn_sync, 1, 0);
    lv_obj_add_event_cb(btn_sync, sync_click_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *slbl = lv_label_create(btn_sync);
    lv_label_set_text(slbl, LV_SYMBOL_WIFI " START SYNC");
    lv_obj_set_style_text_color(slbl, G, 0);
    lv_obj_set_style_text_font(slbl, &lv_font_montserrat_12, 0);
    lv_obj_center(slbl);

    btn_profile = lv_button_create(wars_modal);
    lv_obj_set_size(btn_profile, bw, 36);
    lv_obj_set_pos(btn_profile, SAFE_LEFT + bw + 8, btn_y);
    lv_obj_set_style_bg_color(btn_profile, BG, 0);
    lv_obj_set_style_border_color(btn_profile, G, 0);
    lv_obj_set_style_border_width(btn_profile, 1, 0);
    lv_obj_add_event_cb(btn_profile, profile_click_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *plbl = lv_label_create(btn_profile);
    lv_label_set_text(plbl, LV_SYMBOL_IMAGE " MY PROFILE");
    lv_obj_set_style_text_color(plbl, G, 0);
    lv_obj_set_style_text_font(plbl, &lv_font_montserrat_12, 0);
    lv_obj_center(plbl);

    int card_y = btn_y + 42;
    lbl_key_status = lv_label_create(wars_modal);
    if (wars_sync_has_key()) {
        lv_label_set_text(lbl_key_status, "Key: #00FF00 /wdgwars/key.txt DETECTED#");
    } else {
        lv_label_set_text(lbl_key_status, "Key: #FFCC00 /wdgwars/key.txt NOT FOUND#");
    }
    lv_label_set_recolor(lbl_key_status, true);
    lv_obj_set_style_text_font(lbl_key_status, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(lbl_key_status, SAFE_LEFT + 2, card_y);

    int log_y = card_y + 24;
    int log_h = SCREEN_HEIGHT - log_y - SAFE_BOTTOM - 6;

    lv_obj_t *log_box = lv_obj_create(wars_modal);
    lv_obj_set_size(log_box, SCREEN_WIDTH - SAFE_LEFT - SAFE_RIGHT, log_h);
    lv_obj_set_pos(log_box, SAFE_LEFT, log_y);
    lv_obj_set_style_bg_color(log_box, BG, 0);
    lv_obj_set_style_bg_opa(log_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(log_box, D, 0);
    lv_obj_set_style_border_width(log_box, 1, 0);
    lv_obj_set_style_pad_all(log_box, 6, 0);
    lv_obj_set_scrollbar_mode(log_box, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(log_box, LV_OBJ_FLAG_SCROLLABLE);

    lbl_console = lv_label_create(log_box);
    lv_label_set_recolor(lbl_console, true);
    console_log = "#00FF00 WDGWARS Terminal Ready.#\n#00E5FF - Tap START SYNC to upload scans.#\n#FFA500 - Tap MY PROFILE to view server stats.#";
    lv_label_set_text(lbl_console, console_log.c_str());
    lv_obj_set_style_text_color(lbl_console, D, 0);
    lv_obj_set_style_text_font(lbl_console, &lv_font_montserrat_14, 0);
    lv_obj_set_width(lbl_console, lv_pct(100));
    lv_label_set_long_mode(lbl_console, LV_LABEL_LONG_WRAP);
#endif
}

void wars_sync_close_modal(void) {
    sync_in_progress = false;
    wars_sync_disconnect_wifi();
    if (wars_modal) {
        lv_obj_delete(wars_modal);
        wars_modal = nullptr;
        lbl_console = nullptr;
        lbl_key_status = nullptr;
        btn_sync = nullptr;
        btn_profile = nullptr;
    }
}

bool wars_sync_is_active(void) {
    return (wars_modal != nullptr) || sync_in_progress;
}

