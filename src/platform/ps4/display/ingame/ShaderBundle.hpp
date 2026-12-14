#pragma once

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct ShaderBundle {
    const std::uint32_t* words{};
    std::uint32_t wordCount{};
    std::uint32_t resource1{};
    std::uint32_t resource2{};
};

}

// The C symbol gives the PRX linker a stable retention anchor while rendering remains disabled.
extern "C" const Winshipping::Ps4::Ingame::ShaderBundle* winshipping_ps4_shader_bundle();
