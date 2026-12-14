#include "platform/ps4/display/shell/runtime/RemoteTarget.hpp"

#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <string>

using namespace Winshipping::Ps4::Shell;

static_assert(sizeof(RemoteMapEntry) == 58);
static_assert(offsetof(RemoteMapEntry, name) == 0);
static_assert(offsetof(RemoteMapEntry, begin) == 32);
static_assert(offsetof(RemoteMapEntry, protection) == 56);

namespace {

struct Fixture {
    std::int32_t pid{66};
    std::uint64_t base{0x400000};
    bool validTitle{true};
    bool validBuild{true};
    bool duplicate{};
    unsigned reads{};
};

Fixture* active;

bool list(void* context, RemoteProcessEntry* entries, std::size_t capacity, std::size_t& count) {
    const auto& fixture = *static_cast<Fixture*>(context);
    if (capacity < 2) return false;
    std::memcpy(entries[0].name, "eboot.bin", 10);
    entries[0].pid = fixture.pid;
    if (fixture.duplicate) {
        std::memcpy(entries[1].name, "eboot.bin", 10);
        entries[1].pid = fixture.pid + 1;
    }
    count = fixture.duplicate ? 2 : 1;
    return true;
}

bool info(void* context, std::int32_t pid, RemoteProcessInfo& result) {
    const auto& fixture = *static_cast<Fixture*>(context);
    result.pid = pid;
    std::memcpy(result.name, "eboot.bin", 10);
    std::memcpy(result.titleId, fixture.validTitle ? "CUSA07022" : "CUSA00000", 10);
    return true;
}

bool maps(void* context, std::int32_t, RemoteMapEntry* entries, std::size_t count) {
    const auto& fixture = *static_cast<Fixture*>(context);
    if (count < 2) return false;
    entries[0].begin = fixture.base;
    entries[0].end = fixture.base + 0xee00000;
    entries[0].protection = 5;
    std::memcpy(entries[0].name, "executable", 11);
    return true;
}

std::int32_t read(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length) {
    if (!active || pid < active->pid || address != active->base + Offsets::BuildStringRva || length != 96) return -1;
    ++active->reads;
    auto* bytes = static_cast<std::uint8_t*>(destination);
    if (!active->validBuild) return -1;
    for (std::size_t index = 0; index < Offsets::BuildString.size(); ++index) bytes[index * 2] = static_cast<std::uint8_t>(Offsets::BuildString[index]);
    return 0;
}

RemoteTargetOps ops(Fixture& fixture) {
    active = &fixture;
    return RemoteTargetOps{&fixture, list, info, maps, read};
}

}

int main() {
    Fixture fixture;
    std::string error;
    RemoteDiscoveryStage stage{};
    auto found = discoverRemoteTarget(ops(fixture), error, &stage);
    assert(found && found->pid == 66 && found->imageBase == 0x400000 && fixture.reads >= 2);
    assert(stage == RemoteDiscoveryStage::Ready);
    assert(remoteTargetStillCurrent(ops(fixture), *found, error));
    fixture.base = 0x32000000;
    assert(!remoteTargetStillCurrent(ops(fixture), *found, error));
    found = discoverRemoteTarget(ops(fixture), error);
    assert(found && found->imageBase == fixture.base);
    fixture.validTitle = false;
    assert(!discoverRemoteTarget(ops(fixture), error, &stage));
    assert(stage == RemoteDiscoveryStage::Candidate);
    fixture.validTitle = true;
    fixture.validBuild = false;
    assert(!discoverRemoteTarget(ops(fixture), error, &stage));
    assert(stage == RemoteDiscoveryStage::Image);
    fixture.validBuild = true;
    fixture.duplicate = true;
    assert(!discoverRemoteTarget(ops(fixture), error, &stage));
    assert(stage == RemoteDiscoveryStage::Duplicate);
}
