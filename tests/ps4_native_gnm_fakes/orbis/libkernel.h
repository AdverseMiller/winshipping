#pragma once

#include <cstddef>
#include <cstdint>
#include <sys/types.h>

#define ORBIS_KERNEL_PROT_CPU_READ 0x1

extern "C" {

std::int32_t sceKernelMapFlexibleMemory(void**, std::size_t, std::int32_t, int);
std::int32_t sceKernelAllocateDirectMemory(off_t, off_t, std::size_t, std::size_t, std::int32_t, off_t*);
std::int32_t sceKernelMapDirectMemory(void**, std::size_t, std::int32_t, std::int32_t, off_t, std::size_t);
std::int32_t sceKernelQueryMemoryProtection(void*, void**, void**, std::int32_t*);
std::int32_t sceKernelMunmap(void*, std::size_t);
std::int32_t sceKernelReleaseDirectMemory(off_t, std::size_t);
std::size_t sceKernelGetDirectMemorySize();

}
