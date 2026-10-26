#include "diagnostics/OffsetProbe.hpp"

#include "Config.hpp"
#include "Offsets.hpp"

#include <cstdint>
#include <optional>
#include <ostream>
#include <string_view>

namespace OffsetProbe {
namespace {
struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

bool plausiblePointer(std::uint64_t address) {
    return address >= 0x10000 && address <= 0x00007FFFFFFFFFFFULL && (address & 7) == 0;
}

template <typename T> std::optional<T> read(GuestProcess &process, std::uint64_t address) {
    T value{};
    if (process.read(address, MutableBytes(reinterpret_cast<std::uint8_t *>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

std::optional<std::uint64_t> pointer(GuestProcess &process, std::uint64_t address, std::string_view label, std::ostream &output) {
    const auto value = read<std::uint64_t>(process, address);
    output << label << " at 0x" << std::hex << address << std::dec << ": ";
    if (!value) {
        output << "unreadable\n";
        return std::nullopt;
    }
    output << "0x" << std::hex << *value << std::dec;
    if (!plausiblePointer(*value)) {
        output << " (not a plausible pointer)\n";
        return std::nullopt;
    }
    output << '\n';
    return value;
}
}

bool run(GuestProcess &process, std::uint64_t imageBase, std::ostream &output) {
    output << "offset probe: image=0x" << std::hex << imageBase << " GEngineRVA=0x" << Offsets::GEngine << std::dec << '\n';
    const auto engine = pointer(process, imageBase + Offsets::GEngine, "GEngine", output);
    if (!engine) return false;
    const auto viewport = pointer(process, *engine + Offsets::GameViewport, "GameViewport", output);
    if (!viewport) return false;
    const auto world = pointer(process, *viewport + Offsets::ViewportWorld, "World", output);
    if (!world) return false;
    const auto gameState = pointer(process, *world + Offsets::WorldGameState, "GameState", output);
    if (!gameState) return false;
    const auto players = read<RemoteArray>(process, *gameState + Offsets::GameStatePlayerArray);
    output << "PlayerArray at 0x" << std::hex << *gameState + Offsets::GameStatePlayerArray << std::dec << ": ";
    if (!players) {
        output << "unreadable\n";
        return false;
    }
    output << "data=0x" << std::hex << players->data << std::dec << " count=" << players->count << " capacity=" << players->capacity << '\n';
    if (players->count < 0 || players->capacity < players->count || static_cast<std::size_t>(players->count) > Config::MaximumActorCount || (players->count && !plausiblePointer(players->data))) return false;
    return true;
}
}
