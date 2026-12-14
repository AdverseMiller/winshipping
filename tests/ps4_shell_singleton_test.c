#include "platform/ps4/display/shell/ShellSingleton.h"

#include <orbis/libkernel.h>

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static size_t moduleCount;
static int moduleListFails;
static int moduleInfoFails;
static int hideSelfSymbol;
static int nullSymbol;
static int nonExecutable;
static int queryFails;
static size_t observedCapacity;
static size_t selfIndex;
static size_t otherIndex = 1;
static int sawSelfHandle;
static const char *lastLog;
static int lastLogValue;

void shell_log_number(const char *prefix, int value) {
    lastLog = prefix;
    lastLogValue = value;
}

int shell_probe_identity(void) { return 0; }
static int other_probe_identity(void) { return 0; }

int32_t sceKernelGetModuleList(OrbisKernelModule *array, size_t size, size_t *available) {
    observedCapacity = size;
    if (moduleListFails) return -1;
    *available = moduleCount;
    if (selfIndex < moduleCount && selfIndex < size / sizeof(OrbisKernelModule)) array[selfIndex] = 1;
    if (otherIndex < moduleCount && otherIndex < size / sizeof(OrbisKernelModule)) array[otherIndex] = 2;
    return 0;
}

int32_t sceKernelDlsym(int32_t handle, const char *symbol, void **address) {
    assert(strcmp(symbol, "shell_probe_identity") == 0);
    if (handle == 1) sawSelfHandle = 1;
    if (handle == 1 && nullSymbol) return 0;
    if (handle == 1 && !hideSelfSymbol) *address = (void *)(uintptr_t)&shell_probe_identity;
    else if (handle == 2) *address = (void *)(uintptr_t)&other_probe_identity;
    else return -1;
    return 0;
}

int32_t sceKernelGetModuleInfo(OrbisKernelModule handle, OrbisKernelModuleInfo *info) {
    if (moduleInfoFails) return -1;
    assert(info->size == sizeof(*info));
    const uintptr_t symbol = handle == 1 ? (uintptr_t)&shell_probe_identity : (uintptr_t)&other_probe_identity;
    info->segmentCount = 1;
    info->segmentInfo[0].address = (void *)symbol;
    info->segmentInfo[0].size = 1;
    info->segmentInfo[0].prot = nonExecutable ? 0 : ORBIS_KERNEL_PROT_CPU_EXEC;
    return 0;
}

int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection) {
    if (queryFails) return -1;
    *begin = address;
    *end = (void *)((uintptr_t)address + 1);
    *protection = nonExecutable ? 0 : ORBIS_KERNEL_PROT_CPU_EXEC;
    return 0;
}

int main(void) {
    moduleCount = 1;
    assert(shell_probe_is_unique_instance());
    assert(observedCapacity == sizeof(OrbisKernelModule) * 512);
    moduleCount = 129;
    selfIndex = 128;
    otherIndex = SIZE_MAX;
    sawSelfHandle = 0;
    assert(shell_probe_is_unique_instance());
    assert(sawSelfHandle);
    moduleCount = 1;
    selfIndex = 0;
    otherIndex = 1;
    nullSymbol = 1;
    assert(!shell_probe_is_unique_instance());
    nullSymbol = 0;
    moduleCount = 2;
    assert(!shell_probe_is_unique_instance());
    moduleCount = 512;
    assert(!shell_probe_is_unique_instance());
    moduleCount = 513;
    assert(!shell_probe_is_unique_instance());
    moduleCount = 1;
    hideSelfSymbol = 1;
    assert(shell_probe_is_unique_instance());
    assert(strstr(lastLog, "self absent during start") != NULL && lastLogValue == 0);
    moduleCount = 2;
    assert(!shell_probe_is_unique_instance());
    moduleCount = 1;
    hideSelfSymbol = 0;
    queryFails = 1;
    assert(!shell_probe_is_unique_instance());
    queryFails = 0;
    nonExecutable = 1;
    assert(!shell_probe_is_unique_instance());
    nonExecutable = 0;
    moduleInfoFails = 1;
    assert(!shell_probe_is_unique_instance());
    moduleInfoFails = 0;
    moduleListFails = 1;
    assert(!shell_probe_is_unique_instance());
    return 0;
}
