#include "platform/ps4/display/ingame/PassiveImportInspection.hpp"

#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace {

using namespace Winshipping::Ps4::Ingame;

constexpr std::uint64_t Eboot = 0x32000000u;
constexpr std::uint64_t Gnm = 0x800474000u;
constexpr std::uint64_t VideoOut = 0x800454000u;
constexpr std::uint64_t Plugin = 0x900000000u;
constexpr std::uint64_t Callback = Plugin + 0x1230u;

struct Fixture {
    std::map<std::uint64_t, std::vector<std::uint8_t>> memory;
    std::array<ImportModule, 3> modules{};
    std::array<ImportRegion, 4> regions{};
    int identityCalls{};
    int moduleCalls{};
    int slotReads{};
    bool replaceModuleOnSecondSample{};
    bool replaceSlotOnSecondSample{};
    bool changePidAtEnd{};

    static bool identity(void* raw, std::int32_t& pid, std::uint64_t& base) {
        auto& fixture = *static_cast<Fixture*>(raw);
        ++fixture.identityCalls;
        pid = fixture.changePidAtEnd && fixture.identityCalls == 3 ? 73 : 72;
        base = Eboot;
        return true;
    }

    static bool list(void* raw, ImportModule* output, std::size_t capacity, std::size_t& count) {
        auto& fixture = *static_cast<Fixture*>(raw);
        ++fixture.moduleCalls;
        if (capacity < fixture.modules.size()) return false;
        if (fixture.replaceModuleOnSecondSample && fixture.moduleCalls == 2) fixture.modules[1].handle = 44;
        count = fixture.modules.size();
        for (std::size_t index = 0; index < count; ++index) output[index] = fixture.modules[index];
        return true;
    }

    static bool read(void* raw, std::uint64_t address, void* output, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(raw);
        if (address == Eboot + 0x10CB2908u || address == Eboot + 0x10CAEAC8u || address == Eboot + 0x10CAEA68u || address == Eboot + 0x10CAE528u) {
            ++fixture.slotReads;
            if (fixture.replaceSlotOnSecondSample && fixture.slotReads == 2) {
                auto& value = fixture.memory.at(address);
                const std::uint64_t replacement = Gnm + 0x1810u;
                std::memcpy(value.data(), &replacement, sizeof(replacement));
            }
        }
        const auto found = fixture.memory.find(address);
        if (found == fixture.memory.end() || bytes > found->second.size()) return false;
        std::memcpy(output, found->second.data(), bytes);
        return true;
    }

    static bool query(void* raw, std::uint64_t address, ImportRegion& output) {
        auto& fixture = *static_cast<Fixture*>(raw);
        for (const auto& region : fixture.regions) {
            if (region.begin <= address && address < region.end) { output = region; return true; }
        }
        return false;
    }

    PassiveImportInspectionOps ops() { return {this, identity, list, read, query}; }
};

ImportModule module(std::uint32_t handle, const char* name, ImportRegion first, ImportRegion second = {}) {
    ImportModule result{};
    result.handle = handle;
    std::memcpy(result.name.data(), name, std::strlen(name) + 1u);
    result.segments[0] = first;
    result.segmentCount = 1;
    if (second.end) { result.segments[1] = second; result.segmentCount = 2; }
    result.fingerprint[0] = static_cast<std::uint8_t>(handle);
    return result;
}

void setName(ImportModule& module, const char* name) {
    const std::size_t length = std::strlen(name);
    assert(length < module.name.size());
    module.name.fill('\0');
    std::memcpy(module.name.data(), name, length);
}

template <class T> void set(Fixture& fixture, std::uint64_t address, T value) {
    auto& bytes = fixture.memory[address];
    bytes.resize(sizeof(value));
    std::memcpy(bytes.data(), &value, sizeof(value));
}

Fixture makeFixture(PassiveImport which) {
    Fixture fixture{};
    const ImportRegion code{Eboot, Eboot + 0xEA30000u, 5};
    const ImportRegion data{Eboot + 0xEC00000u, Eboot + 0x10E00000u, 1};
    const ImportRegion library = which == PassiveImport::GnmSubmitAndFlip ? ImportRegion{Gnm, Gnm + 0xC000u, 5} : ImportRegion{VideoOut, VideoOut + 0x18000u, 5};
    const ImportRegion plugin{Plugin, Plugin + 0x5000u, 5};
    fixture.modules = {module(1, "eboot.bin", code, data), module(2, which == PassiveImport::GnmSubmitAndFlip ? "libSceGnmDriverForNeoMode.sprx" : "libSceVideoOut.sprx", library), module(3, "NativeSnapshotProbe.prx", plugin)};
    fixture.regions = {code, data, which == PassiveImport::GnmSubmitAndFlip ? library : which == PassiveImport::VideoOutClose ? ImportRegion{VideoOut + 0xC000u, VideoOut + 0x10000u, 5} : ImportRegion{VideoOut + 0x8000u, VideoOut + 0xC000u, 5}, plugin};
    const auto expected = Offsets::BuildString;
    auto& build = fixture.memory[Eboot + Offsets::BuildStringRva];
    build.resize((expected.size() + 1u) * 2u);
    for (std::size_t index = 0; index < expected.size(); ++index) build[index * 2u] = static_cast<std::uint8_t>(expected[index]);
    const std::uint64_t thunkRva = which == PassiveImport::GnmSubmitAndFlip ? 0x0D38D620u : which == PassiveImport::VideoOutRegister ? 0x0D3859A0u : which == PassiveImport::VideoOutUnregister ? 0x0D3858E0u : 0x0D384E60u;
    const std::uint64_t slotRva = which == PassiveImport::GnmSubmitAndFlip ? 0x10CB2908u : which == PassiveImport::VideoOutRegister ? 0x10CAEAC8u : which == PassiveImport::VideoOutUnregister ? 0x10CAEA68u : 0x10CAE528u;
    const std::uint64_t offset = which == PassiveImport::GnmSubmitAndFlip ? 0x1690u : which == PassiveImport::VideoOutRegister ? 0xB620u : which == PassiveImport::VideoOutUnregister ? 0xB5A0u : 0xC0E0u;
    auto& thunk = fixture.memory[Eboot + thunkRva];
    thunk.resize(16u, 0xCCu);
    thunk[0] = 0xFFu;
    thunk[1] = 0x25u;
    const std::int32_t displacement = static_cast<std::int32_t>(slotRva - thunkRva - 6u);
    std::memcpy(thunk.data() + 2u, &displacement, sizeof(displacement));
    set(fixture, Eboot + slotRva, library.begin + offset);
    return fixture;
}

bool inspect(Fixture& fixture, PassiveImport which, PassiveImportSnapshot& output, PassiveImportFailure* failure = nullptr, std::uint64_t callback = Callback) { return inspectPassiveImport(which, callback, fixture.ops(), output, failure); }

}

int main() {
    for (const auto which : {PassiveImport::GnmSubmitAndFlip, PassiveImport::VideoOutRegister, PassiveImport::VideoOutUnregister, PassiveImport::VideoOutClose}) {
        auto fixture = makeFixture(which);
        PassiveImportSnapshot output{};
        PassiveImportFailure failure{PassiveImportFailure::InvalidOperations};
        assert(inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::None);
        assert(output.pid == 72 && output.imageBase == Eboot && output.callbackAddress == Callback && output.callbackModule.handle == 3);
        assert(fixture.identityCalls == 3 && fixture.moduleCalls == 2 && fixture.slotReads == 2);
        const char* alias = which == PassiveImport::GnmSubmitAndFlip ? "libSceGnmDriverForNeoMode.prx" : "libSceVideoOut.prx";
        const std::array<const char*, 4> deceptive = which == PassiveImport::GnmSubmitAndFlip ? std::array<const char*, 4>{"libSceGnmDriverForNeoMode.prx.extra", "libSceGnmDriverForNeoMode.sprx.extra", "libSceGnmDriverForNeoModeX.prx", "libSceGnmDriverX.prx"} : std::array<const char*, 4>{"libSceVideoOut.prx.extra", "libSceVideoOut.sprx.extra", "libSceVideoOutX.prx", "libSceVideoOut"};
        fixture = makeFixture(which);
        setName(fixture.modules[1], alias);
        assert(inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::None && std::strcmp(output.library.name.data(), alias) == 0);
        if (which == PassiveImport::GnmSubmitAndFlip) {
            for (const char* shortName : {"libSceGnmDriver.sprx", "libSceGnmDriver.prx"}) {
                fixture = makeFixture(which);
                setName(fixture.modules[1], shortName);
                assert(inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::None && std::strcmp(output.library.name.data(), shortName) == 0);
            }
        }
        fixture = makeFixture(which);
        setName(fixture.modules[1], alias);
        fixture.modules[1].fingerprint.fill(0u);
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::LibraryFingerprintMissing);
        fixture = makeFixture(which);
        setName(fixture.modules[2], alias);
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::DuplicateModule);
        for (const char* name : deceptive) {
            fixture = makeFixture(which);
            setName(fixture.modules[1], name);
            assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::LibraryModuleMissing);
        }
        fixture = makeFixture(which);
        fixture.memory[Eboot + Offsets::BuildStringRva][0] = 'X';
        assert(!inspect(fixture, which, output, &failure) && output.pid == 0 && failure == PassiveImportFailure::BuildMismatch);
        fixture = makeFixture(which);
        fixture.regions[1].protection = 3;
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::RegionMismatch);
        fixture = makeFixture(which);
        fixture.modules[2].segments[0].protection = 1;
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::CallbackModuleMissing);
        fixture = makeFixture(which);
        fixture.modules[0].name[0] = 'x';
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::ExecutableModuleMissing);
        fixture = makeFixture(which);
        fixture.modules[1].name[0] = 'x';
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::LibraryModuleMissing);
        fixture = makeFixture(which);
        fixture.replaceModuleOnSecondSample = true;
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::SnapshotChanged);
        fixture = makeFixture(which);
        fixture.changePidAtEnd = true;
        assert(!inspect(fixture, which, output, &failure) && failure == PassiveImportFailure::FinalIdentityChanged);
        fixture = makeFixture(which);
        assert(!inspect(fixture, which, output, &failure, Eboot + 0x1000u) && failure == PassiveImportFailure::ModuleAlias);
    }
    auto fixture = makeFixture(PassiveImport::GnmSubmitAndFlip);
    PassiveImportSnapshot output{};
    PassiveImportFailure failure{};
    for (std::size_t index = 0; index < 3u; ++index) {
        fixture = makeFixture(PassiveImport::GnmSubmitAndFlip);
        fixture.modules[index].handle = 0u;
        assert(inspect(fixture, PassiveImport::GnmSubmitAndFlip, output, &failure) && failure == PassiveImportFailure::None);
        assert((index == 0u && output.executable.handle == 0u) || (index == 1u && output.library.handle == 0u) || (index == 2u && output.callbackModule.handle == 0u));
    }
    fixture = makeFixture(PassiveImport::GnmSubmitAndFlip);
    fixture.modules[0].handle = 0u;
    fixture.modules[1].handle = 0u;
    assert(!inspect(fixture, PassiveImport::GnmSubmitAndFlip, output, &failure) && failure == PassiveImportFailure::ModuleAlias);
    fixture = makeFixture(PassiveImport::GnmSubmitAndFlip);
    fixture.replaceSlotOnSecondSample = true;
    assert(!inspect(fixture, PassiveImport::GnmSubmitAndFlip, output, &failure) && failure == PassiveImportFailure::TargetOffsetMismatch);
    fixture = makeFixture(PassiveImport::GnmSubmitAndFlip);
    fixture.memory[Eboot + 0x0D38D620u][6] = 0x90u;
    assert(!inspect(fixture, PassiveImport::GnmSubmitAndFlip, output, &failure) && failure == PassiveImportFailure::ThunkMismatch);
    fixture = makeFixture(PassiveImport::GnmSubmitAndFlip);
    fixture.modules[1].fingerprint.fill(0);
    assert(!inspect(fixture, PassiveImport::GnmSubmitAndFlip, output, &failure) && failure == PassiveImportFailure::LibraryFingerprintMissing);
    fixture = makeFixture(PassiveImport::GnmSubmitAndFlip);
    fixture.modules[2].fingerprint.fill(0);
    assert(!inspect(fixture, PassiveImport::GnmSubmitAndFlip, output, &failure) && failure == PassiveImportFailure::CallbackFingerprintMissing);
}
