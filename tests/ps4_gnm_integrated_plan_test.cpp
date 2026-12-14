#include "platform/ps4/display/ingame/GnmIntegratedPlan.hpp"

#include "platform/ps4/display/ingame/GnmDescriptors.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <limits>

using Winshipping::Ps4::Ingame::GnmCommandView;
using Winshipping::Ps4::Ingame::GnmIntegratedError;
using Winshipping::Ps4::Ingame::GnmIntegratedInput;
using Winshipping::Ps4::Ingame::GnmPlannedSource;
using Winshipping::Ps4::Ingame::SdrTenBitVideoOutFormat;
using Winshipping::Ps4::Ingame::planIntegratedGnmSubmit;

namespace {

void placeTail(std::uint32_t* words, std::uint32_t start, std::uint32_t length) {
    words[start] = 0xC0001000u | ((length - 2u) << 16);
    words[start + 1u] = 0x68750777u;
}

}

int main() {
    std::array<GnmCommandView, 8> direct{{{0x100000u, 256u}, {0x200000u, 384u}}};
    std::array<GnmCommandView, 8> compute{{{0x300000u, 64u}, {0u, 0u}}};
    std::array<std::uint32_t, 128> suffix{};
    placeTail(suffix.data(), 32u, 64u);
    GnmIntegratedInput input{direct.data(), compute.data(), 2u, suffix.data(), 96u, SdrTenBitVideoOutFormat, 89u, 153u};
    const auto appended = planIntegratedGnmSubmit(input);
    assert(appended && appended.plan.count == 3u && appended.plan.overlayIndex == 2u && appended.plan.tailStartWord == 32u && appended.plan.tailWords == 64u && appended.plan.overlayTotalWords == 153u && !appended.plan.replacesTailOnly);
    assert(appended.plan.buffers[0].source == GnmPlannedSource::Game && appended.plan.buffers[0].directBytes == 256u && appended.plan.buffers[0].computeBytes == 64u);
    assert(appended.plan.buffers[1].source == GnmPlannedSource::Game && appended.plan.buffers[1].directBytes == 128u && appended.plan.buffers[1].computeBytes == 0u);
    assert(appended.plan.buffers[2].source == GnmPlannedSource::Overlay && appended.plan.buffers[2].directBytes == 612u && appended.plan.buffers[2].computeBytes == 0u);
    assert(direct[1].byteCount == 384u && compute[0].byteCount == 64u && suffix[32] == 0xC03E1000u);

    direct[1].byteCount = 256u;
    suffix.fill(0);
    placeTail(suffix.data(), 0u, 64u);
    input.suffixWords = 64u;
    const auto replaced = planIntegratedGnmSubmit(input);
    assert(replaced && replaced.plan.count == 2u && replaced.plan.overlayIndex == 1u && replaced.plan.replacesTailOnly && replaced.plan.buffers[1].source == GnmPlannedSource::Overlay && direct[1].byteCount == 256u);
    compute[1] = {0x300100u, 4u};
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::TailOnlyComputeBuffer);
    compute[1] = {0u, 0u};

    std::array<GnmCommandView, 8> eight{};
    for (std::uint32_t index = 0; index < eight.size(); ++index) eight[index] = {0x100000u + index * 0x10000u, 256u};
    input.direct = eight.data();
    input.compute = nullptr;
    input.count = 8u;
    assert(planIntegratedGnmSubmit(input) && planIntegratedGnmSubmit(input).plan.count == 8u);
    eight[7].byteCount = 384u;
    suffix.fill(0);
    placeTail(suffix.data(), 32u, 64u);
    input.suffixWords = 96u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidBufferCount);

    input.direct = direct.data();
    input.compute = compute.data();
    input.count = 2u;
    direct[1].byteCount = 384u;
    input.surfaceFormat = 0x88740000u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::UnsupportedFormat);
    input.surfaceFormat = SdrTenBitVideoOutFormat;
    direct[0].address = 0u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidDirectBuffer);
    direct[0].address = 0x100000u;
    direct[1].byteCount = 385u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidDirectBuffer);
    direct[1].byteCount = Winshipping::Ps4::Ingame::MaximumIntegratedCommandBytes + 4u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidDirectBuffer);
    direct[1].byteCount = 384u;
    direct[1].address = (1ull << 48) - 128u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidDirectBuffer);
    direct[1].address = 0x200000u;
    compute[0].address = 0u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidComputeBuffer);
    compute[0].address = 0x300000u;
    input.suffixWords = 64u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidSuffix);
    input.suffixWords = 96u;

    suffix[32] = 0u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::MissingTail);
    placeTail(suffix.data(), 32u, 64u);
    placeTail(suffix.data(), 64u, 32u);
    assert(planIntegratedGnmSubmit(input));
    suffix.fill(0);
    placeTail(suffix.data(), 32u, 64u);
    input.overlayCapacityWords = 152u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::OverlayCapacity);
    input.overlayCapacityWords = std::numeric_limits<std::uint32_t>::max();
    input.overlayWords = std::numeric_limits<std::uint32_t>::max();
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::Overflow);

    input.overlayWords = 89u;
    direct[1].byteCount = 4096u * 4u;
    suffix.fill(0);
    placeTail(suffix.data(), 64u, 64u);
    input.suffixWords = 128u;
    const auto longBuffer = planIntegratedGnmSubmit(input);
    assert(longBuffer && longBuffer.plan.tailStartWord == 4032u && longBuffer.plan.buffers[1].directBytes == 4032u * 4u);

    input.count = 0u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidBufferCount);
    input.count = 9u;
    assert(planIntegratedGnmSubmit(input).error == GnmIntegratedError::InvalidBufferCount);
}
