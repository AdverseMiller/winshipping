#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

enum class PassiveImport { GnmSubmitAndFlip, VideoOutRegister, VideoOutUnregister, VideoOutClose };

enum class PassiveImportFailure : std::uint8_t {
    None,
    InvalidOperations,
    InvalidSpecification,
    InvalidCallback,
    IdentityRejected,
    ModuleEnumerationRejected,
    InvalidModule,
    DuplicateModule,
    ExecutableFingerprintMissing,
    LibraryFingerprintMissing,
    CallbackFingerprintMissing,
    RequiredModuleMissing,
    ModuleAlias,
    ExecutableMappingMismatch,
    BuildMismatch,
    ImportAddressInvalid,
    RegionQueryRejected,
    RegionMismatch,
    ThunkMismatch,
    SlotReadRejected,
    TargetAddressInvalid,
    TargetRegionQueryRejected,
    TargetMappingMismatch,
    TargetOffsetMismatch,
    SnapshotChanged,
    FinalIdentityChanged,
    ExecutableModuleMissing = 26,
    LibraryModuleMissing = 27,
    CallbackModuleMissing = 28
};

struct ImportRegion {
    std::uint64_t begin{};
    std::uint64_t end{};
    std::uint32_t protection{};
};

struct ImportModule {
    std::uint32_t handle{};
    std::array<char, 256> name{};
    std::array<ImportRegion, 4> segments{};
    std::uint32_t segmentCount{};
    std::array<std::uint8_t, 20> fingerprint{};
};

struct PassiveImportInspectionOps {
    void* context{};
    bool (*identity)(void*, std::int32_t&, std::uint64_t&){};
    bool (*modules)(void*, ImportModule*, std::size_t, std::size_t&){};
    bool (*read)(void*, std::uint64_t, void*, std::size_t){};
    bool (*query)(void*, std::uint64_t, ImportRegion&){};
};

struct PassiveImportSnapshot {
    std::int32_t pid{};
    std::uint64_t imageBase{};
    std::uint64_t thunk{};
    std::uint64_t slot{};
    std::uint64_t originalTarget{};
    std::uint64_t callbackAddress{};
    ImportModule executable{};
    ImportModule library{};
    ImportModule callbackModule{};
    ImportRegion thunkRegion{};
    ImportRegion slotRegion{};
    ImportRegion targetRegion{};
    ImportRegion callbackRegion{};
};

// This is a sampled, read-only identity check. It does not provide a mapping
// generation or authorize a RELRO permission change, slot swap, or hot unload.
bool exactImportLibraryName(const char* observed, std::size_t capacity, const char* expected) noexcept;
std::uint64_t passiveImportSlotRva(PassiveImport which) noexcept;
bool inspectPassiveImport(PassiveImport which, std::uint64_t callbackAddress, PassiveImportInspectionOps ops, PassiveImportSnapshot& output, PassiveImportFailure* failure = nullptr);

}
