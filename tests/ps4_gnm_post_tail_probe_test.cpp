#include "platform/ps4/display/ingame/GnmPostTailProbe.hpp"

#include <cassert>

using namespace Winshipping::Ps4::Ingame;

int main() {
    GnmFlipTailPatchObservation tail{GnmFlipTailPatchError::None, GnmTailEndPacketKind::WriteConfirmedEop32, 0x68750781u, 0x120000u, 0x220000u, 0x12345678u};
    GnmPostTailLabelSamples samples{0x220000u, 0x12345678u, 0u, 0x12345678u, 0x12345678u};
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::FreshWriteCandidate);

    tail.error = GnmFlipTailPatchError::UnexpectedDriverPatch;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::RejectedTail);
    tail.error = GnmFlipTailPatchError::None;
    tail.endPacket = GnmTailEndPacketKind::AsyncWriteData32;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::NoConfirmedTerminalWrite);
    tail.endPacket = GnmTailEndPacketKind::InterruptOnlyEop;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::NoConfirmedTerminalWrite);
    tail.endPacket = GnmTailEndPacketKind::WriteConfirmedEop32;
    tail.marker = 0x68750777u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::NoConfirmedTerminalWrite);
    tail.marker = 0x68750781u;

    samples.expectedGpuAddress = 0x120008u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::VideoOutLabelAlias);
    samples.expectedGpuAddress = 0x11fff8u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::VideoOutLabelAlias);
    samples.expectedGpuAddress = 0x11ff88u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::VideoOutLabelAlias);
    samples.expectedGpuAddress = 0x120078u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::VideoOutLabelAlias);
    samples.expectedGpuAddress = 0x220004u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::TerminalAddressMismatch);
    samples.expectedGpuAddress = 0x220000u;
    samples.expectedValue = 0u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::InvalidExpectedLabel);
    samples.expectedValue = 0x12345679u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::TerminalValueMismatch);
    samples.expectedValue = 0x12345678u;
    samples.beforeSubmission = samples.expectedValue;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::StaleInitialValue);
    samples.beforeSubmission = 0u;
    samples.afterSubmissionSecond = 0u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::UnstableFinalValue);
    samples.afterSubmissionFirst = 0u;
    assert(assessGnmPostTailLabel(tail, samples) == GnmPostTailProbeVerdict::WriteNotObserved);
}
