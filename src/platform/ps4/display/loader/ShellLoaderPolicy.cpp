#include "platform/ps4/display/loader/ShellLoaderPolicy.hpp"

#include "platform/ps4/Offsets.hpp"

#include <cstring>
#include <limits>
#include <string_view>

namespace Winshipping::Ps4::Display {
namespace {

bool exactField(const char* field, std::size_t capacity, std::string_view expected) { return field && expected.size() < capacity && std::memcmp(field, expected.data(), expected.size()) == 0 && field[expected.size()] == '\0'; }

}

std::size_t expectedShellLoaderBuildBytes() { return (Offsets::BuildString.size() + 1) * 2; }

bool expectedShellLoaderIdentity(const ShellLoaderIdentity& identity) {
    if (identity.pid <= 0 || identity.imageBase < 0x10000 || identity.imageBase > std::numeric_limits<std::uint64_t>::max() - Offsets::BuildStringRva - expectedShellLoaderBuildBytes()) return false;
    return exactField(identity.name, identity.nameBytes, "eboot.bin") && exactField(identity.titleId, identity.titleIdBytes, "CUSA07022") && exactField(identity.contentId, identity.contentIdBytes, "UP1477-CUSA07022_00-FORTNITETESTING1") && exactField(identity.version, identity.versionBytes, "05.28");
}

bool expectedShellLoaderBuild(const std::uint8_t* bytes, std::size_t length) {
    if (!bytes || length != expectedShellLoaderBuildBytes()) return false;
    for (std::size_t index = 0; index < Offsets::BuildString.size(); ++index) {
        if (bytes[index * 2] != static_cast<std::uint8_t>(Offsets::BuildString[index]) || bytes[index * 2 + 1] != 0) return false;
    }
    return bytes[length - 2] == 0 && bytes[length - 1] == 0;
}

}
