#pragma once

// The T-Watch Ultra board uses the original ST25R3916 device. ST's current
// Arduino driver defaults to ST25R3916B, whose chip-ID check rejects the
// original part with ERR_HW_MISMATCH (36).
#define ST25R3916
