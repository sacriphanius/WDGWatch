#include "haptic.h"
#include <Preferences.h>
#ifdef ARDUINO_T_EMBED_CC1101
#include "tembed_periph.h"
#include "../config.h"
#endif

static bool enabled = true;

void haptic_init(void) {
    Preferences prefs;
    prefs.begin("settings", true);
    enabled = prefs.getBool("haptic", true);
    prefs.end();
}

#ifdef ARDUINO_T_EMBED_CC1101
static void tembed_theme_flash(uint32_t ms) {
    uint32_t hex = PIPBOY_GREEN;
    uint8_t r = (uint8_t)(((hex >> 16) & 0xFF) * 18 / 100);
    uint8_t g = (uint8_t)(((hex >> 8) & 0xFF) * 18 / 100);
    uint8_t b = (uint8_t)((hex & 0xFF) * 18 / 100);
    tembed_rgb_flash(r, g, b, ms);
}

void haptic_click(void) {
    if (!enabled) return;
    tembed_theme_flash(35);
    tembed_audio_beep(1800, 12, 12);
}

void haptic_double_click(void) {
    if (!enabled) return;
    tembed_theme_flash(50);
    tembed_audio_beep(1800, 12, 12);
    delay(18);
    tembed_audio_beep(2100, 12, 12);
}

void haptic_buzz(void) {
    if (!enabled) return;
    tembed_rgb_flash(100, 50, 0, 160);
    tembed_audio_beep(1200, 70, 22);
}

void haptic_alarm(void) {
    if (!enabled) return;
    tembed_rgb_flash(100, 50, 0, 160);
    tembed_audio_beep(1200, 70, 22);
}

void haptic_success(void) {
    if (!enabled) return;
    tembed_rgb_flash(0, 80, 30, 120);
    tembed_audio_beep(2200, 45, 18);
}

void haptic_error(void) {
    if (!enabled) return;
    tembed_rgb_flash(90, 0, 0, 180);
    tembed_audio_beep(420, 90, 22);
}

void haptic_play(uint8_t effect) {
    (void)effect;
    haptic_click();
}
#else
static void play_effect(uint8_t e1, uint8_t e2 = 0, uint8_t e3 = 0) {
    if (!enabled) return;
    instance.drv.setWaveform(0, e1);
    instance.drv.setWaveform(1, e2);
    instance.drv.setWaveform(2, e3);
    instance.drv.setWaveform(e2 ? (e3 ? 3 : 2) : 1, 0);
    instance.drv.run();
}

void haptic_click(void)        { play_effect(17); }
void haptic_double_click(void) { play_effect(10); }
void haptic_buzz(void)         { play_effect(15, 15); }
void haptic_alarm(void)        { play_effect(16, 16, 16); }
void haptic_success(void)      { play_effect(14); }
void haptic_error(void)        { play_effect(54); }

void haptic_play(uint8_t effect) { play_effect(effect); }
#endif

void haptic_set_enabled(bool en) {
    enabled = en;
    Preferences prefs;
    prefs.begin("settings", false);
    prefs.putBool("haptic", en);
    prefs.end();
}
bool haptic_is_enabled(void)     { return enabled; }

