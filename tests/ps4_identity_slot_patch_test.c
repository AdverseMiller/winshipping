#include "platform/ps4/identity_trace/SlotPatch.h"

#include <orbis/libkernel.h>

#include <assert.h>
#include <stdint.h>
#include <string.h>

static _Alignas(0x4000) uint8_t g_page[0x4000];
static int32_t g_pageProtection = ORBIS_KERNEL_PROT_CPU_READ;
static int32_t g_mprotectCalls;
static int32_t g_failMprotectCall;

int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection) {
    const uintptr_t value = (uintptr_t)address;
    const uintptr_t page = (uintptr_t)g_page;
    if (page <= value && value < page + sizeof(g_page)) {
        *begin = (void *)page;
        *end = (void *)(page + sizeof(g_page));
        *protection = g_pageProtection;
        return 0;
    }
    if (0x10000000u <= value && value < 0x10004000u) {
        *begin = (void *)0x10000000u;
        *end = (void *)0x10004000u;
        *protection = ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC;
        return 0;
    }
    return -1;
}

int32_t sceKernelMprotect(void *address, uint64_t length, int32_t protection) {
    ++g_mprotectCalls;
    if (g_failMprotectCall == g_mprotectCalls) return -1;
    if (address != g_page || length != sizeof(g_page)) return -1;
    g_pageProtection = protection;
    return 0;
}

static void reset_fixture(void) {
    memset(g_page, 0, sizeof(g_page));
    g_pageProtection = ORBIS_KERNEL_PROT_CPU_READ;
    g_mprotectCalls = 0;
    g_failMprotectCall = 0;
}

int main(void) {
    reset_fixture();
    uint64_t *slot = (uint64_t *)(void *)(g_page + 0x100u);
    *slot = 0x10000080u;
    SlotPatch patch = {0};
    assert(slot_patch_prepare(&patch, (uintptr_t)slot, 0x10000080u, 0x20000080u) == 0);
    assert(slot_patch_install(&patch) == 0);
    assert(*slot == 0x20000080u && patch.installed && g_pageProtection == ORBIS_KERNEL_PROT_CPU_READ);
    assert(slot_patch_restore(&patch) == 0);
    assert(*slot == 0x10000080u && !patch.installed && g_pageProtection == ORBIS_KERNEL_PROT_CPU_READ);

    reset_fixture();
    *slot = 0x10000080u;
    assert(slot_patch_prepare(&patch, (uintptr_t)slot, 0x10000080u, 0x20000080u) == 0);
    *slot = 0x10000090u;
    assert(slot_patch_install(&patch) == -5);
    assert(*slot == 0x10000090u && !patch.installed && g_pageProtection == ORBIS_KERNEL_PROT_CPU_READ);

    reset_fixture();
    *slot = 0x10000080u;
    assert(slot_patch_prepare(&patch, (uintptr_t)slot, 0x10000080u, 0x20000080u) == 0);
    g_failMprotectCall = 1;
    assert(slot_patch_install(&patch) == -2);
    assert(*slot == 0x10000080u && !patch.installed && g_pageProtection == ORBIS_KERNEL_PROT_CPU_READ);

    reset_fixture();
    *slot = 0x10000080u;
    assert(slot_patch_prepare(&patch, (uintptr_t)slot, 0x10000080u, 0x20000080u) == 0);
    g_failMprotectCall = 2;
    assert(slot_patch_install(&patch) == -4);
    assert(*slot == 0x20000080u && patch.installed && g_pageProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE));
    g_failMprotectCall = 0;
    assert(slot_patch_restore(&patch) == 0);
    assert(*slot == 0x10000080u && !patch.installed && g_pageProtection == ORBIS_KERNEL_PROT_CPU_READ);
    return 0;
}
