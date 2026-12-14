#include "platform/pc/diagnostics/OffsetProbe.hpp"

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

struct RemoteVector {
    double x{};
    double y{};
    double z{};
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
    const auto cameraLocation = pointer(process, *world + Offsets::WorldCameraLocationPointer, "CameraLocation", output);
    if (cameraLocation) {
        const auto location = read<RemoteVector>(process, *cameraLocation);
        if (location) output << "CameraLocation vector: " << location->x << ',' << location->y << ',' << location->z << '\n';
    }
    pointer(process, *world + Offsets::WorldCameraRotationPointer, "CameraRotation", output);
    const auto seconds = read<double>(process, *world + Offsets::WorldSeconds);
    if (seconds) output << "WorldSeconds: " << *seconds << '\n';
    const auto levels = read<RemoteArray>(process, *world + Offsets::WorldLevels);
    if (!levels) return false;
    output << "WorldLevels: data=0x" << std::hex << levels->data << std::dec << " count=" << levels->count << " capacity=" << levels->capacity << '\n';
    if (levels->count < 0 || levels->capacity < levels->count || static_cast<std::size_t>(levels->count) > Config::MaximumActorCount || (levels->count && !plausiblePointer(levels->data))) return false;
    if (levels->count > 0) {
        const auto firstLevel = read<std::uint64_t>(process, levels->data);
        if (!firstLevel || !plausiblePointer(*firstLevel)) return false;
        output << "FirstLevel: 0x" << std::hex << *firstLevel << std::dec << '\n';
        const auto owningWorld = read<std::uint64_t>(process, *firstLevel + 0x120);
        output << "FirstLevel.OwningWorld: 0x" << std::hex << owningWorld.value_or(0) << std::dec << '\n';
        if (owningWorld != world) return false;
        const auto actors = read<RemoteArray>(process, *firstLevel + Offsets::LevelActors);
        if (!actors) return false;
        output << "FirstLevel.Actors: data=0x" << std::hex << actors->data << std::dec << " count=" << actors->count << " capacity=" << actors->capacity << '\n';
        if (actors->count < 0 || actors->capacity < actors->count || static_cast<std::size_t>(actors->count) > Config::MaximumActorCount || (actors->count && !plausiblePointer(actors->data))) return false;
    }
    const auto gameInstance = pointer(process, *world + Offsets::WorldOwningGameInstance, "GameInstance", output);
    if (gameInstance) {
        const auto localPlayers = read<RemoteArray>(process, *gameInstance + Offsets::GameInstanceLocalPlayers);
        if (localPlayers && localPlayers->count > 0 && plausiblePointer(localPlayers->data)) {
            const auto localPlayer = read<std::uint64_t>(process, localPlayers->data);
            if (localPlayer && plausiblePointer(*localPlayer)) {
                output << "LocalPlayer=0x" << std::hex << *localPlayer << std::dec << '\n';
                const auto controller = pointer(process, *localPlayer + Offsets::LocalPlayerPlayerController, "LocalController", output);
                if (controller) {
                    const auto manager = pointer(process, *controller + Offsets::PlayerControllerCameraManager, "CameraManager", output);
                    if (manager) {
                        const auto defaultFov = read<float>(process, *manager + Offsets::PlayerCameraManagerDefaultFov);
                        const auto cameraFov = read<float>(process, *manager + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov + Offsets::MinimalViewFov);
                        if (defaultFov) output << "CameraManager.DefaultFOV: " << *defaultFov << '\n';
                        if (cameraFov) output << "CameraManager.CameraCache.FOV: " << *cameraFov << '\n';
                    }
                    const auto acknowledgedPawn = read<std::uint64_t>(process, *controller + Offsets::PlayerControllerAcknowledgedPawn);
                    if (acknowledgedPawn) output << "AcknowledgedPawn: 0x" << std::hex << *acknowledgedPawn << std::dec << '\n';
                }
            }
        }
    }
    std::size_t sampledPawns = 0;
    for (std::int32_t index = 0; index < players->count && sampledPawns < 8; ++index) {
        const auto state = read<std::uint64_t>(process, players->data + static_cast<std::uint64_t>(index) * 8);
        if (!state || !plausiblePointer(*state)) continue;
        output << "PlayerState[" << index << "]: 0x" << std::hex << *state << std::dec << '\n';
        const auto stateClass = read<std::uint64_t>(process, *state + Offsets::ObjectClass);
        if (!stateClass || !plausiblePointer(*stateClass)) return false;
        const auto cdo = read<std::uint64_t>(process, *stateClass + Offsets::ClassDefaultObject);
        const auto cdoClass = cdo && plausiblePointer(*cdo) ? read<std::uint64_t>(process, *cdo + Offsets::ObjectClass) : std::nullopt;
        output << "PlayerState.Class: 0x" << std::hex << *stateClass << " CDO=0x" << cdo.value_or(0) << std::dec << " valid=" << (cdoClass && *cdoClass == *stateClass) << '\n';
        if (!cdoClass || *cdoClass != *stateClass) return false;
        const auto pawn = read<std::uint64_t>(process, *state + Offsets::PlayerStatePawnPrivate);
        if (!pawn || !plausiblePointer(*pawn)) continue;
        const auto vtable = read<std::uint64_t>(process, *pawn);
        const auto root = read<std::uint64_t>(process, *pawn + Offsets::ActorRootComponent);
        const auto mesh = read<std::uint64_t>(process, *pawn + Offsets::PlayerPawnMesh);
        output << "pawn probe index=" << index << " state=0x" << std::hex << *state << " pawn=0x" << *pawn << " vtable=0x" << vtable.value_or(0) << " root=0x" << root.value_or(0) << " mesh=0x" << mesh.value_or(0) << std::dec << '\n';
        if (mesh && plausiblePointer(*mesh)) {
            const auto renderTime = read<float>(process, *mesh + Offsets::PrimitiveComponentLastRenderTimeOnScreen);
            if (renderTime) {
                output << "  Mesh.LastRenderTimeOnScreen: " << *renderTime;
                if (seconds) output << " age=" << *seconds - static_cast<double>(*renderTime);
                output << '\n';
            }
        }
        ++sampledPawns;
    }
    return true;
}
}
