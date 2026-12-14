#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct SlotMapping {
    std::uint64_t begin{};
    std::uint64_t end{};
    std::uint32_t protection{};
    // Monotonic mapping identity supplied by the adapter, never a plain address hash.
    std::uint64_t generation{};
};

struct SlotMemoryOps {
    void* context{};
    bool (*read)(void*, std::uint64_t, void*, std::size_t){};
    bool (*query)(void*, std::uint64_t, SlotMapping&){};
    bool (*protect)(void*, std::uint64_t, std::size_t, std::uint32_t){};
    bool (*compareExchange)(void*, std::uint64_t, std::uint64_t, std::uint64_t){};
};

struct ImportSlotSpec {
    std::uint64_t imageBase{};
    std::uint64_t thunkRva{};
    std::uint64_t slotRva{};
    std::uint64_t libraryBegin{};
    std::uint64_t libraryEnd{};
    std::uint64_t hookBegin{};
    std::uint64_t hookEnd{};
    std::uint64_t hookAddress{};
    std::uint64_t pageSize{};
};

struct ImportSlotCandidate {
    std::uint64_t thunkAddress{};
    std::uint64_t slotAddress{};
    std::uint64_t originalTarget{};
    std::uint64_t pageAddress{};
    std::uint64_t hookAddress{};
    std::uint64_t pageSize{};
    std::uint32_t originalProtection{};
    std::uint64_t thunkGeneration{};
    std::uint64_t slotGeneration{};
    std::uint64_t targetGeneration{};
    std::uint64_t hookGeneration{};
};

enum class SlotHookError {
    None,
    InvalidInput,
    AlreadyInstalled,
    NotInstalled,
    OwnershipUncertain,
    MappingMismatch,
    ThunkMismatch,
    TargetMismatch,
    ProtectionChangeFailed,
    ProtectionVerificationFailed,
    SlotChanged,
    RecoveryIncomplete,
};

struct SlotHookResult {
    ImportSlotCandidate candidate{};
    SlotHookError error{SlotHookError::InvalidInput};
    // These are conservative sampled-state warnings, never permission to hot-unload a PRX.
    bool pointerMayBeHooked{true};
    bool pageMayBeWritable{true};
    explicit operator bool() const { return error == SlotHookError::None; }
};

SlotHookResult inspectImportSlot(const ImportSlotSpec& spec, const SlotMemoryOps& ops);

// Own one installation cycle. Keep this object alive while the hook may be executing;
// even a successful restore does not make immediate PRX unload safe.
class ImportSlotLease {
public:
    ImportSlotLease(ImportSlotSpec spec, SlotMemoryOps ops) : spec_(spec), ops_(ops) {}
    ImportSlotLease(const ImportSlotLease&) = delete;
    ImportSlotLease& operator=(const ImportSlotLease&) = delete;
    ImportSlotLease(ImportSlotLease&&) = delete;
    ImportSlotLease& operator=(ImportSlotLease&&) = delete;

    SlotHookResult install();
    SlotHookResult restore();
    bool active() const { return state_ != State::Idle; }

private:
    enum class State { Idle, Owned, Uncertain };
    ImportSlotSpec spec_{};
    SlotMemoryOps ops_{};
    ImportSlotCandidate candidate_{};
    State state_{State::Idle};
};

}
