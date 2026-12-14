#include "Tu104PersistentPlaneLogic.hpp"

#include "ui/UiDrawList.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>

namespace tu104_plane_detail {

namespace {

template <typename T>
void appendValue(std::vector<std::uint8_t> &bytes, std::size_t offset, T value) {
    if (offset + sizeof(value) > bytes.size())
        throw std::runtime_error("GSP message field is outside its buffer");
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

template <typename T> T messageValue(const std::vector<std::uint8_t> &bytes, std::size_t offset) {
    if (offset + sizeof(T) > bytes.size())
        throw std::runtime_error("GSP response field is outside its buffer");
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

std::vector<std::uint8_t> gspRpcMessage(std::uint32_t function, std::size_t payloadBytes,
                                        std::uint32_t rpcSequence) {
    constexpr std::size_t HeaderBytes = 0x20;
    if (payloadBytes > GspQueueElementBytes - 0x10 - HeaderBytes)
        throw std::runtime_error("GSP RPC payload exceeds one queue element");
    std::vector<std::uint8_t> bytes(HeaderBytes + payloadBytes);
    appendValue(bytes, 0x00, std::uint32_t{0x03000000});
    appendValue(bytes, 0x04, std::uint32_t{0x43505256});
    appendValue(bytes, 0x08, static_cast<std::uint32_t>(bytes.size()));
    appendValue(bytes, 0x0c, function);
    appendValue(bytes, 0x10, std::uint32_t{0xffffffff});
    appendValue(bytes, 0x14, std::uint32_t{0xffffffff});
    appendValue(bytes, 0x18, rpcSequence);
    return bytes;
}

void requireRpcResponse(const std::vector<std::uint8_t> &message, std::uint32_t function) {
    if (message.size() < 0x20 || messageValue<std::uint32_t>(message, 0) != 0x03000000 ||
        messageValue<std::uint32_t>(message, 4) != 0x43505256 ||
        messageValue<std::uint32_t>(message, 8) != message.size() ||
        messageValue<std::uint32_t>(message, 0x0c) != function)
        throw std::runtime_error("invalid GSP RPC response header");
    const auto result = messageValue<std::uint32_t>(message, 0x10);
    if (result != 0)
        throw std::runtime_error("GSP RPC failed with status " + std::to_string(result));
}

// GA10x is provisionally matched to NVIDIA's published C67D core, C67E
// window, and C673 capability classes. AD104 uses C77D/C67E/C773. The C67E
// methods used by this backend share the C57E offsets and encodings. Scaler
// availability is read from each live capability register instead of being
// assumed from TU104's window pattern.
constexpr PersistentGpuProfile Profiles[] = {
    {
        "turing-tu104-c57",
        0x164,
        0xc57d,
        0xc57e,
        0xc573,
        8,
        4,
        4,
        false,
        false,
        false,
        512 * 1024,
        0x00100005,
    },
    {
        "ampere-ga102-c67-experimental",
        0x172,
        0xc67d,
        0xc67e,
        0xc673,
        8,
        4,
        4,
        false,
        true,
        true,
        512 * 1024,
        0x00100005,
    },
    {
        "ampere-ga103-c67-experimental",
        0x173,
        0xc67d,
        0xc67e,
        0xc673,
        8,
        4,
        4,
        false,
        true,
        true,
        512 * 1024,
        0x00100005,
    },
    {
        "ampere-ga104-c67-experimental",
        0x174,
        0xc67d,
        0xc67e,
        0xc673,
        8,
        4,
        4,
        false,
        true,
        true,
        512 * 1024,
        0x00100005,
    },
    {
        "ampere-ga106-c67-experimental",
        0x176,
        0xc67d,
        0xc67e,
        0xc673,
        8,
        4,
        4,
        false,
        true,
        true,
        512 * 1024,
        0x00100005,
    },
    {
        "ampere-ga107-c67-experimental",
        0x177,
        0xc67d,
        0xc67e,
        0xc673,
        8,
        4,
        4,
        false,
        true,
        true,
        512 * 1024,
        0x00100005,
    },
    {
        "ada-ad104-c77-c67-experimental",
        0x194,
        0xc77d,
        0xc67e,
        0xc773,
        8,
        4,
        4,
        true,
        true,
        true,
        512 * 1024,
        0x00100005,
    },
};

}

bool validGspQueueHeader(const GspQueueHeader &header) {
    return header.version == 0 && header.size == GspQueueBytes &&
           header.messageSize == GspQueueElementBytes &&
           header.messageCount == GspQueueElementCount &&
           header.writePointer < GspQueueElementCount && header.flags == 1 &&
           header.receiveHeaderOffset == 0x20 && header.entryOffset == GspQueueHeaderBytes;
}

std::uint32_t nextGspQueuePointer(std::uint32_t pointer) {
    if (pointer >= GspQueueElementCount)
        throw std::runtime_error("invalid GSP queue pointer");
    return pointer + 1 == GspQueueElementCount ? 0 : pointer + 1;
}

std::uint32_t gspMessageChecksum(const std::uint8_t *message, std::size_t length) {
    if (!message || !length || length > GspQueueElementBytes || (length & 7))
        throw std::runtime_error("invalid GSP checksum range");
    std::uint64_t checksum{};
    for (std::size_t offset = 0; offset < length; offset += 8) {
        std::uint64_t value{};
        std::memcpy(&value, message + offset, sizeof(value));
        checksum ^= value;
    }
    return static_cast<std::uint32_t>(checksum) ^ static_cast<std::uint32_t>(checksum >> 32);
}

std::vector<std::uint8_t> gspAllocRootMessage(std::uint32_t client, std::uint32_t rpcSequence) {
    auto message = gspRpcMessage(2, 108, rpcSequence);
    appendValue(message, 0x20, client);
    // Match a kernel RM client: KERNEL_PID and an empty processName. No guest
    // user-mode process owns or participates in this allocation.
    appendValue(message, 0x24, std::uint32_t{0xffffffff});
    return message;
}

std::vector<std::uint8_t> gspAllocDeviceMessage(std::uint32_t client, std::uint32_t device,
                                                std::uint32_t rpcSequence) {
    // rpc_alloc_share_device_v03_00: three u32 fields, four bytes of ABI
    // alignment, followed by NV_DEVICE_ALLOCATION_PARAMETERS_v03_00.
    auto message = gspRpcMessage(32, 64, rpcSequence);
    appendValue(message, 0x20, client);
    appendValue(message, 0x24, device);
    appendValue(message, 0x28, std::uint32_t{0x80});
    return message;
}

std::vector<std::uint8_t> gspAllocLocalMemoryMessage(std::uint32_t client, std::uint32_t device,
                                                     std::uint32_t memory,
                                                     std::uint32_t rpcSequence, unsigned width,
                                                     unsigned height, unsigned pitch,
                                                     std::uint64_t size) {
    constexpr std::size_t RpcAllocationBytes = 32;
    constexpr std::size_t MemoryParametersBytes = 128;
    if (!client || !device || !memory || !width || !height || !pitch || !size || (pitch & 63) ||
        (size & 0xffff))
        throw std::runtime_error("invalid local VRAM allocation request");
    auto message = gspRpcMessage(103, RpcAllocationBytes + MemoryParametersBytes, rpcSequence);
    appendValue(message, 0x20, client);
    appendValue(message, 0x24, device);
    appendValue(message, 0x28, memory);
    appendValue(message, 0x2c, std::uint32_t{0x40});
    appendValue(message, 0x34, std::uint32_t{MemoryParametersBytes});

    constexpr std::size_t Params = 0x40;
    appendValue(message, Params + 0x00, std::uint32_t{0xdeaf0006});
    appendValue(message, Params + 0x04, std::uint32_t{0});
    appendValue(message, Params + 0x08, std::uint32_t{0x100});
    appendValue(message, Params + 0x0c, static_cast<std::uint32_t>(width));
    appendValue(message, Params + 0x10, static_cast<std::uint32_t>(height));
    appendValue(message, Params + 0x14, static_cast<std::int32_t>(pitch));
    // VIDMEM, uncached, pitch, contiguous, default page size, no compression.
    appendValue(message, Params + 0x18, std::uint32_t{0x10000000});
    appendValue(message, Params + 0x40, size);
    appendValue(message, Params + 0x48, std::uint64_t{0x200000});
    return message;
}

std::vector<std::uint8_t> gspFreeMessage(std::uint32_t client, std::uint32_t object,
                                         std::uint32_t rpcSequence) {
    if (!client || !object)
        throw std::runtime_error("invalid GSP free request");
    auto message = gspRpcMessage(10, 16, rpcSequence);
    appendValue(message, 0x20, client);
    appendValue(message, 0x28, object);
    return message;
}

GspMemoryAllocation parseGspLocalMemoryResponse(const std::vector<std::uint8_t> &message,
                                                std::uint32_t client, std::uint32_t device,
                                                std::uint32_t memory) {
    requireRpcResponse(message, 103);
    if (message.size() < 0xc0 || messageValue<std::uint32_t>(message, 0x20) != client ||
        messageValue<std::uint32_t>(message, 0x24) != device ||
        messageValue<std::uint32_t>(message, 0x28) != memory ||
        messageValue<std::uint32_t>(message, 0x2c) != 0x40 ||
        messageValue<std::uint32_t>(message, 0x30) != 0 ||
        messageValue<std::uint32_t>(message, 0x34) != 128)
        throw std::runtime_error("invalid local VRAM allocation response");
    constexpr std::size_t Params = 0x40;
    GspMemoryAllocation result;
    result.pitch = messageValue<std::int32_t>(message, Params + 0x14);
    result.size = messageValue<std::uint64_t>(message, Params + 0x40);
    result.alignment = messageValue<std::uint64_t>(message, Params + 0x48);
    result.offset = messageValue<std::uint64_t>(message, Params + 0x50);
    result.limit = messageValue<std::uint64_t>(message, Params + 0x58);
    if (!result.size || !result.offset || result.limit < result.offset ||
        result.limit - result.offset + 1 < result.size || result.pitch <= 0)
        throw std::runtime_error("GSP returned invalid local VRAM geometry");
    return result;
}

const PersistentGpuProfile *persistentGpuProfile(std::uint32_t chipset) {
    const auto found =
        std::find_if(std::begin(Profiles), std::end(Profiles),
                     [chipset](const auto &profile) { return profile.chipset == chipset; });
    return found == std::end(Profiles) ? nullptr : &*found;
}

std::uint64_t decodeBar1InstanceSize(std::uint64_t encodedLimit, std::uint64_t apertureBytes,
                                     bool zeroLimitUsesAperture) {
    if (!apertureBytes)
        throw std::runtime_error("invalid BAR1 aperture size");
    if (encodedLimit == 0 && zeroLimitUsesAperture)
        return apertureBytes;
    if (encodedLimit == std::numeric_limits<std::uint64_t>::max())
        throw std::runtime_error("invalid BAR1 instance limit");
    return encodedLimit + 1;
}

std::size_t sparseBar1PageCount(std::uint64_t address, std::uint64_t length,
                                std::uint64_t pageBytes) {
    if (!length || !pageBytes || (pageBytes & (pageBytes - 1)))
        throw std::runtime_error("invalid sparse BAR1 mapping geometry");
    const auto inPage = address & (pageBytes - 1);
    if (length > std::numeric_limits<std::uint64_t>::max() - inPage - (pageBytes - 1))
        throw std::runtime_error("sparse BAR1 mapping geometry overflow");
    return static_cast<std::size_t>((inPage + length + pageBytes - 1) / pageBytes);
}

std::optional<AllocatorSurfaceRange>
chooseAllocatorSurfaceRange(const std::vector<AllocatorFreeBlock> &blocks, std::uint64_t length,
                            std::uint64_t alignment, std::uint64_t guardBytes) {
    if (!length || !alignment || (alignment & (alignment - 1)))
        return std::nullopt;
    const AllocatorFreeBlock *best = nullptr;
    for (const auto &block : blocks) {
        if (!block.node || block.end < block.begin)
            continue;
        const auto size = block.end - block.begin + 1;
        if (!best || size > best->end - best->begin + 1)
            best = &block;
    }
    if (!best || best->begin > std::numeric_limits<std::uint64_t>::max() - guardBytes)
        return std::nullopt;
    const auto guarded = best->begin + guardBytes;
    if (guarded > std::numeric_limits<std::uint64_t>::max() - (alignment - 1))
        return std::nullopt;
    const auto base = (guarded + alignment - 1) & ~(alignment - 1);
    if (base > best->end || length - 1 > best->end - base)
        return std::nullopt;
    const auto rangeEnd = base + length - 1;
    if (guardBytes > best->end - rangeEnd)
        return std::nullopt;
    return AllocatorSurfaceRange{best->node, best->begin, best->end, base, length};
}

std::optional<AllocatorFreeBlock>
allocatorFreeBlockCoveringRange(const std::vector<AllocatorFreeBlock> &blocks, std::uint64_t base,
                                std::uint64_t length) {
    if (!length || base > std::numeric_limits<std::uint64_t>::max() - (length - 1))
        return std::nullopt;
    const auto end = base + length - 1;
    const auto found = std::find_if(blocks.begin(), blocks.end(), [&](const auto &block) {
        return block.node && block.end >= block.begin && block.begin <= base && block.end >= end;
    });
    return found == blocks.end() ? std::nullopt : std::optional<AllocatorFreeBlock>(*found);
}

namespace {

constexpr std::size_t AllocatorBlockProbeBytes = 0x400;
constexpr std::uint64_t MinimumFramebufferHeapBytes = 0x10000000ULL;
constexpr std::uint64_t MaximumFramebufferHeapBytes = 0x10000000000ULL;

template <typename T> T allocatorValue(const std::vector<std::uint8_t> &bytes, std::size_t offset) {
    if (offset > bytes.size() || sizeof(T) > bytes.size() - offset)
        throw std::runtime_error("allocator structure field is outside its probe");
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

bool allocatorKernelPointer(std::uint64_t value) {
    return value >= 0xffff800000000000ULL;
}

class AllocatorBlockCache {
  public:
    explicit AllocatorBlockCache(const AllocatorReadCallback &read) : read_(read) {}

    const std::vector<std::uint8_t> *get(std::uint64_t address) {
        const auto existing = blocks_.find(address);
        if (existing != blocks_.end())
            return &existing->second;
        try {
            const auto bytes = read_(address, AllocatorBlockProbeBytes);
            if (!bytes || bytes->size() < AllocatorBlockProbeBytes)
                return nullptr;
            return &blocks_.emplace(address, *bytes).first->second;
        } catch (const std::exception &) {
            return nullptr;
        }
    }

  private:
    const AllocatorReadCallback &read_;
    std::map<std::uint64_t, std::vector<std::uint8_t>> blocks_;
};

struct AllocatorMainNode {
    std::uint64_t address{}, begin{}, end{};
};

struct AllocatorMainTopology {
    std::size_t beginOffset{}, endOffset{}, linkAOffset{}, linkBOffset{};
    std::vector<AllocatorMainNode> nodes;
};

std::optional<AllocatorMainTopology>
walkAllocatorMainList(AllocatorBlockCache &cache, std::uint64_t root, std::uint64_t total,
                      std::size_t beginOffset, std::size_t endOffset, std::size_t linkAOffset,
                      std::size_t linkBOffset) {
    AllocatorMainTopology result{beginOffset, endOffset, linkAOffset, linkBOffset, {}};
    std::set<std::uint64_t> visited;
    std::uint64_t current = root, previous{};
    for (unsigned count = 0; count < 16384; ++count) {
        if (!allocatorKernelPointer(current) || !visited.insert(current).second)
            return std::nullopt;
        const auto *block = cache.get(current);
        if (!block)
            return std::nullopt;
        const auto begin = allocatorValue<std::uint64_t>(*block, beginOffset);
        const auto end = allocatorValue<std::uint64_t>(*block, endOffset);
        const auto previousAddress = allocatorValue<std::uint64_t>(*block, linkAOffset);
        const auto nextAddress = allocatorValue<std::uint64_t>(*block, linkBOffset);
        if (end < begin || end >= total || (begin & 0xfff) || ((end + 1) & 0xfff) ||
            !allocatorKernelPointer(previousAddress) || !allocatorKernelPointer(nextAddress) ||
            (previous && previousAddress != previous))
            return std::nullopt;
        result.nodes.push_back({current, begin, end});
        previous = current;
        current = nextAddress;
        if (current == root) {
            const auto *first = cache.get(root);
            if (!first || allocatorValue<std::uint64_t>(*first, linkAOffset) != previous)
                return std::nullopt;
            break;
        }
    }
    if (result.nodes.empty() || current != root)
        return std::nullopt;
    auto ordered = result.nodes;
    std::sort(ordered.begin(), ordered.end(), [](const auto &left, const auto &right) {
        return std::tie(left.begin, left.end, left.address) <
               std::tie(right.begin, right.end, right.address);
    });
    if (ordered.front().begin != 0 || ordered.back().end != total - 1)
        return std::nullopt;
    for (std::size_t index = 1; index < ordered.size(); ++index) {
        if (ordered[index].begin != ordered[index - 1].end + 1)
            return std::nullopt;
    }
    return result;
}

std::optional<std::vector<AllocatorFreeBlock>>
walkAllocatorFreeList(AllocatorBlockCache &cache, const AllocatorMainTopology &main,
                      std::uint64_t root, std::uint64_t total, std::size_t ownerOffset,
                      std::size_t beginOffset, std::size_t endOffset, std::size_t linkAOffset,
                      std::size_t linkBOffset) {
    std::map<std::uint64_t, std::pair<std::uint64_t, std::uint64_t>> mainRanges;
    for (const auto &node : main.nodes)
        mainRanges.emplace(node.address, std::make_pair(node.begin, node.end));
    std::vector<AllocatorFreeBlock> blocks;
    std::set<std::uint64_t> visited;
    std::uint64_t current = root, previous{};
    for (unsigned count = 0; count < 16384; ++count) {
        const auto known = mainRanges.find(current);
        if (known == mainRanges.end() || !visited.insert(current).second)
            return std::nullopt;
        const auto *block = cache.get(current);
        if (!block || allocatorValue<std::uint32_t>(*block, ownerOffset) != 0xffffffffU)
            return std::nullopt;
        const auto begin = allocatorValue<std::uint64_t>(*block, beginOffset);
        const auto end = allocatorValue<std::uint64_t>(*block, endOffset);
        const auto previousAddress = allocatorValue<std::uint64_t>(*block, linkAOffset);
        const auto nextAddress = allocatorValue<std::uint64_t>(*block, linkBOffset);
        if (known->second != std::make_pair(begin, end) || end < begin || end >= total ||
            !allocatorKernelPointer(previousAddress) || !allocatorKernelPointer(nextAddress) ||
            (previous && previousAddress != previous))
            return std::nullopt;
        blocks.push_back({current, begin, end});
        previous = current;
        current = nextAddress;
        if (current == root) {
            const auto *first = cache.get(root);
            if (!first || allocatorValue<std::uint64_t>(*first, linkAOffset) != previous)
                return std::nullopt;
            break;
        }
    }
    if (blocks.empty() || current != root)
        return std::nullopt;
    for (const auto &node : main.nodes) {
        const auto *block = cache.get(node.address);
        if (!block)
            return std::nullopt;
        const bool listedFree = visited.count(node.address) != 0;
        const bool ownerSaysFree =
            allocatorValue<std::uint32_t>(*block, ownerOffset) == 0xffffffffU;
        if (listedFree != ownerSaysFree)
            return std::nullopt;
    }
    std::sort(blocks.begin(), blocks.end(), [](const auto &left, const auto &right) {
        return std::tie(left.node, left.begin, left.end) <
               std::tie(right.node, right.begin, right.end);
    });
    return blocks;
}

std::optional<std::vector<AllocatorFreeBlock>>
walkAllocatorFreeListOnly(AllocatorBlockCache &cache, std::uint64_t root, std::uint64_t total,
                          std::size_t ownerOffset, std::size_t beginOffset, std::size_t endOffset,
                          std::size_t linkAOffset, std::size_t linkBOffset) {
    std::vector<AllocatorFreeBlock> blocks;
    std::set<std::uint64_t> visited;
    std::uint64_t current = root, previous{}, freeBytes{};
    for (unsigned count = 0; count < 16384; ++count) {
        if (!allocatorKernelPointer(current) || !visited.insert(current).second)
            return std::nullopt;
        const auto *block = cache.get(current);
        if (!block || allocatorValue<std::uint32_t>(*block, ownerOffset) != 0xffffffffU)
            return std::nullopt;
        const auto begin = allocatorValue<std::uint64_t>(*block, beginOffset);
        const auto end = allocatorValue<std::uint64_t>(*block, endOffset);
        const auto previousAddress = allocatorValue<std::uint64_t>(*block, linkAOffset);
        const auto nextAddress = allocatorValue<std::uint64_t>(*block, linkBOffset);
        if (end < begin || end >= total || (begin & 0xfff) || ((end + 1) & 0xfff) ||
            !allocatorKernelPointer(previousAddress) || !allocatorKernelPointer(nextAddress) ||
            (previous && previousAddress != previous) || end - begin + 1 > total - freeBytes)
            return std::nullopt;
        freeBytes += end - begin + 1;
        blocks.push_back({current, begin, end});
        previous = current;
        current = nextAddress;
        if (current == root) {
            const auto *first = cache.get(root);
            if (!first || allocatorValue<std::uint64_t>(*first, linkAOffset) != previous)
                return std::nullopt;
            break;
        }
    }
    if (blocks.empty() || current != root)
        return std::nullopt;
    auto ordered = blocks;
    std::sort(ordered.begin(), ordered.end(), [](const auto &left, const auto &right) {
        return std::tie(left.begin, left.end, left.node) <
               std::tie(right.begin, right.end, right.node);
    });
    for (std::size_t index = 1; index < ordered.size(); ++index)
        if (ordered[index].begin <= ordered[index - 1].end)
            return std::nullopt;
    std::sort(blocks.begin(), blocks.end(), [](const auto &left, const auto &right) {
        return std::tie(left.node, left.begin, left.end) <
               std::tie(right.node, right.begin, right.end);
    });
    return blocks;
}

bool sameAllocatorSignature(const AllocatorHeapLayout &left, const AllocatorHeapLayout &right) {
    return left.total == right.total && left.freeRoot == right.freeRoot &&
           left.totalOffset == right.totalOffset &&
           left.freeCounterOffset == right.freeCounterOffset &&
           left.blockOwnerOffset == right.blockOwnerOffset &&
           left.blockFreeLinkAOffset == right.blockFreeLinkAOffset &&
           left.blockFreeLinkBOffset == right.blockFreeLinkBOffset;
}

bool sameAllocatorCore(const AllocatorHeapLayout &left, const AllocatorHeapLayout &right) {
    return left.total == right.total && left.totalOffset == right.totalOffset &&
           left.freeCounterOffset == right.freeCounterOffset &&
           left.blockOwnerOffset == right.blockOwnerOffset &&
           left.blockBeginOffset == right.blockBeginOffset &&
           left.blockEndOffset == right.blockEndOffset;
}

bool sameAllocatorBlocks(const std::vector<AllocatorFreeBlock> &left,
                         const std::vector<AllocatorFreeBlock> &right) {
    if (left.size() != right.size())
        return false;
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (left[index].node != right[index].node || left[index].begin != right[index].begin ||
            left[index].end != right[index].end)
            return false;
    }
    return true;
}

} // namespace

AllocatorHeapSnapshot inferAllocatorHeapLayout(const std::vector<std::uint8_t> &heap,
                                               const AllocatorReadCallback &read) {
    if (!read || heap.size() < 0x40)
        throw std::runtime_error("NVIDIA heap probe is too small for structural discovery");
    std::vector<std::pair<std::size_t, std::uint64_t>> totals;
    std::vector<std::uint64_t> roots;
    for (std::size_t offset = 0; offset + 8 <= heap.size(); offset += 8) {
        const auto value = allocatorValue<std::uint64_t>(heap, offset);
        if (value >= MinimumFramebufferHeapBytes && value <= MaximumFramebufferHeapBytes &&
            (value & 0xfffff) == 0)
            totals.emplace_back(offset, value);
        if (allocatorKernelPointer(value))
            roots.push_back(value);
    }
    std::sort(roots.begin(), roots.end());
    roots.erase(std::unique(roots.begin(), roots.end()), roots.end());
    AllocatorBlockCache cache(read);
    std::vector<AllocatorHeapSnapshot> candidates;
    std::size_t topologyAttempts{};
    std::size_t readableRoots{}, mainTopologies{}, freeTopologies{}, freeCounterMatches{};
    for (const auto &[totalOffset, total] : totals) {
        for (const auto root : roots) {
            const auto *rootBlock = cache.get(root);
            if (!rootBlock)
                continue;
            ++readableRoots;
            std::vector<std::size_t> begins, ends, pointers, owners;
            for (std::size_t offset = 0; offset + 8 <= rootBlock->size(); offset += 8) {
                const auto value = allocatorValue<std::uint64_t>(*rootBlock, offset);
                if (value < total && (value & 0xfff) == 0)
                    begins.push_back(offset);
                if (value < total && ((value + 1) & 0xfff) == 0)
                    ends.push_back(offset);
                if (allocatorKernelPointer(value))
                    pointers.push_back(offset);
            }
            for (std::size_t offset = 0; offset + 4 <= rootBlock->size(); offset += 4) {
                if (allocatorValue<std::uint32_t>(*rootBlock, offset) == 0xffffffffU)
                    owners.push_back(offset);
            }
            for (const auto beginOffset : begins) {
                for (const auto endOffset : ends) {
                    if (beginOffset == endOffset ||
                        allocatorValue<std::uint64_t>(*rootBlock, endOffset) <
                            allocatorValue<std::uint64_t>(*rootBlock, beginOffset))
                        continue;
                    for (std::size_t firstLink = 0; firstLink < pointers.size(); ++firstLink) {
                        for (std::size_t secondLink = firstLink + 1; secondLink < pointers.size();
                             ++secondLink) {
                            const auto linkA = pointers[firstLink];
                            const auto linkB = pointers[secondLink];
                            if (linkA == beginOffset || linkA == endOffset ||
                                linkB == beginOffset || linkB == endOffset)
                                continue;
                            const auto previousAddress =
                                allocatorValue<std::uint64_t>(*rootBlock, linkA);
                            const auto nextAddress =
                                allocatorValue<std::uint64_t>(*rootBlock, linkB);
                            const auto *previousBlock = cache.get(previousAddress);
                            const auto *nextBlock = cache.get(nextAddress);
                            if (!previousBlock || !nextBlock ||
                                allocatorValue<std::uint64_t>(*previousBlock, linkB) != root ||
                                allocatorValue<std::uint64_t>(*nextBlock, linkA) != root)
                                continue;
                            if (++topologyAttempts > 200000)
                                throw std::runtime_error(
                                    "NVIDIA allocator topology is too ambiguous to infer safely");
                            const auto main = walkAllocatorMainList(cache, root, total, beginOffset,
                                                                    endOffset, linkA, linkB);
                            if (!main)
                                continue;
                            ++mainTopologies;
                            for (const auto ownerOffset : owners) {
                                for (std::size_t freeA = 0; freeA < pointers.size(); ++freeA) {
                                    for (std::size_t freeB = freeA + 1; freeB < pointers.size();
                                         ++freeB) {
                                        if (pointers[freeA] == linkA || pointers[freeA] == linkB ||
                                            pointers[freeB] == linkA || pointers[freeB] == linkB)
                                            continue;
                                        const auto blocks = walkAllocatorFreeList(
                                            cache, *main, root, total, ownerOffset, beginOffset,
                                            endOffset, pointers[freeA], pointers[freeB]);
                                        if (!blocks)
                                            continue;
                                        ++freeTopologies;
                                        std::uint64_t freeBytes{};
                                        bool overflow = false;
                                        for (const auto &block : *blocks) {
                                            const auto bytes = block.end - block.begin + 1;
                                            if (bytes > total - freeBytes) {
                                                overflow = true;
                                                break;
                                            }
                                            freeBytes += bytes;
                                        }
                                        if (overflow || !freeBytes || freeBytes > total)
                                            continue;
                                        for (std::size_t freeOffset = 0;
                                             freeOffset + 8 <= heap.size(); freeOffset += 8) {
                                            if (allocatorValue<std::uint64_t>(heap, freeOffset) !=
                                                freeBytes)
                                                continue;
                                            ++freeCounterMatches;
                                            AllocatorHeapLayout layout{
                                                total,
                                                blocks->front().node,
                                                totalOffset,
                                                freeOffset,
                                                ownerOffset,
                                                beginOffset,
                                                endOffset,
                                                std::min(pointers[freeA], pointers[freeB]),
                                                std::max(pointers[freeA], pointers[freeB]),
                                            };
                                            for (const auto &block : *blocks)
                                                layout.freeRoot =
                                                    std::min(layout.freeRoot, block.node);
                                            AllocatorHeapSnapshot candidate{layout, *blocks};
                                            // RM mirrors range endpoints in several bookkeeping
                                            // fields on some builds.  Equivalent mirrors describe
                                            // one signature; retain a deterministic representative.
                                            const auto duplicate = std::find_if(
                                                candidates.begin(), candidates.end(),
                                                [&](const auto &existing) {
                                                    return sameAllocatorSignature(
                                                               existing.layout, candidate.layout) &&
                                                           sameAllocatorBlocks(
                                                               existing.freeBlocks,
                                                               candidate.freeBlocks);
                                                });
                                            if (duplicate == candidates.end()) {
                                                candidates.push_back(std::move(candidate));
                                            } else if (std::tie(candidate.layout.blockBeginOffset,
                                                                candidate.layout.blockEndOffset) <
                                                       std::tie(duplicate->layout.blockBeginOffset,
                                                                duplicate->layout.blockEndOffset)) {
                                                *duplicate = std::move(candidate);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    if (candidates.empty()) {
        std::vector<AllocatorHeapSnapshot> freeListCandidates;
        std::size_t freeListAttempts{};
        for (const auto &[totalOffset, total] : totals) {
            for (const auto root : roots) {
                const auto *rootBlock = cache.get(root);
                if (!rootBlock)
                    continue;
                std::vector<std::size_t> begins, ends, pointers, owners;
                for (std::size_t offset = 0; offset + 8 <= rootBlock->size(); offset += 8) {
                    const auto value = allocatorValue<std::uint64_t>(*rootBlock, offset);
                    if (value < total && (value & 0xfff) == 0)
                        begins.push_back(offset);
                    if (value < total && ((value + 1) & 0xfff) == 0)
                        ends.push_back(offset);
                    if (allocatorKernelPointer(value))
                        pointers.push_back(offset);
                }
                for (std::size_t offset = 0; offset + 4 <= rootBlock->size(); offset += 4)
                    if (allocatorValue<std::uint32_t>(*rootBlock, offset) == 0xffffffffU)
                        owners.push_back(offset);
                // NVOC places allocator-node identity, range, and intrusive-list
                // fields in the fixed header. Keeping this fallback within that
                // header avoids treating payload zeros and pointers as millions
                // of meaningless field combinations.
                const auto headerField = [](std::size_t offset) { return offset < 0x100; };
                begins.erase(
                    std::remove_if(begins.begin(), begins.end(),
                                   [&](std::size_t offset) { return !headerField(offset); }),
                    begins.end());
                ends.erase(std::remove_if(ends.begin(), ends.end(),
                                          [&](std::size_t offset) { return !headerField(offset); }),
                           ends.end());
                pointers.erase(
                    std::remove_if(pointers.begin(), pointers.end(),
                                   [&](std::size_t offset) { return !headerField(offset); }),
                    pointers.end());
                owners.erase(std::remove_if(owners.begin(), owners.end(),
                                            [](std::size_t offset) { return offset >= 0x80; }),
                             owners.end());
                for (const auto beginOffset : begins) {
                    for (const auto endOffset : ends) {
                        if (beginOffset == endOffset ||
                            allocatorValue<std::uint64_t>(*rootBlock, endOffset) <
                                allocatorValue<std::uint64_t>(*rootBlock, beginOffset))
                            continue;
                        for (const auto ownerOffset : owners) {
                            for (std::size_t firstLink = 0; firstLink < pointers.size();
                                 ++firstLink) {
                                for (std::size_t secondLink = firstLink + 1;
                                     secondLink < pointers.size(); ++secondLink) {
                                    const auto linkA = pointers[firstLink];
                                    const auto linkB = pointers[secondLink];
                                    if (linkA == beginOffset || linkA == endOffset ||
                                        linkB == beginOffset || linkB == endOffset)
                                        continue;
                                    if (++freeListAttempts > 200000)
                                        throw std::runtime_error(
                                            "NVIDIA allocator free-list topology is too ambiguous "
                                            "to infer safely");
                                    const auto blocks = walkAllocatorFreeListOnly(
                                        cache, root, total, ownerOffset, beginOffset, endOffset,
                                        linkA, linkB);
                                    if (!blocks)
                                        continue;
                                    std::uint64_t freeBytes{};
                                    for (const auto &block : *blocks)
                                        freeBytes += block.end - block.begin + 1;
                                    for (std::size_t freeOffset = 0; freeOffset + 8 <= heap.size();
                                         freeOffset += 8) {
                                        if (allocatorValue<std::uint64_t>(heap, freeOffset) !=
                                            freeBytes)
                                            continue;
                                        AllocatorHeapLayout layout{
                                            total,
                                            blocks->front().node,
                                            totalOffset,
                                            freeOffset,
                                            ownerOffset,
                                            beginOffset,
                                            endOffset,
                                            std::min(linkA, linkB),
                                            std::max(linkA, linkB),
                                        };
                                        for (const auto &block : *blocks)
                                            layout.freeRoot = std::min(layout.freeRoot, block.node);
                                        AllocatorHeapSnapshot candidate{layout, *blocks};
                                        const auto duplicate = std::find_if(
                                            freeListCandidates.begin(), freeListCandidates.end(),
                                            [&](const auto &existing) {
                                                return sameAllocatorSignature(existing.layout,
                                                                              candidate.layout) &&
                                                       sameAllocatorBlocks(existing.freeBlocks,
                                                                           candidate.freeBlocks);
                                            });
                                        if (duplicate == freeListCandidates.end()) {
                                            freeListCandidates.push_back(std::move(candidate));
                                        } else if (std::tie(candidate.layout.blockBeginOffset,
                                                            candidate.layout.blockEndOffset) <
                                                   std::tie(duplicate->layout.blockBeginOffset,
                                                            duplicate->layout.blockEndOffset)) {
                                            *duplicate = std::move(candidate);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        if (!freeListCandidates.empty()) {
            const auto &reference = freeListCandidates.front();
            const bool equivalent = std::all_of(
                freeListCandidates.begin() + 1, freeListCandidates.end(),
                [&](const auto &candidate) {
                    return candidate.layout.total == reference.layout.total &&
                           candidate.layout.totalOffset == reference.layout.totalOffset &&
                           candidate.layout.freeCounterOffset ==
                               reference.layout.freeCounterOffset &&
                           sameAllocatorBlocks(reference.freeBlocks, candidate.freeBlocks);
                });
            if (equivalent) {
                const auto preferred = std::min_element(
                    freeListCandidates.begin(), freeListCandidates.end(),
                    [](const auto &left, const auto &right) {
                        if (left.layout.blockOwnerOffset != right.layout.blockOwnerOffset)
                            return left.layout.blockOwnerOffset < right.layout.blockOwnerOffset;
                        if (left.layout.blockBeginOffset != right.layout.blockBeginOffset)
                            return left.layout.blockBeginOffset < right.layout.blockBeginOffset;
                        if (left.layout.blockEndOffset != right.layout.blockEndOffset)
                            return left.layout.blockEndOffset < right.layout.blockEndOffset;
                        return std::tie(left.layout.blockFreeLinkAOffset,
                                        left.layout.blockFreeLinkBOffset) >
                               std::tie(right.layout.blockFreeLinkAOffset,
                                        right.layout.blockFreeLinkBOffset);
                    });
                return *preferred;
            }
        }
        candidates = std::move(freeListCandidates);
    }
    if (candidates.size() > 1) {
        const auto &reference = candidates.front();
        const bool equivalent =
            std::all_of(candidates.begin() + 1, candidates.end(), [&](const auto &candidate) {
                return sameAllocatorCore(reference.layout, candidate.layout) &&
                       sameAllocatorBlocks(reference.freeBlocks, candidate.freeBlocks);
            });
        if (equivalent) {
            // A one-node intrusive list can make several link pairs
            // structurally indistinguishable because every hook points back
            // to the same block. They prove the same free ranges. Pick a
            // stable representative now; a later multi-node snapshot can
            // identify and replace it with the unique pair.
            return *std::max_element(candidates.begin(), candidates.end(),
                                     [](const auto &left, const auto &right) {
                                         return std::tie(left.layout.blockFreeLinkAOffset,
                                                         left.layout.blockFreeLinkBOffset) <
                                                std::tie(right.layout.blockFreeLinkAOffset,
                                                         right.layout.blockFreeLinkBOffset);
                                     });
        }
    }
    if (candidates.size() != 1) {
        std::string detail =
            "NVIDIA allocator layout structural candidates=" + std::to_string(candidates.size()) +
            " totals=" + std::to_string(totals.size()) + " roots=" + std::to_string(roots.size()) +
            " readable-roots=" + std::to_string(readableRoots) +
            " main-topologies=" + std::to_string(mainTopologies) +
            " free-topologies=" + std::to_string(freeTopologies) +
            " counter-matches=" + std::to_string(freeCounterMatches);
        for (std::size_t index = 0; index < std::min<std::size_t>(candidates.size(), 8); ++index) {
            const auto &layout = candidates[index].layout;
            detail += " [total=" + std::to_string(layout.totalOffset) +
                      " free=" + std::to_string(layout.freeCounterOffset) +
                      " owner=" + std::to_string(layout.blockOwnerOffset) +
                      " range=" + std::to_string(layout.blockBeginOffset) + "/" +
                      std::to_string(layout.blockEndOffset) +
                      " links=" + std::to_string(layout.blockFreeLinkAOffset) + "/" +
                      std::to_string(layout.blockFreeLinkBOffset) + "]";
        }
        throw std::runtime_error(detail);
    }
    return candidates.front();
}

std::vector<AllocatorFreeBlock> readAllocatorFreeBlocks(const std::vector<std::uint8_t> &heap,
                                                        const AllocatorHeapLayout &layout,
                                                        const AllocatorReadCallback &read) {
    if (!read || allocatorValue<std::uint64_t>(heap, layout.totalOffset) != layout.total)
        throw std::runtime_error("NVIDIA allocator heap size signature changed");
    AllocatorBlockCache cache(read);
    std::vector<AllocatorFreeBlock> blocks;
    std::set<std::uint64_t> visited;
    std::uint64_t current = layout.freeRoot, previous{};
    std::uint64_t freeBytes{};
    for (unsigned count = 0; count < 16384; ++count) {
        if (!allocatorKernelPointer(current) || !visited.insert(current).second)
            throw std::runtime_error("NVIDIA allocator free-list signature changed");
        const auto *block = cache.get(current);
        if (!block || allocatorValue<std::uint32_t>(*block, layout.blockOwnerOffset) != 0xffffffffU)
            throw std::runtime_error("NVIDIA allocator free-node signature changed");
        const auto begin = allocatorValue<std::uint64_t>(*block, layout.blockBeginOffset);
        const auto end = allocatorValue<std::uint64_t>(*block, layout.blockEndOffset);
        const auto previousAddress =
            allocatorValue<std::uint64_t>(*block, layout.blockFreeLinkAOffset);
        const auto nextAddress = allocatorValue<std::uint64_t>(*block, layout.blockFreeLinkBOffset);
        if (end < begin || end >= layout.total || (begin & 0xfff) || ((end + 1) & 0xfff) ||
            !allocatorKernelPointer(previousAddress) || !allocatorKernelPointer(nextAddress) ||
            (previous && previousAddress != previous) || end - begin + 1 > layout.total - freeBytes)
            throw std::runtime_error("NVIDIA allocator free-list signature changed");
        freeBytes += end - begin + 1;
        blocks.push_back({current, begin, end});
        previous = current;
        current = nextAddress;
        if (current == layout.freeRoot) {
            const auto *first = cache.get(layout.freeRoot);
            if (!first ||
                allocatorValue<std::uint64_t>(*first, layout.blockFreeLinkAOffset) != previous)
                throw std::runtime_error("NVIDIA allocator free-list signature changed");
            break;
        }
    }
    if (blocks.empty() || current != layout.freeRoot ||
        allocatorValue<std::uint64_t>(heap, layout.freeCounterOffset) != freeBytes)
        throw std::runtime_error("NVIDIA allocator free counter does not match its topology");
    std::sort(blocks.begin(), blocks.end(), [](const auto &left, const auto &right) {
        return std::tie(left.node, left.begin, left.end) <
               std::tie(right.node, right.begin, right.end);
    });
    return blocks;
}

AllocatorHeapSnapshot rediscoverAllocatorFreeBlocks(const std::vector<std::uint8_t> &heap,
                                                    const AllocatorHeapLayout &layout,
                                                    const AllocatorReadCallback &read) {
    if (!read || allocatorValue<std::uint64_t>(heap, layout.totalOffset) != layout.total)
        throw std::runtime_error("NVIDIA allocator heap size signature changed");
    std::vector<AllocatorHeapSnapshot> candidates;
    std::set<std::uint64_t> roots;
    for (std::size_t offset = 0; offset + 8 <= heap.size(); offset += 8) {
        const auto root = allocatorValue<std::uint64_t>(heap, offset);
        if (!allocatorKernelPointer(root) || !roots.insert(root).second)
            continue;
        auto candidateLayout = layout;
        candidateLayout.freeRoot = root;
        try {
            auto blocks = readAllocatorFreeBlocks(heap, candidateLayout, read);
            candidateLayout.freeRoot = blocks.front().node;
            const auto duplicate =
                std::find_if(candidates.begin(), candidates.end(), [&](const auto &candidate) {
                    return sameAllocatorBlocks(candidate.freeBlocks, blocks);
                });
            if (duplicate == candidates.end())
                candidates.push_back({candidateLayout, std::move(blocks)});
        } catch (const std::exception &) {
        }
    }
    if (candidates.size() != 1)
        throw std::runtime_error("NVIDIA allocator free-list anchor candidates=" +
                                 std::to_string(candidates.size()));
    return candidates.front();
}

bool sameCoreWindowState(const CoreWindowState &left, const CoreWindowState &right) {
    return left.owner == right.owner && left.formatBounds == right.formatBounds &&
           left.rotatedFormatBounds == right.rotatedFormatBounds &&
           left.maxInputScaleFactor == right.maxInputScaleFactor &&
           left.usageBounds == right.usageBounds;
}

bool precompScalerPresent(std::uint32_t capabilityA) {
    return (capabilityA & (1U << 19)) != 0;
}

std::vector<unsigned> windowSelectionOrder(const std::vector<bool> &scalerCapable,
                                           bool exactSizeSurface,
                                           std::uint32_t availableMask) {
    std::vector<unsigned> order;
    order.reserve(scalerCapable.size());
    for (unsigned window = static_cast<unsigned>(scalerCapable.size()); window-- > 0;) {
        if (window >= 32 || (availableMask & (1U << window)) == 0)
            continue;
        // Native-size scanout works on the direct window pipelines and avoids
        // the scaler pool that DWM reprograms during desktop transitions. A
        // surface that may be scaled must stay on a scaler-equipped pipeline.
        if (scalerCapable[window] != !exactSizeSurface)
            continue;
        order.push_back(window);
    }
    return order;
}

std::uint32_t methodHeader(std::uint32_t method, std::uint32_t count) {
    if ((method & 3) || method > 0x3ffc || !count || count > 0x3ff)
        throw std::runtime_error("invalid C57B method packet");
    // NVC57B_DMA_METHOD_OFFSET occupies bits 13:2.  The class headers pass
    // a byte offset divided by four to NVVAL(), which inserts it back at bit
    // two; the final packet therefore contains the byte offset unchanged.
    return (count << 18) | method;
}

std::vector<std::uint32_t> coreWindowStateAndCommitBatch(unsigned window,
                                                         const CoreWindowState &state) {
    auto commands = coreWindowStateBatch(window, state);
    const auto commit = coreCommitBatch(0);
    commands.insert(commands.end(), commit.begin(), commit.end());
    return commands;
}

std::vector<std::uint32_t> coreWindowStateBatch(unsigned window, const CoreWindowState &state) {
    if (window >= 8 || state.owner > 15)
        throw std::runtime_error("invalid C57D core window state");
    return {
        methodHeader(0x1000 + window * 0x80, 5),
        state.owner,
        state.formatBounds,
        state.rotatedFormatBounds,
        state.maxInputScaleFactor,
        state.usageBounds,
    };
}

std::vector<std::uint32_t> coreCommitBatch(std::uint32_t windowInterlocks) {
    return {
        methodHeader(0x218, 2), 0, windowInterlocks, methodHeader(0x200, 1), 1,
    };
}

unsigned chooseOverlayDepth(unsigned mainDepth, const std::vector<unsigned> &occupiedDepths) {
    if (!mainDepth || mainDepth > 0xff)
        throw std::runtime_error("invalid C57E main-plane depth");
    std::array<bool, 256> occupied{};
    for (const auto depth : occupiedDepths) {
        if (depth > 0xff)
            throw std::runtime_error("invalid C57E occupied depth");
        occupied[depth] = true;
    }
    for (unsigned depth = mainDepth; depth-- > 0;) {
        if (!occupied[depth])
            return depth;
    }
    throw std::runtime_error("no free C57E composition depth in front of the main plane");
}

unsigned chooseAutomaticHead(const std::vector<HeadTiming> &candidates) {
    if (candidates.empty())
        throw std::runtime_error("no active C57D head candidates");
    for (const auto &candidate : candidates) {
        if (candidate.head >= 8 || !candidate.width || !candidate.height || !candidate.pixelClock ||
            !candidate.rasterPixels)
            throw std::runtime_error("invalid C57D head candidate");
    }
    return std::max_element(candidates.begin(), candidates.end(),
                            [](const auto &left, const auto &right) {
                                const long double leftRefresh =
                                    static_cast<long double>(left.pixelClock) / left.rasterPixels;
                                const long double rightRefresh =
                                    static_cast<long double>(right.pixelClock) / right.rasterPixels;
                                if (leftRefresh != rightRefresh)
                                    return leftRefresh < rightRefresh;
                                return static_cast<std::uint64_t>(left.width) * left.height <
                                       static_cast<std::uint64_t>(right.width) * right.height;
                            })
        ->head;
}

std::uint32_t windowMethodValue(const WindowMethodState &state, std::uint16_t method) {
    const auto begin = std::begin(WindowStateMethodOffsets);
    const auto end = std::end(WindowStateMethodOffsets);
    const auto found = std::lower_bound(begin, end, method);
    if (found == end || *found != method)
        throw std::runtime_error("method is outside the retained C57E state image");
    return state[static_cast<std::size_t>(found - begin)];
}

void setWindowMethodValue(WindowMethodState &state, std::uint16_t method, std::uint32_t value) {
    const auto begin = std::begin(WindowStateMethodOffsets);
    const auto end = std::end(WindowStateMethodOffsets);
    const auto found = std::lower_bound(begin, end, method);
    if (found == end || *found != method)
        throw std::runtime_error("method is outside the retained C57E state image");
    state[static_cast<std::size_t>(found - begin)] = value;
}

std::vector<std::uint32_t> windowStateBatch(const WindowMethodState &state) {
    std::vector<std::uint32_t> commands;
    commands.reserve(WindowStateMethodCount * 2);
    for (std::size_t first = 0; first < WindowStateMethodCount;) {
        std::size_t last = first + 1;
        while (last < WindowStateMethodCount &&
               WindowStateMethodOffsets[last] == WindowStateMethodOffsets[last - 1] + 4)
            ++last;
        commands.push_back(methodHeader(WindowStateMethodOffsets[first],
                                        static_cast<std::uint32_t>(last - first)));
        commands.insert(commands.end(), state.begin() + first, state.begin() + last);
        first = last;
    }
    return commands;
}

std::vector<std::uint32_t> windowEnableBatch(unsigned width, unsigned height, unsigned pitch,
                                             std::uint32_t handle, unsigned compositionDepth,
                                             const WindowMethodState &templateState,
                                             std::uint32_t storage, unsigned outputWidth,
                                             unsigned outputHeight, std::uint32_t offset,
                                             bool interlockWimm, std::uint32_t format) {
    auto commands = windowSetupBatch(width, height, pitch, handle, compositionDepth, templateState,
                                     storage, outputWidth, outputHeight, offset, format);
    const auto commit = windowCommitBatch(interlockWimm);
    commands.insert(commands.end(), commit.begin(), commit.end());
    return commands;
}

std::vector<std::uint32_t> windowSetupBatch(unsigned width, unsigned height, unsigned pitch,
                                            std::uint32_t handle, unsigned compositionDepth,
                                            const WindowMethodState &templateState,
                                            std::uint32_t storage, unsigned outputWidth,
                                            unsigned outputHeight, std::uint32_t offset,
                                            std::uint32_t format) {
    const unsigned bytesPerPixel = format == 0xcf ? 4 : format == 0xe9 ? 2 : format == 0x1e ? 1 : 0;
    if (!width || !height || width > 0x7fff || height > 0x7fff || !handle || !bytesPerPixel ||
        pitch < width * bytesPerPixel || (pitch & 0x3f) || (pitch >> 6) > 0x1fff ||
        compositionDepth > 0xff || (outputWidth && outputWidth > 0x7fff) ||
        (outputHeight && outputHeight > 0x7fff) || (!outputWidth != !outputHeight))
        throw std::runtime_error("invalid C57E surface geometry");
    if (!windowMethodValue(templateState, 0x444) || !(windowMethodValue(templateState, 0x59c) & 1))
        throw std::runtime_error("incomplete C57E Turing color-pipeline state");
    const std::uint32_t size = width | (height << 16);
    const std::uint32_t outputSize = outputWidth ? outputWidth | (outputHeight << 16) : size;
    // I8 has no alpha component. Index zero maps to black and is source-keyed
    // transparent; every other palette entry is composed opaquely. Packed RGB
    // formats carry their own alpha and use the normal source-over factors.
    const bool indexed = format == 0x1e;
    const std::uint32_t factor = indexed ? 0x77220110 : 0x77227711;
    auto state = templateState;
    setWindowMethodValue(state, 0x224, size);
    setWindowMethodValue(state, 0x228, storage);
    setWindowMethodValue(state, 0x22c, format);
    for (std::uint16_t method = 0x230; method <= 0x238; method += 4)
        setWindowMethodValue(state, method, method == 0x230 ? pitch >> 6 : 0);
    for (std::uint16_t method = 0x240; method <= 0x254; method += 4)
        setWindowMethodValue(state, method, method == 0x240 ? handle : 0);
    for (std::uint16_t method = 0x260; method <= 0x274; method += 4)
        setWindowMethodValue(state, method, method == 0x260 ? offset : 0);
    setWindowMethodValue(state, 0x290, 0);
    setWindowMethodValue(state, 0x294, 0);
    setWindowMethodValue(state, 0x298, size);
    setWindowMethodValue(state, 0x2a4, outputSize);
    setWindowMethodValue(state, 0x2a8, 0x11);
    setWindowMethodValue(state, 0x2ec, (compositionDepth << 4) | (indexed ? 1U : 0U));
    setWindowMethodValue(state, 0x2f0, 0xff);
    setWindowMethodValue(state, 0x2f4, factor);
    setWindowMethodValue(state, 0x2f8, 0xffff0000U);
    setWindowMethodValue(state, 0x2fc, indexed ? 0 : 0xffff0000U);
    setWindowMethodValue(state, 0x300, indexed ? 0 : 0xffff0000U);
    setWindowMethodValue(state, 0x304, indexed ? 0 : 0xffff0000U);
    setWindowMethodValue(state, 0x308, 1);
    if (outputSize != size) {
        constexpr std::array<std::uint32_t, 12> Rec709RgbToLms{
            0x4bb8, 0x9f84, 0x14c8, 0, 0x27fc, 0xba2c, 0x1dd4, 0, 0x8fc, 0x2818, 0xcef0, 0,
        };
        constexpr std::array<std::uint32_t, 12> LmsToICtCp{
            0x460d0, 0x1bc120, 0x1fde10, 0x8000,   0x8000,  0x8000,
            0,       0,        0x19d20,  0x1cad30, 0x1b5b0, 0x8000,
        };
        constexpr std::array<std::uint32_t, 12> ICtCpToLms{
            0x1c6c,   0x10000, 0x234,    0x1ff0b0, 0x1fe394, 0x10000,
            0x1ffdcc, 0xf50,   0x1fadec, 0x10000,  0x8f5e,   0x1fe15b,
        };
        constexpr std::array<std::uint32_t, 12> LmsToRec709Rgb{
            0x62c48,  0x1aadf4, 0x25a8,   0,        0x1ead18, 0x28f64,
            0x1fc390, 0,        0x1ffd00, 0x1fbc34, 0x146c4,  0,
        };
        const auto setMatrix = [&state](std::uint16_t control, std::uint16_t coefficients,
                                        const auto &matrix) {
            setWindowMethodValue(state, control, 1);
            for (std::size_t index = 0; index < matrix.size(); ++index)
                setWindowMethodValue(state, coefficients + static_cast<std::uint16_t>(index * 4),
                                     matrix[index] & 0x1fffff);
        };
        setMatrix(0x45c, 0x460, Rec709RgbToLms);
        // NVIDIA initializes the inline CSC LUTs with inverse PQ curves when
        // the window channel is created. 0x11 enables interpolation and the
        // LUT; bit 1 must stay clear because it mirrors the transfer curve.
        setWindowMethodValue(state, 0x4a0, 0x11);
        setMatrix(0x4bc, 0x4c0, LmsToICtCp);
        setMatrix(0x53c, 0x540, ICtCpToLms);
        setWindowMethodValue(state, 0x580, 0x11);
        setMatrix(0x59c, 0x5a0, LmsToRec709Rgb);
    }
    return windowStateBatch(state);
}

std::vector<std::uint32_t> windowCommitBatch(bool interlockWimm, bool interlockCore) {
    return {
        methodHeader(0x370, 2), interlockCore ? 1U : 0U,      0,
        methodHeader(0x200, 1), interlockWimm ? 0x1001U : 1U,
    };
}

std::vector<std::uint32_t> windowDisableBatch() {
    return {
        methodHeader(0x308, 1), 0, methodHeader(0x240, 1), 0, methodHeader(0x370, 2), 0, 0,
        methodHeader(0x200, 1), 1,
    };
}

std::vector<std::uint32_t> wimmPointBatch(unsigned x, unsigned y) {
    if (x > 0xffff || y > 0xffff)
        throw std::runtime_error("invalid C37B output point");
    return {
        methodHeader(0x208, 1),
        x | (y << 16),
        methodHeader(0x200, 1),
        3,
    };
}

std::array<std::uint8_t, 24> pciDescriptor(std::uint64_t iova, std::uint64_t length,
                                           bool blockLinear) {
    constexpr std::uint64_t AddressLimit = 1ULL << 47;
    if (!length || (iova & 0xff) || (length & 0xff) || iova + length < iova ||
        iova + length > AddressLimit)
        throw std::runtime_error("invalid PCI context descriptor range");
    std::array<std::uint8_t, 24> descriptor{};
    const std::uint64_t start = iova >> 8;
    const std::uint64_t limit = (iova + length - 1) >> 8;
    const auto store = [&descriptor](std::size_t offset, std::uint32_t value) {
        std::memcpy(descriptor.data() + offset, &value, sizeof(value));
    };
    // GV100 context-DMA bit 2 enables read/write access and target 2 selects
    // snooped/coherent PCI memory. A coherent PCI object is therefore 0x6;
    // 0x2 selects the same target but omits the access bit.
    store(0, 0x00000006 | (blockLinear ? 0x00100000 : 0));
    store(4, static_cast<std::uint32_t>(start));
    store(8, static_cast<std::uint32_t>(start >> 32));
    store(12, static_cast<std::uint32_t>(limit));
    store(16, static_cast<std::uint32_t>(limit >> 32));
    return descriptor;
}

std::uint32_t installBatch(std::uint8_t *ring, std::uint32_t original,
                           const std::vector<std::uint32_t> &commands) {
    if (!ring || (original & 3) || original >= RingBytes || commands.empty() ||
        commands.size() >= RingBytes / 8)
        throw std::runtime_error("invalid bounded display batch");
    const std::size_t bytes = commands.size() * sizeof(commands.front());
    if (original + bytes <= RingBytes - sizeof(std::uint32_t)) {
        std::memcpy(ring + original, commands.data(), bytes);
        return original + static_cast<std::uint32_t>(bytes);
    }

    std::memset(ring + original, 0, RingBytes - original);
    const std::uint32_t jump = 1U << 29;
    std::memcpy(ring + RingBytes - sizeof(jump), &jump, sizeof(jump));
    std::memcpy(ring, commands.data(), bytes);
    return static_cast<std::uint32_t>(bytes);
}

void installReturnPath(std::uint8_t *ring, std::uint32_t original, std::uint32_t batchEnd) {
    if (!ring || (original & 3) || (batchEnd & 3) || original >= RingBytes || batchEnd >= RingBytes)
        throw std::runtime_error("invalid display return path");
    if (batchEnd < original) {
        std::memset(ring + batchEnd, 0, original - batchEnd);
        return;
    }

    std::memset(ring + batchEnd, 0, RingBytes - batchEnd);
    const std::uint32_t jump = 1U << 29;
    std::memcpy(ring + RingBytes - sizeof(jump), &jump, sizeof(jump));
    if (original)
        std::memset(ring, 0, original);
}

std::uint32_t argb8(std::uint32_t a2r10g10b10) {
    const auto expand = [](std::uint32_t value) { return (value * 255 + 511) / 1023; };
    const std::uint32_t a = ((a2r10g10b10 >> 30) & 3) * 85;
    const std::uint32_t r = expand((a2r10g10b10 >> 20) & 0x3ff);
    const std::uint32_t g = expand((a2r10g10b10 >> 10) & 0x3ff);
    const std::uint32_t b = expand(a2r10g10b10 & 0x3ff);
    return (a << 24) | (r << 16) | (g << 8) | b;
}

std::uint16_t argb1555(std::uint32_t a2r10g10b10) {
    const std::uint16_t a = (a2r10g10b10 >> 30) != 0 ? 1 : 0;
    const std::uint16_t r =
        static_cast<std::uint16_t>((((a2r10g10b10 >> 20) & 0x3ff) * 31 + 511) / 1023);
    const std::uint16_t g =
        static_cast<std::uint16_t>((((a2r10g10b10 >> 10) & 0x3ff) * 31 + 511) / 1023);
    const std::uint16_t b = static_cast<std::uint16_t>(((a2r10g10b10 & 0x3ff) * 31 + 511) / 1023);
    return static_cast<std::uint16_t>((a << 15) | (r << 10) | (g << 5) | b);
}

std::uint8_t indexed8(std::uint32_t a2r10g10b10) {
    if ((a2r10g10b10 >> 30) == 0)
        return 0;
    const auto quantize = [](std::uint32_t value, std::uint32_t maximum) {
        return (value * maximum + 511) / 1023;
    };
    const auto red = quantize((a2r10g10b10 >> 20) & 0x3ff, 7);
    const auto green = quantize((a2r10g10b10 >> 10) & 0x3ff, 7);
    const auto blue = quantize(a2r10g10b10 & 0x3ff, 3);
    const auto index = static_cast<std::uint8_t>((red << 5) | (green << 2) | blue);
    // Palette index zero is the transparent color key. Preserve opaque black
    // as the almost-black entry at index one.
    return index == 0 ? 1 : index;
}

namespace {

std::uint16_t unorm8ToHalf(std::uint8_t value) {
    if (value == 0)
        return 0;
    // A one-pixel source line reaches 3/4 coverage at the strongest sample
    // under exact 2x two-tap scaling. Keep its premultiplied output at full
    // intensity without widening the source geometry.
    const float normalized = static_cast<float>(value) / 255.0F * (4.0F / 3.0F);
    std::uint32_t bits{};
    std::memcpy(&bits, &normalized, sizeof(bits));
    std::uint32_t exponent = (bits >> 23) & 0xff;
    std::uint32_t mantissa = bits & 0x7fffff;
    exponent = exponent - 127 + 15;
    mantissa += 0x1000;
    if (mantissa & 0x800000) {
        mantissa = 0;
        ++exponent;
    }
    return static_cast<std::uint16_t>((exponent << 10) | (mantissa >> 13));
}

void store16(std::array<std::uint8_t, IndexedLutBytes> &bytes, std::size_t offset,
             std::uint16_t value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

}

std::array<std::uint8_t, IndexedLutBytes> compensatedIdentity8Lut() {
    std::array<std::uint8_t, IndexedLutBytes> bytes{};
    for (std::size_t lutIndex = 0; lutIndex < 257; ++lutIndex) {
        const auto component = static_cast<std::uint8_t>(std::min<std::size_t>(255, lutIndex));
        const auto offset = (4 + lutIndex) * 8;
        store16(bytes, offset, unorm8ToHalf(component));
        store16(bytes, offset + 2, unorm8ToHalf(component));
        store16(bytes, offset + 4, unorm8ToHalf(component));
    }
    return bytes;
}

std::size_t blockLinearSurfaceBytes(unsigned pitchBytes, unsigned height, unsigned log2GobsY) {
    if (!pitchBytes || (pitchBytes & 63) || !height || log2GobsY > 5)
        throw std::runtime_error("invalid block-linear surface geometry");
    const std::size_t blockHeight = 8U << log2GobsY;
    const std::size_t rows =
        (static_cast<std::size_t>(height) + blockHeight - 1) / blockHeight * blockHeight;
    if (rows > std::numeric_limits<std::size_t>::max() / pitchBytes)
        throw std::runtime_error("block-linear surface size overflow");
    return rows * pitchBytes;
}

std::size_t blockLinearOffset(unsigned x, unsigned y, unsigned pitchBytes, unsigned log2GobsY,
                              unsigned bytesPerPixel) {
    if (!pitchBytes || (pitchBytes & 63) || log2GobsY > 5 ||
        (bytesPerPixel != 1 && bytesPerPixel != 2 && bytesPerPixel != 4))
        throw std::runtime_error("invalid block-linear surface geometry");
    const unsigned pitchBlocks = pitchBytes / 64;
    const unsigned blockHeight = 8U << log2GobsY;
    const unsigned byteX = (x * bytesPerPixel) & 63U;
    const unsigned blockX = (x * bytesPerPixel) / 64U;
    const unsigned blockY = y / blockHeight;
    const unsigned iy = y % blockHeight;
    const unsigned swizzle = (byteX & 0xfU) | ((iy & 3U) << 4) | ((byteX & 0x10U) << 2) |
                             ((iy & 4U) << 5) | ((byteX & 0x20U) << 3) | ((iy >> 3) << 9);
    return (static_cast<std::size_t>(blockY) * pitchBlocks + blockX) * 64U * blockHeight + swizzle;
}

PlanePainter::PlanePainter(volatile std::uint32_t *pixels, unsigned width, unsigned height,
                           unsigned pitch, int blockLinearLog2GobsY, unsigned bytesPerPixel,
                           unsigned outputWidth, unsigned outputHeight)
    : bytes_(reinterpret_cast<volatile std::uint8_t *>(pixels)), width_(width), height_(height),
      stride_(pitch / bytesPerPixel), bytesPerPixel_(bytesPerPixel),
      metrics_(tu104_raster_metrics_for_surface(width, height, outputWidth, outputHeight)) {
    const unsigned storageWidth = width_;
    if (!bytes_ || !width_ || !height_ ||
        (bytesPerPixel_ != 1 && bytesPerPixel_ != 2 && bytesPerPixel_ != 4) ||
        pitch < storageWidth * bytesPerPixel_ || (pitch % bytesPerPixel_) ||
        blockLinearLog2GobsY < -1 || blockLinearLog2GobsY > 5)
        throw std::runtime_error("invalid persistent-plane surface geometry");
    std::size_t trackedPixels = static_cast<std::size_t>(stride_) * height_;
    if (blockLinearLog2GobsY >= 0) {
        offsets_.resize(static_cast<std::size_t>(width_) * height_);
        const auto surfaceBytes =
            blockLinearSurfaceBytes(pitch, height_, static_cast<unsigned>(blockLinearLog2GobsY));
        trackedPixels = surfaceBytes / bytesPerPixel_;
        for (unsigned y = 0; y < height_; ++y) {
            for (unsigned x = 0; x < width_; ++x) {
                const auto offset = blockLinearOffset(
                    x, y, pitch, static_cast<unsigned>(blockLinearLog2GobsY), bytesPerPixel_);
                if (offset + bytesPerPixel_ > surfaceBytes)
                    throw std::runtime_error("block-linear pixel exceeds persistent-plane surface");
                offsets_[static_cast<std::size_t>(y) * width_ + x] = offset / bytesPerPixel_;
            }
        }
    }
    painted_.resize(trackedPixels);
    colors_.resize(trackedPixels);
    nextPainted_.resize(trackedPixels);
    nextColors_.resize(trackedPixels);
    menuPainted_.resize(trackedPixels);
    menuColors_.resize(trackedPixels);
    nextMenuPainted_.resize(trackedPixels);
    nextMenuColors_.resize(trackedPixels);
}

bool PlanePainter::render(tu104_box_frame frame, const Vancar::Ui::UiDrawList *ui, PlanePaintTiming *timing, const Vancar::Ui::UiDrawList *menuUi) {
    if (timing) *timing = {};
    if (!scale(frame)) return false;
    const auto *uiIdentity = ui && !ui->empty() ? ui : nullptr;
    const std::uint64_t uiRevision = uiIdentity ? uiIdentity->revision() : 0;
    const auto *menuIdentity = menuUi && !menuUi->empty() ? menuUi : nullptr;
    const std::uint64_t menuRevision = menuIdentity ? menuIdentity->revision() : 0;
    const bool menuChanged = !haveMenuCache_ || menuIdentity != lastMenuUi_ || menuRevision != lastMenuRevision_;
    if (haveLast_ && !menuChanged && uiIdentity == lastUi_ && uiRevision == lastUiRevision_ && frame.count == last_.count && frame.hat_count == last_.hat_count && std::memcmp(frame.boxes, last_.boxes, frame.count * sizeof(frame.boxes[0])) == 0 && std::memcmp(frame.hats, last_.hats, frame.hat_count * sizeof(frame.hats[0])) == 0) return true;
    const auto buildStart = std::chrono::steady_clock::now();
    for (const auto offset : nextTouched_) nextPainted_[offset] = 0;
    nextTouched_.clear();
    const tu104_raster_sink sink{this, &PlanePainter::emitPixel};
    if (!tu104_rasterize_frame(&frame, width_, height_, &metrics_, &sink)) return false;
    if (uiIdentity) Vancar::Ui::rasterizeUi(*uiIdentity, width_, height_, this, &PlanePainter::emitUiPixel);
    if (menuChanged) {
        for (const auto offset : nextMenuTouched_) nextMenuPainted_[offset] = 0;
        nextMenuTouched_.clear();
        if (menuIdentity) Vancar::Ui::rasterizeUi(*menuIdentity, width_, height_, this, &PlanePainter::emitMenuPixel);
    }
    const auto& newMenuPainted = menuChanged ? nextMenuPainted_ : menuPainted_;
    const auto& newMenuColors = menuChanged ? nextMenuColors_ : menuColors_;
    const auto oldColor = [&](std::size_t offset) { return menuPainted_[offset] ? menuColors_[offset] : painted_[offset] ? colors_[offset] : 0U; };
    const auto newColor = [&](std::size_t offset) { return newMenuPainted[offset] ? newMenuColors[offset] : nextPainted_[offset] ? nextColors_[offset] : 0U; };
    const auto drawStart = std::chrono::steady_clock::now();
    std::uint64_t writes = 0;
    const auto reconcile = [&](std::size_t offset) { const auto desired = newColor(offset); if (oldColor(offset) != desired) { store(offset, desired); ++writes; } };
    // Publish new dynamic and menu pixels before removing old pixels from scanout.
    for (const auto offset : nextTouched_) reconcile(offset);
    if (menuChanged) {
        for (const auto offset : nextMenuTouched_) {
            if (!nextPainted_[offset]) reconcile(offset);
        }
    }
    std::atomic_thread_fence(std::memory_order_seq_cst);
    for (const auto offset : touched_) {
        if (!nextPainted_[offset] && (!menuChanged || !nextMenuPainted_[offset])) reconcile(offset);
    }
    if (menuChanged) {
        for (const auto offset : menuTouched_) {
            if (!nextMenuPainted_[offset] && !nextPainted_[offset] && !painted_[offset]) reconcile(offset);
        }
    }
    std::atomic_thread_fence(std::memory_order_seq_cst);
    for (const auto offset : touched_) painted_[offset] = 0;
    painted_.swap(nextPainted_);
    colors_.swap(nextColors_);
    touched_.swap(nextTouched_);
    if (menuChanged) {
        menuPainted_.swap(nextMenuPainted_);
        menuColors_.swap(nextMenuColors_);
        menuTouched_.swap(nextMenuTouched_);
        lastMenuUi_ = menuIdentity;
        lastMenuRevision_ = menuRevision;
        haveMenuCache_ = true;
    }
    last_ = frame;
    lastUi_ = uiIdentity;
    lastUiRevision_ = uiRevision;
    haveLast_ = true;
    if (timing) {
        const auto finished = std::chrono::steady_clock::now();
        timing->changed = true;
        timing->menuRebuilt = menuChanged && menuIdentity;
        timing->writeCount = writes;
        timing->buildNanoseconds = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(drawStart - buildStart).count());
        timing->drawNanoseconds = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(finished - drawStart).count());
    }
    return true;
}

void PlanePainter::clear() {
    for (const auto offset : touched_) {
        store(offset, 0);
        painted_[offset] = 0;
    }
    touched_.clear();
    for (const auto offset : menuTouched_) {
        store(offset, 0);
        menuPainted_[offset] = 0;
    }
    menuTouched_.clear();
    for (const auto offset : nextTouched_) nextPainted_[offset] = 0;
    nextTouched_.clear();
    for (const auto offset : nextMenuTouched_) nextMenuPainted_[offset] = 0;
    nextMenuTouched_.clear();
    haveLast_ = false;
    haveMenuCache_ = false;
    lastUi_ = nullptr;
    lastUiRevision_ = 0;
    lastMenuUi_ = nullptr;
    lastMenuRevision_ = 0;
    std::atomic_thread_fence(std::memory_order_seq_cst);
}

bool PlanePainter::scale(tu104_box_frame &frame) const {
    return tu104_scale_frame(width_, height_, &frame);
}

void PlanePainter::pixel(int x, int y, std::uint32_t color) {
    if (x < 0 || y < 0 || static_cast<unsigned>(x) >= width_ || static_cast<unsigned>(y) >= height_)
        return;
    const auto logical = static_cast<std::size_t>(y) * width_ + x;
    const auto offset =
        offsets_.empty() ? static_cast<std::size_t>(y) * stride_ + x : offsets_[logical];
    // BAR1 may be uncached. Keep occupancy in ordinary host memory so
    // overlapping 2x2 stamps never need a device-memory read.
    if (!nextPainted_[offset]) {
        nextPainted_[offset] = 1;
        nextTouched_.push_back(offset);
    }
    nextColors_[offset] = encode(color);
}

void PlanePainter::menuPixel(int x, int y, std::uint32_t color) {
    if (x < 0 || y < 0 || static_cast<unsigned>(x) >= width_ || static_cast<unsigned>(y) >= height_) return;
    const auto logical = static_cast<std::size_t>(y) * width_ + x;
    const auto offset = offsets_.empty() ? static_cast<std::size_t>(y) * stride_ + x : offsets_[logical];
    if (!nextMenuPainted_[offset]) { nextMenuPainted_[offset] = 1; nextMenuTouched_.push_back(offset); }
    nextMenuColors_[offset] = encode(color);
}

bool PlanePainter::emitPixel(void *context, unsigned x, unsigned y, std::uint32_t color,
                             std::uint8_t) {
    static_cast<PlanePainter *>(context)->pixel(static_cast<int>(x), static_cast<int>(y), color);
    return true;
}

void PlanePainter::emitUiPixel(void *context, int x, int y, std::uint32_t color) {
    static_cast<PlanePainter *>(context)->pixel(x, y, color);
}

void PlanePainter::emitMenuPixel(void *context, int x, int y, std::uint32_t color) { static_cast<PlanePainter *>(context)->menuPixel(x, y, color); }

std::uint32_t PlanePainter::encode(std::uint32_t color) const {
    return bytesPerPixel_ == 4   ? argb8(color)
           : bytesPerPixel_ == 2 ? argb1555(color)
                                 : indexed8(color);
}

void PlanePainter::store(std::size_t offset, std::uint32_t color) {
    auto *address = bytes_ + offset * bytesPerPixel_;
    if (bytesPerPixel_ == 4)
        *reinterpret_cast<volatile std::uint32_t *>(address) = color;
    else if (bytesPerPixel_ == 2)
        *reinterpret_cast<volatile std::uint16_t *>(address) = static_cast<std::uint16_t>(color);
    else
        *address = static_cast<std::uint8_t>(color);
}

} // namespace tu104_plane_detail
