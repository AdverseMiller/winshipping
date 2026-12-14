#pragma once

#include <cstdint>

extern "C" std::int32_t sceGnmSubmitAndFlipCommandBuffers(std::uint32_t, void*[], std::uint32_t*, void*[], std::uint32_t*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint64_t);
