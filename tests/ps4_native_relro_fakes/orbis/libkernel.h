#pragma once

#include <cstddef>
#include <cstdint>

#define ORBIS_KERNEL_PROT_CPU_READ 1
#define ORBIS_KERNEL_PROT_CPU_WRITE 2

extern "C" std::int32_t sceKernelQueryMemoryProtection(void*, void**, void**, std::int32_t*);
extern "C" std::int32_t sceKernelMprotect(const void*, std::size_t, std::int32_t);
