#include "Offsets.hpp"
#include "platform/ps4/MeshBoundsProbe.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <unordered_map>

namespace {

constexpr std::uint64_t State = 0x10010000;
constexpr std::uint64_t Pawn = 0x10020000;
constexpr std::uint64_t Root = 0x10030000;
constexpr std::uint64_t Mesh = 0x10040000;

struct Bounds { Winshipping::Ps4::RelativePosition origin; Winshipping::Ps4::RelativePosition extent; double radius; };
static_assert(sizeof(Bounds) == 0x38);

class FixtureMemory final : public ProcessMemory {
public:
    std::size_t writes{};
    std::size_t boundsReads{};
    bool moveSecondBounds{};

    int read(std::uint64_t address, MutableBytes output) override {
        if (address == Mesh + Offsets::SkinnedMeshCachedWorldOrLocalBounds && ++boundsReads == 2 && moveSecondBounds) put(address, Bounds{{1055.0, 2000.0, 3090.0}, {35.0, 35.0, 90.0}, 110.0});
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto byte = bytes_.find(address + index);
            if (byte == bytes_.end()) return -1;
            output.data()[index] = byte->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { ++writes; return -1; }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes_[address + index] = source[index];
    }

private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
};

struct Fixture {
    FixtureMemory memory;
    Winshipping::Ps4::PlayerProbeResult players;

    Fixture() {
        players.players.push_back({State, Pawn, Root, Mesh, 7, 0, Winshipping::Ps4::RelativePosition{1000.0, 2000.0, 3000.0}, std::nullopt});
        memory.put(State + Offsets::PlayerStatePawnPrivate, Pawn);
        memory.put(Pawn + Offsets::ActorRootComponent, Root);
        memory.put(Pawn + Offsets::PlayerPawnMesh, Mesh);
        memory.put(Root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
        memory.put(Root + Offsets::SceneComponentRelativeLocation, Winshipping::Ps4::RelativePosition{1000.0, 2000.0, 3000.0});
        memory.put(Mesh + Offsets::SkinnedMeshBoundsFlags, Offsets::SkinnedMeshWorldBoundsValidMask);
        memory.put(Mesh + Offsets::SkinnedMeshCachedWorldOrLocalBounds, Bounds{{1005.0, 2000.0, 3090.0}, {35.0, 35.0, 90.0}, 110.0});
    }
};

}

int main() {
    std::string error;
    Fixture valid;
    auto result = Winshipping::Ps4::probeMeshBounds(valid.memory, valid.players, error);
    assert(result && result->attempted == 1 && result->candidates.size() == 1 && result->candidates[0].pawn == Pawn);
    assert(std::abs(result->candidates[0].originFromRoot - std::hypot(5.0, 90.0)) < 0.01 && valid.memory.writes == 0);

    Fixture flagUnset;
    flagUnset.memory.put(Mesh + Offsets::SkinnedMeshBoundsFlags, std::uint8_t{0});
    result = Winshipping::Ps4::probeMeshBounds(flagUnset.memory, flagUnset.players, error);
    assert(result && result->candidates.empty() && result->worldFlagUnset == 1 && flagUnset.memory.boundsReads == 1);

    Fixture attached;
    attached.memory.put(Root + Offsets::SceneComponentAttachParent, std::uint64_t{0x10050000});
    result = Winshipping::Ps4::probeMeshBounds(attached.memory, attached.players, error);
    assert(result && result->candidates.empty() && result->attached == 1);

    Fixture invalidExtent;
    invalidExtent.memory.put(Mesh + Offsets::SkinnedMeshCachedWorldOrLocalBounds, Bounds{{1005.0, 2000.0, 3090.0}, {0.0, 35.0, 90.0}, 110.0});
    result = Winshipping::Ps4::probeMeshBounds(invalidExtent.memory, invalidExtent.players, error);
    assert(result && result->candidates.empty() && result->implausible == 1);

    Fixture localSpace;
    localSpace.memory.put(Mesh + Offsets::SkinnedMeshCachedWorldOrLocalBounds, Bounds{{5.0, 0.0, 90.0}, {35.0, 35.0, 90.0}, 110.0});
    result = Winshipping::Ps4::probeMeshBounds(localSpace.memory, localSpace.players, error);
    assert(result && result->candidates.empty() && result->implausible == 1);

    Fixture moving;
    moving.memory.moveSecondBounds = true;
    result = Winshipping::Ps4::probeMeshBounds(moving.memory, moving.players, error);
    assert(result && result->candidates.empty() && result->changed == 1);

    Fixture stale;
    stale.memory.put(Pawn + Offsets::PlayerPawnMesh, std::uint64_t{0x10050000});
    result = Winshipping::Ps4::probeMeshBounds(stale.memory, stale.players, error);
    assert(result && result->candidates.empty() && result->stale == 1 && stale.memory.boundsReads == 0);

    Fixture drifted;
    drifted.players.arrayDrifted = true;
    assert(!Winshipping::Ps4::probeMeshBounds(drifted.memory, drifted.players, error) && error.find("stable PlayerArray") != std::string::npos);
    assert(!Winshipping::Ps4::probeMeshBounds(drifted.memory, valid.players, error, 33) && error.find("1..32") != std::string::npos);
    std::cout << "PS4 mesh bounds probe tests passed\n";
}
