#include "compass_hal.h"
#include <Preferences.h>
#include <SD.h>
#include <cmath>

#define CAL_PREFS_NS  "compass"
#define CAL_PREFS_KEY "offset"
#define CAL_SD_PATH   "/compass_cal.json"

static float cal_offset  = 0.0f;
static bool  calibrated  = false;

void compass_save_cal(float offset) {
    cal_offset = offset;
    calibrated = true;

    Preferences p;
    if (p.begin(CAL_PREFS_NS, false)) {
        p.putFloat(CAL_PREFS_KEY, cal_offset);
        p.end();
    }

    File f = SD.open(CAL_SD_PATH, FILE_WRITE);
    if (f) {
        char buf[48];
        snprintf(buf, sizeof(buf), "{\"offset\":%.4f}", cal_offset);
        f.print(buf);
        f.close();
    }
}

void compass_load_cal(void) {
    Preferences p;
    if (p.begin(CAL_PREFS_NS, true)) {
        if (p.isKey(CAL_PREFS_KEY)) {
            cal_offset = p.getFloat(CAL_PREFS_KEY, 0.0f);
            calibrated = true;
            p.end();
            return;
        }
        p.end();
    }

    if (!SD.exists(CAL_SD_PATH)) return;
    File f = SD.open(CAL_SD_PATH, FILE_READ);
    if (!f) return;

    char buf[64] = {};
    int  idx = 0;
    while (f.available() && idx < (int)sizeof(buf) - 1) {
        buf[idx++] = (char)f.read();
    }
    f.close();

    float val = 0.0f;
    if (sscanf(buf, "{\"offset\":%f}", &val) == 1) {
        cal_offset = val;
        calibrated = true;
        Preferences p2;
        if (p2.begin(CAL_PREFS_NS, false)) {
            p2.putFloat(CAL_PREFS_KEY, cal_offset);
            p2.end();
        }
    }
}

float compass_get_cal_offset(void) {
    return cal_offset;
}

float compass_get_heading(float raw_yaw) {
    float h = raw_yaw + cal_offset;
    h = fmodf(h, 360.0f);
    if (h < 0.0f) h += 360.0f;
    return h;
}

bool compass_is_calibrated(void) {
    return calibrated;
}

