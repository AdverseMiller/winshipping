#include "platform/ps4/display/ingame/ShaderBundle.hpp"

#include "osdrgba_code.h"

#include <cassert>
#include <cstring>

int main() {
    const auto* bundle = winshipping_ps4_shader_bundle();
    assert(bundle && bundle->words && bundle->wordCount == WINSHIPPING_OSDRGBA_WORDS);
    assert(bundle->resource1 == WINSHIPPING_OSDRGBA_RSRC1 && bundle->resource2 == WINSHIPPING_OSDRGBA_RSRC2);
    assert(std::memcmp(bundle->words, winshipping_osdrgba_code, sizeof(winshipping_osdrgba_code)) == 0);
}
