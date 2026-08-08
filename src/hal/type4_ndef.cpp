#include "type4_ndef.h"

#include <cstring>

namespace {
constexpr uint8_t kNdefTlv = 0x03;
constexpr uint8_t kNullTlv = 0x00;
constexpr uint8_t kTerminatorTlv = 0xFE;
constexpr uint8_t kExtendedLength = 0xFF;

constexpr uint8_t kNdefAidPrefix[] = {
    0xD2, 0x76, 0x00, 0x00, 0x85, 0x01,
};

constexpr uint8_t kCapabilityContainer[] = {
    0x00, 0x0F, // CCLEN: 15 bytes
    0x20,       // NFC Forum Type 4 Tag mapping version 2.0
    0x00, 0xFF, // MLe: maximum response data length
    0x00, 0xFF, // MLc: maximum command data length
    0x04, 0x06, // NDEF File Control TLV, six-byte value
    0xE1, 0x04, // NDEF file identifier
    0x01, 0x00, // Maximum NDEF file size: 256 bytes
    0x00,       // Read access without security
    0xFF,       // No write access
};

constexpr uint16_t kStatusOk = 0x9000;
constexpr uint16_t kStatusWrongLength = 0x6700;
constexpr uint16_t kStatusSecurity = 0x6982;
constexpr uint16_t kStatusFileNotFound = 0x6A82;
constexpr uint16_t kStatusWrongOffset = 0x6B00;
constexpr uint16_t kStatusInstruction = 0x6D00;
constexpr uint16_t kStatusClass = 0x6E00;
}

bool Type4NdefTag::beginFromType2(const uint8_t *memory,
                                  size_t memoryLength) {
    if (memory == nullptr || memoryLength <= 16U) {
        return false;
    }

    memset(ndefFile_, 0, sizeof(ndefFile_));
    ndefFileLength_ = 0;

    size_t cursor = 16U;
    while (cursor < memoryLength) {
        const uint8_t type = memory[cursor++];
        if (type == kNullTlv) {
            continue;
        }
        if (type == kTerminatorTlv) {
            break;
        }
        if (cursor >= memoryLength) {
            return false;
        }

        size_t valueLength = memory[cursor++];
        if (valueLength == kExtendedLength) {
            if (cursor + 2U > memoryLength) {
                return false;
            }
            valueLength = (static_cast<size_t>(memory[cursor]) << 8U) |
                          memory[cursor + 1U];
            cursor += 2U;
        }
        if (cursor + valueLength > memoryLength) {
            return false;
        }

        if (type == kNdefTlv) {
            if (valueLength > sizeof(ndefFile_) - 2U) {
                return false;
            }
            ndefFile_[0] = static_cast<uint8_t>(valueLength >> 8U);
            ndefFile_[1] = static_cast<uint8_t>(valueLength & 0xFFU);
            memcpy(&ndefFile_[2], &memory[cursor], valueLength);
            ndefFileLength_ = static_cast<uint16_t>(valueLength + 2U);
            resetSession();
            return true;
        }

        cursor += valueLength;
    }
    return false;
}

bool Type4NdefTag::beginFromNdef(const uint8_t *ndefMessage,
                                  size_t ndefLength) {
    if (ndefMessage == nullptr || ndefLength == 0U ||
        ndefLength > sizeof(ndefFile_) - 2U) {
        return false;
    }
    memset(ndefFile_, 0, sizeof(ndefFile_));
    ndefFile_[0] = static_cast<uint8_t>(ndefLength >> 8U);
    ndefFile_[1] = static_cast<uint8_t>(ndefLength & 0xFFU);
    memcpy(&ndefFile_[2], ndefMessage, ndefLength);
    ndefFileLength_ = static_cast<uint16_t>(ndefLength + 2U);
    resetSession();
    return true;
}

void Type4NdefTag::resetSession() {
    applicationSelected_ = false;
    selectedFile_ = SelectedFile::None;
}

size_t Type4NdefTag::appendStatus(uint8_t *response,
                                  size_t responseCapacity,
                                  size_t bodyLength,
                                  uint16_t statusWord) {
    if (response == nullptr || bodyLength + 2U > responseCapacity) {
        return 0;
    }
    response[bodyLength] = static_cast<uint8_t>(statusWord >> 8U);
    response[bodyLength + 1U] = static_cast<uint8_t>(statusWord & 0xFFU);
    return bodyLength + 2U;
}

size_t Type4NdefTag::process(const uint8_t *command, size_t commandLength,
                             uint8_t *response,
                             size_t responseCapacity) {
    if (command == nullptr || response == nullptr || commandLength < 4U) {
        return appendStatus(response, responseCapacity, 0,
                            kStatusWrongLength);
    }
    if (command[0] != 0x00U) {
        return appendStatus(response, responseCapacity, 0, kStatusClass);
    }

    const uint8_t instruction = command[1];
    if (instruction == 0xA4U) { // SELECT
        if (commandLength < 5U) {
            return appendStatus(response, responseCapacity, 0,
                                kStatusWrongLength);
        }
        const size_t lc = command[4];
        if (commandLength < 5U + lc) {
            return appendStatus(response, responseCapacity, 0,
                                kStatusWrongLength);
        }

        if (command[2] == 0x04U && lc == 7U &&
            memcmp(&command[5], kNdefAidPrefix,
                   sizeof(kNdefAidPrefix)) == 0 &&
            (command[11] == 0x00U || command[11] == 0x01U)) {
            applicationSelected_ = true;
            selectedFile_ = SelectedFile::None;
            return appendStatus(response, responseCapacity, 0, kStatusOk);
        }

        if (command[2] == 0x00U && lc == 2U && applicationSelected_) {
            const uint16_t fileId =
                (static_cast<uint16_t>(command[5]) << 8U) | command[6];
            if (fileId == 0xE103U) {
                selectedFile_ = SelectedFile::CapabilityContainer;
                return appendStatus(response, responseCapacity, 0, kStatusOk);
            }
            if (fileId == 0xE104U) {
                selectedFile_ = SelectedFile::Ndef;
                return appendStatus(response, responseCapacity, 0, kStatusOk);
            }
        }
        return appendStatus(response, responseCapacity, 0,
                            kStatusFileNotFound);
    }

    if (instruction == 0xB0U) { // READ BINARY
        if (commandLength < 5U) {
            return appendStatus(response, responseCapacity, 0,
                                kStatusWrongLength);
        }
        if (!applicationSelected_ || selectedFile_ == SelectedFile::None) {
            return appendStatus(response, responseCapacity, 0,
                                kStatusFileNotFound);
        }

        const uint8_t *file = nullptr;
        size_t fileLength = 0;
        if (selectedFile_ == SelectedFile::CapabilityContainer) {
            file = kCapabilityContainer;
            fileLength = sizeof(kCapabilityContainer);
        } else {
            file = ndefFile_;
            fileLength = ndefFileLength_;
        }

        const size_t offset =
            (static_cast<size_t>(command[2]) << 8U) | command[3];
        if (offset > fileLength) {
            return appendStatus(response, responseCapacity, 0,
                                kStatusWrongOffset);
        }

        const size_t requested = command[4] == 0U ? 256U : command[4];
        const size_t available = fileLength - offset;
        const size_t responseLength = requested < available ? requested : available;
        if (responseLength + 2U > responseCapacity) {
            return appendStatus(response, responseCapacity, 0,
                                kStatusWrongLength);
        }
        if (responseLength > 0U) {
            memcpy(response, &file[offset], responseLength);
        }
        return appendStatus(response, responseCapacity, responseLength,
                            kStatusOk);
    }

    if (instruction == 0xD6U) { // UPDATE BINARY
        return appendStatus(response, responseCapacity, 0, kStatusSecurity);
    }

    return appendStatus(response, responseCapacity, 0, kStatusInstruction);
}

uint16_t Type4NdefTag::ndefMessageLength() const {
    return ndefFileLength_ >= 2U
               ? static_cast<uint16_t>(ndefFileLength_ - 2U)
               : 0U;
}
