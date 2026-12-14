#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <type_traits>

using namespace Winshipping::Ps4::Ingame;

namespace {

using Tail = std::array<std::uint32_t, 64>;

GnmCompletionBinding binding() {
    GnmCompletionBinding result{};
    result.identity.ticket = {0u, 7u, 2u};
    result.identity.surface = {0x400000u, 0x100000u, 1u, 1u, 3u, 3u, 2u, 1920u, 1080u, 1920u, ReferenceVideoOutFormat, 0u, GpuMode::Neo, 0};
    result.identity.packet.count = 2u;
    result.identity.packet.overlayIndex = 1u;
    result.identity.packet.overlayWordCount = 80u;
    result.identity.packet.directAddresses[0] = 0x100000u;
    result.identity.packet.directBytes[0] = 256u;
    result.identity.packet.directAddresses[1] = 0x200000u;
    result.identity.packet.directBytes[1] = 320u;
    result.identity.packet.computeAddresses[0] = 0x180000u;
    result.identity.packet.computeBytes[0] = 64u;
    result.identity.packet.hasComputeArrays = true;
    result.identity.frameSequence = 9u;
    result.identity.flipArg = 42u;
    result.terminalFenceAddress = 0x220000u;
    result.terminalToken = 0x12345678u;
    result.preSubmitFenceValue = 0u;
    return result;
}

Tail beforeTail(const GnmCompletionBinding& target) {
    Tail words{};
    words[0] = 0xC03E1000u;
    words[1] = 0x68750781u;
    words[2] = static_cast<std::uint32_t>(target.terminalFenceAddress);
    words[3] = static_cast<std::uint32_t>(target.terminalFenceAddress >> 32);
    words[4] = target.terminalToken;
    words[5] = 0x28u;
    words[6] = 0u;
    words[58] = 0xC0044700u;
    return words;
}

Tail afterTail(const Tail& before) {
    Tail words = before;
    words[0] = 0xC0033700u;
    words[1] = 0x500u;
    words[2] = 0x120000u;
    words[3] = 0u;
    words[4] = 1u;
    words[5] = 0xC0331000u;
    words[6] = 0x68750776u;
    words[58] = 0xC0044700u;
    words[59] = 0x500u | (before[5] & 0x3fu) | ((before[6] & 0x3fu) << 12);
    words[60] = before[2] & ~3u;
    words[61] = 0x22000000u | (before[3] & 0xffffu);
    words[62] = before[4];
    words[63] = 0u;
    return words;
}

GnmTerminalCompletionObservation terminal(const GnmCompletionBinding& target, const Tail& before, const Tail& after) {
    return {target.identity, before.data(), after.data(), before.size(), target.terminalToken, target.terminalToken, true, true, true, true};
}

GnmVideoOutReleaseObservation release(const GnmCompletionBinding& target) { return {target.identity, 11u, true, true}; }

void reachReturned(GnmCompletionProtocol& protocol, const GnmCompletionBinding& target) {
    assert(protocol.arm(target));
    assert(protocol.markSubmissionAttempted(target.identity) == GnmCompletionError::None);
    assert(protocol.markOriginalReturned(target.identity, true) == GnmCompletionError::None);
}

}

int main() {
    static_assert(!std::is_default_constructible_v<GnmTerminalCompletionProof>);
    const GnmCompletionBinding target = binding();
    const Tail before = beforeTail(target);
    const Tail after = afterTail(before);
    GnmCompletionProtocol protocol;
    assert(!protocol.overlayLeasesComplete(target.identity) && !protocol.scanoutReleaseObserved(target.identity));
    assert(protocol.arm(target) && !protocol.arm(target));
    const auto observed = terminal(target, before, after);
    assert(protocol.observeTerminal(observed) == GnmCompletionError::WrongStage);
    GnmCompletionIdentity wrong = target.identity;
    ++wrong.ticket.sequence;
    assert(protocol.markSubmissionAttempted(wrong) == GnmCompletionError::IdentityMismatch);
    wrong = target.identity;
    ++wrong.surface.generation;
    assert(protocol.markSubmissionAttempted(wrong) == GnmCompletionError::IdentityMismatch);
    wrong = target.identity;
    ++wrong.packet.directAddresses[1];
    assert(protocol.markSubmissionAttempted(wrong) == GnmCompletionError::IdentityMismatch);
    wrong = target.identity;
    ++wrong.frameSequence;
    assert(protocol.markSubmissionAttempted(wrong) == GnmCompletionError::IdentityMismatch);
    assert(protocol.markSubmissionAttempted(target.identity) == GnmCompletionError::None);
    assert(protocol.observeTerminal(observed) == GnmCompletionError::WrongStage);
    assert(protocol.markOriginalReturned(target.identity, true) == GnmCompletionError::None);
    assert(protocol.observeVideoOutRelease(release(target)) == GnmCompletionError::WrongStage);

    auto missingSource = observed;
    missingSource.directOnionCoherenceVerified = false;
    assert(protocol.observeTerminal(missingSource) == GnmCompletionError::SourceUnverified);
    missingSource = observed;
    missingSource.mappingHeldThroughSubmit = false;
    assert(protocol.observeTerminal(missingSource) == GnmCompletionError::SourceUnverified);
    missingSource = observed;
    missingSource.exclusiveFenceWriterVerified = false;
    assert(protocol.observeTerminal(missingSource) == GnmCompletionError::SourceUnverified);
    missingSource = observed;
    missingSource.stableTailCopiesVerified = false;
    assert(protocol.observeTerminal(missingSource) == GnmCompletionError::SourceUnverified);
    auto stale = observed;
    stale.fenceAfterSecond = 0u;
    assert(protocol.observeTerminal(stale) == GnmCompletionError::TerminalMismatch);
    wrong = target.identity;
    ++wrong.flipArg;
    auto mixed = observed;
    mixed.identity = wrong;
    assert(protocol.observeTerminal(mixed) == GnmCompletionError::IdentityMismatch);
    Tail wrongTail = before;
    wrongTail[1] = 0x68750777u;
    auto wrongTerminal = observed;
    wrongTerminal.tailBeforeDriver = wrongTail.data();
    assert(protocol.observeTerminal(wrongTerminal) == GnmCompletionError::TerminalMismatch);
    assert(!protocol.overlayLeasesComplete(target.identity) && !protocol.overlayLeaseProof(target.identity) && !protocol.scanoutReleaseObserved(target.identity));
    assert(protocol.observeTerminal(observed) == GnmCompletionError::None);
    assert(protocol.overlayLeasesComplete(target.identity) && !protocol.scanoutReleaseObserved(target.identity));
    const auto proof = protocol.overlayLeaseProof(target.identity);
    assert(proof && proof->matches(target.identity) && !proof->matches(wrong) && !protocol.overlayLeaseProof(wrong));
    assert(proof->matches(target) && proof->matchesTerminalFence(target.terminalFenceAddress, target.terminalToken));
    GnmCompletionBinding wrongBinding = target;
    ++wrongBinding.terminalFenceAddress;
    assert(!proof->matches(wrongBinding) && !proof->matchesTerminalFence(wrongBinding.terminalFenceAddress, target.terminalToken));
    wrongBinding = target;
    ++wrongBinding.terminalToken;
    assert(!proof->matches(wrongBinding) && !proof->matchesTerminalFence(target.terminalFenceAddress, wrongBinding.terminalToken));
    wrongBinding = target;
    ++wrongBinding.preSubmitFenceValue;
    assert(!proof->matches(wrongBinding));
    assert(!protocol.overlayLeasesComplete(wrong) && protocol.observeTerminal(observed) == GnmCompletionError::WrongStage);

    auto releaseEvidence = release(target);
    releaseEvidence.nativeReleaseOrderingVerified = false;
    assert(protocol.observeVideoOutRelease(releaseEvidence) == GnmCompletionError::ScanoutUnverified);
    releaseEvidence = release(target);
    releaseEvidence.nativeReleaseEvent = 0u;
    assert(protocol.observeVideoOutRelease(releaseEvidence) == GnmCompletionError::ScanoutUnverified);
    releaseEvidence = release(target);
    releaseEvidence.surfaceNoLongerScanned = false;
    assert(protocol.observeVideoOutRelease(releaseEvidence) == GnmCompletionError::ScanoutUnverified);
    releaseEvidence = release(target);
    ++releaseEvidence.identity.surface.address;
    assert(protocol.observeVideoOutRelease(releaseEvidence) == GnmCompletionError::IdentityMismatch);
    assert(protocol.observeVideoOutRelease(release(target)) == GnmCompletionError::None);
    assert(protocol.overlayLeasesComplete(target.identity) && protocol.scanoutReleaseObserved(target.identity));
    assert(protocol.observeVideoOutRelease(release(target)) == GnmCompletionError::WrongStage);

    GnmCompletionBinding invalid = target;
    invalid.terminalToken = 0u;
    GnmCompletionProtocol reject;
    assert(!reject.arm(invalid));
    invalid = target;
    invalid.preSubmitFenceValue = invalid.terminalToken;
    assert(!reject.arm(invalid));
    invalid = target;
    invalid.identity.surface.registeredMask = 1u;
    assert(!reject.arm(invalid));
    invalid = target;
    invalid.terminalFenceAddress = invalid.identity.surface.address;
    assert(!reject.arm(invalid));
    invalid = target;
    invalid.terminalFenceAddress = invalid.identity.packet.directAddresses[invalid.identity.packet.overlayIndex];
    assert(!reject.arm(invalid));
    invalid = target;
    invalid.terminalFenceAddress = invalid.identity.packet.directAddresses[0];
    assert(!reject.arm(invalid));
    invalid = target;
    invalid.terminalFenceAddress = invalid.identity.packet.computeAddresses[0];
    assert(!reject.arm(invalid));
    assert(!reject.overlayLeasesComplete(target.identity));

    GnmCompletionProtocol ambiguousSubmit;
    reachReturned(ambiguousSubmit, target);
    assert(!ambiguousSubmit.overlayLeasesComplete(target.identity));

    GnmCompletionProtocol failedSubmit;
    assert(failedSubmit.arm(target));
    assert(failedSubmit.markSubmissionAttempted(target.identity) == GnmCompletionError::None);
    assert(failedSubmit.markOriginalReturned(target.identity, false) == GnmCompletionError::SubmitFailed);
    assert(failedSubmit.markOriginalReturned(target.identity, true) == GnmCompletionError::WrongStage);
    assert(failedSubmit.observeTerminal(observed) == GnmCompletionError::WrongStage);
    assert(!failedSubmit.overlayLeasesComplete(target.identity));
}
