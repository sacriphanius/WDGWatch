#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <ESP_I2S.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "TinyGPSPlus.h"

#ifdef __cplusplus
extern "C" {
#endif
void tembed_periph_init(void);
void tembed_periph_loop(void);
uint8_t tembed_pmu_battery_percent(void);
uint16_t tembed_pmu_battery_mv(void);
bool tembed_pmu_is_charging(void);
bool tembed_pmu_is_vbus_in(void);
float tembed_pmu_temperature(void);
void tembed_rgb_off(void);
void tembed_audio_configure(uint32_t rate, int bits, int slots);
void tembed_audio_write(const uint8_t *data, size_t len);
#ifdef __cplusplus
}
#endif

#ifndef POWER_SPEAK
#define POWER_SPEAK 0
#define POWER_GPS   1
#define POWER_NFC   2
#define POWER_LORA  3
#define POWER_RADIO 4
#endif

typedef uint32_t WakeupSource_t;
typedef uint32_t DeviceEvent_t;
typedef uint32_t PMUEventType_t;
#define POWER_EVENT            0x01
#define WAKEUP_SRC_POWER_KEY   0x01
#define WAKEUP_SRC_BOOT_BUTTON 0x02
#define WAKEUP_SRC_TOUCH_PANEL 0x04
#define PMU_EVENT_KEY_CLICKED  0x10
#ifndef SENSOR_INT
#define SENSOR_INT 0
#endif

struct RTC_DateTime {
    uint16_t getYear() const { return 2026; }
    uint8_t getMonth() const { return 12; }
    uint8_t getDay() const { return 31; }
    uint8_t getHour() const { return 0; }
    uint8_t getMinute() const { return 0; }
    uint8_t getSecond() const { return 0; }
};

struct TEmbedRTC {
    void hwClockRead() {}
    void hwClockWrite() {}
    RTC_DateTime getDateTime() const { return RTC_DateTime(); }
    void setDateTime(uint16_t, uint8_t, uint8_t, uint8_t, uint8_t, uint8_t) {}
    uint8_t getDayOfWeek(uint8_t, uint8_t, uint16_t) const { return 0; }
};

struct TEmbedPMU {
    int getBattPercentage() const { return (int)tembed_pmu_battery_percent(); }
    int getBatteryPercent() const { return (int)tembed_pmu_battery_percent(); }
    bool isCharging() const { return tembed_pmu_is_charging(); }
    bool isVbusIn() const { return tembed_pmu_is_vbus_in(); }
    uint16_t getBattVoltage() const { return tembed_pmu_battery_mv(); }
    void enableTemperatureMeasure() {}
    void disableTemperatureMeasure() {}
    float getTemperature() const { return tembed_pmu_temperature(); }
};

struct TEmbedPlayer {
    void configureTX(uint32_t rate, int bits, int slots) {
        tembed_audio_configure(rate, bits, slots);
    }
    void write(const uint8_t *data, size_t len) {
        tembed_audio_write(data, len);
    }
};

struct SensorBHI260AP {
    static constexpr int ACCELEROMETER_WAKEUP = 0;
    static constexpr int GYROSCOPE_WAKEUP = 1;
    static constexpr int GAME_ROTATION_VECTOR = 2;
};

struct TEmbedSensor {
    void onResultEvent(int, void(*)(uint8_t, uint8_t*, uint32_t, uint64_t*, void*)) {}
    void removeResultEvent(int, void(*)(uint8_t, uint8_t*, uint32_t, uint64_t*, void*)) {}
    void configure(int, float, uint32_t) {}
    void update() {}
};

struct SensorStepCounter {
    SensorStepCounter(TEmbedSensor&) {}
    bool begin() { return false; }
    bool enable(...) { return false; }
    uint32_t getStep() const { return 0; }
    uint32_t getStepCount() const { return 0; }
};

struct TEmbedMic {
    size_t readBytes(char*, size_t) { return 0; }
};

struct TEmbedDrv {
    void setWaveform(uint8_t, uint8_t) {}
    void run() {}
};

class TEmbedInstance {
public:
    TEmbedRTC rtc;
    TEmbedPMU pmu;
    TinyGPSPlus gps;
    TEmbedPlayer player;
    TEmbedSensor sensor;
    TEmbedMic mic;
    TEmbedDrv drv;
    SemaphoreHandle_t spi_mutex = nullptr;
    SemaphoreHandle_t i2c_mutex = nullptr;
    bool begin() {
        if (!spi_mutex) spi_mutex = xSemaphoreCreateRecursiveMutex();
        if (!i2c_mutex) i2c_mutex = xSemaphoreCreateRecursiveMutex();
        return true;
    }
    void loop() {
        tembed_periph_loop();
    }
    void powerControl(int ch, bool en) { (void)ch; (void)en; }
    void onEvent(void (*)(DeviceEvent_t, void*, void*), void* = nullptr) {}
    PMUEventType_t getPMUEventType(void*) const { return 0; }
    void sleep(WakeupSource_t = 0) {}
    void lightSleep(WakeupSource_t = 0) {}
    int getPoint(int16_t*, int16_t*, uint8_t = 1) { return 0; }
    bool lockSPI(uint32_t timeout = portMAX_DELAY) {
        if (!spi_mutex) spi_mutex = xSemaphoreCreateRecursiveMutex();
        if (!spi_mutex) return true;
        return xSemaphoreTakeRecursive(spi_mutex, timeout) == pdTRUE;
    }
    void unlockSPI() {
        if (spi_mutex) xSemaphoreGiveRecursive(spi_mutex);
    }
    bool lockI2C(uint32_t timeout = portMAX_DELAY) {
        if (!i2c_mutex) i2c_mutex = xSemaphoreCreateRecursiveMutex();
        if (!i2c_mutex) return true;
        return xSemaphoreTakeRecursive(i2c_mutex, timeout) == pdTRUE;
    }
    void unlockI2C() {
        if (i2c_mutex) xSemaphoreGiveRecursive(i2c_mutex);
    }
    void setBrightness(uint8_t b) {
        analogWrite(TFT_BL, b);
    }
};

inline TEmbedInstance instance;
inline TFT_eSPI tft = TFT_eSPI();

struct TEmbedRadio {
    int begin(...) { return 0; }
    int beginFSK(...) { return 0; }
    int standby() { return 0; }
    int transmitDirect() { return 0; }
    int setFrequency(float) { return 0; }
    int setOutputPower(int8_t) { return 0; }
    int setDio2AsRfSwitch(bool) { return 0; }
    int setCRC(bool) { return 0; }
    int setRxBoostedGainMode(bool) { return 0; }
    int readData(uint8_t*, size_t) { return 0; }
    float getRSSI() { return -120.0f; }
    float getSNR() { return 0.0f; }
    int startReceive() { return 0; }
    void setPacketReceivedAction(void (*)()) {}
    void clearPacketReceivedAction() {}
    size_t getPacketLength() { return 0; }
    int transmit(const uint8_t*, size_t) { return 0; }
};
inline TEmbedRadio radio;
