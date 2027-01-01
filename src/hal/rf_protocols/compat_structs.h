#pragma once
#include <Arduino.h>
#include <stdint.h>

struct KeeloqKey {
    String mf_name{};
    uint64_t key = 0;
    uint32_t type = 0;
};
