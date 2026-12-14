#include "platform/ps4/display/ingame/VideoOutSurfaceVerifier.hpp"

#include <orbis/libkernel.h>

namespace Winshipping::Ps4::Ingame {
namespace {

std::int32_t queryProtection(void*, void* address, void** begin, void** end, std::int32_t* protection) { return sceKernelQueryMemoryProtection(address, begin, end, protection); }

}

VideoOutSurfaceProtectionOps makeNativeVideoOutSurfaceProtectionOps() { return {nullptr, queryProtection}; }

}
