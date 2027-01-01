#pragma once

#include <vector>
#include "../rf_protocol.h"

bool rf_decode_faac_slh(const std::vector<int>& durations, RfCodes& out);

bool rf_encode_faac_slh(const RfCodes& in, std::vector<int>& out);
