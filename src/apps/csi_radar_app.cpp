#include "csi_radar_app.h"
#include <LilyGoLib.h>
#include <WiFi.h>
#include "esp_wifi.h"
#include <cstdio>
#include <cmath>
#include "../config.h"
#include "../hal/power_hal.h"
#include "../hal/haptic.h"
#include "../app_manager.h"
#include "../hal/compass_hal.h"
#include "app_common.h"
#include <bosch/bhy2_parse.h>

#define G  lv_color_hex(PIPBOY_GREEN)
#define D  lv_color_hex(PIPBOY_GREEN_DIM)
#define BG lv_color_hex(PIPBOY_BG)
#define DK lv_color_hex(PIPBOY_GREEN_DARK)
#define R  lv_color_hex(0xFF3333)

#ifdef ARDUINO_T_EMBED_CC1101
#define RADAR_R 62
#define CENTER_X 78
#define CENTER_Y 96
#else
#define RADAR_R 130
#define CENTER_X 205
#define CENTER_Y 215
#endif
#define SWEEP_TRAILS 1
#define MAX_TARGET_DOTS 4

#define HISTORY_LEN 30
#define SUBCARRIERS 64

struct WifiApTarget {
    uint8_t mac[6];
    char ssid[33];
    int8_t rssi;
    int channel;
    bool active;
};

static lv_obj_t *scr = nullptr;
static lv_obj_t *lbl_title = nullptr;
static lv_obj_t *btn_cancel = nullptr;
static lv_obj_t *lbl_status = nullptr;
static lv_obj_t *lbl_console = nullptr;
static lv_obj_t *radar_rings[3] = {};
static lv_obj_t *cross_lines[2] = {};
static lv_obj_t *sweep_lines[SWEEP_TRAILS] = {};
static lv_point_precise_t sweep_pts[SWEEP_TRAILS][2];

static lv_obj_t *target_dots[MAX_TARGET_DOTS] = {};
static float target_opacities[MAX_TARGET_DOTS] = {};
static float target_angles[MAX_TARGET_DOTS] = {};
static float target_dists[MAX_TARGET_DOTS] = {};
static int target_dot_index = 0;
static float last_motion_score = 0.0f;
static bool score_was_rising = false;
static uint32_t last_target_plot_time = 0;

static WifiApTarget locked_ap;
static volatile bool ap_locked = false;
static uint32_t last_packet_time = 0;
static float sweep_angle = 0;
static uint8_t scan_channel = 1;
static uint32_t last_hop_time = 0;
static volatile int current_wifi_channel = -1;

#define RESCAN_RSSI_WEAK       -92
#define RESCAN_RSSI_WEAK_SECS   4000
#define RESCAN_MIN_INTERVAL     6000
#define RESCAN_SWITCH_MARGIN       4

static volatile int8_t  live_rssi         = -100;
static uint32_t         weak_since_ms     = 0;
static volatile uint32_t csi_packet_count = 0;
static volatile uint32_t csi_matched_packet_count = 0;
static volatile uint8_t last_incoming_mac[6] = {0};
static bool             weak_timer_active = false;
static bool             rescan_on_unlock  = false;

static volatile bool passive_scan_active = false;
static uint32_t passive_scan_start_ms = 0;
static int passive_scan_channel_idx = 0;
static const int passive_scan_channels[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
#define NUM_PASSIVE_CHANNELS 13

struct MacTrack {
    uint8_t mac[6];
    uint32_t count;
    int8_t rssi;
    int channel;
};
#define MAX_TRACKED_MACS 16
static MacTrack tracked_macs[MAX_TRACKED_MACS];
static int tracked_macs_count = 0;

static volatile int8_t raw_csi_buffer[SUBCARRIERS * 2];
static volatile bool new_csi_data = false;
static volatile int csi_subcarriers_count = 0;
static int last_active_subs = 0;

static float csi_history[HISTORY_LEN][SUBCARRIERS];
static int csi_history_idx = 0;
static int csi_history_count = 0;
static float dynamic_threshold = 0.06f;
static float noise_floor = 0.03f;
static float smoothed_motion_score = 0.0f;

static float imu_roll = 0, imu_pitch = 0, imu_yaw = 0;
static float last_roll = 0, last_pitch = 0, last_yaw = 0;
static bool imu_moving = false;
static bool imu_active = false;

#define CONSOLE_LINES 4
static char console_buffer[CONSOLE_LINES][64];
static int console_line_count = 0;

static lv_timer_t *update_timer = nullptr;
static bool was_wifi_on = false;

static TaskHandle_t wifi_hop_task_handle = nullptr;
static volatile bool wifi_hop_task_running = false;

static void send_csi_probe_ping(uint8_t ch, const uint8_t* target_bssid) {
    if (WiFi.getMode() == WIFI_OFF) return;

    uint8_t frame[48];
    int idx = 0;

    frame[idx++] = 0x40;
    frame[idx++] = 0x00;

    frame[idx++] = 0x00;
    frame[idx++] = 0x00;

    if (target_bssid && (target_bssid[0] != 0 || target_bssid[1] != 0)) {
        memcpy(frame + idx, target_bssid, 6);
    } else {
        memset(frame + idx, 0xFF, 6);
    }
    idx += 6;

    uint8_t src_mac[6] = {0x02, 0x58, 0x44, 0x47, 0x01, 0x01};
    memcpy(frame + idx, src_mac, 6);
    idx += 6;

    if (target_bssid && (target_bssid[0] != 0 || target_bssid[1] != 0)) {
        memcpy(frame + idx, target_bssid, 6);
    } else {
        memset(frame + idx, 0xFF, 6);
    }
    idx += 6;

    frame[idx++] = 0x00;
    frame[idx++] = 0x00;

    frame[idx++] = 0x00;
    frame[idx++] = 0x00;

    frame[idx++] = 0x01;
    frame[idx++] = 0x04;
    frame[idx++] = 0x82; frame[idx++] = 0x84; frame[idx++] = 0x8b; frame[idx++] = 0x96;

    frame[idx++] = 0x03;
    frame[idx++] = 0x01;
    frame[idx++] = ch;

    esp_wifi_80211_tx(WIFI_IF_STA, frame, idx, false);
}

static void wifi_hop_task(void *pvParameters) {
    (void)pvParameters;
    uint32_t last_hop_time = millis();
    uint32_t last_ping_time = 0;
    wifi_hop_task_running = true;
    while (wifi_hop_task_running) {
        uint32_t now = millis();
        if (ap_locked) {
            if (current_wifi_channel != locked_ap.channel) {
                esp_wifi_set_channel(locked_ap.channel, WIFI_SECOND_CHAN_NONE);
                current_wifi_channel = locked_ap.channel;
                if (Serial) {
                    Serial.printf("[CSI RADAR] [*] Lock AP: %02X:%02X:%02X on Ch %d\n",
                        locked_ap.mac[0], locked_ap.mac[1], locked_ap.mac[2], locked_ap.channel);
                }
            }

            if (now - last_ping_time >= 30) {
                last_ping_time = now;
                send_csi_probe_ping(locked_ap.channel, locked_ap.mac);
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        } else {
            if (now - last_hop_time > 250) {
                scan_channel = (scan_channel % 13) + 1;
                esp_wifi_set_channel(scan_channel, WIFI_SECOND_CHAN_NONE);
                current_wifi_channel = scan_channel;
                last_hop_time = now;
            }
            vTaskDelay(pdMS_TO_TICKS(25));
        }
    }
    wifi_hop_task_handle = nullptr;
    vTaskDelete(NULL);
}

static void console_log(const char *format, ...) {
    char buf[64];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);

    if (Serial) {
        Serial.printf("[CSI RADAR] %s\n", buf);
    }

    if (console_line_count < CONSOLE_LINES) {
        strncpy(console_buffer[console_line_count], buf, 63);
        console_buffer[console_line_count][63] = '\0';
        console_line_count++;
    } else {
        for (int i = 0; i < CONSOLE_LINES - 1; i++) {
            strcpy(console_buffer[i], console_buffer[i+1]);
        }
        strncpy(console_buffer[CONSOLE_LINES - 1], buf, 63);
        console_buffer[CONSOLE_LINES - 1][63] = '\0';
    }

    if (lbl_console) {
        char total_buf[256] = "";
        for (int i = 0; i < console_line_count; i++) {
            strcat(total_buf, console_buffer[i]);
            if (i < console_line_count - 1) {
                strcat(total_buf, "\n");
            }
        }
        lv_label_set_text(lbl_console, total_buf);
    }
}

static void csi_imu_cb(uint8_t sensor_id, uint8_t *data_ptr, uint32_t len, uint64_t *timestamp, void *user_data) {
    float roll, pitch, yaw;
    bhy2_quaternion_to_euler(data_ptr, &roll, &pitch, &yaw);
    imu_roll  = roll;
    imu_pitch = pitch;
    imu_yaw   = -yaw;
}

static void IRAM_ATTR csi_rx_cb(void *ctx, wifi_csi_info_t *info) {
    csi_packet_count++;
    if (!info || !info->buf || info->len < 2) return;

    last_incoming_mac[0] = info->mac[0];
    last_incoming_mac[1] = info->mac[1];
    last_incoming_mac[2] = info->mac[2];
    last_incoming_mac[3] = info->mac[3];
    last_incoming_mac[4] = info->mac[4];
    last_incoming_mac[5] = info->mac[5];

    if (passive_scan_active) {
        int idx = -1;
        for (int i = 0; i < tracked_macs_count; i++) {
            if (memcmp(tracked_macs[i].mac, info->mac, 6) == 0) {
                idx = i;
                break;
            }
        }
        if (idx == -1 && tracked_macs_count < MAX_TRACKED_MACS) {
            idx = tracked_macs_count++;
            memcpy(tracked_macs[idx].mac, info->mac, 6);
            tracked_macs[idx].count = 0;
            tracked_macs[idx].rssi = info->rx_ctrl.rssi;
            tracked_macs[idx].channel = current_wifi_channel;
        }
        if (idx != -1) {
            tracked_macs[idx].count++;
            if (info->rx_ctrl.rssi > tracked_macs[idx].rssi) {
                tracked_macs[idx].rssi = info->rx_ctrl.rssi;
            }
        }
        return;
    }

    if (!ap_locked) return;

    csi_matched_packet_count++;

    last_packet_time = millis();
    live_rssi = (int8_t)info->rx_ctrl.rssi;

    int copy_len = info->len;
    if (copy_len > SUBCARRIERS * 2) copy_len = SUBCARRIERS * 2;
    memcpy((void*)raw_csi_buffer, info->buf, copy_len);
    csi_subcarriers_count = copy_len / 2;
    new_csi_data = true;
}

static float compute_motion_score(void) {
    if (csi_history_count < 10) return 0.0f;

    float d_roll = fabsf(imu_roll - last_roll);
    float d_pitch = fabsf(imu_pitch - last_pitch);
    float d_yaw = fabsf(imu_yaw - last_yaw);

    last_roll = imu_roll;
    last_pitch = imu_pitch;
    last_yaw = imu_yaw;

    if (d_roll > 3.0f || d_pitch > 3.0f || d_yaw > 3.5f) {
        imu_moving = true;
        return 0.0f;
    }
    imu_moving = false;

    float total_cv = 0.0f;
    int active_subs = 0;

    for (int s = 0; s < SUBCARRIERS; s++) {

        float sum = 0.0f;
        for (int h = 0; h < csi_history_count; h++) {
            sum += csi_history[h][s];
        }
        float mean = sum / csi_history_count;
        if (mean < 0.4f) continue;

        float var_sum = 0.0f;
        for (int h = 0; h < csi_history_count; h++) {
            float diff = csi_history[h][s] - mean;
            var_sum += diff * diff;
        }
        float stddev = sqrtf(var_sum / csi_history_count);

        total_cv += (stddev / mean);
        active_subs++;
    }

    last_active_subs = active_subs;
    if (active_subs == 0) return 0.0f;
    return total_cv / active_subs;
}

static void start_rescan() {
    if (passive_scan_active) return;
    passive_scan_active = true;
    passive_scan_start_ms = millis();
    passive_scan_channel_idx = 0;
    tracked_macs_count = 0;
    ap_locked = false;
    csi_history_count = 0;

    WiFi.mode(WIFI_STA);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_csi(false);

    int ch = passive_scan_channels[0];
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
    current_wifi_channel = ch;

    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_promiscuous(true);
    wifi_promiscuous_filter_t filter = {.filter_mask = WIFI_PROMIS_FILTER_MASK_ALL};
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_csi(true);

    console_log("[+] PASSIVE SCAN ON CH%d...", ch);
}

static void restore_csi_promiscuous() {
    WiFi.mode(WIFI_STA);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_csi(false);

    int target_ch = ap_locked ? locked_ap.channel : 1;
    esp_wifi_set_channel(target_ch, WIFI_SECOND_CHAN_NONE);
    current_wifi_channel = target_ch;

    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_promiscuous(true);
    wifi_promiscuous_filter_t filter = {.filter_mask = WIFI_PROMIS_FILTER_MASK_ALL};
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_csi(true);

    console_log("[*] Lock AP: %02X:%02X:%02X on Ch %d",
                locked_ap.mac[0], locked_ap.mac[1], locked_ap.mac[2], target_ch);
}

static void update_loop(lv_timer_t *timer) {
    (void)timer;

    power_hal_reset_activity();

    if (passive_scan_active) {
        uint32_t elapsed = millis() - passive_scan_start_ms;
        if (elapsed > 400) {
            passive_scan_channel_idx++;
            if (passive_scan_channel_idx < NUM_PASSIVE_CHANNELS) {
                int next_ch = passive_scan_channels[passive_scan_channel_idx];
                passive_scan_start_ms = millis();
                console_log("[+] PASSIVE SCAN ON CH%d...", next_ch);
                esp_wifi_set_channel(next_ch, WIFI_SECOND_CHAN_NONE);
                current_wifi_channel = next_ch;
            } else {
                passive_scan_active = false;
                int best_idx = -1;
                uint32_t max_count = 0;

                for (int i = 0; i < tracked_macs_count; i++) {
                    if (tracked_macs[i].mac[0] == 0xFF || tracked_macs[i].mac[0] == 0x00) continue;
                    if (tracked_macs[i].mac[0] & 0x01) continue;

                    if (tracked_macs[i].count > max_count) {
                        max_count = tracked_macs[i].count;
                        best_idx = i;
                    }
                }

                if (best_idx >= 0 && max_count >= 3) {
                    memcpy(locked_ap.mac, tracked_macs[best_idx].mac, 6);
                    locked_ap.channel = tracked_macs[best_idx].channel;
                    locked_ap.rssi = tracked_macs[best_idx].rssi;
                    snprintf(locked_ap.ssid, sizeof(locked_ap.ssid), "TX-%02X%02X", locked_ap.mac[4], locked_ap.mac[5]);
                    ap_locked = true;
                    last_packet_time = millis();
                    live_rssi = locked_ap.rssi;

                    restore_csi_promiscuous();
                } else {
                    console_log("[!] No active MAC. Retrying...");
                    start_rescan();
                }
            }
        }
        return;
    }

    static uint32_t last_debug_time = 0;
    if (millis() - last_debug_time > 1000) {
        last_debug_time = millis();
        if (Serial) {
            Serial.printf("[DEBUG] Packets: %u | Matched: %u | RSSI: %d | IMU: %s | Score: %.4f | Subs: %d/%d | Last MAC: %02X:%02X:%02X | Locked: %02X:%02X:%02X\n",
                csi_packet_count, csi_matched_packet_count, live_rssi,
                imu_moving ? "MOVING" : "STABLE", last_motion_score,
                last_active_subs, csi_subcarriers_count,
                last_incoming_mac[0], last_incoming_mac[1], last_incoming_mac[2],
                locked_ap.mac[0], locked_ap.mac[1], locked_ap.mac[2]);
        }
    }

    bool processed_new_data = false;
    if (new_csi_data) {
        new_csi_data = false;
        processed_new_data = true;

        int8_t temp_buf[SUBCARRIERS * 2];
        memcpy(temp_buf, (void*)raw_csi_buffer, SUBCARRIERS * 2);

        int subcarriers_to_process = csi_subcarriers_count;
        if (subcarriers_to_process > SUBCARRIERS) subcarriers_to_process = SUBCARRIERS;

        for (int i = 0; i < subcarriers_to_process; i++) {
            int8_t r_val = temp_buf[2 * i];
            int8_t i_val = temp_buf[2 * i + 1];
            float amp = sqrtf(r_val * r_val + i_val * i_val);
            csi_history[csi_history_idx][i] = amp;
        }

        for (int i = subcarriers_to_process; i < SUBCARRIERS; i++) {
            csi_history[csi_history_idx][i] = 0.0f;
        }

        csi_history_idx = (csi_history_idx + 1) % HISTORY_LEN;
        if (csi_history_count < HISTORY_LEN) {
            csi_history_count++;
        }
    }

    sweep_angle += 8.0f;
    if (sweep_angle >= 360.0f) sweep_angle -= 360.0f;

    float heading_deg = compass_get_heading(imu_yaw);
    float heading_rad = heading_deg * 3.141592f / 180.0f;

    for (int i = 0; i < SWEEP_TRAILS; i++) {
        float line_angle = sweep_angle - (i * 1.2f);
        float line_rad = (line_angle - 90.0f) * 3.141592f / 180.0f;
        float final_rad = line_rad - heading_rad;

        sweep_pts[i][0].x = CENTER_X;
        sweep_pts[i][0].y = CENTER_Y;
        sweep_pts[i][1].x = CENTER_X + (int)(cosf(final_rad) * (RADAR_R - 2));
        sweep_pts[i][1].y = CENTER_Y + (int)(sinf(final_rad) * (RADAR_R - 2));
        lv_line_set_points(sweep_lines[i], sweep_pts[i], 2);
    }

    if (processed_new_data) {
        float raw_score = compute_motion_score();
        float motion_score = smoothed_motion_score * 0.7f + raw_score * 0.3f;
        smoothed_motion_score = motion_score;

        if (!imu_moving && motion_score > 0.0f) {
            if (motion_score < dynamic_threshold * 1.5f) {
                noise_floor = noise_floor * 0.95f + motion_score * 0.05f;
                if (noise_floor < 0.015f) noise_floor = 0.015f;
                if (noise_floor > 0.08f) noise_floor = 0.08f;
                dynamic_threshold = noise_floor + 0.022f;
                if (dynamic_threshold < 0.04f) dynamic_threshold = 0.04f;
                if (dynamic_threshold > 0.12f) dynamic_threshold = 0.12f;
            }
        }

        bool is_motion = false;
        if (!imu_moving) {
            if (motion_score > dynamic_threshold) {
                is_motion = true;
            }
        }
        last_motion_score = motion_score;

        if (ap_locked && is_motion && (millis() - last_target_plot_time > 600)) {
            last_target_plot_time = millis();

            float norm_score = (last_motion_score - dynamic_threshold) / 0.5f;
            if (norm_score > 1.0f) norm_score = 1.0f;
            float dist = RADAR_R * (1.0f - (norm_score * 0.7f));

            int idx = target_dot_index;
            target_angles[idx] = sweep_angle;
            target_dists[idx] = dist;
            target_opacities[idx] = 255.0f;
            lv_obj_remove_flag(target_dots[idx], LV_OBJ_FLAG_HIDDEN);

            target_dot_index = (target_dot_index + 1) % MAX_TARGET_DOTS;

            int active_targets = 0;
            for (int t = 0; t < MAX_TARGET_DOTS; t++) {
                if (target_opacities[t] > 0.0f) {
                    active_targets++;
                }
            }
            console_log("[!] MOTION DETECTED | TARGETS: %d | DIST: ~%.1fm", active_targets, dist / 25.0f);
        }

        static uint32_t last_status_update_time = 0;
        if (millis() - last_status_update_time > 250) {
            last_status_update_time = millis();
            char status_buf[64];
            if (imu_moving) {
                snprintf(status_buf, sizeof(status_buf), "IMU: MOVING | THRESH: %.2f", dynamic_threshold);
                lv_label_set_text(lbl_status, status_buf);
                lv_obj_set_style_text_color(lbl_status, R, 0);
            } else {
                snprintf(status_buf, sizeof(status_buf), "IMU: STABLE | SCORE: %.3f / %.2f", motion_score, dynamic_threshold);
                lv_label_set_text(lbl_status, status_buf);
                lv_obj_set_style_text_color(lbl_status, G, 0);
            }
        }
    }

    for (int i = 0; i < MAX_TARGET_DOTS; i++) {
        if (target_opacities[i] > 0) {
            target_opacities[i] -= 8.0f;
            if (target_opacities[i] <= 0) {
                target_opacities[i] = 0;
                lv_obj_add_flag(target_dots[i], LV_OBJ_FLAG_HIDDEN);
            } else {

                float target_rad = (target_angles[i] - 90.0f) * 3.141592f / 180.0f;
                float final_target_rad = target_rad - heading_rad;

                int tx = CENTER_X + (int)(cosf(final_target_rad) * target_dists[i]) - 6;
                int ty = CENTER_Y + (int)(sinf(final_target_rad) * target_dists[i]) - 6;
                lv_obj_set_pos(target_dots[i], tx, ty);
                lv_obj_set_style_bg_opa(target_dots[i], (lv_opa_t)target_opacities[i], 0);
            }
        }
    }

    if (ap_locked && (millis() - last_packet_time > 10000)) {
        console_log("[?] Lost lock. Re-scanning...");
        ap_locked = false;
        csi_history_count = 0;
        live_rssi = -100;
        weak_timer_active = false;
        rescan_on_unlock  = false;
        if (!passive_scan_active) {
            start_rescan();
        }
    }

    uint32_t now_ms = millis();

    if (ap_locked && !passive_scan_active) {
        if (live_rssi < RESCAN_RSSI_WEAK) {
            if (!weak_timer_active) {
                weak_since_ms = now_ms;
                weak_timer_active = true;
            } else if (now_ms - weak_since_ms > RESCAN_RSSI_WEAK_SECS) {
                start_rescan();
                weak_timer_active = false;
            }
        } else {
            weak_timer_active = false;
        }
    }

    if (!ap_locked && rescan_on_unlock && !passive_scan_active) {
        start_rescan();
        rescan_on_unlock = false;
    }
}

static void redetect_click_cb(lv_event_t *e) {
    (void)e;
    haptic_success();
    ap_locked = false;
    memset(locked_ap.mac, 0, 6);
    locked_ap.rssi = -127;
    locked_ap.channel = 0;
    current_wifi_channel = -1;
    csi_history_count = 0;
    live_rssi = -100;
    weak_timer_active = false;
    rescan_on_unlock  = true;
    console_log("[+] FORCE REDETECTING...");
}

static void cancel_click_cb(lv_event_t *e) {
    (void)e;
    haptic_success();
#ifdef ARDUINO_T_EMBED_CC1101
    app_manager_back();
#else
    app_manager_show(APP_SENSOR);
#endif
}

void csi_radar_app_create(lv_obj_t *parent) {
    scr = lv_obj_create(parent);
    lv_obj_remove_style_all(scr);
    lv_obj_set_size(scr, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_bg_color(scr, BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_center(scr);

    ap_locked = false;
    memset(locked_ap.mac, 0, 6);
    locked_ap.rssi = -127;
    locked_ap.channel = 0;
    csi_history_idx = 0;
    csi_history_count = 0;
    console_line_count = 0;
    sweep_angle = 0;
    scan_channel = 1;
    last_hop_time = millis();
    current_wifi_channel = -1;
    last_motion_score = 0.0f;
    score_was_rising = false;
    last_target_plot_time = 0;
    live_rssi = -100;
    weak_since_ms = 0;
    weak_timer_active = false;
    passive_scan_active = false;
    passive_scan_start_ms = 0;
    rescan_on_unlock = false;
    dynamic_threshold = 0.06f;
    noise_floor = 0.03f;
    smoothed_motion_score = 0.0f;
    csi_subcarriers_count = 0;
    last_active_subs = 0;
    csi_packet_count = 0;
    csi_matched_packet_count = 0;

#ifdef ARDUINO_T_EMBED_CC1101
    tembed_make_topbar(scr, "[ HUMAN RADAR ]");
#else
    lbl_title = lv_label_create(scr);
    lv_label_set_text(lbl_title, "[ HUMAN RADAR ]");
    lv_obj_set_style_text_color(lbl_title, G, 0);
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_20, 0);
    lv_obj_align(lbl_title, LV_ALIGN_TOP_LEFT, SAFE_LEFT, SAFE_TOP + 8);

    btn_cancel = lv_button_create(scr);
    lv_obj_set_size(btn_cancel, 90, 40);
    lv_obj_set_pos(btn_cancel, SCREEN_WIDTH - SAFE_RIGHT - 90, SAFE_TOP);
    lv_obj_set_style_bg_color(btn_cancel, BG, 0);
    lv_obj_set_style_border_color(btn_cancel, R, 0);
    lv_obj_set_style_border_width(btn_cancel, 1, 0);
    lv_obj_set_style_radius(btn_cancel, 8, 0);
    lv_obj_add_event_cb(btn_cancel, cancel_click_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl_cancel = lv_label_create(btn_cancel);
    lv_label_set_text(lbl_cancel, "CANCEL");
    lv_obj_set_style_text_color(lbl_cancel, R, 0);
    lv_obj_set_style_text_font(lbl_cancel, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_cancel);
#endif

    lv_obj_t *radar_bg = lv_obj_create(scr);
    lv_obj_remove_style_all(radar_bg);
    lv_obj_set_size(radar_bg, RADAR_R * 2, RADAR_R * 2);
    lv_obj_set_pos(radar_bg, CENTER_X - RADAR_R, CENTER_Y - RADAR_R);
    lv_obj_set_style_bg_color(radar_bg, G, 0);
    lv_obj_set_style_bg_opa(radar_bg, 15, 0);
    lv_obj_set_style_radius(radar_bg, LV_RADIUS_CIRCLE, 0);

    for (int i = 0; i < 3; i++) {
        radar_rings[i] = lv_arc_create(scr);
        lv_obj_remove_style_all(radar_rings[i]);
        int size = (RADAR_R * 2) * (i + 1) / 3;
        lv_obj_set_size(radar_rings[i], size, size);
        lv_arc_set_bg_angles(radar_rings[i], 0, 360);
        lv_obj_set_style_arc_width(radar_rings[i], 1, LV_PART_MAIN);
        lv_obj_set_style_arc_color(radar_rings[i], G, LV_PART_MAIN);
        lv_obj_set_style_arc_opa(radar_rings[i], 180 - i * 50, LV_PART_MAIN);
        lv_obj_set_pos(radar_rings[i], CENTER_X - size / 2, CENTER_Y - size / 2);
    }

    static lv_point_precise_t lh_pts[2], lv_pts[2];
    lh_pts[0].x = CENTER_X - RADAR_R; lh_pts[0].y = CENTER_Y;
    lh_pts[1].x = CENTER_X + RADAR_R; lh_pts[1].y = CENTER_Y;
    cross_lines[0] = lv_line_create(scr);
    lv_line_set_points(cross_lines[0], lh_pts, 2);
    lv_obj_set_style_line_width(cross_lines[0], 1, 0);
    lv_obj_set_style_line_color(cross_lines[0], G, 0);
    lv_obj_set_style_line_opa(cross_lines[0], 80, 0);

    lv_pts[0].x = CENTER_X; lv_pts[0].y = CENTER_Y - RADAR_R;
    lv_pts[1].x = CENTER_X; lv_pts[1].y = CENTER_Y + RADAR_R;
    cross_lines[1] = lv_line_create(scr);
    lv_line_set_points(cross_lines[1], lv_pts, 2);
    lv_obj_set_style_line_width(cross_lines[1], 1, 0);
    lv_obj_set_style_line_color(cross_lines[1], G, 0);
    lv_obj_set_style_line_opa(cross_lines[1], 80, 0);

    for (int i = 0; i < SWEEP_TRAILS; i++) {
        sweep_lines[i] = lv_line_create(scr);
        sweep_pts[i][0].x = CENTER_X; sweep_pts[i][0].y = CENTER_Y;
        sweep_pts[i][1].x = CENTER_X; sweep_pts[i][1].y = CENTER_Y;
        lv_line_set_points(sweep_lines[i], sweep_pts[i], 2);

        if (i == 0) {
            lv_obj_set_style_line_width(sweep_lines[i], 3, 0);
            lv_obj_set_style_line_color(sweep_lines[i], G, 0);
            lv_obj_set_style_line_opa(sweep_lines[i], 255, 0);
        } else {
            lv_obj_set_style_line_width(sweep_lines[i], 4, 0);
            lv_obj_set_style_line_color(sweep_lines[i], D, 0);

            float factor = (float)(SWEEP_TRAILS - i) / SWEEP_TRAILS;
            uint8_t line_opa = (uint8_t)(160.0f * factor * factor);
            lv_obj_set_style_line_opa(sweep_lines[i], line_opa, 0);
        }
    }

    for (int i = 0; i < MAX_TARGET_DOTS; i++) {
        target_dots[i] = lv_obj_create(scr);
        lv_obj_set_size(target_dots[i], 12, 12);
        lv_obj_set_style_bg_color(target_dots[i], lv_color_hex(0xFF8800), 0);
        lv_obj_set_style_bg_opa(target_dots[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(target_dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_color(target_dots[i], G, 0);
        lv_obj_set_style_border_width(target_dots[i], 1, 0);
        lv_obj_add_flag(target_dots[i], LV_OBJ_FLAG_HIDDEN);
        target_opacities[i] = 0;
    }

#ifdef ARDUINO_T_EMBED_CC1101
    lbl_status = lv_label_create(scr);
    lv_obj_set_size(lbl_status, 156, 26);
    lv_obj_set_pos(lbl_status, 158, 24);
    lv_obj_set_style_text_color(lbl_status, D, 0);
    lv_obj_set_style_text_font(lbl_status, &tembed_font_bold_12, 0);
    lv_label_set_long_mode(lbl_status, LV_LABEL_LONG_WRAP);
    lv_label_set_text(lbl_status, "IMU: INIT");

    lbl_console = lv_label_create(scr);
    lv_obj_set_size(lbl_console, 156, 86);
    lv_obj_set_pos(lbl_console, 158, 52);
    lv_obj_set_style_text_color(lbl_console, G, 0);
    lv_obj_set_style_text_font(lbl_console, &tembed_font_bold_12, 0);
    lv_obj_set_style_border_color(lbl_console, D, 0);
    lv_obj_set_style_border_width(lbl_console, 1, 0);
    lv_obj_set_style_pad_all(lbl_console, 4, 0);
    lv_obj_set_style_bg_color(lbl_console, DK, 0);
    lv_obj_set_style_bg_opa(lbl_console, LV_OPA_COVER, 0);
    lv_label_set_long_mode(lbl_console, LV_LABEL_LONG_WRAP);
    lv_label_set_text(lbl_console, "INITIALIZING...");

    lv_obj_t *btn_redetect = tembed_make_btn(scr, 86, 24, "REDETECT", redetect_click_cb);
    lv_obj_set_pos(btn_redetect, 158, 142);

    btn_cancel = tembed_make_btn(scr, 66, 24, "EXIT", cancel_click_cb);
    lv_obj_set_pos(btn_cancel, 248, 142);
    lv_obj_set_style_border_color(btn_cancel, R, 0);
    lv_obj_t *lc = lv_obj_get_child(btn_cancel, 0);
    if (lc) lv_obj_set_style_text_color(lc, R, 0);

    tembed_focus_obj(btn_redetect);
#else
    lbl_console = lv_label_create(scr);
    lv_obj_set_size(lbl_console, 360, 95);
    lv_obj_set_pos(lbl_console, SAFE_LEFT, 365);
    lv_obj_set_style_text_color(lbl_console, G, 0);
    lv_obj_set_style_text_font(lbl_console, &lv_font_montserrat_14, 0);
    lv_obj_set_style_border_color(lbl_console, D, 0);
    lv_obj_set_style_border_width(lbl_console, 1, 0);
    lv_obj_set_style_pad_all(lbl_console, 6, 0);
    lv_obj_set_style_bg_color(lbl_console, DK, 0);
    lv_obj_set_style_bg_opa(lbl_console, LV_OPA_COVER, 0);
    lv_label_set_text(lbl_console, "INITIALIZING...");

    lv_obj_t *btn_redetect = lv_button_create(scr);
    lv_obj_set_size(btn_redetect, 110, 30);
    lv_obj_set_pos(btn_redetect, SAFE_LEFT, 330);
    lv_obj_set_style_bg_color(btn_redetect, BG, 0);
    lv_obj_set_style_bg_opa(btn_redetect, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_redetect, D, 0);
    lv_obj_set_style_border_width(btn_redetect, 1, 0);
    lv_obj_set_style_radius(btn_redetect, 4, 0);
    lv_obj_add_event_cb(btn_redetect, redetect_click_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl_redetect = lv_label_create(btn_redetect);
    lv_label_set_text(lbl_redetect, "REDETECT");
    lv_obj_set_style_text_color(lbl_redetect, G, 0);
    lv_obj_set_style_text_font(lbl_redetect, &lv_font_montserrat_12, 0);
    lv_obj_center(lbl_redetect);

    lbl_status = lv_label_create(scr);
    lv_obj_set_size(lbl_status, 360, 20);
    lv_obj_set_pos(lbl_status, SAFE_LEFT, 465);
    lv_obj_set_style_text_color(lbl_status, D, 0);
    lv_obj_set_style_text_font(lbl_status, &lv_font_montserrat_12, 0);
    lv_label_set_text(lbl_status, "IMU: INITIALIZING");
#endif

    instance.sensor.configure(SensorBHI260AP::GAME_ROTATION_VECTOR, 50.0f, 0);
    instance.sensor.onResultEvent(SensorBHI260AP::GAME_ROTATION_VECTOR, csi_imu_cb);
    imu_active = true;

    was_wifi_on = (WiFi.getMode() != WIFI_OFF);
    esp_wifi_set_csi(false);
    esp_wifi_set_csi_rx_cb(nullptr, nullptr);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
    WiFi.mode(WIFI_STA);
    delay(100);

    compass_load_cal();
    if (compass_is_calibrated()) {
        console_log("[N] Compass: TRUE-NORTH active.");
    } else {
        console_log("[~] No compass cal! See SENSOR menu.");
    }

    console_log("[+] SCANNING FOR BEST AP...");

    int n = WiFi.scanNetworks(false, true);
    if (n > 0) {
        int best_idx = -1;
        int best_rssi = -127;
        for (int i = 0; i < n; i++) {
            String ssid = WiFi.SSID(i);
            if (ssid.startsWith("DIRECT-") || ssid.startsWith("direct-")) {
                continue;
            }
            if (WiFi.RSSI(i) > best_rssi) {
                best_rssi = WiFi.RSSI(i);
                best_idx  = i;
            }
        }
        if (best_idx >= 0) {
            WiFi.BSSID(best_idx, locked_ap.mac);
            strncpy(locked_ap.ssid, WiFi.SSID(best_idx).c_str(), sizeof(locked_ap.ssid) - 1);
            locked_ap.ssid[sizeof(locked_ap.ssid) - 1] = '\0';
            locked_ap.rssi    = (int8_t)best_rssi;
            locked_ap.channel = WiFi.channel(best_idx);
            ap_locked = true;
            last_packet_time  = millis();
            live_rssi         = (int8_t)best_rssi;
            console_log("[+] LOCK: %s CH%d %ddBm", locked_ap.ssid, locked_ap.channel, locked_ap.rssi);
        } else {
            console_log("[!] No suitable AP found. Hopping...");
            start_rescan();
        }
    } else {
        console_log("[!] No AP found. Hopping...");
        start_rescan();
    }
    WiFi.scanDelete();

    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_max_tx_power(78);
    esp_wifi_set_promiscuous(true);
    wifi_promiscuous_filter_t filter = {.filter_mask = WIFI_PROMIS_FILTER_MASK_ALL};
    esp_wifi_set_promiscuous_filter(&filter);

    wifi_csi_config_t csi_config = {};
    csi_config.lltf_en = true;
    csi_config.htltf_en = true;
    csi_config.stbc_htltf2_en = true;
    csi_config.ltf_merge_en = true;
    csi_config.channel_filter_en = false;
    csi_config.manu_scale = false;
    csi_config.shift = 0;
    csi_config.dump_ack_en = false;
    esp_err_t csi_cfg_err = esp_wifi_set_csi_config(&csi_config);
    esp_wifi_set_csi_rx_cb(&csi_rx_cb, NULL);
    esp_err_t csi_en_err = esp_wifi_set_csi(true);
    if (csi_cfg_err != ESP_OK || csi_en_err != ESP_OK) {
        Serial.printf("[CSI RADAR] CSI init err: cfg=%d en=%d\n", (int)csi_cfg_err, (int)csi_en_err);
    }

    current_wifi_channel = -1;

    if (wifi_hop_task_handle == nullptr) {
        xTaskCreatePinnedToCore(wifi_hop_task, "wifi_hop", 4096, nullptr, 5, &wifi_hop_task_handle, 0);
    }

    update_timer = lv_timer_create(update_loop, 50, nullptr);
}

void csi_radar_app_update(void) {

}

void csi_radar_app_destroy(void) {

    if (update_timer) {
        lv_timer_delete(update_timer);
        update_timer = nullptr;
    }

    esp_wifi_set_csi(false);
    esp_wifi_set_csi_rx_cb(nullptr, nullptr);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(nullptr);

    vTaskDelay(pdMS_TO_TICKS(50));

    if (wifi_hop_task_handle) {
        wifi_hop_task_running = false;

        vTaskDelay(pdMS_TO_TICKS(100));
        wifi_hop_task_handle = nullptr;
    }

    if (imu_active) {
        instance.sensor.configure(SensorBHI260AP::GAME_ROTATION_VECTOR, 0, 0);
        imu_active = false;
    }

    if (!was_wifi_on) {
        WiFi.disconnect(false);
        WiFi.mode(WIFI_OFF);
    }

    scr = nullptr;
    lbl_title = btn_cancel = lbl_status = lbl_console = nullptr;
    for (int i = 0; i < 3; i++) radar_rings[i] = nullptr;
    for (int i = 0; i < 2; i++) cross_lines[i] = nullptr;
    for (int i = 0; i < SWEEP_TRAILS; i++) sweep_lines[i] = nullptr;
    for (int i = 0; i < MAX_TARGET_DOTS; i++) target_dots[i] = nullptr;
}

