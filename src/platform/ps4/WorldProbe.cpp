#include "platform/ps4/WorldProbe.hpp"

#include "Offsets.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4 {
namespace {

bool validPointer(std::uint64_t pointer) {
    return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && !(pointer & 7U);
}

std::optional<std::uint64_t> pointerAt(ProcessMemory& memory, std::uint64_t address) {
    std::uint64_t pointer{};
    if (memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&pointer), sizeof(pointer)}) != 0 || !validPointer(pointer)) return std::nullopt;
    return pointer;
}

bool validateBuild(ProcessMemory& memory, std::uint64_t imageBase, std::string& error) {
    std::array<std::uint8_t, 96> bytes{};
    if (memory.read(imageBase + Offsets::BuildStringRva, MutableBytes{bytes}) != 0) { error = "PS4 build string is unreadable"; return false; }
    std::string observed;
    for (std::size_t index = 0; index + 1 < bytes.size(); index += 2) {
        if (bytes[index] == 0 && bytes[index + 1] == 0) break;
        if (bytes[index + 1] != 0 || bytes[index] < 0x20 || bytes[index] > 0x7e) { error = "PS4 build string has unexpected encoding"; return false; }
        observed.push_back(static_cast<char>(bytes[index]));
    }
    if (observed != Offsets::BuildString) { error = "PS4 build is " + observed + ", expected " + std::string(Offsets::BuildString); return false; }
    return true;
}

}

std::optional<WorldProbe> probeWorld(ProcessMemory& memory, std::uint64_t imageBase, std::string& error) {
    if (!validateBuild(memory, imageBase, error)) return std::nullopt;
    const auto engine = pointerAt(memory, imageBase + Offsets::GEngine);
    const auto viewport = engine ? pointerAt(memory, *engine + Offsets::GameViewport) : std::nullopt;
    const auto world = viewport ? pointerAt(memory, *viewport + Offsets::ViewportWorld) : std::nullopt;
    const auto gameState = world ? pointerAt(memory, *world + Offsets::WorldGameState) : std::nullopt;
    if (!engine || !viewport || !world || !gameState) { error = "PS4 GEngine to GameState pointer chain is incomplete"; return std::nullopt; }
    std::array<std::uint8_t, 16> playerArray{};
    if (memory.read(*gameState + Offsets::GameStatePlayerArray, MutableBytes{playerArray}) != 0) { error = "PS4 PlayerArray is unreadable"; return std::nullopt; }
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
    std::memcpy(&data, playerArray.data(), sizeof(data));
    std::memcpy(&count, playerArray.data() + 8, sizeof(count));
    std::memcpy(&capacity, playerArray.data() + 12, sizeof(capacity));
    if (count < 0 || count > 256 || capacity < count || capacity > 4096 || (count && !validPointer(data))) { error = "PS4 PlayerArray has invalid bounds"; return std::nullopt; }
    if (count) {
        std::uint64_t firstPlayer{};
        if (memory.read(data, MutableBytes{reinterpret_cast<std::uint8_t*>(&firstPlayer), sizeof(firstPlayer)}) != 0) { error = "PS4 PlayerArray data is unreadable"; return std::nullopt; }
        if (!validPointer(firstPlayer)) { error = "PS4 PlayerArray begins with an invalid player pointer"; return std::nullopt; }
    }
    return WorldProbe{*engine, *viewport, *world, *gameState, count};
}

}
