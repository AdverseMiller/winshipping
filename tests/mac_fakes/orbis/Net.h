#pragma once

#include <cstdint>

struct OrbisNetEtherAddr { std::uint8_t data[6]; };

extern "C" std::int32_t sceNetGetMacAddress(OrbisNetEtherAddr*, std::int32_t);
