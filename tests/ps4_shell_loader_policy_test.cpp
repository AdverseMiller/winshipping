#include "platform/ps4/display/loader/ShellLoaderPolicy.hpp"
#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
    char name[40] = "eboot.bin";
    char title[16] = "CUSA07022";
    char content[64] = "UP1477-CUSA07022_00-FORTNITETESTING1";
    char version[6] = "05.28";
    Winshipping::Ps4::Display::ShellLoaderIdentity identity{66, name, sizeof(name), title, sizeof(title), content, sizeof(content), version, sizeof(version), 0x400000};
    assert(Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity));
    std::array<std::uint8_t, (Offsets::BuildString.size() + 1) * 2> build{};
    for (std::size_t index = 0; index < Offsets::BuildString.size(); ++index) build[index * 2] = static_cast<std::uint8_t>(Offsets::BuildString[index]);
    assert(Winshipping::Ps4::Display::expectedShellLoaderBuildBytes() == build.size());
    assert(Winshipping::Ps4::Display::expectedShellLoaderBuild(build.data(), build.size()));
    build[8] ^= 1;
    assert(!Winshipping::Ps4::Display::expectedShellLoaderBuild(build.data(), build.size()));
    build[8] ^= 1;
    build[9] = 1;
    assert(!Winshipping::Ps4::Display::expectedShellLoaderBuild(build.data(), build.size()));
    build[9] = 0;
    build[build.size() - 2] = 'x';
    assert(!Winshipping::Ps4::Display::expectedShellLoaderBuild(build.data(), build.size()));
    build[build.size() - 2] = 0;
    assert(!Winshipping::Ps4::Display::expectedShellLoaderBuild(build.data(), build.size() - 1));
    name[0] = 'x';
    assert(!Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity));
    name[0] = 'e';
    title[0] = 'X';
    assert(!Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity));
    title[0] = 'C';
    content[0] = 'X';
    assert(!Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity));
    content[0] = 'U';
    version[2] = '9';
    assert(!Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity));
    version[2] = '.';
    identity.pid = 0;
    assert(!Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity));
    identity.pid = 66;
    identity.imageBase = UINT64_MAX;
    assert(!Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity));
}
