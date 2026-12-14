#include "platform/ps4/display/ingame/ShaderBundle.hpp"

#include "osdrgba_code.h"

namespace {

static_assert(WINSHIPPING_OSDRGBA_WORDS >= 64u && WINSHIPPING_OSDRGBA_WORDS <= 4096u);
static_assert((WINSHIPPING_OSDRGBA_WORDS & 63u) == 0u);
static_assert(sizeof(winshipping_osdrgba_code) / sizeof(winshipping_osdrgba_code[0]) == WINSHIPPING_OSDRGBA_WORDS);
static_assert(WINSHIPPING_OSDRGBA_RSRC1 != 0u && WINSHIPPING_OSDRGBA_RSRC2 != 0u);

const Winshipping::Ps4::Ingame::ShaderBundle bundle{winshipping_osdrgba_code, WINSHIPPING_OSDRGBA_WORDS, WINSHIPPING_OSDRGBA_RSRC1, WINSHIPPING_OSDRGBA_RSRC2};

}

extern "C" __attribute__((visibility("default"))) const Winshipping::Ps4::Ingame::ShaderBundle* winshipping_ps4_shader_bundle() { return &bundle; }
