#pragma once
#include <Arduino.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void tembed_periph_init(void);
void tembed_periph_loop(void);

bool tembed_pmu_has_gauge(void);
bool tembed_pmu_has_charger(void);
uint8_t tembed_pmu_battery_percent(void);
uint16_t tembed_pmu_battery_mv(void);
bool tembed_pmu_is_charging(void);
bool tembed_pmu_is_vbus_in(void);
float tembed_pmu_temperature(void);

void tembed_rgb_init(void);
void tembed_rgb_set_all(uint8_t r, uint8_t g, uint8_t b);
void tembed_rgb_off(void);
void tembed_rgb_flash(uint8_t r, uint8_t g, uint8_t b, uint32_t ms);
void tembed_rgb_set_flashlight(bool on);

bool tembed_audio_is_ready(void);
void tembed_audio_configure(uint32_t rate, int bits, int slots);
void tembed_audio_write(const uint8_t *data, size_t len);
void tembed_audio_beep(uint16_t freq_hz, uint16_t duration_ms, uint8_t gain_pct);

bool tembed_sd_is_mounted(void);
uint32_t tembed_sd_size_mb(void);

#ifdef __cplusplus
}
#endif
