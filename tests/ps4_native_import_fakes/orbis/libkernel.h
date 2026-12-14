#pragma once

#include <cstddef>
#include <cstdint>

#define ORBIS_KERNEL_PROT_CPU_READ 1

using OrbisKernelModule = std::uint32_t;

struct OrbisKernelModuleSegmentInfo { void* address; std::uint32_t size; std::int32_t prot; };
struct OrbisKernelModuleInfo { std::size_t size; char name[256]; OrbisKernelModuleSegmentInfo segmentInfo[4]; std::uint32_t segmentCount; std::uint8_t fingerprint[20]; };

extern "C" {

std::int32_t sceKernelGetModuleList(OrbisKernelModule*, std::size_t, std::size_t*);
std::int32_t sceKernelGetModuleInfo(OrbisKernelModule, OrbisKernelModuleInfo*);
std::int32_t sceKernelQueryMemoryProtection(void*, void**, void**, std::int32_t*);

}
