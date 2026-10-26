#include "memory/Dtb.hpp"
#include "memory/NativeMemory.hpp"

#include <cstdint>
#include <iostream>
#include <limits>

int main() {
    if (!windowsProcessNameMatches("FortniteClient-", "FortniteClient-Win64-Shipping.exe")) return 1;
    if (!windowsProcessNameMatches("FortniteClient", "FortniteClient-Win64-Shipping.exe")) return 1;
    if (windowsProcessNameMatches("FortniteClient-", "Unrelated-Win64-Shipping.exe")) return 1;
    if (windowsProcessNameMatches("", "FortniteClient-Win64-Shipping.exe")) return 1;

    constexpr std::uint64_t gib = 1024ULL * 1024ULL * 1024ULL;
    const GuestPhysicalMemoryMetadata q35{18 * gib - 1, 16 * gib, false};
    const auto ranges = Dtb::physicalRanges(q35);
    if (!ranges || ranges->size() != 2 || (*ranges)[0].first != 0 || (*ranges)[0].second != 2 * gib || (*ranges)[1].first != 4 * gib || (*ranges)[1].second != 18 * gib) return 1;
    if (Dtb::physicalRanges({std::numeric_limits<std::uint64_t>::max(), 0, true})) return 1;
    if (Dtb::mask(0xfff0000000123fffULL) != 0x123000ULL) return 1;
    std::cout << "native memory name, CR3, and q35 layout tests passed\n";
}
