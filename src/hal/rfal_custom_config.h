#pragma once

// In this library setup, rfal_rf.h provides the base RFAL configuration and types.
#include <rfal_rf.h>

// ESP32-S3's Xtensa headers expose BR as a special-register macro. RFAL uses
// BR as a struct field name, so release that macro before RFAL declarations.
#ifdef BR
#undef BR
#endif

#undef RFAL_SUPPORT_MODE_LISTEN_NFCA
#define RFAL_SUPPORT_MODE_LISTEN_NFCA true

#undef RFAL_SUPPORT_CE
#define RFAL_SUPPORT_CE \
    (RFAL_SUPPORT_MODE_LISTEN_NFCA || RFAL_SUPPORT_MODE_LISTEN_NFCB || \
     RFAL_SUPPORT_MODE_LISTEN_NFCF)
