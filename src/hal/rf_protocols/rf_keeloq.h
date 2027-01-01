#pragma once

#include "compat_structs.h"
#include <FS.h>
#include <stdint.h>
#include <vector>

#include "rf_keeloq_core.h"
class KeeloqKeystore {
public:
    KeeloqKeystore(FS *fs);

    const std::vector<KeeloqKey> &get_keys();

private:
    std::vector<KeeloqKey> keys{};
};

FS *keeloq_mfcodes_fs();

#if !defined(LITE_VERSION)

void keeloq_engine_keystore_load();
void keeloq_engine_keystore_free();
#endif

uint32_t keeloq_build_hop(const String &mf_name, uint8_t btn, uint32_t serial, uint16_t cnt);

bool rf_keeloq_selftest();

bool rf_keeloq_filetest();
