#pragma once

#include <Arduino.h>

class Type2Tag {
public:
    static constexpr size_t kPageSize = 4;
    static constexpr size_t kPageCount = 256;
    static constexpr size_t kMemorySize = kPageSize * kPageCount;

    enum class Profile : uint8_t {
        GenericType2,
        Ntag213,
        Ntag215,
        Ntag216,
    };

    void begin(const uint8_t uid[7], const char *uriBody);
    bool beginRaw(const uint8_t *memory, size_t memoryLength);

    // Returns response byte count. Zero means no response should be transmitted.
    size_t process(const uint8_t *command, size_t commandLength,
                   uint8_t *response, size_t responseCapacity);

    Profile profile() const { return profile_; }
    const char *profileName() const;
    uint32_t unsupportedCommandCount() const { return unsupportedCommandCount_; }
    uint8_t lastCommand() const { return lastCommand_; }
    bool isSyntheticLabProfile() const { return syntheticLabProfile_; }

private:
    uint8_t memory_[kMemorySize] = {};
    size_t memoryLength_ = kMemorySize;
    Profile profile_ = Profile::GenericType2;
    uint32_t unsupportedCommandCount_ = 0;
    uint8_t lastCommand_ = 0;
    bool syntheticLabProfile_ = false;
    uint32_t labReadCounter_ = 0;
};
