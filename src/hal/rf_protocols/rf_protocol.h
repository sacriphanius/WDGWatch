#pragma once

#include "rf_codes.h"
#include <stdint.h>
#include <vector>

constexpr uint64_t RF_MAX_CAPTURE_DURATION_US = 60000000ULL;

struct RfCodes;
struct RfStreamCodec;

typedef bool (*RfDecodeCallback)(const std::vector<int>& durations, RfCodes& out);
typedef bool (*RfEncodeCallback)(const RfCodes& in, std::vector<int>& out);

struct RfPreset {
    const char *name;
    uint8_t modulation;
    float deviation;
    float rxBW;
    float dataRate;
    uint8_t legacyProto;

};

struct RfProtocolDef {
    const char *name;
    uint16_t te;
    HighLow sync;
    HighLow zero;
    HighLow one;
    uint8_t bits;
    bool inverted;
    uint8_t flags;

    RfDecodeCallback decode;

    RfEncodeCallback encode;

    const RfStreamCodec *stream = nullptr;
};

enum RfProtocolFlags : uint8_t {
    RF_PF_HAS_SYNC = 0x01,
    RF_PF_FIXED_LEN = 0x02,
    RF_PF_HAS_DECODER = 0x04,
};
