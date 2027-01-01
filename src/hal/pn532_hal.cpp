#include "pn532_hal.h"

#ifdef ARDUINO_T_EMBED_CC1101

#include <Arduino.h>
#include <Wire.h>
#include <LilyGoLib.h>
#include <cstring>

#ifndef PN532_I2C_ADDR
#define PN532_I2C_ADDR 0x24
#endif
#ifndef PN532_RF_REST
#define PN532_RF_REST 45
#endif
#ifndef PN532_IRQ
#define PN532_IRQ 17
#endif

static bool pn532_ready = false;
static uint32_t pn532_fw_ver = 0;

static void pn532_hw_reset(void) {
    pinMode(PN532_RF_REST, OUTPUT);
    pinMode(PN532_IRQ, INPUT_PULLUP);
    digitalWrite(PN532_RF_REST, HIGH);
    delay(10);
    digitalWrite(PN532_RF_REST, LOW);
    delay(50);
    digitalWrite(PN532_RF_REST, HIGH);
    delay(50);
}

static bool pn532_wait_ready(uint16_t timeout_ms) {
    uint32_t start = millis();
    while ((millis() - start) < timeout_ms) {
        if (digitalRead(PN532_IRQ) == LOW) {
            return true;
        }
#if PN532_IRQ < 0
        if (Wire.requestFrom((uint8_t)PN532_I2C_ADDR, (uint8_t)1) == 1) {
            uint8_t rdy = Wire.read();
            if (rdy == 0x01) {
                return true;
            }
        }
#endif
        delay(1);
        yield();
    }
    return false;
}

static bool pn532_write_cmd(const uint8_t *cmd, uint8_t len) {
    uint8_t frame_len = len + 1; // TFI + cmd
    uint8_t lcs = (uint8_t)(~frame_len + 1);
    uint8_t sum = 0xD4;

    instance.lockI2C(portMAX_DELAY);
    Wire.beginTransmission((uint8_t)PN532_I2C_ADDR);
    Wire.write((uint8_t)0x00); // Preamble
    Wire.write((uint8_t)0x00); // Start code 1
    Wire.write((uint8_t)0xFF); // Start code 2
    Wire.write(frame_len);
    Wire.write(lcs);
    Wire.write((uint8_t)0xD4); // TFI Host -> PN532
    for (uint8_t i = 0; i < len; i++) {
        Wire.write(cmd[i]);
        sum = (uint8_t)(sum + cmd[i]);
    }
    uint8_t dcs = (uint8_t)(~sum + 1);
    Wire.write(dcs);
    Wire.write((uint8_t)0x00); // Postamble
    uint8_t err = Wire.endTransmission();
    instance.unlockI2C();
    return (err == 0);
}

static bool pn532_read_ack(uint16_t timeout_ms = 100) {
    if (!pn532_wait_ready(timeout_ms)) return false;

    uint8_t ack[7] = {0};
    instance.lockI2C(portMAX_DELAY);
    uint8_t got = Wire.requestFrom((uint8_t)PN532_I2C_ADDR, (uint8_t)7);
    if (got >= 7) {
        for (uint8_t i = 0; i < 7; i++) {
            ack[i] = Wire.read();
        }
    }
    instance.unlockI2C();
    if (got < 7) return false;
    static const uint8_t expected[7] = {0x01, 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};
    return (memcmp(ack, expected, 7) == 0);
}

static bool pn532_read_resp(uint8_t *out, uint8_t max_len, uint8_t *out_len, uint16_t timeout_ms) {
    *out_len = 0;
    if (!pn532_wait_ready(timeout_ms)) return false;

    uint8_t read_sz = (uint8_t)(max_len + 9);
    if (read_sz > 120) read_sz = 120;

    uint8_t raw[128] = {0};
    instance.lockI2C(portMAX_DELAY);
    uint8_t got = Wire.requestFrom((uint8_t)PN532_I2C_ADDR, read_sz);
    if (got >= 8) {
        for (uint8_t i = 0; i < got; i++) {
            raw[i] = Wire.read();
        }
    }
    instance.unlockI2C();
    if (got < 8) return false;

    // Check RDY byte and preamble
    uint8_t idx = 0;
    if (raw[0] != 0x01) return false;
    idx = 1;
    while (idx + 5 < got && !(raw[idx] == 0x00 && raw[idx + 1] == 0xFF)) {
        idx++;
    }
    if (idx + 5 >= got) return false;
    idx += 2; // skip 0x00 0xFF

    uint8_t len = raw[idx++];
    uint8_t lcs = raw[idx++];
    if ((uint8_t)(len + lcs) != 0x00) return false;
    if (len < 2) return false;
    if (idx + len + 1 > got) return false;

    uint8_t tfi = raw[idx++];
    if (tfi != 0xD5) return false;

    uint8_t payload_len = len - 1;
    uint8_t sum = tfi;
    for (uint8_t i = 0; i < payload_len; i++) {
        uint8_t b = raw[idx++];
        sum = (uint8_t)(sum + b);
        if (i < max_len) {
            out[i] = b;
        }
    }
    uint8_t dcs = raw[idx];
    if ((uint8_t)(sum + dcs) != 0x00) return false;

    *out_len = (payload_len <= max_len) ? payload_len : max_len;
    return true;
}

static bool pn532_cmd_exchange(const uint8_t *cmd, uint8_t cmd_len,
                               uint8_t *resp, uint8_t max_resp, uint8_t *resp_len,
                               uint16_t timeout_ms = 200) {
    if (!pn532_write_cmd(cmd, cmd_len)) return false;
    if (!pn532_read_ack(100)) return false;
    if (!pn532_read_resp(resp, max_resp, resp_len, timeout_ms)) return false;
    if (*resp_len < 1 || resp[0] != (uint8_t)(cmd[0] + 1)) return false;
    return true;
}

bool pn532_init(void) {
    pn532_hw_reset();

    uint8_t resp[32];
    uint8_t rlen = 0;

    // GetFirmwareVersion (0x02)
    uint8_t cmd_fw[] = {0x02};
    bool ok = false;
    for (int attempt = 0; attempt < 3 && !ok; attempt++) {
        if (attempt > 0) delay(30);
        ok = pn532_cmd_exchange(cmd_fw, sizeof(cmd_fw), resp, sizeof(resp), &rlen, 250);
    }

    if (!ok || rlen < 5 || resp[1] != 0x32) {
        pn532_ready = false;
        pn532_fw_ver = 0;
        Serial.printf("[NFC-PN532] Init FAILED (ok=%d, rlen=%u, ic=0x%02X)\n",
                      ok ? 1 : 0, (unsigned)rlen, (rlen >= 2) ? resp[1] : 0);
        return false;
    }

    uint8_t ic = resp[1];
    uint8_t ver = resp[2];
    uint8_t rev = resp[3];
    uint8_t support = resp[4];
    pn532_fw_ver = ((uint32_t)ic << 24) | ((uint32_t)ver << 16) | ((uint32_t)rev << 8) | support;

    // SAMConfiguration (normal mode, timeout 1s, use IRQ)
    uint8_t cmd_sam[] = {0x14, 0x01, 0x14, 0x01};
    pn532_cmd_exchange(cmd_sam, sizeof(cmd_sam), resp, sizeof(resp), &rlen, 200);

    // RFConfiguration MaxRetries (keep polling fast and non-blocking)
    uint8_t cmd_retries[] = {0x32, 0x05, 0xFF, 0x01, 0x01};
    pn532_cmd_exchange(cmd_retries, sizeof(cmd_retries), resp, sizeof(resp), &rlen, 200);

    pn532_ready = true;
    Serial.printf("[NFC-PN532] Init OK: IC=0x%02X v%u.%u\n", ic, ver, rev);
    return true;
}

void pn532_rf_off(void) {
    if (!pn532_ready) return;
    uint8_t cmd[] = {0x32, 0x01, 0x00};
    uint8_t resp[16];
    uint8_t rlen = 0;
    pn532_cmd_exchange(cmd, sizeof(cmd), resp, sizeof(resp), &rlen, 100);
}

bool pn532_is_ready(void) {
    return pn532_ready;
}

uint32_t pn532_firmware_version(void) {
    return pn532_fw_ver;
}

bool pn532_poll_iso14443a(PN532TagInfo *out, uint16_t timeout_ms) {
    if (!pn532_ready || !out) return false;
    memset(out, 0, sizeof(PN532TagInfo));

    uint8_t cmd[] = {0x4A, 0x01, 0x00}; // InListPassiveTarget: 1 card, 106 kbps Type A
    uint8_t resp[40];
    uint8_t rlen = 0;
    if (!pn532_cmd_exchange(cmd, sizeof(cmd), resp, sizeof(resp), &rlen, timeout_ms)) {
        return false;
    }
    if (rlen < 7 || resp[1] == 0) return false; // NbTg == 0

    // resp[0]=0x4B, resp[1]=NbTg, resp[2]=Tg, resp[3..4]=SENS_RES(ATQA), resp[5]=SEL_RES(SAK), resp[6]=NFCIDLen, resp[7..]=UID
    out->atqa[0] = resp[3];
    out->atqa[1] = resp[4];
    out->sak = resp[5];
    uint8_t ulen = resp[6];
    if (ulen > 10) ulen = 10;
    if (7 + ulen > rlen) return false;
    out->uid_len = ulen;
    memcpy(out->uid, &resp[7], ulen);
    return true;
}

bool pn532_read_ndef_text(char *out_text, size_t max_len) {
    if (!pn532_ready || !out_text || max_len == 0) return false;
    out_text[0] = '\0';

    uint8_t user_data[160];
    size_t pos = 0;
    uint8_t resp[32];
    uint8_t rlen = 0;

    for (uint8_t page = 4; page <= 39 && (pos + 4) <= sizeof(user_data); page++) {
        uint8_t cmd[] = {0x40, 0x01, 0x30, page}; // InDataExchange READ 4 pages (16 bytes)
        if (!pn532_cmd_exchange(cmd, sizeof(cmd), resp, sizeof(resp), &rlen, 100)) {
            break;
        }
        if (rlen < 6 || resp[1] != 0x00) {
            break;
        }
        memcpy(&user_data[pos], &resp[2], 4);
        pos += 4;
        if (page > 4 && user_data[pos - 1] == 0xFE) break;
    }

    size_t i = 0;
    while (i < pos) {
        uint8_t tlv = user_data[i++];
        if (tlv == 0x00) continue;
        if (tlv == 0xFE) break;
        if (i >= pos) break;

        uint16_t tlen = user_data[i++];
        if (tlen == 0xFF) {
            if (i + 1 >= pos) break;
            tlen = ((uint16_t)user_data[i] << 8) | user_data[i + 1];
            i += 2;
        }
        if (i + tlen > pos) break;

        if (tlv == 0x03 && tlen >= 4) {
            uint8_t hdr = user_data[i];
            uint8_t type_len = user_data[i + 1];
            uint8_t pay_len = user_data[i + 2];
            bool sr = (hdr & 0x10) != 0;
            size_t p_off = i + 3;
            if (!sr && i + 6 <= pos) {
                pay_len = user_data[i + 5];
                p_off = i + 6;
            }
            if (p_off + type_len + pay_len <= pos && type_len == 1) {
                uint8_t rec_type = user_data[p_off];
                const uint8_t *pay = &user_data[p_off + 1];
                if (rec_type == 'T' && pay_len >= 1) {
                    uint8_t lang_len = pay[0] & 0x3F;
                    if (1 + lang_len <= pay_len) {
                        size_t txt_len = pay_len - 1 - lang_len;
                        if (txt_len >= max_len) txt_len = max_len - 1;
                        memcpy(out_text, pay + 1 + lang_len, txt_len);
                        out_text[txt_len] = '\0';
                        return true;
                    }
                } else if (rec_type == 'U' && pay_len >= 1) {
                    static const char *prefixes[] = {
                        "", "http://www.", "https://www.", "http://", "https://", "tel:"
                    };
                    uint8_t pcode = pay[0];
                    const char *pref = (pcode < 6) ? prefixes[pcode] : "";
                    size_t pref_len = strlen(pref);
                    size_t body_len = pay_len - 1;
                    size_t out_i = 0;
                    if (pref_len >= max_len) pref_len = max_len - 1;
                    memcpy(out_text, pref, pref_len);
                    out_i = pref_len;
                    if (out_i + body_len >= max_len) body_len = max_len - 1 - out_i;
                    memcpy(out_text + out_i, pay + 1, body_len);
                    out_text[out_i + body_len] = '\0';
                    return true;
                }
            }
            break;
        }
        i += tlen;
    }

    return false;
}

bool pn532_ntag_write_page(uint8_t page, const uint8_t data[4]) {
    if (!pn532_ready || !data) return false;
    uint8_t cmd[] = {0x40, 0x01, 0xA2, page, data[0], data[1], data[2], data[3]};
    uint8_t resp[16];
    uint8_t rlen = 0;
    if (!pn532_cmd_exchange(cmd, sizeof(cmd), resp, sizeof(resp), &rlen, 150)) {
        return false;
    }
    return (rlen >= 2 && resp[1] == 0x00);
}

bool pn532_mifare_auth(uint8_t block, uint8_t key_type, const uint8_t key[6], const uint8_t *uid, uint8_t uid_len) {
    if (!pn532_ready || !key || !uid || uid_len < 4) return false;
    uint8_t cmd[14];
    cmd[0] = 0x40; // InDataExchange
    cmd[1] = 0x01; // Tg 1
    cmd[2] = (key_type == 0) ? 0x60 : 0x61; // Auth A / B
    cmd[3] = block;
    memcpy(&cmd[4], key, 6);
    memcpy(&cmd[10], uid, 4);

    uint8_t resp[16];
    uint8_t rlen = 0;
    if (!pn532_cmd_exchange(cmd, sizeof(cmd), resp, sizeof(resp), &rlen, 120)) {
        return false;
    }
    return (rlen >= 2 && resp[1] == 0x00);
}

bool pn532_mifare_read_block(uint8_t block, uint8_t out16[16]) {
    if (!pn532_ready || !out16) return false;
    uint8_t cmd[] = {0x40, 0x01, 0x30, block};
    uint8_t resp[32];
    uint8_t rlen = 0;
    if (!pn532_cmd_exchange(cmd, sizeof(cmd), resp, sizeof(resp), &rlen, 120)) {
        return false;
    }
    if (rlen < 18 || resp[1] != 0x00) return false;
    memcpy(out16, &resp[2], 16);
    return true;
}

bool pn532_apdu_transceive(const uint8_t *apdu, uint8_t apdu_len, uint8_t *resp, uint16_t *resp_len) {
    if (!pn532_ready || !apdu || !resp || !resp_len || apdu_len > 90) return false;
    *resp_len = 0;

    uint8_t cmd[96];
    cmd[0] = 0x40; // InDataExchange
    cmd[1] = 0x01; // Tg 1
    memcpy(&cmd[2], apdu, apdu_len);

    uint8_t raw[110];
    uint8_t rlen = 0;
    if (!pn532_cmd_exchange(cmd, (uint8_t)(2 + apdu_len), raw, sizeof(raw), &rlen, 500)) {
        return false;
    }
    if (rlen < 2 || raw[1] != 0x00) return false;
    uint8_t out_n = (uint8_t)(rlen - 2);
    memcpy(resp, &raw[2], out_n);
    *resp_len = out_n;
    return true;
}

bool pn532_tg_init_as_target_step(const uint8_t uid[4], uint8_t sak, const uint8_t atqa[2], uint16_t timeout_ms) {
    if (!pn532_ready || !uid || !atqa) return false;
    uint8_t cmd[] = {
        0x8C,       // TgInitAsTarget
        0x01,       // PassiveOnly
        atqa[0], atqa[1],
        uid[0], uid[1], uid[2],
        sak,
        0x01, 0xFE, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, // NFCID2t
        0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, // PAD
        0xFF, 0xFF,                                     // SystemCode
        0xAA, 0x99, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, // NFCID3t
        0x00,       // Gt len
        0x00        // Tk len
    };
    uint8_t resp[48];
    uint8_t rlen = 0;
    return pn532_cmd_exchange(cmd, sizeof(cmd), resp, sizeof(resp), &rlen, timeout_ms);
}

#endif
