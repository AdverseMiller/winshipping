#pragma once

#include "platform/ps4/DebugTransport.hpp"

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace Winshipping::Ps4::Display::Trace {

struct GnmImportProbeAccess {
    void* context{};
    bool (*read)(void*, std::uint64_t, void*, std::size_t){};
    bool (*verifyIdentity)(void*, std::string&){};
    bool (*maps)(void*, std::vector<MemoryMap>&){};
};

bool printGnmSubmitImportCandidate(const ProcessInfo& process, std::uint64_t imageBase, std::uint64_t imageSize, GnmImportProbeAccess access, std::ostream& output, std::string& error);

}
