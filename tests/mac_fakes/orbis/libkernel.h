#pragma once

#include <cstddef>
#include <cstdint>

#define ORBIS_KERNEL_PROT_CPU_READ 1
#define ORBIS_KERNEL_PROT_CPU_WRITE 2
#define ORBIS_KERNEL_PROT_CPU_EXEC 4

struct OrbisKernelVirtualQueryInfo {
    void* unk01;
    void* unk02;
    std::int64_t offset;
    std::int32_t unk04;
    std::int32_t unk05;
    char name[32];
};

extern "C" std::int32_t sceKernelVirtualQuery(const void*, std::int32_t, OrbisKernelVirtualQueryInfo*, std::size_t);
extern "C" std::int32_t sceKernelQueryMemoryProtection(void*, void**, void**, std::int32_t*);
extern "C" std::int32_t sceKernelDebugOutText(std::int32_t, const char*, ...);
