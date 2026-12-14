#include "platform/pc/memory/Dtb.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <iostream>
#include <limits>
#include <string_view>
#include <vector>

namespace {
constexpr std::uint64_t PageSize = 0x1000;
constexpr std::uint64_t EntryMask = 0x000FFFFFFFFFF000ULL;
constexpr std::uint64_t PhysicalMask = (1ULL << 52) - 1;
constexpr std::uint64_t Present = 1;
constexpr std::uint64_t LargePage = 1ULL << 7;
constexpr std::uint64_t Q35LowEnd = 0x80000000;
constexpr std::uint64_t Q35HighStart = 0x100000000;
constexpr std::size_t BatchPages = 16384;

bool inRanges(std::uint64_t address, const Dtb::PhysicalRanges &ranges) {
    return std::any_of(ranges.begin(), ranges.end(), [address](const auto &range) {
        return address >= range.first && address < range.second;
    });
}

bool plausible(std::uint64_t entry, const Dtb::PhysicalRanges &ranges) {
    return (entry & Present) && inRanges(entry & EntryMask, ranges);
}

bool readU64(GuestPhysicalMemory &memory, std::uint64_t address, std::uint64_t &value) {
    std::array<std::uint8_t, 8> bytes{};
    if (memory.read(address, MutableBytes(bytes)) != 0)
        return false;
    std::memcpy(&value, bytes.data(), sizeof(value));
    return true;
}

std::optional<std::uint64_t> translate(GuestPhysicalMemory &memory, std::uint64_t dtb,
                                       std::uint64_t va, const Dtb::PhysicalRanges &ranges) {
    const std::array<std::uint64_t, 4> indexes{(va >> 39) & 0x1ff, (va >> 30) & 0x1ff,
                                               (va >> 21) & 0x1ff, (va >> 12) & 0x1ff};
    std::uint64_t e = 0;
    if (!readU64(memory, (dtb & EntryMask) + indexes[0] * 8, e) || !plausible(e, ranges))
        return std::nullopt;
    if (!readU64(memory, (e & EntryMask) + indexes[1] * 8, e) || !plausible(e, ranges))
        return std::nullopt;
    if (e & LargePage)
        return (e & 0x000FFFFFC0000000ULL) + (va & 0x3fffffff);
    if (!readU64(memory, (e & EntryMask) + indexes[2] * 8, e) || !plausible(e, ranges))
        return std::nullopt;
    if (e & LargePage)
        return (e & 0x000FFFFFFFE00000ULL) + (va & 0x1fffff);
    if (!readU64(memory, (e & EntryMask) + indexes[3] * 8, e) || !plausible(e, ranges))
        return std::nullopt;
    return (e & EntryMask) + (va & 0xfff);
}

bool isPe(GuestPhysicalMemory &memory, std::uint64_t physical) {
    const std::uint64_t base = physical & ~(PageSize - 1);
    const std::size_t offset = static_cast<std::size_t>(physical & (PageSize - 1));
    std::array<std::uint8_t, PageSize> page{};
    if (memory.read(base, MutableBytes(page)) != 0 || offset + 0x40 > page.size())
        return false;
    if (page[offset] != 'M' || page[offset + 1] != 'Z')
        return false;
    std::uint32_t peOffset = 0;
    std::memcpy(&peOffset, page.data() + offset + 0x3c, sizeof(peOffset));
    const std::size_t signature = offset + peOffset;
    return signature + 4 <= page.size() && std::memcmp(page.data() + signature, "PE\0\0", 4) == 0;
}

bool readVirtual(GuestPhysicalMemory &memory, std::uint64_t dtb, std::uint64_t address,
                 std::uint8_t *output, std::size_t size, const Dtb::PhysicalRanges &ranges) {
    while (size) {
        const auto physical = translate(memory, dtb, address, ranges);
        if (!physical)
            return false;
        const std::size_t count = std::min<std::size_t>(
            size, PageSize - static_cast<std::size_t>(address & (PageSize - 1)));
        if (memory.read(*physical, MutableBytes(reinterpret_cast<char *>(output), count)) != 0)
            return false;
        address += count;
        output += count;
        size -= count;
    }
    return true;
}

bool isNtoskrnl(GuestPhysicalMemory &memory, std::uint64_t dtb, std::uint64_t base,
                const Dtb::PhysicalRanges &ranges) {
    std::array<std::uint8_t, PageSize> header{};
    if (!readVirtual(memory, dtb, base, header.data(), header.size(), ranges) || header[0] != 'M' ||
        header[1] != 'Z')
        return false;
    std::uint32_t peOffset = 0;
    std::memcpy(&peOffset, header.data() + 0x3c, sizeof(peOffset));
    if (peOffset > 0x800 || peOffset + 0x88 > header.size() ||
        std::memcmp(header.data() + peOffset, "PE\0\0", 4) != 0)
        return false;
    const std::size_t optional = peOffset + 24;
    std::uint16_t magic = 0;
    std::memcpy(&magic, header.data() + optional, sizeof(magic));
    const std::size_t exportDirectoryOffset = optional + (magic == 0x20b   ? 112
                                                          : magic == 0x10b ? 96
                                                                           : 0);
    if (!exportDirectoryOffset || exportDirectoryOffset + 8 > header.size())
        return false;
    std::uint32_t exportRva = 0;
    std::memcpy(&exportRva, header.data() + exportDirectoryOffset, sizeof(exportRva));
    if (!exportRva || exportRva > 0x40000000)
        return false;
    std::array<std::uint8_t, 16> exportDirectory{};
    if (!readVirtual(memory, dtb, base + exportRva, exportDirectory.data(), exportDirectory.size(),
                     ranges))
        return false;
    std::uint32_t nameRva = 0;
    std::memcpy(&nameRva, exportDirectory.data() + 12, sizeof(nameRva));
    if (!nameRva || nameRva > 0x40000000)
        return false;
    std::array<std::uint8_t, 32> name{};
    if (!readVirtual(memory, dtb, base + nameRva, name.data(), name.size(), ranges))
        return false;
    constexpr std::string_view expected = "ntoskrnl.exe";
    return std::equal(expected.begin(), expected.end(), name.begin(),
                      [](char a, std::uint8_t b) {
                          return static_cast<unsigned char>(std::tolower(
                                     static_cast<unsigned char>(a))) == std::tolower(b);
                      }) &&
           name[expected.size()] == 0;
}

std::vector<std::uint64_t> pml4Candidates(GuestPhysicalMemory &memory, std::uint64_t va,
                                          const Dtb::PhysicalRanges &ranges) {
    const std::uint64_t index = (va >> 39) & 0x1ff;
    std::vector<std::uint64_t> result;
    for (const auto &range : ranges) {
        for (std::uint64_t start = range.first; start < range.second;) {
            const std::size_t count = static_cast<std::size_t>(
                std::min<std::uint64_t>((range.second - start) / PageSize, BatchPages));
            if (!count)
                break;
            std::vector<std::uint64_t> entries(count);
            std::vector<ReadRequest> reads;
            reads.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                auto *bytes = reinterpret_cast<std::uint8_t *>(&entries[i]);
                reads.push_back(ReadRequest{start + i * PageSize + index * 8,
                                            MutableBytes(reinterpret_cast<char *>(bytes), 8)});
            }
            if (memory.readBatch(MutableReadRequests(reads)) == 0) {
                for (std::size_t i = 0; i < count; ++i)
                    if (plausible(entries[i], ranges))
                        result.push_back(start + i * PageSize);
            }
            start += count * PageSize;
        }
    }
    return result;
}
}

namespace Dtb {
std::uint64_t mask(std::uint64_t cr3) {
    return cr3 & PhysicalMask & ~0xfffULL;
}

std::optional<KernelStartBlock> findKernelStartBlock(GuestPhysicalMemory &memory) {
    constexpr std::size_t LowStubSize = 1024 * 1024;
    std::vector<std::uint8_t> lowMemory(LowStubSize);
    if (memory.read(0, MutableBytes(lowMemory)) != 0)
        return std::nullopt;
    for (std::size_t page = PageSize; page < lowMemory.size(); page += PageSize) {
        std::uint64_t signature{}, hint{}, dtb{};
        std::memcpy(&signature, lowMemory.data() + page, sizeof(signature));
        std::memcpy(&hint, lowMemory.data() + page + 0x70, sizeof(hint));
        std::memcpy(&dtb, lowMemory.data() + page + 0xa0, sizeof(dtb));
        if ((signature & 0xffffffffffff00ffULL) != 0x00000001000600e9ULL ||
            (hint & 0xfffff80000000003ULL) != 0xfffff80000000000ULL ||
            (dtb & 0xffffff0000000fffULL) != 0)
            continue;
        return KernelStartBlock{mask(dtb), hint};
    }
    return std::nullopt;
}

std::optional<PhysicalRanges> physicalRanges(const GuestPhysicalMemoryMetadata &metadata) {
    if (metadata.max_address == std::numeric_limits<std::uint64_t>::max())
        return std::nullopt;
    const std::uint64_t end = metadata.max_address + 1;
    if (end == metadata.real_size)
        return PhysicalRanges{{0, end}};
    if (end >= Q35HighStart && metadata.real_size >= Q35LowEnd &&
        end - Q35HighStart + Q35LowEnd == metadata.real_size)
        return PhysicalRanges{{0, Q35LowEnd}, {Q35HighStart, end}};
    return std::nullopt;
}

bool mapsPeImage(GuestPhysicalMemory &memory, std::uint64_t dtb, std::uint64_t imageBase,
                 const PhysicalRanges &ranges) {
    const auto physical = translate(memory, mask(dtb), imageBase, ranges);
    return physical && isPe(memory, *physical);
}

std::vector<std::uint64_t> recoverPeCandidates(GuestPhysicalMemory &memory, std::uint64_t imageBase,
                                               const PhysicalRanges &ranges) {
    std::vector<std::uint64_t> result;
    for (const auto candidate : pml4Candidates(memory, imageBase, ranges))
        if (mapsPeImage(memory, candidate, imageBase, ranges))
            result.push_back(candidate);
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

std::optional<std::uint64_t> findNtoskrnl(GuestPhysicalMemory &memory, std::uint64_t dtb,
                                          std::uint64_t virtualHint, const PhysicalRanges &ranges) {
    constexpr std::uint64_t LargeAlignment = 0x200000;
    constexpr std::uint64_t BackwardWindow = 0x100000000ULL;
    constexpr std::uint64_t ForwardWindow = 0x10000000ULL;
    if ((virtualHint >> 48) != 0xffff)
        return std::nullopt;
    const std::uint64_t origin = virtualHint & ~(LargeAlignment - 1);
    std::size_t mappedProbes = 0;
    std::size_t mzProbes = 0;
    const auto probe = [&](std::uint64_t candidate) {
        if (!translate(memory, mask(dtb), candidate, ranges))
            return false;
        ++mappedProbes;
        std::array<std::uint8_t, 2> magic{};
        if (readVirtual(memory, mask(dtb), candidate, magic.data(), magic.size(), ranges) &&
            magic[0] == 'M' && magic[1] == 'Z')
            ++mzProbes;
        return isNtoskrnl(memory, mask(dtb), candidate, ranges);
    };
    for (std::uint64_t distance = 0; distance <= BackwardWindow && origin >= distance;
         distance += LargeAlignment) {
        const std::uint64_t candidate = origin - distance;
        if (probe(candidate))
            return candidate;
    }
    for (std::uint64_t distance = LargeAlignment;
         distance <= ForwardWindow && origin <= UINT64_MAX - distance; distance += LargeAlignment) {
        const std::uint64_t candidate = origin + distance;
        if (probe(candidate))
            return candidate;
    }
    std::cerr << "  kernel PE search diagnostics: " << mappedProbes << " mapped 2 MiB probes, "
              << mzProbes << " MZ header(s)\n";
    if (mappedProbes == 0) {
        const std::array<std::uint64_t, 4> indexes{
            (virtualHint >> 39) & 0x1ff, (virtualHint >> 30) & 0x1ff, (virtualHint >> 21) & 0x1ff,
            (virtualHint >> 12) & 0x1ff};
        std::uint64_t table = mask(dtb);
        std::cerr << "  page-table trace: CR3=0x" << std::hex << table;
        for (std::size_t level = 0; level < indexes.size(); ++level) {
            std::uint64_t entry = 0;
            const std::uint64_t entryAddress = table + indexes[level] * 8;
            if (!readU64(memory, entryAddress, entry)) {
                std::cerr << " L" << (4 - level) << "[0x" << indexes[level] << "]@0x"
                          << entryAddress << "=<read-failed>";
                break;
            }
            std::cerr << " L" << (4 - level) << "[0x" << indexes[level] << "]@0x" << entryAddress
                      << "=0x" << entry;
            if (!(entry & Present))
                break;
            table = entry & EntryMask;
            if (level > 0 && (entry & LargePage))
                break;
        }
        std::cerr << std::dec << '\n';
    }
    return std::nullopt;
}
}
