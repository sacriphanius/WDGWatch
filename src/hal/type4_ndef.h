#pragma once

#include <stddef.h>
#include <stdint.h>

// Minimal read-only NFC Forum Type 4 Tag NDEF application. It converts the
// NDEF message captured from a Type 2 tag into the standard Type 4 CC/NDEF
// file model used by phone NFC reader stacks.
class Type4NdefTag {
public:
    static constexpr size_t kMaxNdefFileSize = 256;

    bool beginFromType2(const uint8_t *memory, size_t memoryLength);
    bool beginFromNdef(const uint8_t *ndefMessage, size_t ndefLength);
    void resetSession();

    size_t process(const uint8_t *command, size_t commandLength,
                   uint8_t *response, size_t responseCapacity);

    uint16_t ndefMessageLength() const;

private:
    enum class SelectedFile : uint8_t {
        None,
        CapabilityContainer,
        Ndef,
    };

    static size_t appendStatus(uint8_t *response, size_t responseCapacity,
                               size_t bodyLength, uint16_t statusWord);

    uint8_t ndefFile_[kMaxNdefFileSize] = {};
    uint16_t ndefFileLength_ = 0;
    bool applicationSelected_ = false;
    SelectedFile selectedFile_ = SelectedFile::None;
};
