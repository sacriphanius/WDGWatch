#pragma once
#include <cstdint>
#include <cstring>

enum class RfFskReceiveProfileResult { NotFsk, Applied, Failed };

template <typename WriteRegister, typename ReadRegister>
RfFskReceiveProfileResult rf_apply_fsk_receive_profile(
    const char *name, WriteRegister writeRegister, ReadRegister readRegister
) {
    const bool wide = name && std::strcmp(name, "2FSKDev476Async") == 0;
    const bool narrow = name && std::strcmp(name, "2FSKDev238Async") == 0;
    if (!wide && !narrow) return RfFskReceiveProfileResult::NotFsk;

    struct Register { uint8_t address, value; };
    const Register registers[] = {
        {0x02, 0x0D},
        {0x0B, 0x06},
        {0x08, 0x32},
        {0x07, 0x04},
        {0x14, 0x00},
        {0x13, 0x02},
        {0x12, 0x04},
        {0x11, 0x83},
        {0x10, 0x67},
        {0x15, uint8_t(wide ? 0x47 : 0x04)},
        {0x18, 0x18},
        {0x19, 0x16},
        {0x1D, 0x91},
        {0x1C, 0x00},
        {0x1B, 0x07},
        {0x20, 0xFB},
        {0x22, 0x10},
        {0x21, 0x56},
    };
    for (const auto &reg : registers)
        if (!writeRegister(reg.address, reg.value)) return RfFskReceiveProfileResult::Failed;
    for (const auto &reg : registers)
        if (readRegister(reg.address) != reg.value) return RfFskReceiveProfileResult::Failed;
    return RfFskReceiveProfileResult::Applied;
}
