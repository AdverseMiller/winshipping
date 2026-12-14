#include "names/NameCodec.hpp"

namespace Winshipping::Names {

#if defined(WINSHIPPING_LINUX)
namespace {

std::uint32_t advanceNameState(std::uint32_t state) {
    const std::uint32_t rotated = (state << 26) | (state >> 6);
    const std::uint32_t mixed = state * 0x1F6DU + 0x37C4A2U;
    return (state ^ rotated) + (mixed ^ (mixed >> 10));
}

}
#endif

std::uint32_t decodeIndex(std::uint32_t encoded) {
#if defined(WINSHIPPING_LINUX)
    // target build 44.00 CL-61384392: Object, Actor, Class, and Struct resolve to verified pool entries.
    if (!encoded) return 0;
    return (encoded - 0x02427223U) * 0x6CAA3117U;
#else
    // target build 43.11 CL-60803671: the live Class and Object entries decode to name indices 0x271 and 0x253.
    if (!encoded) return 0;
    std::uint32_t value = (encoded - 1U) ^ 0xB9C081U;
    value = ((value << 2) | (value >> 30)) ^ 0x9575403AU;
    return value * 0x8EC51E6DU + 1U;
#endif
}

std::string decodeBytes(std::string_view encoded) {
#if defined(WINSHIPPING_LINUX)
    // Current Linux build: ANSI FName entries use this stateful byte transform.
    std::uint32_t state = advanceNameState(static_cast<std::uint32_t>(encoded.size()));
    std::string decoded(encoded.size(), '\0');
    for (std::size_t index = 0; index < encoded.size(); ++index) {
        state = advanceNameState(state);
        decoded[encoded.size() - index - 1] = static_cast<char>(static_cast<std::uint8_t>((static_cast<std::uint8_t>(encoded[index]) - static_cast<std::uint8_t>(state)) * 21U));
    }
    return decoded;
#else
    // target build 43.11 CL-60803671: validated against the live pool's None, Engine, and Class entries.
    const auto length = static_cast<std::uint32_t>(encoded.size());
    const std::uint32_t product = length * 0x2188U;
    std::uint32_t seed = (0xFFB76A50U - product) ^ ((product + 0x4895A8U) >> 18);
    std::string decoded(encoded.size(), '\0');
    for (std::size_t parity = 0; parity != 2; ++parity) {
        for (std::size_t index = parity; index < encoded.size(); index += 2) {
            const auto byte = static_cast<std::uint8_t>(encoded[index]) ^ 0xBBU;
            const auto rotated = static_cast<std::uint8_t>((byte << 6) | (byte >> 2));
            decoded[index] = static_cast<char>(static_cast<std::uint8_t>((rotated ^ static_cast<std::uint8_t>(seed)) * 0x35U));
            const std::uint32_t next = seed * 0x2188U + 0x4895AFU;
            seed = ~(next ^ (next >> 18));
        }
    }
    return decoded;
#endif
}

}
