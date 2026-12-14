#include "platform/ps4/display/ingame/VideoOutRegistrationAdapter.hpp"

#include "platform/ps4/memory/NativeKernelRead.hpp"

#include <orbis/VideoOut.h>

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {
namespace {

static_assert(sizeof(OrbisVideoOutBufferAttribute) == sizeof(VideoOutBufferAttributes));
static_assert(offsetof(OrbisVideoOutBufferAttribute, format) == offsetof(VideoOutBufferAttributes, pixelFormat));
static_assert(offsetof(OrbisVideoOutBufferAttribute, tmode) == offsetof(VideoOutBufferAttributes, tilingMode));
static_assert(offsetof(OrbisVideoOutBufferAttribute, aspect) == offsetof(VideoOutBufferAttributes, aspect));
static_assert(offsetof(OrbisVideoOutBufferAttribute, width) == offsetof(VideoOutBufferAttributes, width));
static_assert(offsetof(OrbisVideoOutBufferAttribute, height) == offsetof(VideoOutBufferAttributes, height));
static_assert(offsetof(OrbisVideoOutBufferAttribute, pixelPitch) == offsetof(VideoOutBufferAttributes, pixelPitch));
static_assert(offsetof(OrbisVideoOutBufferAttribute, reserved) == offsetof(VideoOutBufferAttributes, reserved));

bool nativeCopy(void*, const void* source, void* output, std::size_t bytes) { return readCurrentProcessSafely(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(source)), output, bytes) == 0; }

}

VideoOutRegistrationReadOps makeNativeVideoOutRegistrationReadOps() { return {nullptr, nativeCopy}; }

}
