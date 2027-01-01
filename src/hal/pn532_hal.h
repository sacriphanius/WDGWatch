#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef ARDUINO_T_EMBED_CC1101

struct PN532TagInfo {
    uint8_t uid[10];
    uint8_t uid_len;
    uint8_t atqa[2];
    uint8_t sak;
};

bool pn532_init(void);
void pn532_rf_off(void);
bool pn532_is_ready(void);
uint32_t pn532_firmware_version(void);

bool pn532_poll_iso14443a(PN532TagInfo *out, uint16_t timeout_ms = 60);
bool pn532_read_ndef_text(char *out_text, size_t max_len);
bool pn532_ntag_write_page(uint8_t page, const uint8_t data[4]);
bool pn532_mifare_auth(uint8_t block, uint8_t key_type, const uint8_t key[6], const uint8_t *uid, uint8_t uid_len);
bool pn532_mifare_read_block(uint8_t block, uint8_t out16[16]);
bool pn532_apdu_transceive(const uint8_t *apdu, uint8_t apdu_len, uint8_t *resp, uint16_t *resp_len);
bool pn532_tg_init_as_target_step(const uint8_t uid[4], uint8_t sak, const uint8_t atqa[2], uint16_t timeout_ms = 50);

#endif
