#include "type2_tag.h"

#include <cstring>

namespace {
constexpr uint8_t kReadCommand = 0x30;
constexpr uint8_t kFastReadCommand = 0x3A;
constexpr uint8_t kGetVersionCommand = 0x60;
constexpr uint8_t kReadSigCommand = 0x3C;
constexpr uint8_t kReadCounterCommand = 0x39;
constexpr uint8_t kPwdAuthCommand = 0x1B;
constexpr uint8_t kHaltCommand = 0x50;

constexpr uint8_t kNtag213Version[8] = {
    0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x0F, 0x03
};
constexpr uint8_t kNtag215Version[8] = {
    0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x11, 0x03
};
constexpr uint8_t kNtag216Version[8] = {
    0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x13, 0x03
};

constexpr uint8_t kLabSignature[32] = {
    0x41, 0x4D, 0x56, 0x45, 0x52, 0x53, 0x45, 0x2D,
    0x4E, 0x46, 0x43, 0x2D, 0x4C, 0x41, 0x42, 0x2D,
    0x53, 0x49, 0x47, 0x2D, 0x4E, 0x4F, 0x54, 0x2D,
    0x4F, 0x52, 0x49, 0x47, 0x49, 0x4E, 0x41, 0x4C
};
constexpr uint8_t kLabPassword[4] = {0xFF, 0xFF, 0xFF, 0xFF};
constexpr uint8_t kLabPack[2] = {0xA5, 0x5A};
}

void Type2Tag::begin(const uint8_t uid[7], const char *uriBody) {
    memset(memory_, 0, sizeof(memory_));
    unsupportedCommandCount_ = 0;
    lastCommand_ = 0;
    syntheticLabProfile_ = true;
    labReadCounter_ = 0;

    memory_[0] = uid[0];
    memory_[1] = uid[1];
    memory_[2] = uid[2];
    memory_[3] = 0x88 ^ uid[0] ^ uid[1] ^ uid[2];
    memory_[4] = uid[3];
    memory_[5] = uid[4];
    memory_[6] = uid[5];
    memory_[7] = uid[6];
    memory_[8] = uid[3] ^ uid[4] ^ uid[5] ^ uid[6];
    memory_[9] = 0x48;

    const char *payload = uriBody ? uriBody : "";
    size_t payloadLen = strlen(payload);

    uint8_t ndefMsg[512];
    size_t ndefMsgLen = 0;

    if (strncmp(payload, "http://www.", 11) == 0) {
        const char *body = payload + 11;
        size_t bLen = strlen(body);
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)(bLen + 1);
        ndefMsg[3] = 'U';
        ndefMsg[4] = 0x01;
        memcpy(&ndefMsg[5], body, bLen);
        ndefMsgLen = 5 + bLen;
    } else if (strncmp(payload, "https://www.", 12) == 0) {
        const char *body = payload + 12;
        size_t bLen = strlen(body);
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)(bLen + 1);
        ndefMsg[3] = 'U';
        ndefMsg[4] = 0x02;
        memcpy(&ndefMsg[5], body, bLen);
        ndefMsgLen = 5 + bLen;
    } else if (strncmp(payload, "http://", 7) == 0) {
        const char *body = payload + 7;
        size_t bLen = strlen(body);
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)(bLen + 1);
        ndefMsg[3] = 'U';
        ndefMsg[4] = 0x03;
        memcpy(&ndefMsg[5], body, bLen);
        ndefMsgLen = 5 + bLen;
    } else if (strncmp(payload, "https://", 8) == 0) {
        const char *body = payload + 8;
        size_t bLen = strlen(body);
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)(bLen + 1);
        ndefMsg[3] = 'U';
        ndefMsg[4] = 0x04;
        memcpy(&ndefMsg[5], body, bLen);
        ndefMsgLen = 5 + bLen;
    } else if (strncmp(payload, "tel:", 4) == 0) {
        const char *body = payload + 4;
        size_t bLen = strlen(body);
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)(bLen + 1);
        ndefMsg[3] = 'U';
        ndefMsg[4] = 0x05;
        memcpy(&ndefMsg[5], body, bLen);
        ndefMsgLen = 5 + bLen;
    } else if (strncmp(payload, "mailto:", 7) == 0) {
        const char *body = payload + 7;
        size_t bLen = strlen(body);
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)(bLen + 1);
        ndefMsg[3] = 'U';
        ndefMsg[4] = 0x06;
        memcpy(&ndefMsg[5], body, bLen);
        ndefMsgLen = 5 + bLen;
    } else if (strncmp(payload, "geo:", 4) == 0 || strncmp(payload, "SMSTO:", 6) == 0 || strncmp(payload, "sms:", 4) == 0) {
        size_t bLen = payloadLen;
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)(bLen + 1);
        ndefMsg[3] = 'U';
        ndefMsg[4] = 0x00;
        memcpy(&ndefMsg[5], payload, bLen);
        ndefMsgLen = 5 + bLen;
    } else if (strstr(payload, "BEGIN:VCARD") != nullptr) {
        const char *mimeType = "text/vcard";
        size_t mimeLen = strlen(mimeType);
        if (payloadLen <= 255) {
            ndefMsg[0] = 0xD2;
            ndefMsg[1] = (uint8_t)mimeLen;
            ndefMsg[2] = (uint8_t)payloadLen;
            memcpy(&ndefMsg[3], mimeType, mimeLen);
            memcpy(&ndefMsg[3 + mimeLen], payload, payloadLen);
            ndefMsgLen = 3 + mimeLen + payloadLen;
        } else {
            ndefMsg[0] = 0xC2;
            ndefMsg[1] = (uint8_t)mimeLen;
            ndefMsg[2] = 0x00;
            ndefMsg[3] = 0x00;
            ndefMsg[4] = (uint8_t)((payloadLen >> 8) & 0xFF);
            ndefMsg[5] = (uint8_t)(payloadLen & 0xFF);
            memcpy(&ndefMsg[6], mimeType, mimeLen);
            memcpy(&ndefMsg[6 + mimeLen], payload, payloadLen);
            ndefMsgLen = 6 + mimeLen + payloadLen;
        }
    } else {
        const char *lang = "en";
        uint8_t status = (uint8_t)strlen(lang);
        size_t pLen = 1 + strlen(lang) + payloadLen;
        ndefMsg[0] = 0xD1;
        ndefMsg[1] = 0x01;
        ndefMsg[2] = (uint8_t)pLen;
        ndefMsg[3] = 'T';
        ndefMsg[4] = status;
        memcpy(&ndefMsg[5], lang, strlen(lang));
        memcpy(&ndefMsg[5 + strlen(lang)], payload, payloadLen);
        ndefMsgLen = 5 + strlen(lang) + payloadLen;
    }

    size_t totalNeeded = 16 + 2 + ndefMsgLen + 1;
    if (totalNeeded <= 45 * kPageSize) {
        profile_ = Profile::Ntag213;
        memoryLength_ = 45U * kPageSize;
        memory_[12] = 0xE1;
        memory_[13] = 0x10;
        memory_[14] = 0x12;
        memory_[15] = 0x00;
    } else if (totalNeeded <= 135 * kPageSize) {
        profile_ = Profile::Ntag215;
        memoryLength_ = 135U * kPageSize;
        memory_[12] = 0xE1;
        memory_[13] = 0x10;
        memory_[14] = 0x3E;
        memory_[15] = 0x00;
    } else {
        profile_ = Profile::Ntag216;
        memoryLength_ = 231U * kPageSize;
        memory_[12] = 0xE1;
        memory_[13] = 0x10;
        memory_[14] = 0x6D;
        memory_[15] = 0x00;
    }

    uint8_t *out = &memory_[16];
    *out++ = 0x03;
    if (ndefMsgLen <= 254) {
        *out++ = (uint8_t)ndefMsgLen;
    } else {
        *out++ = 0xFF;
        *out++ = (uint8_t)((ndefMsgLen >> 8) & 0xFF);
        *out++ = (uint8_t)(ndefMsgLen & 0xFF);
    }
    memcpy(out, ndefMsg, ndefMsgLen);
    out += ndefMsgLen;
    *out++ = 0xFE;
}

bool Type2Tag::beginRaw(const uint8_t *memory, size_t memoryLength) {
    if (memory == nullptr || memoryLength < 16 || memoryLength > kMemorySize) {
        return false;
    }

    memset(memory_, 0, sizeof(memory_));
    memcpy(memory_, memory, memoryLength);
    memoryLength_ = memoryLength;
    profile_ = Profile::GenericType2;
    unsupportedCommandCount_ = 0;
    lastCommand_ = 0;
    syntheticLabProfile_ = false;
    labReadCounter_ = 0;

    if (memoryLength >= 16 && memory_[12] == 0xE1 && memory_[13] == 0x10) {
        if (memory_[14] == 0x12 && memoryLength >= 45U * kPageSize) {
            profile_ = Profile::Ntag213;
        } else if (memory_[14] == 0x3E && memoryLength >= 135U * kPageSize) {
            profile_ = Profile::Ntag215;
        } else if ((memory_[14] == 0x6F || memory_[14] == 0x6D) &&
                   memoryLength >= 231U * kPageSize) {
            profile_ = Profile::Ntag216;
        }
    }
    return true;
}

const char *Type2Tag::profileName() const {
    switch (profile_) {
        case Profile::Ntag213: return "NTAG213";
        case Profile::Ntag215: return "NTAG215";
        case Profile::Ntag216: return "NTAG216";
        case Profile::GenericType2:
        default: return "TYPE2-GENERIC";
    }
}

size_t Type2Tag::process(const uint8_t *command, size_t commandLength,
                         uint8_t *response, size_t responseCapacity) {
    if (!command || commandLength == 0 || !response) {
        return 0;
    }

    lastCommand_ = command[0];

    if (command[0] == kHaltCommand) {
        return 0;
    }

    if (command[0] == kGetVersionCommand && profile_ != Profile::GenericType2) {
        const uint8_t *version = kNtag213Version;
        if (profile_ == Profile::Ntag215) version = kNtag215Version;
        if (profile_ == Profile::Ntag216) version = kNtag216Version;
        if (responseCapacity < 8U) {
            return 0;
        }
        memcpy(response, version, 8U);
        return 8U;
    }

    if (command[0] == kReadSigCommand && syntheticLabProfile_) {
        if (commandLength < 2U || responseCapacity < sizeof(kLabSignature)) {
            return 0;
        }
        memcpy(response, kLabSignature, sizeof(kLabSignature));
        return sizeof(kLabSignature);
    }

    if (command[0] == kReadCounterCommand && syntheticLabProfile_) {
        if (commandLength < 2U || responseCapacity < 3U) {
            return 0;
        }
        const uint32_t value = labReadCounter_++ & 0xFFFFFFUL;
        response[0] = static_cast<uint8_t>(value & 0xFFU);
        response[1] = static_cast<uint8_t>((value >> 8U) & 0xFFU);
        response[2] = static_cast<uint8_t>((value >> 16U) & 0xFFU);
        return 3U;
    }

    if (command[0] == kPwdAuthCommand && syntheticLabProfile_) {
        if (commandLength < 5U || responseCapacity < sizeof(kLabPack) ||
            memcmp(&command[1], kLabPassword, sizeof(kLabPassword)) != 0) {
            return 0;
        }
        memcpy(response, kLabPack, sizeof(kLabPack));
        return sizeof(kLabPack);
    }

    if (command[0] == kReadCommand && commandLength >= 2) {
        constexpr size_t kReadLength = 16;
        if (responseCapacity < kReadLength) {
            return 0;
        }

        const size_t start = static_cast<size_t>(command[1]) * kPageSize;
        if (start >= memoryLength_) {
            return 0;
        }
        for (size_t i = 0; i < kReadLength; ++i) {
            response[i] = (start + i < memoryLength_) ? memory_[start + i] : 0x00;
        }
        return kReadLength;
    }

    if (command[0] == kFastReadCommand && commandLength >= 3) {
        const uint8_t firstPage = command[1];
        const uint8_t lastPage = command[2];
        const size_t pageCount = (memoryLength_ + kPageSize - 1) / kPageSize;
        if (lastPage < firstPage || firstPage >= pageCount) {
            return 0;
        }

        const size_t boundedLast =
            lastPage < (pageCount - 1) ? lastPage : (pageCount - 1);
        const size_t length = (boundedLast - firstPage + 1) * kPageSize;
        if (length > responseCapacity) {
            return 0;
        }

        memcpy(response, &memory_[firstPage * kPageSize], length);
        return length;
    }

    ++unsupportedCommandCount_;
    return 0;
}

