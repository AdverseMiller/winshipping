#include "platform/ps4/memory/NativeKernelRead.hpp"

#include <GoldHEN.h>

#include <limits>

namespace Winshipping::Ps4 {

std::int32_t readCurrentProcessSafely(std::uint64_t address, void* destination, std::size_t length) {
    if (!destination || !length || length > 65536 || address < 0x10000 || address > std::numeric_limits<std::uint64_t>::max() - length) return -1;
    proc_rw request{};
    request.address = address;
    request.data = destination;
    request.length = length;
    request.write_flags = 0;
    return sys_sdk_proc_rw(&request);
}

}
