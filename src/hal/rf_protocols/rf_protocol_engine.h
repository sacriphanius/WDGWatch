#pragma once

#include "rf_protocol.h"

String rf_protocol_catalog_json();
String rf_protocol_decode_json(const char *subfile);
String rf_protocol_encode_json(const char *subfile);
bool rf_protocol_decode_capture(
    const std::vector<int> &durations, uint32_t frequency, const String &preset, RfCodes &out
);
bool rf_protocol_load(const char *subfile, RfCodes &out);
String rf_protocol_serialize(const RfCodes &code);
bool rf_protocol_encode(const RfCodes &code, int repeat, std::vector<int> &durations);
bool rf_protocol_has_encoder(const String &name);

bool rf_protocol_transmit_raw(const char *subfile);
