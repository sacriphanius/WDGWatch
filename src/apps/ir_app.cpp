#include "ir_app.h"

#ifdef ARDUINO_T_EMBED_CC1101

#include <LilyGoLib.h>
#include <SD.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "../config.h"
#include "../app_manager.h"
#include "../hal/haptic.h"
#include "../hal/tembed_periph.h"
#include "../hal/tembed_ir.h"
#include "app_common.h"

#define G   lv_color_hex(PIPBOY_GREEN)
#define D   lv_color_hex(PIPBOY_GREEN_DIM)
#define DK  lv_color_hex(PIPBOY_GREEN_DARK)
#define BG  lv_color_hex(PIPBOY_BG)
#define RED lv_color_hex(0xFF3B30)
#define YEL lv_color_hex(0xFFCC00)

static lv_obj_t *scr = nullptr;
static lv_obj_t *lbl_top_stat = nullptr;
static lv_obj_t *lbl_main_info = nullptr;
static lv_obj_t *sub_modal = nullptr;
static lv_obj_t *btn_main_univ = nullptr;
static lv_obj_t *btn_main_saved = nullptr;
static lv_obj_t *btn_main_learn = nullptr;
static lv_obj_t *btn_main_jam = nullptr;

// Active timers
static lv_timer_t *univ_timer = nullptr;
static lv_timer_t *rx_timer = nullptr;
static lv_timer_t *jam_ui_timer = nullptr;

// Universal sweep state
static TembedIrCategory active_cat = IR_CAT_TV;
static char active_btn_name[24] = "";
static bool univ_using_sd = false;
static File univ_file;
static bool univ_using_mem = false;
static char *univ_mem_buf = nullptr;
static size_t univ_mem_len = 0;
static size_t univ_mem_pos = 0;
static int univ_sent_cnt = 0;
static int univ_builtin_idx = 0;
static int univ_builtin_total = 0;
static const TembedIrBuiltinCode *univ_builtin_arr = nullptr;
static lv_obj_t *univ_stat_lbl = nullptr;

// Saved remotes state
struct SavedIrBtn {
    char name[20];
    bool is_raw;
    char proto[16];
    uint32_t address;
    uint32_t command;
    uint32_t freq;
    uint16_t raw[128];
    uint16_t raw_count;
};
static char saved_files[24][32];
static int saved_file_count = 0;
static char current_remote_path[64] = "";
static SavedIrBtn *saved_btns = nullptr;
static int saved_btn_count = 0;
static lv_obj_t *saved_stat_lbl = nullptr;

// Learn RX state
static TembedIrCapture last_cap;
static bool has_cap = false;
static lv_obj_t *learn_stat_lbl = nullptr;
static lv_obj_t *learn_btn_listen_lbl = nullptr;

// Jammer state
static TembedIrJamMode selected_jam_mode = IR_JAM_38K_FLOOD;
static uint32_t jam_start_ms = 0;
static lv_obj_t *jam_stat_lbl = nullptr;
static lv_obj_t *jam_mode_lbl = nullptr;
static lv_obj_t *jam_toggle_btn = nullptr;
static lv_obj_t *jam_toggle_lbl = nullptr;

static char last_event_text[64] = "READY";

static void stop_univ_sweep(void) {
    if (univ_timer) {
        lv_timer_delete(univ_timer);
        univ_timer = nullptr;
    }
    if (univ_using_sd) {
        instance.lockSPI(portMAX_DELAY);
        if (univ_file) univ_file.close();
        instance.unlockSPI();
        univ_using_sd = false;
    }
    if (univ_using_mem) {
        if (univ_mem_buf) {
            free(univ_mem_buf);
            univ_mem_buf = nullptr;
        }
        univ_mem_len = 0;
        univ_mem_pos = 0;
        univ_using_mem = false;
    }
}

static void stop_rx_listen(void) {
    if (rx_timer) {
        lv_timer_delete(rx_timer);
        rx_timer = nullptr;
    }
    if (learn_btn_listen_lbl) lv_label_set_text(learn_btn_listen_lbl, "LISTEN");
}

static void stop_jam_ui_timer(void) {
    if (jam_ui_timer) {
        lv_timer_delete(jam_ui_timer);
        jam_ui_timer = nullptr;
    }
}

static void close_sub_modal(lv_obj_t *refocus_btn = nullptr) {
    stop_univ_sweep();
    stop_rx_listen();
    stop_jam_ui_timer();
    if (tembed_ir_jammer_is_active()) {
        tembed_ir_jammer_stop();
    }
    if (saved_btns) {
        free(saved_btns);
        saved_btns = nullptr;
        saved_btn_count = 0;
    }
    univ_stat_lbl = nullptr;
    saved_stat_lbl = nullptr;
    learn_stat_lbl = nullptr;
    learn_btn_listen_lbl = nullptr;
    jam_stat_lbl = nullptr;
    jam_mode_lbl = nullptr;
    jam_toggle_btn = nullptr;
    jam_toggle_lbl = nullptr;

    if (sub_modal) {
        lv_obj_delete(sub_modal);
        sub_modal = nullptr;
    }
    if (refocus_btn) tembed_focus_obj(refocus_btn);
}

static void make_sub_topbar(lv_obj_t *m, const char *title, lv_event_cb_t back_cb) {
    lv_obj_t *bar = lv_obj_create(m);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 320, 20);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, DK, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(bar, D, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);

    lv_obj_t *t = lv_label_create(bar);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_color(t, G, 0);
    lv_obj_set_style_text_font(t, &tembed_font_bold_14, 0);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 6, 0);

    lv_obj_t *b = tembed_make_btn(bar, 58, 16, "BACK", back_cb);
    lv_obj_align(b, LV_ALIGN_RIGHT_MID, -4, 0);
    lv_obj_set_style_border_color(b, RED, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), RED, 0);
}

static int count_sd_ir_files(void) {
    int cnt = 0;
    if (!tembed_sd_is_mounted()) return 0;
    if (!instance.lockSPI(pdMS_TO_TICKS(500))) return 0;
    File dir = SD.open("/infrared");
    if (dir && dir.isDirectory()) {
        File f = dir.openNextFile();
        while (f) {
            if (!f.isDirectory()) {
                const char *nm = f.name();
                size_t len = strlen(nm);
                if (len > 3 && strcasecmp(nm + len - 3, ".ir") == 0) cnt++;
            }
            f = dir.openNextFile();
        }
        dir.close();
    }
    instance.unlockSPI();
    return cnt;
}

static void refresh_main_telemetry(void) {
    if (!lbl_main_info) return;
    int sd_cnt = count_sd_ir_files();
    bool has_assets = false;
    if (tembed_sd_is_mounted() && instance.lockSPI(pdMS_TO_TICKS(300))) {
        has_assets = SD.exists("/infrared/assets/tv.ir");
        instance.unlockSPI();
    }
    char buf[180];
    snprintf(buf, sizeof(buf),
             "TX: GPIO 2 (38kHz)\n"
             "RX: GPIO 1 (ACTIVE)\n"
             "SD: %d remotes\n"
             "DB: %s\n"
             "JAM: %s\n"
             "LAST: %s",
             sd_cnt,
             has_assets ? "FLIPPER .IR" : "BUILTIN",
             tembed_ir_jammer_is_active() ? "ACTIVE!" : "IDLE",
             last_event_text);
    lv_label_set_text(lbl_main_info, buf);
    if (lbl_top_stat) {
        lv_label_set_text(lbl_top_stat, tembed_sd_is_mounted() ? "SD OK" : "NO SD");
    }
}

static lv_obj_t *make_telemetry_box(lv_obj_t *parent, int x, int y, int w, int h, const char *init_txt) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, w, h);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_style_bg_color(box, DK, 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(box, D, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_pad_all(box, 5, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lbl = lv_label_create(box);
    lv_label_set_text(lbl, init_txt);
    lv_obj_set_style_text_color(lbl, G, 0);
    lv_obj_set_style_text_font(lbl, &tembed_font_bold_12, 0);
    lv_obj_set_width(lbl, w - 12);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    return lbl;
}

// =========================================================================
// 1. UNIVERSAL REMOTES
// =========================================================================
static void open_universal_picker(void);

static bool parse_next_ir_signal(const char *target_btn, bool *is_raw_out,
                                 char *proto_out, uint32_t *addr_out, uint32_t *cmd_out,
                                 uint32_t *freq_out, uint16_t *raw_out, uint16_t *raw_cnt_out) {
    if (univ_using_sd && !instance.lockSPI(pdMS_TO_TICKS(500))) return false;
    bool found = false;
    char cur_name[32] = "";
    bool cur_raw = false;
    char cur_proto[16] = "";
    uint32_t cur_addr = 0, cur_cmd = 0, cur_freq = 38000;
    uint16_t rcnt = 0;

    auto match_and_finish = [&]() -> bool {
        if (cur_name[0] && strcasecmp(cur_name, target_btn) == 0) {
            if ((!cur_raw && cur_proto[0]) || (cur_raw && rcnt > 0)) {
                *is_raw_out = cur_raw;
                strncpy(proto_out, cur_proto, 15);
                proto_out[15] = '\0';
                *addr_out = cur_addr;
                *cmd_out = cur_cmd;
                *freq_out = cur_freq;
                *raw_cnt_out = rcnt;
                return true;
            }
        }
        return false;
    };

    auto next_line = [&](String &out) -> bool {
        if (univ_using_sd) {
            if (!univ_file || !univ_file.available()) return false;
            out = univ_file.readStringUntil('\n');
            return true;
        }
        if (univ_using_mem && univ_mem_buf && univ_mem_pos < univ_mem_len) {
            const char *start = univ_mem_buf + univ_mem_pos;
            const char *nl = (const char *)memchr(start, '\n', univ_mem_len - univ_mem_pos);
            size_t len = nl ? (size_t)(nl - start) : (univ_mem_len - univ_mem_pos);
            out = String(start, len);
            univ_mem_pos += nl ? (len + 1) : len;
            return true;
        }
        return false;
    };

    String line;
    while (next_line(line)) {
        line.trim();
        if (line.length() == 0) continue;
        if (line.startsWith("#")) {
            if (match_and_finish()) { found = true; break; }
            cur_name[0] = '\0';
            cur_raw = false;
            cur_proto[0] = '\0';
            cur_addr = cur_cmd = 0;
            cur_freq = 38000;
            rcnt = 0;
            continue;
        }
        if (line.startsWith("name:")) {
            String v = line.substring(5); v.trim();
            strncpy(cur_name, v.c_str(), sizeof(cur_name) - 1);
            cur_name[sizeof(cur_name) - 1] = '\0';
        } else if (line.startsWith("type:")) {
            String v = line.substring(5); v.trim();
            cur_raw = v.equalsIgnoreCase("raw");
        } else if (line.startsWith("protocol:")) {
            String v = line.substring(9); v.trim();
            strncpy(cur_proto, v.c_str(), sizeof(cur_proto) - 1);
            cur_proto[sizeof(cur_proto) - 1] = '\0';
        } else if (line.startsWith("address:")) {
            cur_addr = tembed_ir_parse_hex_le(line.c_str() + 8);
        } else if (line.startsWith("command:")) {
            cur_cmd = tembed_ir_parse_hex_le(line.c_str() + 8);
        } else if (line.startsWith("frequency:")) {
            cur_freq = (uint32_t)strtoul(line.c_str() + 10, nullptr, 10);
        } else if (line.startsWith("data:") && cur_raw && cur_name[0] && strcasecmp(cur_name, target_btn) == 0) {
            const char *p = line.c_str() + 5;
            rcnt = 0;
            while (*p && rcnt < 128) {
                while (*p == ' ' || *p == '\t') p++;
                if (!*p) break;
                char *end = nullptr;
                unsigned long v = strtoul(p, &end, 10);
                if (end == p) break;
                raw_out[rcnt++] = (uint16_t)(v > 65535UL ? 65535UL : v);
                p = end;
            }
        }
    }
    if (!found && match_and_finish()) found = true;
    if (univ_using_sd) instance.unlockSPI();
    return found;
}

static void univ_sweep_tick(lv_timer_t *t) {
    (void)t;
    if (univ_using_sd || univ_using_mem) {
        bool is_raw = false;
        char proto[16] = "";
        uint32_t addr = 0, cmd = 0, freq = 38000;
        uint16_t raw[128];
        uint16_t rcnt = 0;
        if (parse_next_ir_signal(active_btn_name, &is_raw, proto, &addr, &cmd, &freq, raw, &rcnt)) {
            if (is_raw) {
                tembed_ir_send_raw_freq(raw, rcnt, freq);
            } else {
                tembed_ir_send_parsed(proto, addr, cmd);
            }
            univ_sent_cnt++;
            tembed_rgb_flash(0, 90, 60, 50);
            if (univ_stat_lbl) {
                char b[96];
                snprintf(b, sizeof(b), "%s SWEEP\nBTN: %s\nTX #%d\n%s",
                         univ_using_sd ? "SD DB" : "IR DB",
                         active_btn_name, univ_sent_cnt, is_raw ? "RAW" : proto);
                lv_label_set_text(univ_stat_lbl, b);
            }
        } else {
            stop_univ_sweep();
            snprintf(last_event_text, sizeof(last_event_text), "%s (%d)", active_btn_name, univ_sent_cnt);
            if (univ_stat_lbl) {
                char b[96];
                snprintf(b, sizeof(b), "SWEEP DONE\nBTN: %s\nSENT: %d codes", active_btn_name, univ_sent_cnt);
                lv_label_set_text(univ_stat_lbl, b);
            }
        }
        return;
    }

    if (univ_builtin_idx >= univ_builtin_total || !univ_builtin_arr) {
        stop_univ_sweep();
        snprintf(last_event_text, sizeof(last_event_text), "%s (%d)", active_btn_name, univ_sent_cnt);
        if (univ_stat_lbl) {
            char b[96];
            snprintf(b, sizeof(b), "SWEEP DONE\nBTN: %s\nSENT: %d codes", active_btn_name, univ_sent_cnt);
            lv_label_set_text(univ_stat_lbl, b);
        }
        return;
    }

    const TembedIrBuiltinCode &c = univ_builtin_arr[univ_builtin_idx++];
    tembed_ir_send_parsed(c.proto, c.address, c.command);
    univ_sent_cnt++;
    tembed_rgb_flash(0, 90, 60, 50);
    if (univ_stat_lbl) {
        char b[96];
        snprintf(b, sizeof(b), "BUILTIN SWEEP\nBTN: %s\nTX %d/%d\n%s (%s)",
                 active_btn_name, univ_builtin_idx, univ_builtin_total, c.label, c.proto);
        lv_label_set_text(univ_stat_lbl, b);
    }
}

static void start_univ_btn_sweep(const char *flipper_btn) {
    stop_univ_sweep();
    strncpy(active_btn_name, flipper_btn, sizeof(active_btn_name) - 1);
    active_btn_name[sizeof(active_btn_name) - 1] = '\0';
    univ_sent_cnt = 0;

    const char *asset = tembed_ir_cat_asset_path(active_cat);
    bool opened_sd = false;
    if (tembed_sd_is_mounted() && asset && asset[0] && instance.lockSPI(pdMS_TO_TICKS(500))) {
        if (SD.exists(asset)) {
            univ_file = SD.open(asset, FILE_READ);
            if (univ_file) opened_sd = true;
        }
        instance.unlockSPI();
    }

    if (opened_sd) {
        univ_using_sd = true;
        if (univ_stat_lbl) lv_label_set_text(univ_stat_lbl, "SD DB: SCANNING...");
    } else if (tembed_ir_load_embedded_asset(active_cat, &univ_mem_buf, &univ_mem_len)) {
        univ_using_mem = true;
        univ_mem_pos = 0;
        if (univ_stat_lbl) lv_label_set_text(univ_stat_lbl, "IR DB: SCANNING...");
    } else {
        univ_using_sd = false;
        univ_builtin_idx = 0;
        univ_builtin_total = tembed_ir_builtin_for_btn(active_cat, flipper_btn, &univ_builtin_arr);
    }
    univ_timer = lv_timer_create(univ_sweep_tick, 180, nullptr);
}

static void open_universal_cat_deck(TembedIrCategory cat) {
    active_cat = cat;
    close_sub_modal(nullptr);

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    char tbuf[40];
    snprintf(tbuf, sizeof(tbuf), "[ UNIV: %s ]", tembed_ir_cat_name(cat));
    make_sub_topbar(sub_modal, tbuf, [](lv_event_t *e) {
        (void)e; haptic_click(); open_universal_picker();
    });

    lv_obj_t *grid = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, 194, 144);
    lv_obj_set_pos(grid, 4, 24);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(grid, 2, 0);
    lv_obj_set_style_pad_row(grid, 4, 0);
    lv_obj_set_style_pad_column(grid, 4, 0);
    lv_obj_clear_flag(grid, LV_OBJ_FLAG_SCROLLABLE);

    int bcnt = tembed_ir_cat_btn_count(cat);
    lv_obj_t *first = nullptr;
    for (int i = 0; i < bcnt; i++) {
        const char *lbl = tembed_ir_cat_btn_label(cat, i);
        lv_obj_t *btn = tembed_make_btn(grid, 92, 34, lbl, [](lv_event_t *e) {
            haptic_click();
            int idx = (int)(intptr_t)lv_event_get_user_data(e);
            start_univ_btn_sweep(tembed_ir_cat_btn_flipper_name(active_cat, idx));
        }, (void *)(intptr_t)i);
        if (!first) first = btn;
    }

    lv_obj_t *btn_stop = tembed_make_btn(grid, 188, 24, "STOP SWEEP", [](lv_event_t *e) {
        (void)e; haptic_click();
        stop_univ_sweep();
        if (univ_stat_lbl) lv_label_set_text(univ_stat_lbl, "SWEEP STOPPED");
    });
    lv_obj_set_style_border_color(btn_stop, YEL, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_stop, 0), YEL, 0);

    bool sd_db = false;
    if (tembed_sd_is_mounted() && instance.lockSPI(pdMS_TO_TICKS(300))) {
        sd_db = SD.exists(tembed_ir_cat_asset_path(cat));
        instance.unlockSPI();
    }
    char init_msg[80];
    snprintf(init_msg, sizeof(init_msg), "SRC: %s\nSelect button\nto blast codes.",
             sd_db ? "SD .IR DB" : "EMBEDDED .IR");
    univ_stat_lbl = make_telemetry_box(sub_modal, 202, 26, 112, 138, init_msg);

    if (first) tembed_focus_obj(first);
}

static void open_universal_picker(void) {
    close_sub_modal(nullptr);

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ UNIVERSAL IR ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_univ); refresh_main_telemetry();
    });

    lv_obj_t *grid = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, 312, 140);
    lv_obj_set_pos(grid, 4, 26);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(grid, 4, 0);
    lv_obj_set_style_pad_row(grid, 8, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);
    lv_obj_clear_flag(grid, LV_OBJ_FLAG_SCROLLABLE);

    static const char *cat_labels[IR_CAT_COUNT] = {
        LV_SYMBOL_VIDEO " TV",
        LV_SYMBOL_AUDIO " AUDIO",
        LV_SYMBOL_IMAGE " PROJ",
        LV_SYMBOL_EYE_OPEN " LED",
        LV_SYMBOL_REFRESH " FAN",
        LV_SYMBOL_CHARGE " AC"
    };

    lv_obj_t *first = nullptr;
    for (int i = 0; i < IR_CAT_COUNT; i++) {
        lv_obj_t *b = tembed_make_btn(grid, 96, 58, cat_labels[i], [](lv_event_t *e) {
            haptic_click();
            int idx = (int)(intptr_t)lv_event_get_user_data(e);
            open_universal_cat_deck((TembedIrCategory)idx);
        }, (void *)(intptr_t)i);
        if (!first) first = b;
    }
    if (first) tembed_focus_obj(first);
}

// =========================================================================
// 2. SAVED REMOTES (.ir)
// =========================================================================
static void open_saved_list(void);

static void load_saved_buttons(const char *path) {
    if (saved_btns) {
        free(saved_btns);
        saved_btns = nullptr;
    }
    saved_btn_count = 0;
    saved_btns = (SavedIrBtn *)ps_calloc(32, sizeof(SavedIrBtn));
    if (!saved_btns) saved_btns = (SavedIrBtn *)calloc(32, sizeof(SavedIrBtn));
    if (!saved_btns) return;

    if (!instance.lockSPI(pdMS_TO_TICKS(1000))) return;
    File f = SD.open(path, FILE_READ);
    if (!f) {
        instance.unlockSPI();
        return;
    }

    int cur = -1;
    while (f.available() && saved_btn_count < 32) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.length() == 0 || line.startsWith("#")) {
            if (cur >= 0 && saved_btns[cur].name[0]) {
                saved_btn_count++;
                cur = -1;
            }
            continue;
        }
        if (line.startsWith("name:")) {
            if (cur >= 0 && saved_btns[cur].name[0]) saved_btn_count++;
            if (saved_btn_count >= 32) break;
            cur = saved_btn_count;
            memset(&saved_btns[cur], 0, sizeof(SavedIrBtn));
            saved_btns[cur].freq = 38000;
            String v = line.substring(5); v.trim();
            strncpy(saved_btns[cur].name, v.c_str(), sizeof(saved_btns[cur].name) - 1);
        } else if (cur >= 0) {
            if (line.startsWith("type:")) {
                String v = line.substring(5); v.trim();
                saved_btns[cur].is_raw = v.equalsIgnoreCase("raw");
            } else if (line.startsWith("protocol:")) {
                String v = line.substring(9); v.trim();
                strncpy(saved_btns[cur].proto, v.c_str(), sizeof(saved_btns[cur].proto) - 1);
            } else if (line.startsWith("address:")) {
                saved_btns[cur].address = tembed_ir_parse_hex_le(line.c_str() + 8);
            } else if (line.startsWith("command:")) {
                saved_btns[cur].command = tembed_ir_parse_hex_le(line.c_str() + 8);
            } else if (line.startsWith("frequency:")) {
                saved_btns[cur].freq = (uint32_t)strtoul(line.c_str() + 10, nullptr, 10);
            } else if (line.startsWith("data:")) {
                const char *p = line.c_str() + 5;
                uint16_t rc = 0;
                while (*p && rc < 128) {
                    while (*p == ' ' || *p == '\t') p++;
                    if (!*p) break;
                    char *end = nullptr;
                    unsigned long v = strtoul(p, &end, 10);
                    if (end == p) break;
                    saved_btns[cur].raw[rc++] = (uint16_t)(v > 65535UL ? 65535UL : v);
                    p = end;
                }
                saved_btns[cur].raw_count = rc;
            }
        }
    }
    if (cur >= 0 && saved_btns[cur].name[0] && saved_btn_count < 32) {
        saved_btn_count++;
    }
    f.close();
    instance.unlockSPI();
}

static void open_saved_remote(const char *filename) {
    close_sub_modal(nullptr);
    snprintf(current_remote_path, sizeof(current_remote_path), "/infrared/%s", filename);
    load_saved_buttons(current_remote_path);

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    char tbuf[48];
    snprintf(tbuf, sizeof(tbuf), "[ %s ]", filename);
    make_sub_topbar(sub_modal, tbuf, [](lv_event_t *e) {
        (void)e; haptic_click(); open_saved_list();
    });

    lv_obj_t *list = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 192, 144);
    lv_obj_set_pos(list, 4, 24);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 3, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);

    lv_obj_t *first = nullptr;
    for (int i = 0; i < saved_btn_count; i++) {
        lv_obj_t *b = tembed_make_btn(list, 182, 26, saved_btns[i].name, [](lv_event_t *e) {
            haptic_click();
            int idx = (int)(intptr_t)lv_event_get_user_data(e);
            if (!saved_btns || idx < 0 || idx >= saved_btn_count) return;
            SavedIrBtn &sb = saved_btns[idx];
            if (sb.is_raw) {
                tembed_ir_send_raw_freq(sb.raw, sb.raw_count, sb.freq);
            } else {
                tembed_ir_send_parsed(sb.proto, sb.address, sb.command);
            }
            tembed_rgb_flash(0, 100, 40, 80);
            snprintf(last_event_text, sizeof(last_event_text), "TX %s", sb.name);
            if (saved_stat_lbl) {
                char msg[96];
                if (sb.is_raw) {
                    snprintf(msg, sizeof(msg), "TX: %s\nTYPE: RAW\n%u pulses", sb.name, (unsigned)sb.raw_count);
                } else {
                    snprintf(msg, sizeof(msg), "TX: %s\n%s\nA:%04lX C:%04lX",
                             sb.name, sb.proto, (unsigned long)sb.address, (unsigned long)sb.command);
                }
                lv_label_set_text(saved_stat_lbl, msg);
            }
        }, (void *)(intptr_t)i);
        if (!first) first = b;
    }

    lv_obj_t *btn_del = tembed_make_btn(list, 182, 24, "DELETE FILE", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (current_remote_path[0] && instance.lockSPI(pdMS_TO_TICKS(500))) {
            SD.remove(current_remote_path);
            instance.unlockSPI();
        }
        open_saved_list();
    });
    lv_obj_set_style_border_color(btn_del, RED, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_del, 0), RED, 0);

    char init_msg[64];
    snprintf(init_msg, sizeof(init_msg), "LOADED:\n%d buttons\nSelect to TX", saved_btn_count);
    saved_stat_lbl = make_telemetry_box(sub_modal, 200, 26, 114, 138, init_msg);

    tembed_focus_obj(first ? first : btn_del);
}

static void open_saved_list(void) {
    close_sub_modal(nullptr);
    saved_file_count = 0;

    if (tembed_sd_is_mounted() && instance.lockSPI(pdMS_TO_TICKS(800))) {
        if (!SD.exists("/infrared")) SD.mkdir("/infrared");
        File dir = SD.open("/infrared");
        if (dir && dir.isDirectory()) {
            File f = dir.openNextFile();
            while (f && saved_file_count < 24) {
                if (!f.isDirectory()) {
                    const char *nm = f.name();
                    const char *base = strrchr(nm, '/');
                    base = base ? (base + 1) : nm;
                    size_t len = strlen(base);
                    if (len > 3 && strcasecmp(base + len - 3, ".ir") == 0) {
                        strncpy(saved_files[saved_file_count], base, 31);
                        saved_files[saved_file_count][31] = '\0';
                        saved_file_count++;
                    }
                }
                f = dir.openNextFile();
            }
            dir.close();
        }
        instance.unlockSPI();
    }

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ SAVED .IR ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_saved); refresh_main_telemetry();
    });

    lv_obj_t *list = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 312, 142);
    lv_obj_set_pos(list, 4, 24);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 3, 0);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);

    if (saved_file_count == 0) {
        lv_obj_t *empty = lv_label_create(list);
        lv_label_set_text(empty, tembed_sd_is_mounted()
            ? "No .ir files in /infrared/\nUse LEARN RX to capture."
            : "SD card not mounted!");
        lv_obj_set_style_text_color(empty, D, 0);
        lv_obj_set_style_text_font(empty, &tembed_font_bold_14, 0);
        return;
    }

    lv_obj_t *first = nullptr;
    for (int i = 0; i < saved_file_count; i++) {
        lv_obj_t *b = tembed_make_btn(list, 300, 26, saved_files[i], [](lv_event_t *e) {
            haptic_click();
            int idx = (int)(intptr_t)lv_event_get_user_data(e);
            if (idx >= 0 && idx < saved_file_count) {
                open_saved_remote(saved_files[idx]);
            }
        }, (void *)(intptr_t)i);
        if (!first) first = b;
    }
    if (first) tembed_focus_obj(first);
}

// =========================================================================
// 3. LEARN RX
// =========================================================================
static void learn_rx_tick(lv_timer_t *t) {
    (void)t;
    TembedIrCapture cap;
    if (tembed_ir_rx_poll(&cap)) {
        last_cap = cap;
        has_cap = true;
        tembed_rgb_flash(0, 120, 60, 120);
        tembed_audio_beep(2400, 30, 16);
        snprintf(last_event_text, sizeof(last_event_text), "RX %s", cap.proto);
        if (learn_stat_lbl) {
            char b[120];
            if (strcasecmp(cap.proto, "RAW") != 0) {
                snprintf(b, sizeof(b), "CAPTURED!\nPROTO: %s\nADDR: 0x%04lX\nCMD:  0x%04lX\nPULSES: %u",
                         cap.proto, (unsigned long)cap.address, (unsigned long)cap.command, (unsigned)cap.count);
            } else {
                snprintf(b, sizeof(b), "CAPTURED!\nPROTO: RAW\nFREQ: %lu Hz\nPULSES: %u",
                         (unsigned long)cap.freq, (unsigned)cap.count);
            }
            lv_label_set_text(learn_stat_lbl, b);
        }
    }
}

static void open_learn_rx(void) {
    close_sub_modal(nullptr);
    tembed_ir_init();

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ LEARN RX ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_learn); refresh_main_telemetry();
    });

    lv_obj_t *left = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 122, 142);
    lv_obj_set_pos(left, 4, 24);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(left, 6, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_listen = tembed_make_btn(left, 120, 32, "STOP RX", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (rx_timer) {
            stop_rx_listen();
            if (learn_stat_lbl) lv_label_set_text(learn_stat_lbl, "RX PAUSED\nPress LISTEN");
        } else {
            if (learn_btn_listen_lbl) lv_label_set_text(learn_btn_listen_lbl, "STOP RX");
            if (learn_stat_lbl) lv_label_set_text(learn_stat_lbl, "LISTENING...\nPoint remote\nat GPIO 1 RX");
            rx_timer = lv_timer_create(learn_rx_tick, 20, nullptr);
        }
    });
    learn_btn_listen_lbl = lv_obj_get_child(btn_listen, 0);

    tembed_make_btn(left, 120, 32, "TEST TX", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (!has_cap) {
            if (learn_stat_lbl) lv_label_set_text(learn_stat_lbl, "NO CAPTURE\nYET!");
            return;
        }
        if (strcasecmp(last_cap.proto, "RAW") != 0) {
            tembed_ir_send_parsed(last_cap.proto, last_cap.address, last_cap.command);
        } else {
            tembed_ir_send_raw_freq(last_cap.raw, last_cap.count, last_cap.freq);
        }
        tembed_rgb_flash(0, 80, 120, 80);
    });

    tembed_make_btn(left, 120, 32, "SAVE .ir", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (!has_cap) {
            if (learn_stat_lbl) lv_label_set_text(learn_stat_lbl, "NO CAPTURE\nTO SAVE!");
            return;
        }
        char saved_path[64] = "";
        if (tembed_ir_save_capture(&last_cap, nullptr, "Learned", saved_path, sizeof(saved_path))) {
            tembed_rgb_flash(0, 120, 40, 100);
            if (learn_stat_lbl) {
                char b[96];
                snprintf(b, sizeof(b), "SAVED TO SD!\n%s", saved_path);
                lv_label_set_text(learn_stat_lbl, b);
            }
        } else {
            if (learn_stat_lbl) lv_label_set_text(learn_stat_lbl, "SAVE FAILED\nCheck SD card");
        }
    });

    learn_stat_lbl = make_telemetry_box(sub_modal, 130, 26, 184, 138,
        "LISTENING...\nPoint remote\nat top IR RX\n(GPIO 1)");

    rx_timer = lv_timer_create(learn_rx_tick, 20, nullptr);
    tembed_focus_obj(btn_listen);
}

// =========================================================================
// 4. IR JAMMER
// =========================================================================
static void update_jam_ui(void) {
    bool active = tembed_ir_jammer_is_active();
    if (jam_mode_lbl) {
        char mb[32];
        snprintf(mb, sizeof(mb), "MODE: %s", tembed_ir_jammer_mode_name(selected_jam_mode));
        lv_label_set_text(jam_mode_lbl, mb);
    }
    if (jam_toggle_lbl) {
        lv_label_set_text(jam_toggle_lbl, active ? "STOP JAM" : "START JAM");
    }
    if (jam_toggle_btn) {
        lv_obj_set_style_bg_color(jam_toggle_btn, active ? RED : BG, 0);
        lv_obj_set_style_border_color(jam_toggle_btn, active ? RED : G, 0);
        lv_obj_set_style_text_color(jam_toggle_lbl, active ? BG : G, 0);
    }
    if (jam_stat_lbl) {
        uint32_t elapsed = active ? (millis() - jam_start_ms) / 1000 : 0;
        char b[120];
        snprintf(b, sizeof(b),
                 "STATUS: %s\n"
                 "MODE: %s\n"
                 "FREQ: %lu kHz%s\n"
                 "BURSTS: %lu\n"
                 "TIME: %lus",
                 active ? "JAMMING!" : "STANDBY",
                 tembed_ir_jammer_mode_name(selected_jam_mode),
                 (unsigned long)tembed_ir_jammer_mode_freq(selected_jam_mode),
                 selected_jam_mode == IR_JAM_SWEEP_36_40K ? "-40" : "",
                 (unsigned long)tembed_ir_jammer_bursts(),
                 (unsigned long)elapsed);
        lv_label_set_text(jam_stat_lbl, b);
    }
}

static void jam_ui_tick(lv_timer_t *t) {
    (void)t;
    if (tembed_ir_jammer_is_active()) {
        tembed_rgb_flash(110, 0, 0, 60);
    }
    update_jam_ui();
}

static void open_ir_jammer(void) {
    close_sub_modal(nullptr);
    tembed_ir_init();

    sub_modal = lv_obj_create(scr);
    lv_obj_remove_style_all(sub_modal);
    lv_obj_set_size(sub_modal, 320, 170);
    lv_obj_set_pos(sub_modal, 0, 0);
    lv_obj_set_style_bg_color(sub_modal, BG, 0);
    lv_obj_set_style_bg_opa(sub_modal, LV_OPA_COVER, 0);
    lv_obj_clear_flag(sub_modal, LV_OBJ_FLAG_SCROLLABLE);

    make_sub_topbar(sub_modal, "[ IR JAMMER ]", [](lv_event_t *e) {
        (void)e; haptic_click(); close_sub_modal(btn_main_jam); refresh_main_telemetry();
    });

    lv_obj_t *left = lv_obj_create(sub_modal);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 146, 142);
    lv_obj_set_pos(left, 4, 24);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(left, 8, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_mode = tembed_make_btn(left, 144, 38, "MODE: 38K FLOOD", [](lv_event_t *e) {
        (void)e; haptic_click();
        selected_jam_mode = (TembedIrJamMode)(((int)selected_jam_mode + 1) % IR_JAM_MODE_COUNT);
        if (tembed_ir_jammer_is_active()) {
            tembed_ir_jammer_start(selected_jam_mode);
        }
        update_jam_ui();
    });
    jam_mode_lbl = lv_obj_get_child(btn_mode, 0);

    jam_toggle_btn = tembed_make_btn(left, 144, 46, "START JAM", [](lv_event_t *e) {
        (void)e; haptic_click();
        if (tembed_ir_jammer_is_active()) {
            tembed_ir_jammer_stop();
            strcpy(last_event_text, "JAM STOPPED");
        } else {
            jam_start_ms = millis();
            tembed_ir_jammer_start(selected_jam_mode);
            strcpy(last_event_text, "JAM ACTIVE");
        }
        update_jam_ui();
    });
    jam_toggle_lbl = lv_obj_get_child(jam_toggle_btn, 0);

    lv_obj_t *warn = lv_label_create(left);
    lv_label_set_text(warn, "TX: GPIO 2 (36-40kHz)");
    lv_obj_set_style_text_color(warn, D, 0);
    lv_obj_set_style_text_font(warn, &tembed_font_bold_12, 0);

    jam_stat_lbl = make_telemetry_box(sub_modal, 154, 26, 160, 138, "");
    update_jam_ui();
    jam_ui_timer = lv_timer_create(jam_ui_tick, 200, nullptr);
    tembed_focus_obj(jam_toggle_btn);
}

// =========================================================================
// MAIN IR APP ENTRY
// =========================================================================
void ir_app_create(lv_obj_t *parent) {
    tembed_ir_init();

    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_pos(scr, 0, 0);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    tembed_make_topbar(scr, "[ IR TERMINAL ]", &lbl_top_stat);

    lv_obj_t *left = lv_obj_create(scr);
    lv_obj_remove_style_all(left);
    lv_obj_set_size(left, 122, 144);
    lv_obj_set_pos(left, 4, 22);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(left, 2, 0);
    lv_obj_set_style_pad_row(left, 5, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);

    btn_main_univ = tembed_make_btn(left, 118, 30, "UNIVERSAL", [](lv_event_t *e) {
        (void)e; haptic_click(); open_universal_picker();
    });
    btn_main_saved = tembed_make_btn(left, 118, 30, "SAVED (.ir)", [](lv_event_t *e) {
        (void)e; haptic_click(); open_saved_list();
    });
    btn_main_learn = tembed_make_btn(left, 118, 30, "LEARN RX", [](lv_event_t *e) {
        (void)e; haptic_click(); open_learn_rx();
    });
    btn_main_jam = tembed_make_btn(left, 118, 30, "IR JAMMER", [](lv_event_t *e) {
        (void)e; haptic_click(); open_ir_jammer();
    });
    lv_obj_set_style_border_color(btn_main_jam, RED, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_main_jam, 0), RED, 0);

    lbl_main_info = make_telemetry_box(scr, 130, 24, 184, 140, "");
    refresh_main_telemetry();
    tembed_focus_obj(btn_main_univ);
}

void ir_app_destroy(void) {
    close_sub_modal(nullptr);
    lbl_top_stat = nullptr;
    lbl_main_info = nullptr;
    btn_main_univ = nullptr;
    btn_main_saved = nullptr;
    btn_main_learn = nullptr;
    btn_main_jam = nullptr;
    scr = nullptr;
}

#else

void ir_app_create(lv_obj_t *parent) { (void)parent; }
void ir_app_destroy(void) {}

#endif // ARDUINO_T_EMBED_CC1101
