#pragma once

#include <stddef.h>
#include <stdint.h>

#define ORBIS_KERNEL_PROT_CPU_READ 1
#define ORBIS_KERNEL_PROT_CPU_WRITE 2
#define ORBIS_KERNEL_PROT_CPU_EXEC 4

typedef uint32_t OrbisKernelModule;
typedef void *OrbisPthread;
typedef struct OrbisPthreadAttr OrbisPthreadAttr;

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
    uint8_t fingerprint[20];
} OrbisKernelModuleInfo;

int32_t sceKernelGetModuleList(OrbisKernelModule *array, size_t size, size_t *available);
int32_t sceKernelDlsym(int32_t handle, const char *symbol, void **address);
int32_t sceKernelGetModuleInfo(OrbisKernelModule handle, OrbisKernelModuleInfo *info);
int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection);
int32_t sceKernelMprotect(const void *address, size_t length, int protection);
int32_t sceKernelUsleep(unsigned int microseconds);
uint64_t sceKernelGetProcessTime(void);
OrbisPthread scePthreadSelf(void);
int32_t scePthreadCreate(OrbisPthread *thread, const OrbisPthreadAttr *attributes, void *(*entry)(void *), void *argument, const char *name);
int32_t scePthreadJoin(OrbisPthread thread, void **result);
int32_t sceKernelDebugOutText(int32_t channel, const char *text, ...);
