#include "platform/ps4/display/VideoOutHostCommand.hpp"

#include <iomanip>
#include <sstream>
#include <string>

namespace Winshipping::Ps4::Display {
namespace {

const char* probeErrorName(ManagerProbeError error) {
    switch (error) {
        case ManagerProbeError::None: return "none";
        case ManagerProbeError::InvalidInput: return "invalid input";
        case ManagerProbeError::BuildMismatch: return "internal build mismatch";
        case ManagerProbeError::UnreadableGlobal: return "manager global unreadable";
        case ManagerProbeError::InvalidManagerPointer: return "manager pointer invalid";
        case ManagerProbeError::UnreadableManager: return "manager unreadable";
        case ManagerProbeError::VtableMismatch: return "manager vtable mismatch";
        case ManagerProbeError::InvalidHandle: return "VideoOut handle invalid";
        case ManagerProbeError::InvalidGeometry: return "surface geometry invalid";
        case ManagerProbeError::InvalidFormatSelector: return "format selector invalid";
        case ManagerProbeError::InvalidBufferCount: return "buffer count invalid";
        case ManagerProbeError::InvalidBufferArray: return "buffer array pointer invalid";
        case ManagerProbeError::UnreadableBufferArray: return "buffer array unreadable";
        case ManagerProbeError::InvalidBufferEntry: return "buffer entry pointer invalid";
        case ManagerProbeError::UnreadableBufferEntry: return "buffer entry unreadable";
        case ManagerProbeError::InvalidSurface: return "surface pointer invalid";
        case ManagerProbeError::InvalidPitch: return "surface pitch invalid";
    }
    return "unknown probe error";
}

bool sameCandidate(const VideoOutManagerCandidate& first, const VideoOutManagerCandidate& second) {
    if (first.managerAddress != second.managerAddress || first.bufferArrayAddress != second.bufferArrayAddress || first.handle != second.handle || first.inferredRegistrationGroup != second.inferredRegistrationGroup || first.width != second.width || first.height != second.height || first.inferredPixelFormat != second.inferredPixelFormat || first.inferredTilingMode != second.inferredTilingMode || first.bufferCount != second.bufferCount) return false;
    for (std::size_t index = 0; index < first.bufferCount; ++index) {
        if (first.buffers[index].entryAddress != second.buffers[index].entryAddress || first.buffers[index].surfaceAddress != second.buffers[index].surfaceAddress || first.buffers[index].inferredPixelPitch != second.buffers[index].inferredPixelPitch) return false;
    }
    return true;
}

bool checkedIdentity(VideoOutProbeAccess access, std::string& error) {
    if (access.verifyIdentity(access.context, error)) return true;
    if (error.empty()) error = "PS4 process identity check failed";
    return false;
}

}

bool printVideoOutManagerCandidate(const ProcessInfo& process, std::uint64_t imageBase, VideoOutProbeAccess access, std::ostream& output, std::string& error) {
    error.clear();
    if (process.pid == 0 || process.name != "eboot.bin" || process.titleId != "CUSA07022" || process.version != "05.28" || !imageBase || !access.context || !access.read || !access.verifyIdentity) { error = "PS4 VideoOut probe requires eboot.bin CUSA07022 package 05.28 and a verified read-only target"; return false; }
    if (!checkedIdentity(access, error)) return false;
    const auto first = probeVideoOutManager(imageBase, access.read, access.context);
    if (!first) { error = std::string("PS4 VideoOut manager candidate rejected: ") + probeErrorName(first.error); return false; }
    const auto second = probeVideoOutManager(imageBase, access.read, access.context);
    if (!second) { error = std::string("PS4 VideoOut manager candidate changed or became unreadable: ") + probeErrorName(second.error); return false; }
    if (!checkedIdentity(access, error)) return false;
    if (!sameCandidate(first.candidate, second.candidate)) { error = "PS4 VideoOut manager candidate changed between samples"; return false; }
    const auto& candidate = second.candidate;
    std::ostringstream text;
    text << "PS4 VideoOut manager candidate: title=" << process.titleId << " package=" << process.version << " pid=" << process.pid << " image=0x" << std::hex << imageBase << " manager=0x" << candidate.managerAddress << " buffer_array=0x" << candidate.bufferArrayAddress << " handle=" << std::dec << candidate.handle << " registration_group_inferred=" << (candidate.inferredRegistrationGroup ? std::to_string(*candidate.inferredRegistrationGroup) : "unknown") << " size=" << candidate.width << 'x' << candidate.height << " format_inferred=0x" << std::hex << std::setw(8) << std::setfill('0') << candidate.inferredPixelFormat << " tiling_inferred=" << std::dec << candidate.inferredTilingMode << " buffers=" << candidate.bufferCount << " read_only=1 registration_unverified=1 active_flip_unverified=1\n";
    for (std::size_t index = 0; index < candidate.bufferCount; ++index) text << "  buffer[" << index << "]: entry=0x" << std::hex << candidate.buffers[index].entryAddress << " surface=0x" << candidate.buffers[index].surfaceAddress << " pitch_inferred=" << std::dec << candidate.buffers[index].inferredPixelPitch << '\n';
    output << text.str();
    return true;
}

}
