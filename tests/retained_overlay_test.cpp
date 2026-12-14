#include "platform/pc/display/Tu104PersistentPlaneLogic.hpp"
#include "ui/UiDrawList.hpp"
#include "weapon_icon_ids.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <vector>

namespace {

void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

std::uint32_t word(const std::array<std::uint8_t, tu104_plane_detail::RingBytes> &ring,
                   std::size_t offset) {
    std::uint32_t value{};
    std::memcpy(&value, ring.data() + offset, sizeof(value));
    return value;
}

std::uint32_t walkNopsTo(const std::array<std::uint8_t, tu104_plane_detail::RingBytes> &ring,
                         std::uint32_t start, std::uint32_t target) {
    std::uint32_t cursor = start;
    for (unsigned step = 0; step <= tu104_plane_detail::RingBytes / 4; ++step) {
        if (cursor == target)
            return cursor;
        const auto instruction = word(ring, cursor);
        require(instruction == 0 || instruction == (1U << 29),
                "return path contains a non-NOP instruction");
        cursor = instruction == (1U << 29) ? 0 : cursor + 4;
        require(cursor < tu104_plane_detail::RingBytes, "return path walked beyond ring");
    }
    throw std::runtime_error("return path did not reach original producer");
}

void testRingNoWrap() {
    std::array<std::uint8_t, tu104_plane_detail::RingBytes> ring{};
    std::fill(ring.begin(), ring.end(), 0x5a);
    const std::vector<std::uint32_t> commands{0x11111111, 0x22222222, 0x33333333};
    const auto end = tu104_plane_detail::installBatch(ring.data(), 0x100, commands);
    require(end == 0x10c, "non-wrapping end");
    require(word(ring, 0x100) == commands[0] && word(ring, 0x108) == commands[2],
            "non-wrapping payload");
    tu104_plane_detail::installReturnPath(ring.data(), 0x100, end);
    require(word(ring, end) == 0 && word(ring, ring.size() - 4) == (1U << 29),
            "non-wrapping return path");
    require(word(ring, 0) == 0 && word(ring, 0xfc) == 0, "non-wrapping return prefix");
}

void testRingWrap() {
    std::array<std::uint8_t, tu104_plane_detail::RingBytes> ring{};
    std::fill(ring.begin(), ring.end(), 0xa5);
    const std::vector<std::uint32_t> commands{0x01020304, 0x11121314, 0x21222324};
    const auto end = tu104_plane_detail::installBatch(ring.data(), 0xff8, commands);
    require(end == 12, "wrapping end");
    require(word(ring, ring.size() - 4) == (1U << 29), "wrapping jump");
    require(word(ring, 0) == commands[0] && word(ring, 8) == commands[2], "wrapping payload");
    tu104_plane_detail::installReturnPath(ring.data(), 0xff8, end);
    require(word(ring, 12) == 0 && word(ring, 0xff4) == 0, "wrapping return path");
}

void testRingBoundaryAndValidation() {
    std::array<std::uint8_t, tu104_plane_detail::RingBytes> ring{};
    const std::vector<std::uint32_t> one{0xfeedface};
    const auto end = tu104_plane_detail::installBatch(ring.data(), 0xff8, one);
    require(end == 0xffc && word(ring, 0xff8) == one[0], "boundary batch");
    tu104_plane_detail::installReturnPath(ring.data(), 0xff8, end);
    require(word(ring, 0xffc) == (1U << 29), "boundary return jump");
    bool rejected = false;
    try {
        (void)tu104_plane_detail::installBatch(ring.data(), 3, one);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    require(rejected, "unaligned producer must be rejected");
}

void testRingPathsExhaustively() {
    constexpr std::array<std::size_t, 7> counts{1, 2, 3, 7, 32, 128, 511};
    for (std::uint32_t original = 0; original < tu104_plane_detail::RingBytes; original += 4) {
        for (const auto count : counts) {
            std::array<std::uint8_t, tu104_plane_detail::RingBytes> ring{};
            std::fill(ring.begin(), ring.end(), 0x6d);
            std::vector<std::uint32_t> commands(count);
            for (std::size_t index = 0; index < commands.size(); ++index)
                commands[index] = 0x40000000U | static_cast<std::uint32_t>(index);
            const auto end = tu104_plane_detail::installBatch(ring.data(), original, commands);
            const bool wraps = original + commands.size() * 4 > tu104_plane_detail::RingBytes - 4;
            require(end == (wraps ? commands.size() * 4 : original + commands.size() * 4),
                    "exhaustive batch end");
            const auto payload = wraps ? 0U : original;
            require(word(ring, payload) == commands.front() &&
                        word(ring, payload + (commands.size() - 1) * 4) == commands.back(),
                    "exhaustive batch payload");
            tu104_plane_detail::installReturnPath(ring.data(), original, end);
            require(walkNopsTo(ring, end, original) == original, "exhaustive producer return");
        }
    }
}

void testMethodHeader() {
    require(tu104_plane_detail::methodHeader(0x224, 4) == 0x00100224,
            "C37B method header encoding");
    require(tu104_plane_detail::methodHeader(0x200, 1) == 0x00040200,
            "C37B update header encoding");
    bool rejected = false;
    try {
        (void)tu104_plane_detail::methodHeader(0x201, 1);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    require(rejected, "unaligned C37B method rejected");
}

void testMethodBatches() {
    const tu104_plane_detail::CoreWindowState state{
        2, 0x00000007, 0, 0x04000400, 0x00110796,
    };
    const std::vector<std::uint32_t> expectedState{
        tu104_plane_detail::methodHeader(0x1180, 5), 2, 0x00000007, 0, 0x04000400, 0x00110796,
    };
    require(tu104_plane_detail::coreWindowStateBatch(3, state) == expectedState,
            "complete C57D window state batch");
    auto expectedCommit = expectedState;
    expectedCommit.insert(expectedCommit.end(), {
                                                    tu104_plane_detail::methodHeader(0x218, 2),
                                                    0,
                                                    0,
                                                    tu104_plane_detail::methodHeader(0x200, 1),
                                                    1,
                                                });
    require(tu104_plane_detail::coreWindowStateAndCommitBatch(3, state) == expectedCommit,
            "complete C57D window state and commit batch");
    require(tu104_plane_detail::sameCoreWindowState(state, state), "identical C57D state");
    auto changed = state;
    changed.usageBounds ^= 1;
    require(!tu104_plane_detail::sameCoreWindowState(state, changed),
            "C57D usage difference detected");

    tu104_plane_detail::WindowMethodState templateState{};
    tu104_plane_detail::setWindowMethodValue(templateState, 0x400, 0x00010000);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x414, 0x00010000);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x428, 0x00010000);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x440, 0x0004050a);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x444, 0xff1fe313);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x448, 0x000001ef);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x500, 1);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x59c, 1);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x5a0, 0x00010000);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x5b4, 0x00010000);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x5c8, 0x00010000);
    tu104_plane_detail::setWindowMethodValue(templateState, 0x5d0, 0x3c000000);

    auto expectedWindowState = templateState;
    const auto setExpected = [&expectedWindowState](std::uint16_t method, std::uint32_t value) {
        tu104_plane_detail::setWindowMethodValue(expectedWindowState, method, value);
    };
    setExpected(0x224, 0x04380780);
    setExpected(0x228, 0x10);
    setExpected(0x22c, 0xcf);
    setExpected(0x230, 120);
    setExpected(0x240, 0x12345678);
    setExpected(0x298, 0x04380780);
    setExpected(0x2a4, 0x04380780);
    setExpected(0x2a8, 0x11);
    setExpected(0x2ec, 0x90);
    setExpected(0x2f0, 0xff);
    setExpected(0x2f4, 0x77227711);
    setExpected(0x2f8, 0xffff0000);
    setExpected(0x2fc, 0xffff0000);
    setExpected(0x300, 0xffff0000);
    setExpected(0x304, 0xffff0000);
    setExpected(0x308, 1);
    const auto setup =
        tu104_plane_detail::windowSetupBatch(1920, 1080, 7680, 0x12345678, 9, templateState);
    require(setup == tu104_plane_detail::windowStateBatch(expectedWindowState),
            "complete Turing window setup state");
    const auto &offsets = tu104_plane_detail::WindowStateMethodOffsets;
    std::size_t command = 0, stateIndex = 0;
    while (command < setup.size()) {
        const auto header = setup[command++];
        const auto count = (header >> 18) & 0x3ff;
        const auto firstMethod = header & 0x3ffc;
        require(count && stateIndex + count <= tu104_plane_detail::WindowStateMethodCount,
                "valid C57E state packet length");
        for (std::uint32_t index = 0; index < count; ++index) {
            require(firstMethod + index * 4 == offsets[stateIndex],
                    "C57E state packet skips reserved method holes");
            require(setup[command++] == expectedWindowState[stateIndex++],
                    "C57E state packet value");
        }
    }
    require(stateIndex == tu104_plane_detail::WindowStateMethodCount,
            "C57E state packet covers the complete journaled image");

    const auto enable =
        tu104_plane_detail::windowEnableBatch(1920, 1080, 7680, 0x12345678, 9, templateState);
    auto expectedEnable = setup;
    const auto commit = tu104_plane_detail::windowCommitBatch(false);
    expectedEnable.insert(expectedEnable.end(), commit.begin(), commit.end());
    require(enable == expectedEnable, "window enable batch");

    auto scaledTemplate = templateState;
    for (const auto control : {0x45c, 0x4a0, 0x4bc, 0x53c, 0x580, 0x59c})
        tu104_plane_detail::setWindowMethodValue(scaledTemplate, control, 0x13);
    for (const auto first : {0x460, 0x4c0, 0x540, 0x5a0})
        for (std::uint16_t method = first; method <= first + 0x2c; method += 4)
            tu104_plane_detail::setWindowMethodValue(scaledTemplate, method, 0x12345);
    const auto scaled = tu104_plane_detail::windowEnableBatch(1920, 1080, 7680, 0x12345678, 8,
                                                              scaledTemplate, 4, 960, 540);
    auto expectedScaledState = scaledTemplate;
    const auto setScaled = [&expectedScaledState](std::uint16_t method, std::uint32_t value) {
        tu104_plane_detail::setWindowMethodValue(expectedScaledState, method, value);
    };
    setScaled(0x224, 0x04380780);
    setScaled(0x228, 4);
    setScaled(0x22c, 0xcf);
    setScaled(0x230, 120);
    setScaled(0x240, 0x12345678);
    setScaled(0x298, 0x04380780);
    setScaled(0x2a4, 0x021c03c0);
    setScaled(0x2a8, 0x11);
    setScaled(0x2ec, 0x80);
    setScaled(0x2f0, 0xff);
    setScaled(0x2f4, 0x77227711);
    setScaled(0x2f8, 0xffff0000);
    setScaled(0x2fc, 0xffff0000);
    setScaled(0x300, 0xffff0000);
    setScaled(0x304, 0xffff0000);
    setScaled(0x308, 1);
    const auto setCoefficients = [&setScaled](std::uint16_t control, std::uint16_t coefficients,
                                              std::initializer_list<std::uint32_t> matrix) {
        setScaled(control, 1);
        std::size_t index = 0;
        for (const auto value : matrix)
            setScaled(coefficients + static_cast<std::uint16_t>(index++ * 4), value);
    };
    setCoefficients(
        0x45c, 0x460,
        {0x4bb8, 0x9f84, 0x14c8, 0, 0x27fc, 0xba2c, 0x1dd4, 0, 0x8fc, 0x2818, 0xcef0, 0});
    setScaled(0x4a0, 0x11);
    setCoefficients(0x4bc, 0x4c0,
                    {0x460d0, 0x1bc120, 0x1fde10, 0x8000, 0x8000, 0x8000, 0, 0, 0x19d20, 0x1cad30,
                     0x1b5b0, 0x8000});
    setCoefficients(0x53c, 0x540,
                    {0x1c6c, 0x10000, 0x234, 0x1ff0b0, 0x1fe394, 0x10000, 0x1ffdcc, 0xf50, 0x1fadec,
                     0x10000, 0x8f5e, 0x1fe15b});
    setScaled(0x580, 0x11);
    setCoefficients(0x59c, 0x5a0,
                    {0x62c48, 0x1aadf4, 0x25a8, 0, 0x1ead18, 0x28f64, 0x1fc390, 0, 0x1ffd00,
                     0x1fbc34, 0x146c4, 0});
    auto expectedScaled = tu104_plane_detail::windowStateBatch(expectedScaledState);
    expectedScaled.insert(expectedScaled.end(), commit.begin(), commit.end());
    require(scaled == expectedScaled, "block-linear scaled window batch");
    auto expected16State = expectedScaledState;
    tu104_plane_detail::setWindowMethodValue(expected16State, 0x224, 0x01680280);
    tu104_plane_detail::setWindowMethodValue(expected16State, 0x228, 0);
    tu104_plane_detail::setWindowMethodValue(expected16State, 0x22c, 0xe9);
    tu104_plane_detail::setWindowMethodValue(expected16State, 0x230, 20);
    tu104_plane_detail::setWindowMethodValue(expected16State, 0x298, 0x01680280);
    tu104_plane_detail::setWindowMethodValue(expected16State, 0x2a4, 0x04380780);
    const auto setup16 = tu104_plane_detail::windowSetupBatch(
        640, 360, 1280, 0x12345678, 8, scaledTemplate, 0, 1920, 1080, 0, 0xe9);
    require(setup16 == tu104_plane_detail::windowStateBatch(expected16State),
            "scaled A1R5G5B5 window batch");

    auto indexedTemplate = templateState;
    tu104_plane_detail::setWindowMethodValue(indexedTemplate, 0x440, 0x00010504);
    tu104_plane_detail::setWindowMethodValue(indexedTemplate, 0x444, 0xff1fe144);
    tu104_plane_detail::setWindowMethodValue(indexedTemplate, 0x448, 0);
    auto expectedIndexedState = indexedTemplate;
    const auto setIndexed = [&expectedIndexedState](std::uint16_t method, std::uint32_t value) {
        tu104_plane_detail::setWindowMethodValue(expectedIndexedState, method, value);
    };
    setIndexed(0x224, 0x04380780);
    setIndexed(0x228, 0);
    setIndexed(0x22c, 0x1e);
    setIndexed(0x230, 30);
    setIndexed(0x240, 0x12345678);
    setIndexed(0x298, 0x04380780);
    setIndexed(0x2a4, 0x04380780);
    setIndexed(0x2a8, 0x11);
    setIndexed(0x2ec, 0x91);
    setIndexed(0x2f0, 0xff);
    setIndexed(0x2f4, 0x77220110);
    setIndexed(0x2f8, 0xffff0000);
    setIndexed(0x2fc, 0);
    setIndexed(0x300, 0);
    setIndexed(0x304, 0);
    setIndexed(0x308, 1);
    const auto setupIndexed = tu104_plane_detail::windowSetupBatch(
        1920, 1080, 1920, 0x12345678, 9, indexedTemplate, 0, 0, 0, 0, 0x1e);
    require(setupIndexed == tu104_plane_detail::windowStateBatch(expectedIndexedState),
            "I8 source-keyed window batch");
    const auto disable = tu104_plane_detail::windowDisableBatch();
    const std::vector<std::uint32_t> expectedDisable{
        tu104_plane_detail::methodHeader(0x308, 1),
        0,
        tu104_plane_detail::methodHeader(0x240, 1),
        0,
        tu104_plane_detail::methodHeader(0x370, 2),
        0,
        0,
        tu104_plane_detail::methodHeader(0x200, 1),
        1,
    };
    require(disable == expectedDisable, "window disable batch");

    const std::vector<std::uint32_t> expectedWimm{
        tu104_plane_detail::methodHeader(0x208, 1),
        0x00220011,
        tu104_plane_detail::methodHeader(0x200, 1),
        3,
    };
    require(tu104_plane_detail::wimmPointBatch(0x11, 0x22) == expectedWimm,
            "window immediate point batch");
}

void testCompositionDepthSelection() {
    require(tu104_plane_detail::chooseOverlayDepth(11, {11, 10}) == 9,
            "overlay depth skips active Windows planes");
    require(tu104_plane_detail::chooseOverlayDepth(10, {10}) == 9,
            "overlay depth sits in front of main plane");
    require(tu104_plane_detail::chooseOverlayDepth(1, {1}) == 0, "front-most depth zero is usable");
    bool rejected = false;
    try {
        (void)tu104_plane_detail::chooseOverlayDepth(1, {0, 1});
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    require(rejected, "exhausted composition depths rejected");
}

void testAutomaticHeadSelection() {
    const std::vector<tu104_plane_detail::HeadTiming> mixed{
        {0, 1920, 1080, 970000000, 2080ULL * 1295},
        {1, 1920, 1080, 148500000, 2200ULL * 1125},
        {2, 2560, 1440, 241500000, 2720ULL * 1481},
    };
    require(tu104_plane_detail::chooseAutomaticHead(mixed) == 0,
            "highest-refresh routed head selected");
    const std::vector<tu104_plane_detail::HeadTiming> tied{
        {1, 1920, 1080, 148500000, 2200ULL * 1125},
        {2, 2560, 1440, 148500000, 2200ULL * 1125},
    };
    require(tu104_plane_detail::chooseAutomaticHead(tied) == 2,
            "larger viewport breaks equal-refresh tie");
}

void testPersistentGpuProfiles() {
    const auto *tu104 = tu104_plane_detail::persistentGpuProfile(0x164);
    const auto *ad104 = tu104_plane_detail::persistentGpuProfile(0x194);
    require(tu104 && ad104, "TU104 and AD104 profiles exist");
    require(tu104->coreClass == 0xc57d && tu104->windowClass == 0xc57e &&
                tu104->capabilitiesClass == 0xc573 && tu104->windowCount == 8 &&
                tu104->headCount == 4 && !tu104->zeroBar1LimitUsesAperture && !tu104->experimental,
            "TU104 published display classes and BAR1 convention");
    require(tu104->backingAllocationBytes == 512 * 1024 &&
                tu104->blockLinearVramFlags == 0x00100005,
            "TU104 retained VRAM allocation geometry");
    require(ad104->coreClass == 0xc77d && ad104->windowClass == 0xc67e &&
                ad104->capabilitiesClass == 0xc773 && ad104->windowCount == 8 &&
                ad104->headCount == 4 && ad104->zeroBar1LimitUsesAperture && ad104->c67WindowAbi &&
                ad104->experimental,
            "AD104 published display classes and provisional profile");
    require(ad104->backingAllocationBytes == 512 * 1024 &&
                ad104->blockLinearVramFlags == 0x00100005,
            "AD104 retained VRAM allocation geometry");
    for (const auto chipset : {0x172U, 0x173U, 0x174U, 0x176U, 0x177U}) {
        const auto *ampere = tu104_plane_detail::persistentGpuProfile(chipset);
        require(ampere && ampere->chipset == chipset && ampere->coreClass == 0xc67d &&
                    ampere->windowClass == 0xc67e && ampere->capabilitiesClass == 0xc673 &&
                    ampere->windowCount == 8 && ampere->headCount == 4 &&
                    !ampere->zeroBar1LimitUsesAperture && ampere->c67WindowAbi &&
                    ampere->experimental && ampere->blockLinearVramFlags == 0x00100005,
                "RTX 30 series C67 retained-plane profile");
    }
    require(tu104_plane_detail::persistentGpuProfile(0x170) == nullptr &&
                tu104_plane_detail::persistentGpuProfile(0x175) == nullptr,
            "GA100 and unprofiled Ampere chips remain rejected");
    require(tu104_plane_detail::persistentGpuProfile(0x192) == nullptr &&
                tu104_plane_detail::persistentGpuProfile(0x1ff) == nullptr,
            "unprofiled GPUs remain rejected");

    require(!tu104_plane_detail::precompScalerPresent(0) &&
                tu104_plane_detail::precompScalerPresent(1U << 19) &&
                tu104_plane_detail::precompScalerPresent(0xffffffffU),
            "C573/C773 live precomp-scaler capability bit");
    const std::vector<bool> alternatingScaler{true, false, true, false, true, false, true, false};
    require(tu104_plane_detail::windowSelectionOrder(alternatingScaler, true) ==
                std::vector<unsigned>({7, 5, 3, 1}),
            "native-size surfaces use only direct window pipelines");
    require(tu104_plane_detail::windowSelectionOrder(alternatingScaler, false) ==
                std::vector<unsigned>({6, 4, 2, 0}),
            "scaled surfaces use only scaler window pipelines");
    require(tu104_plane_detail::windowSelectionOrder(alternatingScaler, true, 0x0f) ==
                std::vector<unsigned>({3, 1}),
            "Ampere selection ignores display windows absent from SYS_CAPB");
    require(tu104_plane_detail::windowSelectionOrder(std::vector<bool>(4, true), true).empty(),
            "native-size selection does not fall back to contested scaler windows");

    constexpr std::uint64_t aperture = 0x10000000;
    require(tu104_plane_detail::decodeBar1InstanceSize(aperture - 1, aperture, false) == aperture,
            "TU104 BAR1 inclusive limit");
    require(tu104_plane_detail::decodeBar1InstanceSize(0, aperture, true) == aperture,
            "AD104 zero BAR1 limit expands to the VFIO aperture");
    require(tu104_plane_detail::decodeBar1InstanceSize(0, aperture, false) == 1,
            "zero BAR1 limit is literal outside the Ada profile");
    bool rejected = false;
    try {
        (void)tu104_plane_detail::decodeBar1InstanceSize(std::numeric_limits<std::uint64_t>::max(),
                                                         aperture, false);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    require(rejected, "overflowing BAR1 limit rejected");

    require(tu104_plane_detail::sparseBar1PageCount(0, 1, 0x200000) == 1 &&
                tu104_plane_detail::sparseBar1PageCount(0x1fffff, 2, 0x200000) == 2 &&
                tu104_plane_detail::sparseBar1PageCount(0x180000, 0x200000, 0x200000) == 2 &&
                tu104_plane_detail::sparseBar1PageCount(0, 0xe10000, 0x200000) == 8,
            "sparse BAR1 page count includes unaligned endpoints");
}

void testAllocatorSurfaceRangeSelection() {
    const std::vector<tu104_plane_detail::AllocatorFreeBlock> blocks{
        {0x10, 0x1000, 0x1fffff},
        {0x20, 0x1f72a0000, 0x1fc14afff},
        {0x30, 0x300000000, 0x3000fffff},
    };
    const auto selected =
        tu104_plane_detail::chooseAllocatorSurfaceRange(blocks, 0x7e9000, 0x200000, 0x200000);
    require(selected && selected->node == 0x20 && selected->base == 0x1f7600000 &&
                selected->length == 0x7e9000 && selected->blockBegin == 0x1f72a0000 &&
                selected->blockEnd == 0x1fc14afff,
            "largest allocator free block supplies a guarded aligned 1080p range");
    require(!tu104_plane_detail::chooseAllocatorSurfaceRange({{1, 0, 0x7fffff}}, 0x700000, 0x200000,
                                                             0x100000),
            "allocator range requires guard space on both sides");
    require(!tu104_plane_detail::chooseAllocatorSurfaceRange(blocks, 1, 0x3000, 0),
            "allocator range rejects non-power-of-two alignment");

    const auto replacement = tu104_plane_detail::allocatorFreeBlockCoveringRange(
        {{0x99, 0x1f72a0000, 0x1fc14afff}}, selected->base, selected->length);
    require(replacement && replacement->node == 0x99,
            "replacement allocator node can retain the selected physical range");
    require(!tu104_plane_detail::allocatorFreeBlockCoveringRange(
                {{0x99, selected->base, selected->base + selected->length - 2}}, selected->base,
                selected->length),
            "partial free block does not retain the selected physical range");
    require(!tu104_plane_detail::allocatorFreeBlockCoveringRange(
                blocks, std::numeric_limits<std::uint64_t>::max() - 1, 4),
            "allocator coverage rejects range overflow");
}

template <typename T>
void putAllocatorValue(std::vector<std::uint8_t> &bytes, std::size_t offset, T value) {
    require(offset <= bytes.size() && sizeof(value) <= bytes.size() - offset,
            "synthetic allocator field fits");
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

void testAllocatorLayoutStructuralDiscovery() {
    constexpr std::uint64_t nodeA = 0xffffa10000100000ULL;
    constexpr std::uint64_t nodeB = 0xffffa10000200000ULL;
    constexpr std::uint64_t nodeC = 0xffffa10000300000ULL;
    constexpr std::uint64_t total = 0x80000000ULL;
    constexpr std::size_t owner = 0x24, begin = 0x58, end = 0x88;
    constexpr std::size_t mirroredBegin = 0x60, mirroredEnd = 0xc8;
    constexpr std::size_t freeA = 0x10, freeB = 0x70;
    constexpr std::size_t mainA = 0x98, mainB = 0xb8;

    std::vector<std::uint8_t> heap(0x140);
    std::map<std::uint64_t, std::vector<std::uint8_t>> nodes;
    for (const auto address : {nodeA, nodeB, nodeC})
        nodes.emplace(address, std::vector<std::uint8_t>(0x400));
    putAllocatorValue(heap, 0x20, nodeA);
    putAllocatorValue(heap, 0x38, total);
    putAllocatorValue(heap, 0xa8, nodeB);

    const auto initialize = [&](std::uint64_t address, std::uint32_t blockOwner,
                                std::uint64_t blockBegin, std::uint64_t blockEnd,
                                std::uint64_t previous, std::uint64_t next) {
        auto &block = nodes.at(address);
        putAllocatorValue(block, owner, blockOwner);
        putAllocatorValue(block, begin, blockBegin);
        putAllocatorValue(block, end, blockEnd);
        putAllocatorValue(block, mirroredBegin, blockBegin);
        putAllocatorValue(block, mirroredEnd, blockEnd);
        putAllocatorValue(block, mainA, previous);
        putAllocatorValue(block, mainB, next);
    };
    initialize(nodeA, 1, 0, 0xfffff, nodeC, nodeB);
    initialize(nodeB, 0xffffffffU, 0x100000, 0x2fffff, nodeA, nodeC);
    initialize(nodeC, 0xffffffffU, 0x300000, total - 1, nodeB, nodeA);
    putAllocatorValue(nodes.at(nodeB), freeA, nodeC);
    putAllocatorValue(nodes.at(nodeB), freeB, nodeC);
    putAllocatorValue(nodes.at(nodeC), freeA, nodeB);
    putAllocatorValue(nodes.at(nodeC), freeB, nodeB);
    constexpr std::uint64_t freeBytes = total - 0x100000;
    putAllocatorValue(heap, 0x90, freeBytes);

    const tu104_plane_detail::AllocatorReadCallback read =
        [&](std::uint64_t address, std::size_t length) -> std::optional<std::vector<std::uint8_t>> {
        const auto found = nodes.find(address);
        if (found == nodes.end() || length > found->second.size())
            return std::nullopt;
        return std::vector<std::uint8_t>(found->second.begin(), found->second.begin() + length);
    };
    const auto inferred = tu104_plane_detail::inferAllocatorHeapLayout(heap, read);
    require(inferred.layout.total == total && inferred.layout.totalOffset == 0x38 &&
                inferred.layout.freeCounterOffset == 0x90 &&
                inferred.layout.blockOwnerOffset == owner &&
                inferred.layout.blockBeginOffset == begin &&
                inferred.layout.blockEndOffset == end &&
                inferred.layout.blockFreeLinkAOffset == freeA &&
                inferred.layout.blockFreeLinkBOffset == freeB &&
                inferred.layout.freeRoot == nodeB && inferred.freeBlocks.size() == 2,
            "allocator layout follows topology rather than fixed offsets");
    require(tu104_plane_detail::readAllocatorFreeBlocks(heap, inferred.layout, read).size() == 2,
            "inferred allocator layout remains readable");

    // An RM snapshot can have no complete main-range topology while the
    // dedicated free list and its byte counter remain coherent. Discovery
    // must still identify the same free ranges without guessing.
    putAllocatorValue(nodes.at(nodeA), mainA, nodeA);
    putAllocatorValue(nodes.at(nodeA), mainB, nodeA);
    const auto freeListOnly = tu104_plane_detail::inferAllocatorHeapLayout(heap, read);
    require(freeListOnly.layout.blockOwnerOffset == owner &&
                freeListOnly.layout.blockBeginOffset == begin &&
                freeListOnly.layout.blockEndOffset == end &&
                freeListOnly.layout.blockFreeLinkAOffset == freeA &&
                freeListOnly.layout.blockFreeLinkBOffset == freeB &&
                freeListOnly.freeBlocks.size() == 2,
            "allocator discovery falls back to a fully validated dedicated free list");

    putAllocatorValue(nodes.at(nodeC), freeA, nodeA);
    bool rejected = false;
    try {
        (void)tu104_plane_detail::readAllocatorFreeBlocks(heap, inferred.layout, read);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    require(rejected, "changed allocator topology is rejected");

    constexpr std::uint64_t nodeD = 0xffffa10000400000ULL;
    nodes.emplace(nodeD, std::vector<std::uint8_t>(0x400));
    auto &replacement = nodes.at(nodeD);
    putAllocatorValue(replacement, owner, 0xffffffffU);
    putAllocatorValue(replacement, begin, std::uint64_t{0x100000});
    putAllocatorValue(replacement, end, total - 1);
    putAllocatorValue(replacement, freeA, nodeD);
    putAllocatorValue(replacement, freeB, nodeD);
    putAllocatorValue(heap, 0xa8, nodeD);
    const auto rediscovered =
        tu104_plane_detail::rediscoverAllocatorFreeBlocks(heap, inferred.layout, read);
    require(rediscovered.layout.freeRoot == nodeD && rediscovered.freeBlocks.size() == 1 &&
                rediscovered.freeBlocks.front().begin == 0x100000 &&
                rediscovered.freeBlocks.front().end == total - 1,
            "known allocator layout follows a replacement free-list anchor");
}

void testPciDescriptor() {
    constexpr std::uint64_t iova = 0x700000000000ULL;
    constexpr std::uint64_t length = 0x7e9000;
    const auto descriptor = tu104_plane_detail::pciDescriptor(iova, length);
    const auto descriptorWord = [&descriptor](std::size_t offset) {
        std::uint32_t value{};
        std::memcpy(&value, descriptor.data() + offset, sizeof(value));
        return value;
    };
    const std::uint64_t start =
        (static_cast<std::uint64_t>(descriptorWord(8)) << 32 | descriptorWord(4)) << 8;
    const std::uint64_t limit =
        ((static_cast<std::uint64_t>(descriptorWord(16)) << 32 | descriptorWord(12)) << 8) | 0xff;
    require(descriptorWord(0) == 6, "coherent PCI descriptor flags");
    require(start == iova && limit - start + 1 == length, "PCI descriptor address range");
    bool rejected = false;
    try {
        (void)tu104_plane_detail::pciDescriptor(iova, length - 1);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    require(rejected, "unaligned PCI descriptor range rejected");
}

tu104_box_frame frame(unsigned width, unsigned height) {
    tu104_box_frame result{};
    result.magic = TU104_BOX_STREAM_MAGIC;
    result.version = TU104_BOX_STREAM_VERSION;
    result.reference_width = width;
    result.reference_height = height;
    return result;
}

void testPainterBoxMemoAndClear() {
    constexpr unsigned width = 16, height = 12, stride = 20;
    std::vector<std::uint32_t> pixels(stride * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, stride * 4);
    auto input = frame(width, height);
    input.count = 1;
    input.boxes[0] = {2, 3, 5, 6, 0xffffffff};
    require(painter.render(input), "valid box frame");
    const auto white = tu104_plane_detail::argb8(0xffffffff);
    require(pixels[3 * stride + 2] == white && pixels[8 * stride + 6] == white, "box corners");
    require(pixels[5 * stride + 4] == 0, "box interior remains transparent");
    pixels[5 * stride + 4] = 0x12345678;
    require(painter.render(input), "memoized box frame");
    require(pixels[5 * stride + 4] == 0x12345678, "identical frame does no work");
    painter.clear();
    require(
        std::none_of(pixels.begin(), pixels.end(), [white](auto value) { return value == white; }),
        "clear removes touched pixels");
    require(painter.render(input), "redraw after clear");
    require(pixels[3 * stride + 2] == white, "clear invalidates geometry memo");
}

void testPainterScaleLineAndReject() {
    constexpr unsigned width = 20, height = 10;
    std::vector<std::uint32_t> pixels(width * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, width * 4);
    auto input = frame(10, 5);
    input.count = 1;
    input.boxes[0] = {1, 1, static_cast<std::uint16_t>(8 | TU104_BOX_STREAM_LINE_FLAG), 3,
                      0xc00003ff};
    require(painter.render(input), "scaled line frame");
    require(pixels[2 * width + 2] != 0 && pixels[6 * width + 16] != 0, "scaled line endpoints");
    auto invalid = frame(10, 5);
    invalid.count = 1;
    invalid.boxes[0] = {9, 0, 2, 1, 0xffffffff};
    require(!painter.render(invalid), "out-of-range box rejected");
}

void testBlockLinearPainter() {
    constexpr unsigned width = 32, height = 16, pitch = width * 4;
    require(tu104_plane_detail::blockLinearOffset(0, 0, pitch, 0) == 0, "block-linear origin");
    require(tu104_plane_detail::blockLinearOffset(1, 0, pitch, 0) == 4,
            "block-linear adjacent pixel");
    require(tu104_plane_detail::blockLinearOffset(0, 1, pitch, 0) == 16,
            "block-linear adjacent row");
    require(tu104_plane_detail::blockLinearOffset(4, 0, pitch, 0) == 64, "block-linear x swizzle");
    require(tu104_plane_detail::blockLinearOffset(16, 0, pitch, 0) == 512, "block-linear next GOB");
    require(tu104_plane_detail::blockLinearOffset(0, 8, pitch, 0) == 1024,
            "block-linear next GOB row");

    std::vector<std::uint32_t> pixels(width * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, pitch, 0);
    auto input = frame(width, height);
    input.count = 1;
    input.boxes[0] = {0, 0, 17, 9, 0xffffffff};
    require(painter.render(input), "block-linear box frame");
    const auto white = tu104_plane_detail::argb8(0xffffffff);
    require(pixels[tu104_plane_detail::blockLinearOffset(0, 0, pitch, 0) / 4] == white &&
                pixels[tu104_plane_detail::blockLinearOffset(16, 8, pitch, 0) / 4] == white,
            "block-linear box corners");
    require(pixels[tu104_plane_detail::blockLinearOffset(8, 4, pitch, 0) / 4] == 0,
            "block-linear box interior remains transparent");
    Vancar::Ui::UiDrawList menu;
    menu.addFilledRectangle(6, 4, 4, 4, 0xFFF00000U);
    require(painter.render(input, nullptr, nullptr, &menu), "block-linear menu cache paints");
    require(pixels[tu104_plane_detail::blockLinearOffset(8, 5, pitch, 0) / 4] == tu104_plane_detail::argb8(0xFFF00000U), "block-linear menu pixel uses swizzled storage offset");
    require(painter.render(input, nullptr, nullptr, nullptr), "block-linear menu cache clears");
    require(pixels[tu104_plane_detail::blockLinearOffset(8, 5, pitch, 0) / 4] == 0, "block-linear menu teardown restores transparent box interior");
    painter.clear();
    require(
        std::none_of(pixels.begin(), pixels.end(), [white](auto value) { return value == white; }),
        "block-linear clear removes touched pixels");
}

void testBlockLinear16Painter() {
    constexpr unsigned width = 32, height = 16, pitch = width * 2;
    require(tu104_plane_detail::blockLinearOffset(1, 0, pitch, 0, 2) == 2,
            "16-bit block-linear adjacent pixel");
    require(tu104_plane_detail::blockLinearOffset(0, 1, pitch, 0, 2) == 16,
            "16-bit block-linear adjacent row");
    require(tu104_plane_detail::blockLinearOffset(8, 0, pitch, 0, 2) == 64,
            "16-bit block-linear x swizzle");
    require(tu104_plane_detail::blockLinearOffset(16, 0, pitch, 0, 2) == 256,
            "16-bit block-linear upper x swizzle");

    std::vector<std::uint32_t> storage(pitch * height / 4, 0);
    auto *pixels = reinterpret_cast<std::uint16_t *>(storage.data());
    tu104_plane_detail::PlanePainter painter(storage.data(), width, height, pitch, 0, 2);
    auto input = frame(width, height);
    input.count = 1;
    input.boxes[0] = {0, 0, 17, 9, 0xc00fffff};
    require(painter.render(input), "16-bit block-linear box frame");
    const auto aqua = tu104_plane_detail::argb1555(0xc00fffff);
    require(pixels[tu104_plane_detail::blockLinearOffset(0, 0, pitch, 0, 2) / 2] == aqua &&
                pixels[tu104_plane_detail::blockLinearOffset(16, 8, pitch, 0, 2) / 2] == aqua,
            "16-bit block-linear box corners");
    painter.clear();
    require(std::none_of(pixels, pixels + pitch * height / 2,
                         [aqua](auto value) { return value == aqua; }),
            "16-bit block-linear clear removes touched pixels");
}

void testPainterCurrentProtocolFeatures() {
    constexpr unsigned width = 40, height = 30;
    std::vector<std::uint32_t> pixels(width * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, width * 4);
    auto input = frame(width, height);
    input.count = 2;
    input.boxes[0] = {10, 5, 10, 20,
                      (0xc00fffffU & ~TU104_BOX_STREAM_METADATA_MASK) |
                          TU104_BOX_STREAM_HEALTH_FLAG | 50U};
    input.boxes[1] = {2, 26,
                      static_cast<std::uint16_t>(35 | TU104_BOX_STREAM_LINE_FLAG |
                                                 TU104_BOX_STREAM_LINE_OUTLINE_FLAG),
                      26, 0xffffffffU};
    input.hat_count = 1;
    input.hats[0].color = 0xfff00000U;
    const std::array<std::array<std::int16_t, 2>, TU104_HAT_POINTS> hat{{
        {{20, 2}},
        {{10, 15}},
        {{11, 12}},
        {{12, 10}},
        {{14, 9}},
        {{17, 8}},
        {{20, 8}},
        {{23, 8}},
        {{26, 9}},
        {{28, 10}},
        {{29, 12}},
        {{30, 15}},
        {{29, 17}},
        {{27, 18}},
        {{23, 19}},
        {{17, 19}},
        {{13, 18}},
    }};
    for (unsigned point = 0; point < TU104_HAT_POINTS; ++point) {
        input.hats[0].xy[point][0] = hat[point][0];
        input.hats[0].xy[point][1] = hat[point][1];
    }

    require(painter.render(input), "current protocol feature frame");
    require(pixels[5 * width + 10] == tu104_plane_detail::argb8(0xc00fffffU),
            "box color metadata decoded before drawing");
    require(pixels[20 * width + 2] == tu104_plane_detail::argb8(0xfffffc00U),
            "health fill drawn beside box");
    require(pixels[10 * width + 2] == tu104_plane_detail::argb8(0xc0000000U),
            "unfilled health region remains black");
    require(pixels[26 * width + 20] == tu104_plane_detail::argb8(0xffffffffU) &&
                pixels[25 * width + 20] == tu104_plane_detail::argb8(0xc0000000U),
            "outlined line keeps black edge and white foreground");
    require(pixels[26 * width + 1] == tu104_plane_detail::argb8(0xc0000000U) &&
                pixels[26 * width + 36] == tu104_plane_detail::argb8(0xc0000000U),
            "outlined line keeps black caps at both endpoints");
    const auto red = tu104_plane_detail::argb8(0xfff00000U);
    require(std::find(pixels.begin(), pixels.end(), red) != pixels.end(),
            "solid hat or silhouette fan is filled");

    pixels[3 * width + 20] = 0x12345678U;
    require(painter.render(input), "memoized current protocol frame");
    require(pixels[3 * width + 20] == 0x12345678U,
            "hat geometry participates in frame memoization");
}

void testPainterUiCompositionAndPixelDiff() {
    constexpr unsigned width = 32, height = 24;
    constexpr std::uint32_t Aqua = 0xC00FFFFFU;
    constexpr std::uint32_t Red = 0xFFF00000U;
    std::vector<std::uint32_t> pixels(width * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, width * 4);
    Vancar::Ui::UiDrawList ui;
    ui.addScissor(0, 0, width, height);
    ui.addFilledRectangle(0, 0, 10, 10, Red);

    auto first = frame(width, height);
    first.count = 1;
    first.boxes[0] = {2, 2, 5, 5, Aqua};
    tu104_plane_detail::PlanePaintTiming timing;
    require(painter.render(first, &ui, &timing) && timing.changed,
            "UI frame paints over game geometry");
    require(pixels[2 * width + 2] == tu104_plane_detail::argb8(Red),
            "UI pixels take precedence over game overlay pixels");

    auto moved = frame(width, height);
    moved.count = 1;
    moved.boxes[0] = {20, 12, 4, 4, Aqua};
    require(painter.render(moved, &ui, &timing) && timing.changed,
            "moving game geometry with unchanged UI repaints");
    require(timing.writeCount < 100,
            "unchanged one-hundred-pixel UI rectangle is not rewritten");
    require(painter.render(moved, &ui, &timing) && !timing.changed && timing.writeCount == 0,
            "identical UI and game frames remain memoized");

    require(painter.render(moved, nullptr, &timing) && timing.changed,
            "hiding UI produces a replacement frame");
    require(pixels[0] == 0 && pixels[2 * width + 2] == 0,
            "hiding UI clears its prior pixels");
    require(pixels[12 * width + 20] == tu104_plane_detail::argb8(Aqua),
            "game overlay remains after UI is hidden");
}

void testPainterCachedMenuLayer() {
    constexpr unsigned width = 32, height = 24;
    constexpr std::uint32_t Red = 0xFFF00000U;
    constexpr std::uint32_t Blue = 0xC00003FFU;
    constexpr std::uint32_t Aqua = 0xC00FFFFFU;
    std::vector<std::uint32_t> pixels(width * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, width * 4);
    Vancar::Ui::UiDrawList dynamic;
    Vancar::Ui::UiDrawList menu;
    dynamic.addFilledRectangle(5, 5, 10, 10, Aqua);
    menu.addFilledRectangle(0, 0, 10, 10, Red);
    auto input = frame(width, height);
    tu104_plane_detail::PlanePaintTiming timing;
    require(painter.render(input, &dynamic, &timing, &menu) && timing.menuRebuilt, "first menu frame builds its cached layer");
    require(pixels[5 * width + 5] == tu104_plane_detail::argb8(Red) && pixels[5 * width + 12] == tu104_plane_detail::argb8(Aqua), "menu remains above dynamic pixels");
    dynamic.clear();
    dynamic.addFilledRectangle(10, 5, 10, 10, Aqua);
    require(painter.render(input, &dynamic, &timing, &menu) && timing.changed && !timing.menuRebuilt, "dynamic update reuses the menu layer");
    require(pixels[5 * width + 5] == tu104_plane_detail::argb8(Red) && pixels[5 * width + 12] == tu104_plane_detail::argb8(Aqua), "dynamic update preserves cached menu pixels");
    menu.clear();
    menu.addFilledRectangle(0, 0, 10, 10, Blue);
    require(painter.render(input, &dynamic, &timing, &menu) && timing.menuRebuilt, "changed menu rebuilds its layer");
    require(pixels[5 * width + 5] == tu104_plane_detail::argb8(Blue), "changed menu pixels replace old colors");
    require(painter.render(input, &dynamic, &timing, nullptr) && timing.changed && !timing.menuRebuilt, "hiding menu restores dynamic layer");
    require(pixels[5 * width + 5] == 0 && pixels[5 * width + 12] == tu104_plane_detail::argb8(Aqua), "hiding menu clears only its uncovered pixels");
    painter.clear();
    require(pixels[5 * width + 12] == 0, "clear removes the dynamic layer after menu teardown");
}

void testPainterCachedMenuMatchesComposedFrames() {
    constexpr unsigned width = 96, height = 64;
    std::vector<std::uint32_t> separatePixels(width * height, 0);
    std::vector<std::uint32_t> composedPixels(width * height, 0);
    tu104_plane_detail::PlanePainter separate(separatePixels.data(), width, height, width * 4);
    tu104_plane_detail::PlanePainter composed(composedPixels.data(), width, height, width * 4);
    Vancar::Ui::UiDrawList dynamic;
    Vancar::Ui::UiDrawList menu;
    Vancar::Ui::UiDrawList combined;
    auto input = frame(width, height);
    for (unsigned step = 0; step < 70; ++step) {
        dynamic.clear();
        dynamic.addFilledRectangle(static_cast<int>(step % 80), static_cast<int>((step * 3) % 48), 15, 13, 0xC00FFFFFU);
        if (step % 7 == 0) {
            menu.clear();
            if (step % 21 != 0) {
                menu.addRoundedRectangle(10 + static_cast<int>(step % 14), 8, 48, 36, 5, step % 2 ? 0xFFF00000U : 0xC00003FFU);
                menu.addText(16 + static_cast<int>(step % 14), 15, 40, 22, "MENU", 0xFFFFFFFFU, 0, 0xC00003FFU);
            }
        }
        combined.clear();
        combined.appendFrom(dynamic);
        combined.appendFrom(menu);
        require(separate.render(input, &dynamic, nullptr, menu.empty() ? nullptr : &menu), "cached menu sequence renders");
        require(composed.render(input, &combined), "composed menu sequence renders");
        require(separatePixels == composedPixels, "cached menu pixels match full composition across movement and menu changes");
    }
}

void testPainterFullResolutionStrokeWidths() {
    constexpr unsigned width = 40, height = 30;
    std::vector<std::uint32_t> pixels(width * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, width * 4, -1, 4, width,
                                             height);
    auto input = frame(width, height);
    input.count = 2;
    input.boxes[0] = {10, 5, 10, 20,
                      (0xc00fffffU & ~TU104_BOX_STREAM_METADATA_MASK) |
                          TU104_BOX_STREAM_HEALTH_FLAG | 50U};
    input.boxes[1] = {2, 26, static_cast<std::uint16_t>(35 | TU104_BOX_STREAM_LINE_FLAG), 26,
                      0xfff00000U};

    require(painter.render(input), "full-resolution stroke frame");
    const auto aqua = tu104_plane_detail::argb8(0xc00fffffU);
    const auto red = tu104_plane_detail::argb8(0xfff00000U);
    const auto black = tu104_plane_detail::argb8(0xc0000000U);
    const auto yellow = tu104_plane_detail::argb8(0xfffffc00U);
    require(pixels[5 * width + 15] == aqua && pixels[6 * width + 15] == aqua &&
                pixels[7 * width + 15] == 0,
            "full-resolution box uses the scanout renderer's two-pixel edge");
    require(pixels[25 * width + 20] == red && pixels[26 * width + 20] == red &&
                pixels[27 * width + 20] == red,
            "full-resolution line uses the scanout renderer's three-pixel stroke");
    require(pixels[20 * width + 1] == black && pixels[20 * width + 2] == yellow &&
                pixels[20 * width + 5] == yellow && pixels[20 * width + 6] == black &&
                pixels[20 * width + 7] == 0 && pixels[20 * width + 9] == 0,
            "full-resolution health bar uses a six-pixel body and three-pixel gap");
}

void testPainterWeaponAndSpikeIcons() {
    constexpr unsigned width = 100, height = 40;
    std::vector<std::uint32_t> pixels(width * height, 0);
    tu104_plane_detail::PlanePainter painter(pixels.data(), width, height, width * 4);
    auto input = frame(width, height);
    input.count = 2;
    input.boxes[0] = {5, 5, 0, 12, 0xFFFF0C00U | TU104_ICON_SPIKE};
    input.boxes[1] = {22, 5, 0, 48,
                      (0xC00FFFFFU & ~TU104_BOX_STREAM_ICON_ID_MASK) |
                          TU104_ICON_VANDAL};
    require(painter.render(input), "weapon and spike icon frame");
    const auto spikeColor = tu104_plane_detail::argb8(0xFFFF0C00U);
    const auto spikeDark = tu104_plane_detail::argb8(0xC0000000U);
    bool foundSpikeLight = false;
    bool foundSpikeDark = false;
    for (unsigned y = 5; y < 19; ++y)
        for (unsigned x = 5; x < 17; ++x) {
            foundSpikeLight |= pixels[y * width + x] == spikeColor;
            foundSpikeDark |= pixels[y * width + x] == spikeDark;
        }
    require(foundSpikeLight && foundSpikeDark && pixels[10 * width + 5] == 0,
            "spike uses the cleaned emblem with clear background and dark detail");
    const auto weaponColor =
        tu104_plane_detail::argb8(0xC00FFFFFU & ~TU104_BOX_STREAM_ICON_ID_MASK);
    bool foundWeaponPixel = false;
    for (unsigned y = 5; y < 21; ++y)
        for (unsigned x = 22; x < 70; ++x)
            foundWeaponPixel |= pixels[y * width + x] == weaponColor;
    require(foundWeaponPixel, "held weapon silhouette is rasterized");
    const auto countColor = [&](std::uint32_t color) {
        return std::count(pixels.begin(), pixels.end(), color);
    };
    const auto largeWeaponPixels = countColor(weaponColor);
    const auto largeSpikePixels = countColor(spikeColor);
    input.boxes[0].height = 4;
    input.boxes[1].height = 20;
    require(painter.render(input), "distant weapon and spike icon frame");
    require(countColor(weaponColor) > 0 && countColor(weaponColor) < largeWeaponPixels &&
                countColor(spikeColor) > 0 && countColor(spikeColor) < largeSpikePixels,
            "both icon silhouettes shrink with their requested widths");
    input.boxes[1].color =
        (input.boxes[1].color & ~TU104_BOX_STREAM_ICON_ID_MASK) | TU104_ICON_COUNT;
    require(!painter.render(input), "invalid icon ID is rejected");

    auto scaled = frame(width, height);
    scaled.count = 1;
    scaled.boxes[0] = {10, 5, 0, 40,
                       (0xC00FFFFFU & ~TU104_BOX_STREAM_ICON_ID_MASK) |
                           TU104_ICON_VANDAL};
    require(tu104_scale_frame(width * 2, height * 2, &scaled),
            "scaled icon record remains valid");
    require(scaled.boxes[0].x == 20 && scaled.boxes[0].y == 10 &&
                scaled.boxes[0].height == 80,
            "icon width scales with the box reference viewport");
}

void testColorConversion() {
    require(tu104_plane_detail::argb8(0) == 0, "transparent black conversion");
    require(tu104_plane_detail::argb8(0xffffffff) == 0xffffffff, "opaque white conversion");
    require(tu104_plane_detail::argb8(0xc00003ff) == 0xff0000ff, "opaque blue conversion");
    require(tu104_plane_detail::argb1555(0) == 0, "transparent 1555 conversion");
    require(tu104_plane_detail::argb1555(0xffffffff) == 0xffff, "opaque white 1555 conversion");
    require(tu104_plane_detail::argb1555(0xc00fffff) == 0x83ff, "opaque aqua 1555 conversion");
    require(tu104_plane_detail::indexed8(0) == 0, "transparent indexed conversion");
    require(tu104_plane_detail::indexed8(0xc0000000) == 1,
            "opaque black avoids the transparent palette key");
    require(tu104_plane_detail::indexed8(0xffffffff) == 0xff, "opaque white indexed conversion");
    require(tu104_plane_detail::indexed8(0xc00fffff) == 0x1f, "opaque aqua indexed conversion");
    const auto lut = tu104_plane_detail::compensatedIdentity8Lut();
    const auto lut16 = [&lut](std::size_t offset) {
        std::uint16_t value{};
        std::memcpy(&value, lut.data() + offset, sizeof(value));
        return value;
    };
    require(lut.size() == 0x828 && lut16(4 * 8) == 0, "identity LUT begins at black");
    require(lut16((4 + 128) * 8) != 0, "identity LUT preserves intermediate values");
    require(lut16((4 + 255) * 8) > 0x3c00 && lut16((4 + 255) * 8 + 2) == lut16((4 + 255) * 8) &&
                lut16((4 + 255) * 8 + 4) == lut16((4 + 255) * 8),
            "identity LUT compensates two-tap scaling equally across RGB");
}

void testLegacyPciSurfaceGeometry() {
    constexpr std::uint64_t page = 4096;
    constexpr std::uint64_t pitch = (1920U * 4U + 63U) & ~63U;
    constexpr std::uint64_t visible = pitch * 1080U;
    constexpr std::uint64_t mapped = (visible + page - 1) & ~(page - 1);
    require(pitch == 7680 && visible == 0x7e9000 && mapped == visible,
            "full-HD iommufd surface geometry");
    const auto descriptor = tu104_plane_detail::pciDescriptor(0xc0000000ULL, mapped);
    std::uint32_t flags{};
    std::memcpy(&flags, descriptor.data(), sizeof(flags));
    require(flags == 6, "host surface uses a coherent PCI descriptor");
}

std::uint32_t messageWord(const std::vector<std::uint8_t> &message, std::size_t offset) {
    std::uint32_t value{};
    require(offset + sizeof(value) <= message.size(), "message word is in range");
    std::memcpy(&value, message.data() + offset, sizeof(value));
    return value;
}

std::uint64_t messageQword(const std::vector<std::uint8_t> &message, std::size_t offset) {
    std::uint64_t value{};
    require(offset + sizeof(value) <= message.size(), "message qword is in range");
    std::memcpy(&value, message.data() + offset, sizeof(value));
    return value;
}

void testGspQueueAndAllocationMessages() {
    const tu104_plane_detail::GspQueueHeader valid{0, 0x40000, 0x1000, 63, 62, 1, 0x20, 0x1000};
    require(tu104_plane_detail::validGspQueueHeader(valid), "published GSP queue geometry");
    auto invalid = valid;
    invalid.messageCount = 64;
    require(!tu104_plane_detail::validGspQueueHeader(invalid),
            "nonmatching GSP queue geometry rejected");
    require(tu104_plane_detail::nextGspQueuePointer(0) == 1 &&
                tu104_plane_detail::nextGspQueuePointer(62) == 0,
            "GSP queue pointer wraps at 63 elements");

    constexpr std::uint32_t client = 0xc1d00100;
    constexpr std::uint32_t device = 0xcaf00001;
    constexpr std::uint32_t memory = 0xcaf00002;
    const auto root = tu104_plane_detail::gspAllocRootMessage(client, 7);
    require(root.size() == 0x8c && messageWord(root, 4) == 0x43505256 &&
                messageWord(root, 0x0c) == 2 && messageWord(root, 0x18) == 7 &&
                messageWord(root, 0x20) == client && messageWord(root, 0x24) == 0xffffffff &&
                messageWord(root, 0x28) == 0,
            "isolated GSP root request");
    const auto gpu = tu104_plane_detail::gspAllocDeviceMessage(client, device, 8);
    require(gpu.size() == 0x60 && messageWord(gpu, 0x0c) == 32 &&
                messageWord(gpu, 0x20) == client && messageWord(gpu, 0x24) == device &&
                messageWord(gpu, 0x28) == 0x80,
            "isolated GSP device request");
    auto allocation = tu104_plane_detail::gspAllocLocalMemoryMessage(
        client, device, memory, 9, 1920, 1080, 7680, 8 * 1024 * 1024);
    require(allocation.size() == 0xc0 && messageWord(allocation, 0x0c) == 103 &&
                messageWord(allocation, 0x2c) == 0x40 && messageWord(allocation, 0x34) == 128 &&
                messageWord(allocation, 0x40) == 0xdeaf0006 &&
                messageWord(allocation, 0x58) == 0x10000000 &&
                messageQword(allocation, 0x80) == 8 * 1024 * 1024ULL &&
                messageQword(allocation, 0x88) == 0x200000,
            "8 MiB contiguous pitch allocation request");

    // Turn the request into the successful response GSP-RM sends back.
    std::uint32_t ok = 0;
    std::memcpy(allocation.data() + 0x10, &ok, sizeof(ok));
    std::memcpy(allocation.data() + 0x30, &ok, sizeof(ok));
    constexpr std::uint64_t offset = 0x1e0000000ULL;
    constexpr std::uint64_t limit = offset + 8 * 1024 * 1024ULL - 1;
    std::memcpy(allocation.data() + 0x90, &offset, sizeof(offset));
    std::memcpy(allocation.data() + 0x98, &limit, sizeof(limit));
    const auto parsed =
        tu104_plane_detail::parseGspLocalMemoryResponse(allocation, client, device, memory);
    require(parsed.offset == offset && parsed.limit == limit && parsed.size == 8 * 1024 * 1024ULL &&
                parsed.pitch == 7680,
            "GSP local-memory response geometry");

    std::array<std::uint8_t, 0x1000> element{};
    std::memcpy(element.data() + 0x10, allocation.data(), allocation.size());
    const std::size_t checksumBytes = (0x10 + allocation.size() + 7) & ~std::size_t{7};
    const auto checksum = tu104_plane_detail::gspMessageChecksum(element.data(), checksumBytes);
    std::memcpy(element.data() + 8, &checksum, sizeof(checksum));
    require(tu104_plane_detail::gspMessageChecksum(element.data(), checksumBytes) == 0,
            "GSP queue checksum balances to zero");

    const auto free = tu104_plane_detail::gspFreeMessage(client, client, 10);
    require(free.size() == 0x30 && messageWord(free, 0x0c) == 10 &&
                messageWord(free, 0x20) == client && messageWord(free, 0x28) == client,
            "recursive GSP root free request");
}

} // namespace

int main() {
    try {
        testRingNoWrap();
        testRingWrap();
        testRingBoundaryAndValidation();
        testRingPathsExhaustively();
        testMethodHeader();
        testMethodBatches();
        testCompositionDepthSelection();
        testAutomaticHeadSelection();
        testPersistentGpuProfiles();
        testAllocatorSurfaceRangeSelection();
        testAllocatorLayoutStructuralDiscovery();
        testPciDescriptor();
        testPainterBoxMemoAndClear();
        testPainterScaleLineAndReject();
        testBlockLinearPainter();
        testBlockLinear16Painter();
        testPainterCurrentProtocolFeatures();
        testPainterUiCompositionAndPixelDiff();
        testPainterCachedMenuLayer();
        testPainterCachedMenuMatchesComposedFrames();
        testPainterFullResolutionStrokeWidths();
        testPainterWeaponAndSpikeIcons();
        testColorConversion();
        testLegacyPciSurfaceGeometry();
        testGspQueueAndAllocationMessages();
        std::cout << "tu104 persistent-plane host tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "test failure: " << error.what() << '\n';
        return 1;
    }
}
