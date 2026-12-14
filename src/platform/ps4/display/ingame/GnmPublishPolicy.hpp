#pragma once

#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"

#include <array>
#include <cstddef>

namespace Winshipping::Ps4::Ingame {

constexpr std::size_t GnmPresenterMemoryCount = 5u;

struct GnmPresenterMemorySizes {
    std::size_t pixels{};
    std::size_t shader{};
    std::size_t table{};
    std::size_t commands{};
};

// The fence is a separate, CPU-pollable Onion allocation. Its EOP value proves
// overlay-body completion only; it cannot retire the appended flip tail.
bool makeGnmPresenterMemoryRequests(const GnmPresenterMemorySizes& sizes, std::array<GnmMemoryRequest, GnmPresenterMemoryCount>& requests);

struct GnmPublishOps {
    void* context{};
    // Recheck the complete current mapping for exact CPU/GPU RW protection 0x33.
    bool (*verifyGpuMapping)(void*, const GnmMemoryView&){};
    // Publish all prior CPU writes to Direct Garlic memory before submission.
    void (*flushGarlic)(void*){};
};

// Keep this object alive through GnmFramePresenter::prepare. It verifies the
// exact caller-owned leases before publishing their CPU writes for a submit.
class GnmPublishPolicy {
public:
    GnmPublishPolicy(GnmPresenterResources resources, GnmPublishOps ops) : resources_(resources), ops_(ops) {}
    GnmPresenterWriteOps writeOps() { return {this, publishCallback}; }
    bool publish(const GnmMemoryView* views, std::size_t count) const;

private:
    static bool publishCallback(void* context, const GnmMemoryView* views, std::size_t count);

    GnmPresenterResources resources_{};
    GnmPublishOps ops_{};
};

}
