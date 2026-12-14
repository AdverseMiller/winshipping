#include "names/UnrealNamePool.hpp"
#include "names/NameCodec.hpp"

#include "memory/ProcessMemory.hpp"
#include "Offsets.hpp"

#include <algorithm>

namespace Winshipping::Names {
namespace {

bool plausible(std::uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x0000800000000000ULL && !(pointer & 1); }

template <typename T>
std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    if (memory.read(address, MutableBytes(reinterpret_cast<char*>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

}

UnrealNamePool::UnrealNamePool(ProcessMemory& memory, std::uint64_t imageBase) : memory_(memory) {
    if (!plausible(imageBase)) return;
    table_ = imageBase + Offsets::NamePoolTableRva;
    const auto block = read<std::uint32_t>(memory_, table_ - 8);
    const auto cursor = read<std::uint32_t>(memory_, table_ - 4);
    if (!block || !cursor || *block > 0x4000 || *cursor > 0x20000) return;
    currentBlock_ = *block;
    valid_ = true;
    if (byIndex(0, 0) != std::optional<std::string>("None")) valid_ = false;
}

std::optional<std::string> UnrealNamePool::resolve(std::uint32_t encoded) {
    if (!valid_ || !encoded) return std::nullopt;
    return byIndex(decodeIndex(encoded), 0);
}

std::optional<std::string> UnrealNamePool::byIndex(std::uint32_t index, unsigned depth) {
    if (depth >= 8 || (index >> 16) > currentBlock_) return std::nullopt;
    if (const auto found = cache_.find(index); found != cache_.end()) return found->second;
    const auto block = read<std::uint64_t>(memory_, table_ + static_cast<std::uint64_t>(index >> 16) * 8);
    if (!block || !plausible(*block)) return std::nullopt;
    const auto address = *block + static_cast<std::uint64_t>(static_cast<std::uint16_t>(index)) * 2;
    const auto header = read<std::uint16_t>(memory_, address);
    if (!header) return std::nullopt;
    const auto length = static_cast<std::uint16_t>(((*header >> Offsets::NameLengthShift) & 1023U) ^ Offsets::NameLengthXor);
    if (!length) {
        const auto base = read<std::uint32_t>(memory_, address + (Offsets::NameLengthShift ? 2U : 6U));
        return base && decodeIndex(*base) != index ? byIndex(decodeIndex(*base), depth + 1) : std::nullopt;
    }
    if ((Offsets::NameLengthShift && (*header & 1U)) || length > 1023U) return std::nullopt;
    std::string encoded(length, '\0');
    if (memory_.read(address + 2, MutableBytes(encoded.data(), encoded.size())) != 0) return std::nullopt;
    auto name = decodeBytes(encoded);
    if (!std::all_of(name.begin(), name.end(), [](unsigned char character) { return character >= 0x20 && character < 0x7F; })) return std::nullopt;
    cache_.emplace(index, name);
    return name;
}

}
