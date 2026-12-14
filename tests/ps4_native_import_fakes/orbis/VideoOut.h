#pragma once

#include <cstdint>

struct OrbisVideoOutBufferAttribute {
    std::int32_t format;
    std::int32_t tmode;
    std::int32_t aspect;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t pixelPitch;
    std::uint64_t reserved[2];
};

extern "C" std::int32_t sceVideoOutRegisterBuffers(std::int32_t, std::int32_t, void* const*, std::int32_t, const OrbisVideoOutBufferAttribute*);
extern "C" std::int32_t sceVideoOutUnregisterBuffers(std::int32_t, int);
extern "C" std::int32_t sceVideoOutClose(std::int32_t);
