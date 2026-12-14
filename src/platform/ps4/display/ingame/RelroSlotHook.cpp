#include "platform/ps4/display/ingame/RelroSlotHook.hpp"

#include <array>
#include <cstring>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint32_t CpuRead = 1u;
constexpr std::uint32_t CpuWrite = 2u;
constexpr std::uint32_t CpuExec = 4u;
constexpr std::uint64_t MaxUserAddress = 0x0000800000000000ULL;

enum class ProtectionTransition { Complete, PreconditionFailed, ChangeUnverified };

SlotHookResult fail(SlotHookError error, ImportSlotCandidate candidate = {}, bool pointerMayBeHooked = true, bool pageMayBeWritable = true) { return {candidate, error, pointerMayBeHooked, pageMayBeWritable}; }

bool add(std::uint64_t left, std::uint64_t right, std::uint64_t& output) {
    if (left > std::numeric_limits<std::uint64_t>::max() - right) return false;
    output = left + right;
    return true;
}

bool validAddress(std::uint64_t address) { return address >= 0x10000u && address < MaxUserAddress; }

bool contains(const SlotMapping& mapping, std::uint64_t address, std::uint64_t length) { return mapping.begin <= address && address < mapping.end && length <= mapping.end - address; }

bool validSpec(const ImportSlotSpec& spec, const SlotMemoryOps& ops, bool mutating) {
    if (!ops.read || !ops.query || (mutating && (!ops.protect || !ops.compareExchange))) return false;
    if (!validAddress(spec.imageBase) || !validAddress(spec.libraryBegin) || spec.libraryEnd <= spec.libraryBegin || spec.libraryEnd > MaxUserAddress || !validAddress(spec.hookBegin) || spec.hookEnd <= spec.hookBegin || spec.hookEnd > MaxUserAddress || spec.hookAddress < spec.hookBegin || spec.hookAddress >= spec.hookEnd) return false;
    if (spec.pageSize < 4096u || spec.pageSize > 0x200000u || (spec.pageSize & (spec.pageSize - 1u))) return false;
    return true;
}

bool addresses(const ImportSlotSpec& spec, std::uint64_t& thunk, std::uint64_t& slot) {
    if (!add(spec.imageBase, spec.thunkRva, thunk) || !add(spec.imageBase, spec.slotRva, slot)) return false;
    return validAddress(thunk) && validAddress(slot) && !(slot & 7u) && thunk <= MaxUserAddress - 16u && slot <= MaxUserAddress - 8u;
}

bool thunkMatches(const ImportSlotSpec& spec, const SlotMemoryOps& ops, std::uint64_t thunk, std::uint64_t slot) {
    std::array<std::uint8_t, 16> bytes{};
    if (!ops.read(ops.context, thunk, bytes.data(), bytes.size()) || bytes[0] != 0xFF || bytes[1] != 0x25) return false;
    for (std::size_t index = 6; index < bytes.size(); ++index) {
        if (bytes[index] != 0xCC) return false;
    }
    std::int32_t displacement{};
    std::memcpy(&displacement, bytes.data() + 2, sizeof(displacement));
    std::uint64_t next{};
    if (!add(thunk, 6u, next)) return false;
    std::uint64_t resolved{};
    if (displacement >= 0) {
        if (!add(next, static_cast<std::uint32_t>(displacement), resolved)) return false;
    } else {
        const auto distance = static_cast<std::uint64_t>(-static_cast<std::int64_t>(displacement));
        if (next < distance) return false;
        resolved = next - distance;
    }
    return resolved == slot && spec.slotRva != spec.thunkRva;
}

bool readPointer(const SlotMemoryOps& ops, std::uint64_t address, std::uint64_t& value) { return ops.read(ops.context, address, &value, sizeof(value)); }

bool protectionIs(const SlotMemoryOps& ops, const ImportSlotCandidate& candidate, std::uint64_t pageSize, std::uint32_t expected) {
    SlotMapping mapping{};
    return ops.query(ops.context, candidate.slotAddress, mapping) && contains(mapping, candidate.pageAddress, pageSize) && mapping.protection == expected && mapping.generation == candidate.slotGeneration;
}

ProtectionTransition transitionProtection(const SlotMemoryOps& ops, const ImportSlotCandidate& candidate, std::uint64_t pageSize, std::uint32_t expected, std::uint32_t desired) {
    SlotMapping current{};
    if (!ops.query(ops.context, candidate.slotAddress, current) || !contains(current, candidate.pageAddress, pageSize) || current.generation != candidate.slotGeneration || current.protection != expected) return ProtectionTransition::PreconditionFailed;
    if (!ops.protect(ops.context, candidate.pageAddress, pageSize, desired)) return ProtectionTransition::ChangeUnverified;
    return protectionIs(ops, candidate, pageSize, desired) ? ProtectionTransition::Complete : ProtectionTransition::ChangeUnverified;
}

bool recoverOriginalProtection(const SlotMemoryOps& ops, const ImportSlotCandidate& candidate, std::uint64_t pageSize) {
    SlotMapping current{};
    if (!ops.query(ops.context, candidate.slotAddress, current) || !contains(current, candidate.pageAddress, pageSize) || current.generation != candidate.slotGeneration) return false;
    if (current.protection == candidate.originalProtection) return true;
    if (current.protection != (candidate.originalProtection | CpuWrite)) return false;
    return transitionProtection(ops, candidate, pageSize, current.protection, candidate.originalProtection) == ProtectionTransition::Complete;
}

bool ensureWritableForRollback(const SlotMemoryOps& ops, const ImportSlotCandidate& candidate, std::uint64_t pageSize) {
    SlotMapping current{};
    if (!ops.query(ops.context, candidate.slotAddress, current) || !contains(current, candidate.pageAddress, pageSize) || current.generation != candidate.slotGeneration) return false;
    if (current.protection == (candidate.originalProtection | CpuWrite)) return true;
    if (current.protection != candidate.originalProtection) return false;
    return transitionProtection(ops, candidate, pageSize, current.protection, candidate.originalProtection | CpuWrite) == ProtectionTransition::Complete;
}

SlotHookResult protectionFailure(const SlotMemoryOps& ops, const ImportSlotSpec& spec, const ImportSlotCandidate& candidate, SlotHookError error) {
    std::uint64_t current{};
    const bool pointerMayBeHooked = !readPointer(ops, candidate.slotAddress, current) || current == spec.hookAddress;
    if (recoverOriginalProtection(ops, candidate, spec.pageSize)) return fail(error, candidate, pointerMayBeHooked, false);
    return fail(SlotHookError::RecoveryIncomplete, candidate, pointerMayBeHooked, true);
}

}

SlotHookResult inspectImportSlot(const ImportSlotSpec& spec, const SlotMemoryOps& ops) {
    if (!validSpec(spec, ops, false)) return fail(SlotHookError::InvalidInput);
    ImportSlotCandidate candidate{};
    if (!addresses(spec, candidate.thunkAddress, candidate.slotAddress)) return fail(SlotHookError::InvalidInput);
    if (spec.hookAddress == candidate.thunkAddress || spec.hookAddress == candidate.slotAddress) return fail(SlotHookError::InvalidInput);
    SlotMapping thunkMap{};
    SlotMapping slotMap{};
    SlotMapping targetMap{};
    SlotMapping hookMap{};
    if (!ops.query(ops.context, candidate.thunkAddress, thunkMap) || !ops.query(ops.context, candidate.slotAddress, slotMap) || !ops.query(ops.context, spec.hookAddress, hookMap)) return fail(SlotHookError::MappingMismatch);
    if (!thunkMap.generation || !slotMap.generation || !hookMap.generation) return fail(SlotHookError::MappingMismatch);
    if (!contains(thunkMap, candidate.thunkAddress, 16u) || (thunkMap.protection & (CpuRead | CpuExec)) != (CpuRead | CpuExec)) return fail(SlotHookError::MappingMismatch);
    if (!contains(slotMap, candidate.slotAddress, 8u) || !(slotMap.protection & CpuRead) || (slotMap.protection & (CpuWrite | CpuExec))) return fail(SlotHookError::MappingMismatch);
    if (!contains(hookMap, spec.hookAddress, 1u) || hookMap.begin < spec.hookBegin || hookMap.end > spec.hookEnd || hookMap.begin == thunkMap.begin || (hookMap.protection & (CpuRead | CpuExec)) != (CpuRead | CpuExec)) return fail(SlotHookError::MappingMismatch);
    candidate.pageAddress = candidate.slotAddress & ~(spec.pageSize - 1u);
    if (!contains(slotMap, candidate.pageAddress, spec.pageSize)) return fail(SlotHookError::MappingMismatch);
    candidate.originalProtection = slotMap.protection;
    candidate.hookAddress = spec.hookAddress;
    candidate.pageSize = spec.pageSize;
    candidate.thunkGeneration = thunkMap.generation;
    candidate.slotGeneration = slotMap.generation;
    candidate.hookGeneration = hookMap.generation;
    if (!thunkMatches(spec, ops, candidate.thunkAddress, candidate.slotAddress)) return fail(SlotHookError::ThunkMismatch);
    if (!readPointer(ops, candidate.slotAddress, candidate.originalTarget)) return fail(SlotHookError::TargetMismatch);
    if (candidate.originalTarget == spec.hookAddress) return fail(SlotHookError::TargetMismatch, candidate, true, false);
    if (candidate.originalTarget < spec.libraryBegin || candidate.originalTarget >= spec.libraryEnd || !ops.query(ops.context, candidate.originalTarget, targetMap)) return fail(SlotHookError::TargetMismatch, candidate, false, false);
    if (!targetMap.generation || !contains(targetMap, candidate.originalTarget, 1u) || (targetMap.protection & (CpuRead | CpuExec)) != (CpuRead | CpuExec)) return fail(SlotHookError::TargetMismatch, candidate, false, false);
    candidate.targetGeneration = targetMap.generation;
    return {candidate, SlotHookError::None, false, false};
}

static SlotHookResult installImportSlotImpl(const ImportSlotSpec& spec, const SlotMemoryOps& ops, bool& mutationStarted, bool& swapConfirmed) {
    if (!validSpec(spec, ops, true)) return fail(SlotHookError::InvalidInput);
    const auto inspected = inspectImportSlot(spec, ops);
    if (!inspected) return inspected;
    const auto candidate = inspected.candidate;
    const auto writable = candidate.originalProtection | CpuWrite;
    mutationStarted = true;
    const auto firstWritable = transitionProtection(ops, candidate, spec.pageSize, candidate.originalProtection, writable);
    if (firstWritable == ProtectionTransition::PreconditionFailed) return fail(SlotHookError::MappingMismatch, candidate);
    if (firstWritable != ProtectionTransition::Complete) return protectionFailure(ops, spec, candidate, SlotHookError::ProtectionChangeFailed);
    if (transitionProtection(ops, candidate, spec.pageSize, writable, candidate.originalProtection) != ProtectionTransition::Complete) return fail(SlotHookError::RecoveryIncomplete, candidate, true, true);
    const auto secondWritable = transitionProtection(ops, candidate, spec.pageSize, candidate.originalProtection, writable);
    if (secondWritable == ProtectionTransition::PreconditionFailed) return fail(SlotHookError::MappingMismatch, candidate);
    if (secondWritable != ProtectionTransition::Complete) return protectionFailure(ops, spec, candidate, SlotHookError::ProtectionChangeFailed);
    std::uint64_t current{};
    if (!thunkMatches(spec, ops, candidate.thunkAddress, candidate.slotAddress) || !readPointer(ops, candidate.slotAddress, current) || current != candidate.originalTarget) return protectionFailure(ops, spec, candidate, SlotHookError::SlotChanged);
    if (!ops.compareExchange(ops.context, candidate.slotAddress, candidate.originalTarget, spec.hookAddress)) return protectionFailure(ops, spec, candidate, SlotHookError::SlotChanged);
    swapConfirmed = true;
    const auto finalProtection = transitionProtection(ops, candidate, spec.pageSize, writable, candidate.originalProtection);
    if (finalProtection == ProtectionTransition::Complete) {
        if (!readPointer(ops, candidate.slotAddress, current)) return fail(SlotHookError::RecoveryIncomplete, candidate, true, false);
        if (current != spec.hookAddress) return fail(SlotHookError::SlotChanged, candidate, false, false);
        return {candidate, SlotHookError::None, true, false};
    }
    if (finalProtection == ProtectionTransition::PreconditionFailed) return fail(SlotHookError::RecoveryIncomplete, candidate, true, true);
    const bool writableAgain = ensureWritableForRollback(ops, candidate, spec.pageSize);
    const bool rolledBack = writableAgain && ops.compareExchange(ops.context, candidate.slotAddress, spec.hookAddress, candidate.originalTarget);
    const bool protectedAgain = recoverOriginalProtection(ops, candidate, spec.pageSize);
    if (rolledBack && protectedAgain) return fail(SlotHookError::ProtectionVerificationFailed, candidate, false, false);
    return fail(SlotHookError::RecoveryIncomplete, candidate, !rolledBack, !protectedAgain);
}

static SlotHookResult restoreImportSlotImpl(const ImportSlotSpec& spec, const ImportSlotCandidate& candidate, const SlotMemoryOps& ops) {
    if (!validSpec(spec, ops, true)) return fail(SlotHookError::InvalidInput);
    std::uint64_t thunk{};
    std::uint64_t slot{};
    if (!addresses(spec, thunk, slot) || candidate.thunkAddress != thunk || candidate.slotAddress != slot || candidate.pageAddress != (slot & ~(spec.pageSize - 1u)) || candidate.hookAddress != spec.hookAddress || candidate.pageSize != spec.pageSize || candidate.originalTarget < spec.libraryBegin || candidate.originalTarget >= spec.libraryEnd || !(candidate.originalProtection & CpuRead) || (candidate.originalProtection & (CpuWrite | CpuExec))) return fail(SlotHookError::InvalidInput);
    SlotMapping thunkMap{};
    SlotMapping slotMap{};
    SlotMapping targetMap{};
    SlotMapping hookMap{};
    if (!ops.query(ops.context, thunk, thunkMap) || !ops.query(ops.context, slot, slotMap) || !ops.query(ops.context, candidate.originalTarget, targetMap) || !ops.query(ops.context, spec.hookAddress, hookMap)) return fail(SlotHookError::MappingMismatch, candidate, true);
    if (!candidate.thunkGeneration || !candidate.slotGeneration || !candidate.targetGeneration || !candidate.hookGeneration || thunkMap.generation != candidate.thunkGeneration || slotMap.generation != candidate.slotGeneration || targetMap.generation != candidate.targetGeneration || hookMap.generation != candidate.hookGeneration || !contains(thunkMap, thunk, 16u) || (thunkMap.protection & (CpuRead | CpuExec)) != (CpuRead | CpuExec) || !contains(slotMap, candidate.pageAddress, spec.pageSize) || slotMap.protection != candidate.originalProtection || !contains(targetMap, candidate.originalTarget, 1u) || (targetMap.protection & (CpuRead | CpuExec)) != (CpuRead | CpuExec) || !contains(hookMap, spec.hookAddress, 1u) || hookMap.begin < spec.hookBegin || hookMap.end > spec.hookEnd || hookMap.begin == thunkMap.begin || (hookMap.protection & (CpuRead | CpuExec)) != (CpuRead | CpuExec)) return fail(SlotHookError::MappingMismatch, candidate, true);
    if (!thunkMatches(spec, ops, thunk, slot)) return fail(SlotHookError::ThunkMismatch, candidate, true);
    std::uint64_t current{};
    if (!readPointer(ops, slot, current)) return fail(SlotHookError::RecoveryIncomplete, candidate, true, false);
    if (current != spec.hookAddress) return fail(SlotHookError::SlotChanged, candidate, false, false);
    const auto writable = candidate.originalProtection | CpuWrite;
    const auto writableTransition = transitionProtection(ops, candidate, spec.pageSize, candidate.originalProtection, writable);
    if (writableTransition == ProtectionTransition::PreconditionFailed) return fail(SlotHookError::MappingMismatch, candidate);
    if (writableTransition != ProtectionTransition::Complete) return protectionFailure(ops, spec, candidate, SlotHookError::ProtectionChangeFailed);
    if (!ops.compareExchange(ops.context, slot, spec.hookAddress, candidate.originalTarget)) return protectionFailure(ops, spec, candidate, SlotHookError::SlotChanged);
    if (transitionProtection(ops, candidate, spec.pageSize, writable, candidate.originalProtection) != ProtectionTransition::Complete) return fail(SlotHookError::RecoveryIncomplete, candidate, true, true);
    if (!readPointer(ops, slot, current) || current != candidate.originalTarget) return fail(SlotHookError::RecoveryIncomplete, candidate, true, false);
    return {candidate, SlotHookError::None, false, false};
}

SlotHookResult ImportSlotLease::install() {
    if (state_ != State::Idle) return fail(SlotHookError::AlreadyInstalled, candidate_);
    bool mutationStarted{};
    bool swapConfirmed{};
    const auto result = installImportSlotImpl(spec_, ops_, mutationStarted, swapConfirmed);
    if (result || (mutationStarted && (result.error == SlotHookError::RecoveryIncomplete || result.pointerMayBeHooked || result.pageMayBeWritable))) {
        candidate_ = result.candidate;
        state_ = swapConfirmed ? State::Owned : State::Uncertain;
    }
    return result;
}

SlotHookResult ImportSlotLease::restore() {
    if (state_ == State::Idle) return fail(SlotHookError::NotInstalled);
    if (state_ == State::Uncertain) return fail(SlotHookError::OwnershipUncertain, candidate_);
    const auto result = restoreImportSlotImpl(spec_, candidate_, ops_);
    if (result) {
        candidate_ = {};
        state_ = State::Idle;
    } else {
        state_ = State::Uncertain;
    }
    return result;
}

}
