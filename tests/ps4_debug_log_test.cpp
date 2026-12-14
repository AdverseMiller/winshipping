#include "platform/ps4/game/DebugLog.hpp"

#include <cassert>
#include <cstdint>
#include <string>

namespace {

std::string lastLine;
int lastChannel = -1;

}

std::int32_t sceKernelDebugOutText(std::int32_t channel, const char* line, ...) {
    lastChannel = channel;
    lastLine = line;
    return 0;
}

int main() {
    Winshipping::Ps4::Game::debugLogf("probe pid=%d status=%s\n", 42, "ready");
    assert(lastChannel == 0);
    assert(lastLine == "probe pid=42 status=ready\n");

    Winshipping::Ps4::Game::debugLogf("%s", std::string(2048, 'x').c_str());
    assert(lastLine.size() == 1023);
    assert(lastLine.back() == '\n');
}
