#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4 {

std::int32_t readCurrentProcessSafely(std::uint64_t address, void* destination, std::size_t length);

}
