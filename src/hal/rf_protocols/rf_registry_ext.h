#pragma once

#include "rf_protocol.h"

int rf_protocol_ext_count();

const RfProtocolDef *rf_protocol_ext_at(int index);

const RfProtocolDef *rf_find_ext_protocol(const String &name);
