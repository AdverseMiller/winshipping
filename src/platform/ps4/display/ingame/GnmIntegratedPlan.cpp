#include "platform/ps4/display/ingame/GnmIntegratedPlan.hpp"

#include "platform/ps4/display/ingame/GnmDescriptors.hpp"
#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

#include <algorithm>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;
constexpr std::uint32_t MaximumSuffixWords = 128;

bool validCommand(const GnmCommandView& buffer, bool optional) {
    if (!buffer.byteCount) return optional;
    if (!buffer.address || (buffer.address & 3u) || buffer.address >= MaximumGpuAddress || buffer.byteCount > MaximumIntegratedCommandBytes || (buffer.byteCount & 3u)) return false;
    return buffer.byteCount <= MaximumGpuAddress - buffer.address;
}

GnmIntegratedResult fail(GnmIntegratedError error) { return {{}, error}; }

}

GnmIntegratedResult planIntegratedGnmSubmit(const GnmIntegratedInput& input) {
    if (!input.direct || !input.finalDirectSuffix || !input.overlayWords || !input.overlayCapacityWords) return fail(GnmIntegratedError::InvalidInput);
    if (input.surfaceFormat != SdrEightBitVideoOutFormat && input.surfaceFormat != SdrTenBitVideoOutFormat) return fail(GnmIntegratedError::UnsupportedFormat);
    if (!input.count || input.count > MaximumIntegratedBuffers) return fail(GnmIntegratedError::InvalidBufferCount);
    for (std::uint32_t index = 0; index < input.count; ++index) {
        if (!validCommand(input.direct[index], false)) return fail(GnmIntegratedError::InvalidDirectBuffer);
        if (input.compute && !validCommand(input.compute[index], true)) return fail(GnmIntegratedError::InvalidComputeBuffer);
    }
    const std::uint32_t finalWords = input.direct[input.count - 1u].byteCount / sizeof(std::uint32_t);
    if (input.suffixWords != std::min(finalWords, MaximumSuffixWords) || input.suffixWords < 16u || (reinterpret_cast<std::uintptr_t>(input.finalDirectSuffix) & 3u)) return fail(GnmIntegratedError::InvalidSuffix);
    const auto tail = locateGnmFlipTail(input.finalDirectSuffix, input.suffixWords);
    if (!tail) {
        if (tail.error == GnmFlipTailError::Missing) return fail(GnmIntegratedError::MissingTail);
        return fail(GnmIntegratedError::InvalidSuffix);
    }
    const std::uint32_t tailWords = static_cast<std::uint32_t>(tail.tail.wordCount);
    const std::uint32_t tailStartWord = finalWords - input.suffixWords + static_cast<std::uint32_t>(tail.tail.startWord);
    const bool tailOnly = tailStartWord == 0u;
    if (tailOnly && input.compute && input.compute[input.count - 1u].byteCount) return fail(GnmIntegratedError::TailOnlyComputeBuffer);
    if (!tailOnly && input.count == MaximumIntegratedBuffers) return fail(GnmIntegratedError::InvalidBufferCount);
    const std::uint64_t overlayTotalWords = static_cast<std::uint64_t>(input.overlayWords) + tailWords;
    if (overlayTotalWords > std::numeric_limits<std::uint32_t>::max() || overlayTotalWords * sizeof(std::uint32_t) > MaximumIntegratedCommandBytes) return fail(GnmIntegratedError::Overflow);
    if (overlayTotalWords > input.overlayCapacityWords) return fail(GnmIntegratedError::OverlayCapacity);

    GnmIntegratedPlan plan;
    plan.count = input.count + (tailOnly ? 0u : 1u);
    plan.overlayIndex = tailOnly ? input.count - 1u : input.count;
    plan.tailStartWord = tailStartWord;
    plan.tailWords = tailWords;
    plan.overlayTotalWords = static_cast<std::uint32_t>(overlayTotalWords);
    plan.replacesTailOnly = tailOnly;
    for (std::uint32_t index = 0; index < input.count; ++index) {
        plan.buffers[index] = {GnmPlannedSource::Game, index, input.direct[index].byteCount, input.compute ? input.compute[index].byteCount : 0u};
    }
    if (!tailOnly) plan.buffers[input.count - 1u].directBytes = tailStartWord * sizeof(std::uint32_t);
    plan.buffers[plan.overlayIndex] = {GnmPlannedSource::Overlay, 0u, static_cast<std::uint32_t>(overlayTotalWords * sizeof(std::uint32_t)), 0u};
    return {plan, GnmIntegratedError::None};
}

}
