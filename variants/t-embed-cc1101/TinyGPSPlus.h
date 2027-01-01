#pragma once
#include <Arduino.h>

struct TinyGPSLocation {
    bool isValid() const { return false; }
    bool isUpdated() const { return false; }
    double lat() const { return 0.0; }
    double lng() const { return 0.0; }
};
struct TinyGPSDate {
    bool isValid() const { return false; }
    uint16_t year() const { return 2026; }
    uint8_t month() const { return 1; }
    uint8_t day() const { return 1; }
};
struct TinyGPSTime {
    bool isValid() const { return false; }
    uint8_t hour() const { return 0; }
    uint8_t minute() const { return 0; }
    uint8_t second() const { return 0; }
};
struct TinyGPSSpeed {
    bool isValid() const { return false; }
    double kmph() const { return 0.0; }
};
struct TinyGPSAltitude {
    bool isValid() const { return false; }
    double meters() const { return 0.0; }
};
struct TinyGPSInteger {
    bool isValid() const { return false; }
    uint32_t value() const { return 0; }
};
struct TinyGPSDecimal {
    bool isValid() const { return false; }
    double hdop() const { return 99.9; }
    double deg() const { return 0.0; }
};

class TinyGPSPlus {
public:
    TinyGPSLocation location;
    TinyGPSDate date;
    TinyGPSTime time;
    TinyGPSSpeed speed;
    TinyGPSAltitude altitude;
    TinyGPSInteger satellites;
    TinyGPSDecimal hdop;
    TinyGPSDecimal course;
    bool encode(char c) { (void)c; return false; }
    uint32_t charsProcessed() const { return 0; }
    void init(HardwareSerial* s = nullptr) { (void)s; }
    void loop() {}
};
