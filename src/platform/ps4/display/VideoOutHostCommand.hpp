#pragma once

#include "platform/ps4/DebugTransport.hpp"
#include "platform/ps4/display/VideoOutManagerProbe.hpp"

#include <cstdint>
#include <iosfwd>
#include <string>

namespace Winshipping::Ps4::Display {

struct VideoOutProbeAccess {
    void* context{};
    ReadMemory read{};
    bool (*verifyIdentity)(void*, std::string&){};
};

bool printVideoOutManagerCandidate(const ProcessInfo& process, std::uint64_t imageBase, VideoOutProbeAccess access, std::ostream& output, std::string& error);

}
