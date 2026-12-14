#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Display {

struct ShellLoaderIdentity {
    std::int32_t pid{};
    const char* name{};
    std::size_t nameBytes{};
    const char* titleId{};
    std::size_t titleIdBytes{};
    const char* contentId{};
    std::size_t contentIdBytes{};
    const char* version{};
    std::size_t versionBytes{};
    std::uint64_t imageBase{};
};

bool expectedShellLoaderIdentity(const ShellLoaderIdentity& identity);
bool expectedShellLoaderBuild(const std::uint8_t* bytes, std::size_t length);
std::size_t expectedShellLoaderBuildBytes();

}
