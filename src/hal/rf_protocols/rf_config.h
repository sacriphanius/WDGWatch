#pragma once

#ifndef RF_SUB_LEGACY_MIGRATION
#define RF_SUB_LEGACY_MIGRATION 1
#endif

#ifndef RF_DEBUG
#define RF_DEBUG 0
#endif

#if RF_DEBUG
#include <Arduino.h>
#define RF_DBG(fmt, ...) Serial.printf("[RFDBG] " fmt "\n", ##__VA_ARGS__)
#else
#define RF_DBG(fmt, ...)                                                                                     \
    do {                                                                                                     \
    } while (0)
#endif
