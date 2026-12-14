#pragma once

#include "box_stream_protocol.h"
#include "frame_raster.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace Vancar::Ui {
class UiDrawList;
}

namespace tu104_plane_detail {

constexpr std::size_t GspQueueBytes = 0x40000;
constexpr std::size_t GspQueueElementBytes = 0x1000;
constexpr std::size_t GspQueueElementCount = 63;
constexpr std::size_t GspQueueHeaderBytes = 0x1000;

struct GspQueueHeader {
    std::uint32_t version{};
    std::uint32_t size{};
    std::uint32_t messageSize{};
    std::uint32_t messageCount{};
    std::uint32_t writePointer{};
    std::uint32_t flags{};
    std::uint32_t receiveHeaderOffset{};
    std::uint32_t entryOffset{};
};

struct GspMemoryAllocation {
    std::uint64_t size{};
    std::uint64_t alignment{};
    std::uint64_t offset{};
    std::uint64_t limit{};
    std::int32_t pitch{};
};

bool validGspQueueHeader(const GspQueueHeader &header);
std::uint32_t nextGspQueuePointer(std::uint32_t pointer);
std::uint32_t gspMessageChecksum(const std::uint8_t *message, std::size_t length);
std::vector<std::uint8_t> gspAllocRootMessage(std::uint32_t client, std::uint32_t rpcSequence);
std::vector<std::uint8_t> gspAllocDeviceMessage(std::uint32_t client, std::uint32_t device,
                                                std::uint32_t rpcSequence);
std::vector<std::uint8_t> gspAllocLocalMemoryMessage(std::uint32_t client, std::uint32_t device,
                                                     std::uint32_t memory,
                                                     std::uint32_t rpcSequence, unsigned width,
                                                     unsigned height, unsigned pitch,
                                                     std::uint64_t size);
std::vector<std::uint8_t> gspFreeMessage(std::uint32_t client, std::uint32_t object,
                                         std::uint32_t rpcSequence);
GspMemoryAllocation parseGspLocalMemoryResponse(const std::vector<std::uint8_t> &message,
                                                std::uint32_t client, std::uint32_t device,
                                                std::uint32_t memory);

constexpr std::size_t RingBytes = 0x1000;
constexpr std::size_t IndexedLutEntries = 4 + 257;
constexpr std::size_t IndexedLutBytes = IndexedLutEntries * 8;

// Keep the generation-dependent display facts explicit so a newer GPU cannot
// silently inherit a TU104-only register or class assumption.
struct PersistentGpuProfile {
    const char *name;
    std::uint32_t chipset;
    std::uint32_t coreClass;
    std::uint32_t windowClass;
    std::uint32_t capabilitiesClass;
    unsigned windowCount;
    unsigned headCount;
    unsigned sorCount;
    bool zeroBar1LimitUsesAperture;
    bool c67WindowAbi;
    bool experimental;
    std::uint64_t backingAllocationBytes;
    std::uint32_t blockLinearVramFlags;
};

struct AllocatorFreeBlock {
    std::uint64_t node{};
    std::uint64_t begin{};
    std::uint64_t end{};
};

struct AllocatorSurfaceRange {
    std::uint64_t node{};
    std::uint64_t blockBegin{};
    std::uint64_t blockEnd{};
    std::uint64_t base{};
    std::uint64_t length{};
};

using AllocatorReadCallback =
    std::function<std::optional<std::vector<std::uint8_t>>(std::uint64_t, std::size_t)>;

// Discovered from the live RM heap rather than tied to one nvlddmkm build.
// The two free-link offsets are direction-neutral: either direction walks the
// same reciprocal circular list.
struct AllocatorHeapLayout {
    std::uint64_t total{}, freeRoot{};
    std::size_t totalOffset{}, freeCounterOffset{};
    std::size_t blockOwnerOffset{}, blockBeginOffset{}, blockEndOffset{};
    std::size_t blockFreeLinkAOffset{}, blockFreeLinkBOffset{};
};

struct AllocatorHeapSnapshot {
    AllocatorHeapLayout layout;
    std::vector<AllocatorFreeBlock> freeBlocks;
};

const PersistentGpuProfile *persistentGpuProfile(std::uint32_t chipset);
std::uint64_t decodeBar1InstanceSize(std::uint64_t encodedLimit, std::uint64_t apertureBytes,
                                     bool zeroLimitUsesAperture);
std::size_t sparseBar1PageCount(std::uint64_t address, std::uint64_t length,
                                std::uint64_t pageBytes);
std::optional<AllocatorSurfaceRange>
chooseAllocatorSurfaceRange(const std::vector<AllocatorFreeBlock> &blocks, std::uint64_t length,
                            std::uint64_t alignment, std::uint64_t guardBytes);
std::optional<AllocatorFreeBlock>
allocatorFreeBlockCoveringRange(const std::vector<AllocatorFreeBlock> &blocks, std::uint64_t base,
                                std::uint64_t length);
AllocatorHeapSnapshot inferAllocatorHeapLayout(const std::vector<std::uint8_t> &heap,
                                               const AllocatorReadCallback &read);
std::vector<AllocatorFreeBlock> readAllocatorFreeBlocks(const std::vector<std::uint8_t> &heap,
                                                        const AllocatorHeapLayout &layout,
                                                        const AllocatorReadCallback &read);
AllocatorHeapSnapshot rediscoverAllocatorFreeBlocks(const std::vector<std::uint8_t> &heap,
                                                    const AllocatorHeapLayout &layout,
                                                    const AllocatorReadCallback &read);
bool precompScalerPresent(std::uint32_t capabilityA);
std::vector<unsigned> windowSelectionOrder(const std::vector<bool> &scalerCapable,
                                           bool exactSizeSurface,
                                           std::uint32_t availableMask = 0xffffffffU);

// Methods whose state is replaced while borrowing an idle C57E window.  This
// includes all surface inputs and the complete Turing FMT/ILUT/CSC pipeline.
// Keeping the list explicit prevents a restore batch from touching reserved
// method holes.
inline constexpr std::uint16_t WindowStateMethodOffsets[] = {
    0x224, 0x228, 0x22c, 0x230, 0x234, 0x238, 0x240, 0x244, 0x248, 0x24c, 0x250, 0x254, 0x260,
    0x264, 0x268, 0x26c, 0x270, 0x274, 0x290, 0x294, 0x298, 0x2a4, 0x2a8, 0x2ec, 0x2f0, 0x2f4,
    0x2f8, 0x2fc, 0x300, 0x304, 0x308, 0x400, 0x404, 0x408, 0x40c, 0x410, 0x414, 0x418, 0x41c,
    0x420, 0x424, 0x428, 0x42c, 0x440, 0x444, 0x448, 0x45c, 0x460, 0x464, 0x468, 0x46c, 0x470,
    0x474, 0x478, 0x47c, 0x480, 0x484, 0x488, 0x48c, 0x4a0, 0x4bc, 0x4c0, 0x4c4, 0x4c8, 0x4cc,
    0x4d0, 0x4d4, 0x4d8, 0x4dc, 0x4e0, 0x4e4, 0x4e8, 0x4ec, 0x500, 0x508, 0x50c, 0x510, 0x514,
    0x518, 0x51c, 0x528, 0x52c, 0x53c, 0x540, 0x544, 0x548, 0x54c, 0x550, 0x554, 0x558, 0x55c,
    0x560, 0x564, 0x568, 0x56c, 0x580, 0x59c, 0x5a0, 0x5a4, 0x5a8, 0x5ac, 0x5b0, 0x5b4, 0x5b8,
    0x5bc, 0x5c0, 0x5c4, 0x5c8, 0x5cc, 0x5d0,
};
inline constexpr std::size_t WindowStateMethodCount =
    sizeof(WindowStateMethodOffsets) / sizeof(WindowStateMethodOffsets[0]);
using WindowMethodState = std::array<std::uint32_t, WindowStateMethodCount>;

struct CoreWindowState {
    unsigned owner{};
    std::uint32_t formatBounds{};
    std::uint32_t rotatedFormatBounds{};
    std::uint32_t maxInputScaleFactor{};
    std::uint32_t usageBounds{};
};

struct HeadTiming {
    unsigned head{};
    unsigned width{}, height{};
    std::uint64_t pixelClock{}, rasterPixels{};
};

bool sameCoreWindowState(const CoreWindowState &left, const CoreWindowState &right);
std::uint32_t methodHeader(std::uint32_t method, std::uint32_t count);
std::vector<std::uint32_t> coreWindowStateBatch(unsigned window, const CoreWindowState &state);
std::vector<std::uint32_t> coreWindowStateAndCommitBatch(unsigned window,
                                                         const CoreWindowState &state);
std::vector<std::uint32_t> coreCommitBatch(std::uint32_t windowInterlocks);
unsigned chooseOverlayDepth(unsigned mainDepth, const std::vector<unsigned> &occupiedDepths);
unsigned chooseAutomaticHead(const std::vector<HeadTiming> &candidates);
std::uint32_t windowMethodValue(const WindowMethodState &state, std::uint16_t method);
void setWindowMethodValue(WindowMethodState &state, std::uint16_t method, std::uint32_t value);
std::vector<std::uint32_t> windowStateBatch(const WindowMethodState &state);
std::vector<std::uint32_t> windowEnableBatch(unsigned width, unsigned height, unsigned pitch,
                                             std::uint32_t handle, unsigned compositionDepth,
                                             const WindowMethodState &templateState,
                                             std::uint32_t storage = 0x10, unsigned outputWidth = 0,
                                             unsigned outputHeight = 0, std::uint32_t offset = 0,
                                             bool interlockWimm = false,
                                             std::uint32_t format = 0xcf);
std::vector<std::uint32_t> windowSetupBatch(unsigned width, unsigned height, unsigned pitch,
                                            std::uint32_t handle, unsigned compositionDepth,
                                            const WindowMethodState &templateState,
                                            std::uint32_t storage = 0x10, unsigned outputWidth = 0,
                                            unsigned outputHeight = 0, std::uint32_t offset = 0,
                                            std::uint32_t format = 0xcf);
std::vector<std::uint32_t> windowCommitBatch(bool interlockWimm, bool interlockCore = false);
std::vector<std::uint32_t> windowDisableBatch();
std::vector<std::uint32_t> wimmPointBatch(unsigned x, unsigned y);
std::array<std::uint8_t, 24> pciDescriptor(std::uint64_t iova, std::uint64_t length,
                                           bool blockLinear = false);

// Prepare the two producer-neutral phases used by the live ring injector.
// The caller advances PUT and waits for GET after each operation, then restores
// the saved page only after GET has returned to the original producer offset.
std::uint32_t installBatch(std::uint8_t *ring, std::uint32_t original,
                           const std::vector<std::uint32_t> &commands);
void installReturnPath(std::uint8_t *ring, std::uint32_t original, std::uint32_t batchEnd);

std::uint32_t argb8(std::uint32_t a2r10g10b10);
std::uint16_t argb1555(std::uint32_t a2r10g10b10);
std::uint8_t indexed8(std::uint32_t a2r10g10b10);
std::array<std::uint8_t, IndexedLutBytes> compensatedIdentity8Lut();
std::size_t blockLinearSurfaceBytes(unsigned pitchBytes, unsigned height, unsigned log2GobsY);
std::size_t blockLinearOffset(unsigned x, unsigned y, unsigned pitchBytes, unsigned log2GobsY,
                              unsigned bytesPerPixel = 4);

struct PlanePaintTiming {
    bool changed{};
    bool menuRebuilt{};
    std::uint64_t writeCount{};
    std::uint64_t buildNanoseconds{};
    std::uint64_t drawNanoseconds{};
};

class PlanePainter {
  public:
    PlanePainter(volatile std::uint32_t *pixels, unsigned width, unsigned height, unsigned pitch,
                 int blockLinearLog2GobsY = -1, unsigned bytesPerPixel = 4,
                 unsigned outputWidth = 0, unsigned outputHeight = 0);
    bool render(tu104_box_frame frame, const Vancar::Ui::UiDrawList *ui = nullptr, PlanePaintTiming *timing = nullptr, const Vancar::Ui::UiDrawList *menuUi = nullptr);
    bool render(tu104_box_frame frame, PlanePaintTiming *timing) {
        return render(frame, nullptr, timing);
    }
    void clear();

  private:
    bool scale(tu104_box_frame &frame) const;
    void pixel(int x, int y, std::uint32_t color);
    void menuPixel(int x, int y, std::uint32_t color);
    static bool emitPixel(void *context, unsigned x, unsigned y, std::uint32_t color,
                          std::uint8_t priority);
    static void emitUiPixel(void *context, int x, int y, std::uint32_t color);
    static void emitMenuPixel(void *context, int x, int y, std::uint32_t color);

    void store(std::size_t offset, std::uint32_t color);
    std::uint32_t encode(std::uint32_t color) const;

    volatile std::uint8_t *bytes_{};
    unsigned width_{}, height_{}, stride_{}, bytesPerPixel_{};
    tu104_raster_metrics metrics_{};
    std::vector<std::size_t> offsets_;
    std::vector<std::uint8_t> painted_;
    std::vector<std::uint32_t> colors_;
    std::vector<std::size_t> touched_;
    std::vector<std::uint8_t> nextPainted_;
    std::vector<std::uint32_t> nextColors_;
    std::vector<std::size_t> nextTouched_;
    std::vector<std::uint8_t> menuPainted_;
    std::vector<std::uint32_t> menuColors_;
    std::vector<std::size_t> menuTouched_;
    std::vector<std::uint8_t> nextMenuPainted_;
    std::vector<std::uint32_t> nextMenuColors_;
    std::vector<std::size_t> nextMenuTouched_;
    tu104_box_frame last_{};
    const Vancar::Ui::UiDrawList *lastUi_{};
    std::uint64_t lastUiRevision_{};
    const Vancar::Ui::UiDrawList *lastMenuUi_{};
    std::uint64_t lastMenuRevision_{};
    bool haveMenuCache_{};
    bool haveLast_{};
};

} // namespace tu104_plane_detail
