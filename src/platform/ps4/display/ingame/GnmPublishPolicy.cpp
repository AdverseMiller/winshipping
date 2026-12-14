#include "platform/ps4/display/ingame/GnmPublishPolicy.hpp"

#include <array>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::size_t MaximumPresenterBytes = 64u * 1024u * 1024u;

bool validBytes(std::size_t bytes) { return bytes && bytes <= MaximumPresenterBytes; }

bool sameView(const GnmMemoryView& first, const GnmMemoryView& second) { return first.cpuAddress == second.cpuAddress && first.gpuAddress == second.gpuAddress && first.requestedBytes == second.requestedBytes && first.usableBytes == second.usableBytes; }

bool validView(const GnmMemoryView& view) {
    if (!view.cpuAddress || view.gpuAddress != reinterpret_cast<std::uintptr_t>(view.cpuAddress) || !view.requestedBytes || view.usableBytes < view.requestedBytes) return false;
    if ((view.gpuAddress & (GnmMemoryPageBytes - 1u)) || (view.usableBytes & (GnmMemoryPageBytes - 1u))) return false;
    return true;
}

}

bool makeGnmPresenterMemoryRequests(const GnmPresenterMemorySizes& sizes, std::array<GnmMemoryRequest, GnmPresenterMemoryCount>& requests) {
    requests = {};
    if (!validBytes(sizes.pixels) || !validBytes(sizes.shader) || !validBytes(sizes.table) || !validBytes(sizes.commands)) return false;
    requests = {{{GnmMemoryKind::Direct, sizes.pixels, GnmMemoryPageBytes, GnmDirectMemoryType::Garlic}, {GnmMemoryKind::Direct, sizes.shader, GnmMemoryPageBytes, GnmDirectMemoryType::Garlic}, {GnmMemoryKind::Direct, sizes.table, GnmMemoryPageBytes, GnmDirectMemoryType::Garlic}, {GnmMemoryKind::Direct, 16u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}, {GnmMemoryKind::Direct, sizes.commands, GnmMemoryPageBytes, GnmDirectMemoryType::Garlic}}};
    return true;
}

bool GnmPublishPolicy::publish(const GnmMemoryView* views, std::size_t count) const {
    if (!views || count != GnmPresenterMemoryCount || !ops_.verifyGpuMapping || !ops_.flushGarlic) return false;
    const std::array<const GnmMemoryLease*, GnmPresenterMemoryCount> leases{{resources_.pixels, resources_.shader, resources_.table, resources_.fence, resources_.commands}};
    for (std::size_t index = 0; index < leases.size(); ++index) {
        const GnmDirectMemoryType type = index == 3u ? GnmDirectMemoryType::Onion : GnmDirectMemoryType::Garlic;
        if (!leases[index] || !leases[index]->mappedAs(GnmMemoryKind::Direct, type)) return false;
        const GnmMemoryView current = leases[index]->view();
        if (!sameView(current, views[index]) || !validView(current) || (index == 3u && current.requestedBytes != 16u) || !ops_.verifyGpuMapping(ops_.context, current)) return false;
    }
    ops_.flushGarlic(ops_.context);
    return true;
}

bool GnmPublishPolicy::publishCallback(void* context, const GnmMemoryView* views, std::size_t count) {
    if (!context) return false;
    return static_cast<GnmPublishPolicy*>(context)->publish(views, count);
}

}
