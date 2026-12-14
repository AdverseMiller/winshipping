#include "platform/ps4/display/ingame/GnmPostTailProbe.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t GpuAddressLimit = 1ull << 48;
constexpr std::uint64_t VideoOutLabelBytes = 16u * sizeof(std::uint64_t);
constexpr std::uint64_t MaximumSelectedLabelOffset = 15u * sizeof(std::uint64_t);

bool validLabelAddress(std::uint64_t address) { return address >= 0x10000u && address <= GpuAddressLimit - sizeof(std::uint32_t) && !(address & 3u); }

bool aliasesVideoOutLabels(std::uint64_t labelAddress, std::uint64_t selectedVideoOutLabelAddress) {
    // The decoded address names one selected slot, not the start of the 16-slot array.
    if (labelAddress >= selectedVideoOutLabelAddress) return labelAddress - selectedVideoOutLabelAddress < VideoOutLabelBytes;
    return selectedVideoOutLabelAddress - labelAddress < MaximumSelectedLabelOffset + sizeof(std::uint32_t);
}

}

GnmPostTailProbeVerdict assessGnmPostTailLabel(const GnmFlipTailPatchObservation& tail, const GnmPostTailLabelSamples& samples) {
    if (!tail) return GnmPostTailProbeVerdict::RejectedTail;
    if (tail.endPacket != GnmTailEndPacketKind::WriteConfirmedEop32 || tail.marker != 0x68750781u) return GnmPostTailProbeVerdict::NoConfirmedTerminalWrite;
    if (!validLabelAddress(samples.expectedGpuAddress) || !samples.expectedValue) return GnmPostTailProbeVerdict::InvalidExpectedLabel;
    if (aliasesVideoOutLabels(samples.expectedGpuAddress, tail.bufferLabelAddress)) return GnmPostTailProbeVerdict::VideoOutLabelAlias;
    if (tail.terminalWriteAddress != samples.expectedGpuAddress) return GnmPostTailProbeVerdict::TerminalAddressMismatch;
    if (tail.terminalWriteValue != samples.expectedValue) return GnmPostTailProbeVerdict::TerminalValueMismatch;
    if (samples.beforeSubmission == samples.expectedValue) return GnmPostTailProbeVerdict::StaleInitialValue;
    if (samples.afterSubmissionFirst != samples.afterSubmissionSecond) return GnmPostTailProbeVerdict::UnstableFinalValue;
    if (samples.afterSubmissionFirst != samples.expectedValue) return GnmPostTailProbeVerdict::WriteNotObserved;
    return GnmPostTailProbeVerdict::FreshWriteCandidate;
}

}
