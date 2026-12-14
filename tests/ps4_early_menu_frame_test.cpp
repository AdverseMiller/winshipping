#include "platform/ps4/game/EarlyMenuFrame.hpp"

#include "platform/ps4/display/ingame/FrameMailbox.hpp"
#include "platform/ps4/display/ingame/GnmMemory.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    using Winshipping::Ps4::Game::EarlyMenuViewport;
    using Winshipping::Ps4::Game::buildEarlyMenuFrame;
    std::vector<std::uint8_t> raster{0xA5u};
    assert(!buildEarlyMenuFrame(raster, 0u, EarlyMenuViewport) && raster == std::vector<std::uint8_t>{0xA5u});
    assert(!buildEarlyMenuFrame(raster, 1u, {1280u, 720u}) && raster == std::vector<std::uint8_t>{0xA5u});
    assert(buildEarlyMenuFrame(raster, 1u, EarlyMenuViewport));
    WinshippingPs4RasterHeader header{};
    assert(winshipping_ps4_validate_raster_frame(raster.data(), raster.size(), 0u, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.viewportWidth == EarlyMenuViewport.width && header.viewportHeight == EarlyMenuViewport.height && header.sequence == 1u);
    assert(header.contentWidth > 32u && header.contentHeight > 32u && header.pixelBytes == static_cast<std::uint64_t>(header.contentWidth) * header.contentHeight * 4u);
    constexpr std::uint64_t page = Winshipping::Ps4::Ingame::GnmMemoryPageBytes;
    constexpr std::uint64_t burstBudget = 16u * 1024u * 1024u;
    const std::uint64_t pixelAllocation = (header.pixelBytes + page - 1u) & ~(page - 1u);
    const std::uint64_t perFrameAllocation = pixelAllocation + 4u * page;
    assert(Winshipping::Ps4::Game::EarlyMenuBurstFrames > 1u && Winshipping::Ps4::Game::EarlyMenuBurstFrames * perFrameAllocation <= burstBudget);
    std::cout << "PS4 early menu footprint: rect=(" << header.contentX << ',' << header.contentY << ',' << header.contentWidth << ',' << header.contentHeight << ") pixel_bytes=" << header.pixelBytes << " frame_bytes=" << raster.size() << " pinned_burst_bytes=" << Winshipping::Ps4::Game::EarlyMenuBurstFrames * perFrameAllocation << '\n';
    bool hasOpaquePixel{};
    for (std::size_t index = sizeof(header) + 3u; index < raster.size(); index += 4u) {
        if (raster[index] == 255u) { hasOpaquePixel = true; break; }
    }
    assert(hasOpaquePixel);
    Winshipping::Ps4::Ingame::FrameMailbox mailbox;
    assert(mailbox.open(EarlyMenuViewport));
    assert(mailbox.publish(raster.data(), raster.size()));
    Winshipping::Ps4::Ingame::FrameSnapshot snapshot{};
    assert(mailbox.trySnapshot(snapshot) && snapshot.active && snapshot.frame && *snapshot.frame == raster);
    assert(!mailbox.publish(raster.data(), raster.size()));
    std::cout << "PS4 early menu raster tests passed\n";
}
