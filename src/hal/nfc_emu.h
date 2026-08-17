#pragma once
#include <LilyGoLib.h>

#if defined(USING_ST25R3916)
#include "nfc_hal.h"
#include "type2_tag.h"
#include "type4_ndef.h"

enum class EmuType : uint8_t {
    TYPE2_REPLAY,
    TYPE4_NDEF
};

bool nfc_emu_start(const uint8_t *uid, uint8_t uid_len, const char *ndef_text, uint8_t sak = 0x00, const uint8_t *atqa = nullptr);
bool nfc_emu_start_raw(const uint8_t *uid, uint8_t uid_len, const uint8_t *memory, size_t memory_len, uint8_t sak = 0x00, const uint8_t *atqa = nullptr);
bool nfc_emu_start_type4(const uint8_t *uid, uint8_t uid_len, const uint8_t *ndef_msg, size_t ndef_len, uint8_t sak = 0x20, const uint8_t *atqa = nullptr);

bool nfc_emu_loop(void);
void nfc_emu_stop(void);
bool nfc_emu_is_active(void);

#endif

