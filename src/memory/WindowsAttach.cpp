#include "memory/WindowsAttach.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <iostream>
#include <optional>
#include <vector>

namespace Winshipping {
namespace {
constexpr std::uint64_t HighestUserAddress = 0x00007FFFFFFFFFFFULL;

std::optional<std::uint64_t> readPointer(GuestProcess &process, std::uint64_t address) {
    std::uint64_t value{};
    if (process.read(address, MutableBytes(reinterpret_cast<std::uint8_t *>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

std::optional<std::string> readModuleName(GuestProcess &process, std::uint64_t entry) {
    std::array<std::uint8_t, 16> unicode{};
    if (process.read(entry + 0x58, MutableBytes(unicode)) != 0) return std::nullopt;
    std::uint16_t length{}, maximum{};
    std::uint64_t buffer{};
    std::memcpy(&length, unicode.data(), sizeof(length));
    std::memcpy(&maximum, unicode.data() + 2, sizeof(maximum));
    std::memcpy(&buffer, unicode.data() + 8, sizeof(buffer));
    if (!length || (length & 1) || length > maximum || length > 512 || buffer < 0x10000 || buffer > HighestUserAddress) return std::nullopt;
    std::vector<char16_t> characters(length / 2);
    if (process.read(buffer, MutableBytes(reinterpret_cast<std::uint8_t *>(characters.data()), length)) != 0) return std::nullopt;
    std::string name;
    name.reserve(characters.size());
    for (const auto character : characters) {
        if (character > 0x7f) return std::nullopt;
        name.push_back(static_cast<char>(character));
    }
    return name;
}

bool sameName(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) return false;
    return std::equal(left.begin(), left.end(), right.begin(), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); });
}
}

bool matchesProcessImage(WindowsKernel &os, const WindowsProcessInfo &info, GuestProcess &process, std::uint64_t imageBase, std::string_view expectedName) {
    std::array<std::uint8_t, 0x500> eprocess{};
    if (os.read(info.address, MutableBytes(eprocess)) != 0) return false;
    for (std::size_t offset = 0x200; offset + sizeof(std::uint64_t) <= eprocess.size(); offset += sizeof(std::uint64_t)) {
        std::uint64_t peb{};
        std::memcpy(&peb, eprocess.data() + offset, sizeof(peb));
        if (peb < 0x10000 || peb > HighestUserAddress || (peb & 7)) continue;
        const auto pebImage = readPointer(process, peb + 0x10);
        if (!pebImage || *pebImage != imageBase) continue;
        const auto ldr = readPointer(process, peb + 0x18);
        if (!ldr || *ldr < 0x10000 || *ldr > HighestUserAddress) continue;
        const auto first = readPointer(process, *ldr + 0x10);
        if (!first || *first < 0x10000 || *first > HighestUserAddress || *first == *ldr + 0x10) continue;
        const auto moduleBase = readPointer(process, *first + 0x30);
        const auto moduleName = readModuleName(process, *first);
        if (moduleBase && *moduleBase == imageBase && moduleName && sameName(*moduleName, expectedName)) return true;
    }
    return false;
}
bool attachWindowsKernel(const std::string &domain, GuestPhysicalMemory &physical, Dtb::PhysicalRanges &ranges, WindowsKernel &os, std::string &error) {
    physical = GuestPhysicalMemory::openQemu(domain, error);
    if (!physical) return false;
    const auto foundRanges = Dtb::physicalRanges(physical.metadata());
    if (!foundRanges) {
        error = "unsupported guest physical memory layout";
        return false;
    }
    ranges = *foundRanges;
    const auto start = Dtb::findKernelStartBlock(physical);
    if (!start) {
        error = "could not find a Windows kernel CR3 in guest low memory";
        return false;
    }
    std::cerr << "native Windows attachment trying kernel DTB 0x" << std::hex << start->dtb << " with hint 0x" << start->hint << std::dec << '\n';
    if (WindowsKernel::create(physical, start->dtb, start->hint, os, error)) return true;
    const auto kernelBase = Dtb::findNtoskrnl(physical, start->dtb, start->hint, ranges);
    if (!kernelBase) return false;
    std::cerr << "verified ntoskrnl.exe at 0x" << std::hex << *kernelBase << std::dec << '\n';
    return WindowsKernel::create(physical, start->dtb, *kernelBase, os, error);
}
}
