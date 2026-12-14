#ifndef WINSHIPPING_PS4_IDENTITY_DISPATCH_LIBKERNEL_H
#define WINSHIPPING_PS4_IDENTITY_DISPATCH_LIBKERNEL_H

#include <stddef.h>
#include <stdint.h>

#define ORBIS_KERNEL_PROT_CPU_READ 1
#define ORBIS_KERNEL_PROT_CPU_WRITE 2
#define ORBIS_KERNEL_PROT_CPU_EXEC 4

typedef int32_t OrbisKernelModule;

typedef struct OrbisKernelModuleSegmentInfo {
    void *address;
    uint32_t size;
    int32_t prot;
} OrbisKernelModuleSegmentInfo;

typedef struct OrbisKernelModuleInfo {
    size_t size;
    char name[256];
    OrbisKernelModuleSegmentInfo segmentInfo[4];
    uint32_t segmentCount;
} OrbisKernelModuleInfo;

int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection);
int32_t sceKernelGetModuleList(OrbisKernelModule *handles, size_t size, size_t *available);
int32_t sceKernelGetModuleInfo(OrbisKernelModule handle, OrbisKernelModuleInfo *info);
int32_t sceKernelDebugOutText(int32_t type, const char *text);
uint64_t sceKernelGetProcessTime(void);

#endif
