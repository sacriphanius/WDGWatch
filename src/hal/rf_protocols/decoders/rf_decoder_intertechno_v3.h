#pragma once

#include <vector>
#include "../rf_protocol.h"

bool rf_decode_intertechno_v3(const std::vector<int>& durations, RfCodes& out);

bool rf_encode_intertechno_v3(const RfCodes& in, std::vector<int>& out);
