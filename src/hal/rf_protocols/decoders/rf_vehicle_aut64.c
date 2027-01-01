#if !defined(LITE_VERSION)
#include "rf_vehicle_support.h"

#include <string.h>

static const uint8_t table_ln[AUT64_NUM_ROUNDS][AUT64_BLOCK_SIZE] = {
    {0x4, 0x5, 0x6, 0x7, 0x0, 0x1, 0x2, 0x3},
    {0x5, 0x4, 0x7, 0x6, 0x1, 0x0, 0x3, 0x2},
    {0x6, 0x7, 0x4, 0x5, 0x2, 0x3, 0x0, 0x1},
    {0x7, 0x6, 0x5, 0x4, 0x3, 0x2, 0x1, 0x0},
    {0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7},
    {0x1, 0x0, 0x3, 0x2, 0x5, 0x4, 0x7, 0x6},
    {0x2, 0x3, 0x0, 0x1, 0x6, 0x7, 0x4, 0x5},
    {0x3, 0x2, 0x1, 0x0, 0x7, 0x6, 0x5, 0x4},
    {0x5, 0x4, 0x7, 0x6, 0x1, 0x0, 0x3, 0x2},
    {0x4, 0x5, 0x6, 0x7, 0x0, 0x1, 0x2, 0x3},
    {0x7, 0x6, 0x5, 0x4, 0x3, 0x2, 0x1, 0x0},
    {0x6, 0x7, 0x4, 0x5, 0x2, 0x3, 0x0, 0x1},
};

static const uint8_t table_un[AUT64_NUM_ROUNDS][AUT64_BLOCK_SIZE] = {
    {0x1, 0x0, 0x3, 0x2, 0x5, 0x4, 0x7, 0x6},
    {0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7},
    {0x3, 0x2, 0x1, 0x0, 0x7, 0x6, 0x5, 0x4},
    {0x2, 0x3, 0x0, 0x1, 0x6, 0x7, 0x4, 0x5},
    {0x5, 0x4, 0x7, 0x6, 0x1, 0x0, 0x3, 0x2},
    {0x4, 0x5, 0x6, 0x7, 0x0, 0x1, 0x2, 0x3},
    {0x7, 0x6, 0x5, 0x4, 0x3, 0x2, 0x1, 0x0},
    {0x6, 0x7, 0x4, 0x5, 0x2, 0x3, 0x0, 0x1},
    {0x3, 0x2, 0x1, 0x0, 0x7, 0x6, 0x5, 0x4},
    {0x2, 0x3, 0x0, 0x1, 0x6, 0x7, 0x4, 0x5},
    {0x1, 0x0, 0x3, 0x2, 0x5, 0x4, 0x7, 0x6},
    {0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7},
};

static const uint8_t table_offset[AUT64_OFFSET_TABLE_SIZE] = {

    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7, 0x8, 0x9, 0xA, 0xB, 0xC, 0xD, 0xE, 0xF,
    0x0, 0x2, 0x4, 0x6, 0x8, 0xA, 0xC, 0xE, 0x3, 0x1, 0x7, 0x5, 0xB, 0x9, 0xF, 0xD,
    0x0, 0x3, 0x6, 0x5, 0xC, 0xF, 0xA, 0x9, 0xB, 0x8, 0xD, 0xE, 0x7, 0x4, 0x1, 0x2,
    0x0, 0x4, 0x8, 0xC, 0x3, 0x7, 0xB, 0xF, 0x6, 0x2, 0xE, 0xA, 0x5, 0x1, 0xD, 0x9,
    0x0, 0x5, 0xA, 0xF, 0x7, 0x2, 0xD, 0x8, 0xE, 0xB, 0x4, 0x1, 0x9, 0xC, 0x3, 0x6,
    0x0, 0x6, 0xC, 0xA, 0xB, 0xD, 0x7, 0x1, 0x5, 0x3, 0x9, 0xF, 0xE, 0x8, 0x2, 0x4,
    0x0, 0x7, 0xE, 0x9, 0xF, 0x8, 0x1, 0x6, 0xD, 0xA, 0x3, 0x4, 0x2, 0x5, 0xC, 0xB,
    0x0, 0x8, 0x3, 0xB, 0x6, 0xE, 0x5, 0xD, 0xC, 0x4, 0xF, 0x7, 0xA, 0x2, 0x9, 0x1,
    0x0, 0x9, 0x1, 0x8, 0x2, 0xB, 0x3, 0xA, 0x4, 0xD, 0x5, 0xC, 0x6, 0xF, 0x7, 0xE,
    0x0, 0xA, 0x7, 0xD, 0xE, 0x4, 0x9, 0x3, 0xF, 0x5, 0x8, 0x2, 0x1, 0xB, 0x6, 0xC,
    0x0, 0xB, 0x5, 0xE, 0xA, 0x1, 0xF, 0x4, 0x7, 0xC, 0x2, 0x9, 0xD, 0x6, 0x8, 0x3,
    0x0, 0xC, 0xB, 0x7, 0x5, 0x9, 0xE, 0x2, 0xA, 0x6, 0x1, 0xD, 0xF, 0x3, 0x4, 0x8,
    0x0, 0xD, 0x9, 0x4, 0x1, 0xC, 0x8, 0x5, 0x2, 0xF, 0xB, 0x6, 0x3, 0xE, 0xA, 0x7,
    0x0, 0xE, 0xF, 0x1, 0xD, 0x3, 0x2, 0xC, 0x9, 0x7, 0x6, 0x8, 0x4, 0xA, 0xB, 0x5,
    0x0, 0xF, 0xD, 0x2, 0x9, 0x6, 0x4, 0xB, 0x1, 0xE, 0xC, 0x3, 0x8, 0x7, 0x5, 0xA
};

static const uint8_t table_sub[AUT64_SBOX_SIZE] = {
    0x0,
    0x1,
    0x9,
    0xE,
    0xD,
    0xB,
    0x7,
    0x6,
    0xF,
    0x2,
    0xC,
    0x5,
    0xA,
    0x4,
    0x3,
    0x8,
};

static int reverse_box(uint8_t* reversed, const uint8_t* box, size_t len) {
    size_t i;

    for(i = 0; i < len; i++) {
        reversed[i] = 0xFF;
    }

    for(i = 0; i < len; i++) {
        const uint8_t v = box[i];
#ifdef AUT64_ENABLE_VALIDATIONS
        if(v >= len) {
            return AUT64_ERR_INVALID_KEY;
        }
        if(reversed[v] != 0xFF) {

            return AUT64_ERR_INVALID_KEY;
        }
#endif
        reversed[v] = (uint8_t)i;
    }

#ifdef AUT64_ENABLE_VALIDATIONS
    for(i = 0; i < len; i++) {
        if(reversed[i] == 0xFF) {

            return AUT64_ERR_INVALID_KEY;
        }
    }
#endif

    return AUT64_OK;
}

#ifdef AUT64_ENABLE_VALIDATIONS

static int validate_box_is_permutation(const uint8_t* box, size_t len) {
    uint8_t inv[32];
    size_t i;

    if(len > sizeof(inv)) {
        return AUT64_ERR_INVALID_KEY;
    }

    for(i = 0; i < len; i++) {
        inv[i] = 0xFF;
    }

    for(i = 0; i < len; i++) {
        const uint8_t v = box[i];
        if(v >= len) {
            return AUT64_ERR_INVALID_KEY;
        }
        if(inv[v] != 0xFF) {
            return AUT64_ERR_INVALID_KEY;
        }
        inv[v] = (uint8_t)i;
    }

    for(i = 0; i < len; i++) {
        if(inv[i] == 0xFF) {
            return AUT64_ERR_INVALID_KEY;
        }
    }

    return AUT64_OK;
}

int aut64_validate_key(const struct aut64_key* key) {
    uint8_t i;
    int rc;

    if(!key) {
        return AUT64_ERR_NULL_POINTER;
    }

    for(i = 0; i < AUT64_KEY_SIZE; i++) {
        if(key->key[i] >= AUT64_SBOX_SIZE) {
            return AUT64_ERR_INVALID_KEY;
        }
    }

    rc = validate_box_is_permutation(key->pbox, AUT64_PBOX_SIZE);
    if(rc != AUT64_OK) {
        return rc;
    }

    rc = validate_box_is_permutation(key->sbox, AUT64_SBOX_SIZE);
    if(rc != AUT64_OK) {
        return rc;
    }

    return AUT64_OK;
}

#endif

static uint8_t key_nibble(
    const struct aut64_key* key,
    uint8_t nibble,
    const uint8_t table[AUT64_BLOCK_SIZE],
    uint8_t iteration) {
    const uint8_t keyValue = key->key[table[iteration]];
    const uint8_t offset = (uint8_t)((keyValue << 4) | nibble);
    return table_offset[offset];
}

static uint8_t round_key(const struct aut64_key* key, const uint8_t* state, uint8_t roundN) {
    uint8_t result_hi = 0, result_lo = 0;

    for(int i = 0; i < AUT64_BLOCK_SIZE - 1; i++) {
        result_hi ^= key_nibble(key, (uint8_t)(state[i] >> 4), table_un[roundN], (uint8_t)i);
        result_lo ^= key_nibble(key, (uint8_t)(state[i] & 0x0F), table_ln[roundN], (uint8_t)i);
    }

    return (uint8_t)((result_hi << 4) | result_lo);
}

static uint8_t
    final_byte_nibble(const struct aut64_key* key, const uint8_t table[AUT64_BLOCK_SIZE]) {
    const uint8_t keyValue = key->key[table[AUT64_BLOCK_SIZE - 1]];
    return (uint8_t)(table_sub[keyValue] << 4);
}

static uint8_t encrypt_final_byte_nibble(
    const struct aut64_key* key,
    uint8_t nibble,
    const uint8_t table[AUT64_BLOCK_SIZE]) {
    const uint8_t offset = final_byte_nibble(key, table);

    for(int i = 0; i < 16; i++) {
        if(table_offset[(uint8_t)(offset + i)] == nibble) {
            return (uint8_t)i;
        }
    }

    return 0;
}

static uint8_t
    encrypt_compress(const struct aut64_key* key, const uint8_t* state, uint8_t roundN) {
    const uint8_t roundKey = round_key(key, state, roundN);
    uint8_t result_hi = (uint8_t)(roundKey >> 4), result_lo = (uint8_t)(roundKey & 0x0F);

    result_hi ^= encrypt_final_byte_nibble(
        key, (uint8_t)(state[AUT64_BLOCK_SIZE - 1] >> 4), table_un[roundN]);
    result_lo ^= encrypt_final_byte_nibble(
        key, (uint8_t)(state[AUT64_BLOCK_SIZE - 1] & 0x0F), table_ln[roundN]);

    return (uint8_t)((result_hi << 4) | result_lo);
}

static uint8_t decrypt_final_byte_nibble(
    const struct aut64_key* key,
    uint8_t nibble,
    const uint8_t table[AUT64_BLOCK_SIZE],
    uint8_t result) {
    const uint8_t offset = final_byte_nibble(key, table);
    return table_offset[(uint8_t)((result ^ nibble) + offset)];
}

static uint8_t
    decrypt_compress(const struct aut64_key* key, const uint8_t* state, uint8_t roundN) {
    const uint8_t roundKey = round_key(key, state, roundN);
    uint8_t result_hi = (uint8_t)(roundKey >> 4), result_lo = (uint8_t)(roundKey & 0x0F);

    result_hi = decrypt_final_byte_nibble(
        key, (uint8_t)(state[AUT64_BLOCK_SIZE - 1] >> 4), table_un[roundN], result_hi);
    result_lo = decrypt_final_byte_nibble(
        key, (uint8_t)(state[AUT64_BLOCK_SIZE - 1] & 0x0F), table_ln[roundN], result_lo);

    return (uint8_t)((result_hi << 4) | result_lo);
}

static uint8_t substitute(const struct aut64_key* key, uint8_t byte) {
    return (uint8_t)((key->sbox[byte >> 4] << 4) | key->sbox[byte & 0x0F]);
}

static void permute_bytes(const struct aut64_key* key, uint8_t* state) {

    uint8_t result[AUT64_PBOX_SIZE];

    for(int i = 0; i < AUT64_PBOX_SIZE; i++) {
        result[key->pbox[i]] = state[i];
    }

    memcpy(state, result, AUT64_PBOX_SIZE);
}

static uint8_t permute_bits(const struct aut64_key* key, uint8_t byte) {

    uint8_t result = 0;

    for(int i = 0; i < 8; i++) {
        if(byte & (1 << i)) {
            result |= (uint8_t)(1 << key->pbox[i]);
        }
    }

    return result;
}

int aut64_encrypt(const struct aut64_key* key, uint8_t* message) {
    int rc;

#ifdef AUT64_ENABLE_VALIDATIONS
    if(!key || !message) {
        return AUT64_ERR_NULL_POINTER;
    }

    rc = aut64_validate_key(key);
    if(rc != AUT64_OK) {
        return rc;
    }
#endif

    struct aut64_key reverse_key = (struct aut64_key){0};
    reverse_key.index = key->index;
    memcpy(reverse_key.key, key->key, AUT64_KEY_SIZE);

    rc = reverse_box(reverse_key.pbox, key->pbox, AUT64_PBOX_SIZE);
    if(rc != AUT64_OK) {
        return rc;
    }

    rc = reverse_box(reverse_key.sbox, key->sbox, AUT64_SBOX_SIZE);
    if(rc != AUT64_OK) {
        return rc;
    }

    for(int i = 0; i < AUT64_NUM_ROUNDS; i++) {
        permute_bytes(&reverse_key, message);
        message[AUT64_BLOCK_SIZE - 1] = encrypt_compress(&reverse_key, message, (uint8_t)i);
        message[AUT64_BLOCK_SIZE - 1] = substitute(&reverse_key, message[AUT64_BLOCK_SIZE - 1]);
        message[AUT64_BLOCK_SIZE - 1] = permute_bits(&reverse_key, message[AUT64_BLOCK_SIZE - 1]);
        message[AUT64_BLOCK_SIZE - 1] = substitute(&reverse_key, message[AUT64_BLOCK_SIZE - 1]);
    }

    return AUT64_OK;
}

int aut64_decrypt(const struct aut64_key* key, uint8_t* message) {
#ifdef AUT64_ENABLE_VALIDATIONS
    if(!key || !message) {
        return AUT64_ERR_NULL_POINTER;
    }
    int rc = aut64_validate_key(key);
    if(rc != AUT64_OK) {
        return rc;
    }
#endif

    for(int i = AUT64_NUM_ROUNDS - 1; i >= 0; i--) {
        message[AUT64_BLOCK_SIZE - 1] = substitute(key, message[AUT64_BLOCK_SIZE - 1]);
        message[AUT64_BLOCK_SIZE - 1] = permute_bits(key, message[AUT64_BLOCK_SIZE - 1]);
        message[AUT64_BLOCK_SIZE - 1] = substitute(key, message[AUT64_BLOCK_SIZE - 1]);
        message[AUT64_BLOCK_SIZE - 1] = decrypt_compress(key, message, (uint8_t)i);
        permute_bytes(key, message);
    }

    return AUT64_OK;
}

#ifdef AUT64_PACK_SUPPORT

int aut64_pack(uint8_t* dest, const struct aut64_key* src) {
#ifdef AUT64_ENABLE_VALIDATIONS
    if(!dest || !src) {
        return AUT64_ERR_NULL_POINTER;
    }

    int rc = aut64_validate_key(src);
    if(rc != AUT64_OK) {
        return rc;
    }
#endif

    memset(dest, 0, AUT64_PACKED_KEY_SIZE);

    dest[0] = src->index;

    for(uint8_t i = 0; i < AUT64_KEY_SIZE / 2; i++) {
        dest[i + 1] = (uint8_t)((src->key[i * 2] << 4) | src->key[i * 2 + 1]);
    }

    uint32_t pbox = 0;
    for(uint8_t i = 0; i < AUT64_PBOX_SIZE; i++) {
        pbox = (pbox << 3) | src->pbox[i];
    }

    dest[5] = (uint8_t)(pbox >> 16);
    dest[6] = (uint8_t)((pbox >> 8) & 0xFF);
    dest[7] = (uint8_t)(pbox & 0xFF);

    for(uint8_t i = 0; i < AUT64_SBOX_SIZE / 2; i++) {
        dest[i + 8] = (uint8_t)((src->sbox[i * 2] << 4) | src->sbox[i * 2 + 1]);
    }

    return AUT64_OK;
}
#endif

int aut64_unpack(struct aut64_key* dest, const uint8_t* src) {
#ifdef AUT64_ENABLE_VALIDATIONS
    if(!dest || !src) {
        return AUT64_ERR_NULL_POINTER;
    }
#endif

    *dest = (struct aut64_key){0};

    dest->index = src[0];

    for(uint8_t i = 0; i < AUT64_KEY_SIZE / 2; i++) {
        dest->key[i * 2] = (uint8_t)(src[i + 1] >> 4);
        dest->key[i * 2 + 1] = (uint8_t)(src[i + 1] & 0xF);
    }

    uint32_t pbox = ((uint32_t)src[5] << 16) | ((uint32_t)src[6] << 8) | (uint32_t)src[7];

    for(int8_t i = AUT64_PBOX_SIZE - 1; i >= 0; i--) {
        dest->pbox[i] = (uint8_t)(pbox & 0x7);
        pbox >>= 3;
    }

    for(uint8_t i = 0; i < AUT64_SBOX_SIZE / 2; i++) {
        dest->sbox[i * 2] = (uint8_t)(src[i + 8] >> 4);
        dest->sbox[i * 2 + 1] = (uint8_t)(src[i + 8] & 0xF);
    }

#ifdef AUT64_ENABLE_VALIDATIONS

    int rc = aut64_validate_key(dest);
    if(rc != AUT64_OK) {
        return AUT64_ERR_INVALID_PACKED;
    }
#endif

    return AUT64_OK;
}

#endif
