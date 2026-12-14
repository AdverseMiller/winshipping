#include "EntryDetour.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ENTRY_PAGE_SIZE 0x4000u
#define ENTRY_RX (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)
#define ENTRY_RWX (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC)
#define ENTRY_PS4_ANON_PRIVATE 0x1002

static int mapped_protection(uintptr_t address, size_t length, int32_t required) {
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    if (sceKernelQueryMemoryProtection((void *)address, &begin, &end, &protection) < 0) return 0;
    if ((uintptr_t)begin > address || (uintptr_t)end <= address || length > (uintptr_t)end - address) return 0;
    return protection == required;
}

int winshipping_mac_entry_detour_prepare(WinshippingMacEntryDetour *detour, uintptr_t target, uintptr_t replacement) {
    if (!detour || detour->installed || detour->trampoline) return -1;
    if (!mapped_protection(target, WINSHIPPING_MAC_ENTRY_SIZE, ENTRY_RX) || !mapped_protection(replacement, 1u, ENTRY_RX)) return -2;
    WinshippingMacEntryPatchPlan plan;
    const int planned = winshipping_mac_entry_patch_plan(target, replacement, (const uint8_t *)target, WINSHIPPING_MAC_ENTRY_SIZE, &plan);
    if (planned != 0) return planned;
    void *trampoline = NULL;
    if (sceKernelMmap(NULL, ENTRY_PAGE_SIZE, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE, ENTRY_PS4_ANON_PRIVATE, -1, 0, &trampoline) < 0 || !trampoline) return -4;
    memcpy(trampoline, plan.trampoline, sizeof(plan.trampoline));
    if (sceKernelMprotect(trampoline, ENTRY_PAGE_SIZE, ENTRY_RX) < 0 || !mapped_protection((uintptr_t)trampoline, sizeof(plan.trampoline), ENTRY_RX)) {
        sceKernelMunmap(trampoline, ENTRY_PAGE_SIZE);
        return -5;
    }
    detour->target = target;
    detour->replacement = replacement;
    detour->trampoline = trampoline;
    detour->plan = plan;
    return 0;
}

int winshipping_mac_entry_detour_install(WinshippingMacEntryDetour *detour) {
    if (!detour || detour->installed || !detour->target || !detour->trampoline) return -1;
    const uintptr_t page = detour->target & ~((uintptr_t)ENTRY_PAGE_SIZE - 1u);
    if (!mapped_protection(page, ENTRY_PAGE_SIZE, ENTRY_RX)) return -2;
    detour->observedProtection = -1;
    if (sceKernelMprotect((void *)page, ENTRY_PAGE_SIZE, ENTRY_RWX) < 0) return -3;
    void *begin = NULL;
    void *end = NULL;
    int32_t observed = -1;
    if (sceKernelQueryMemoryProtection((void *)page, &begin, &end, &observed) >= 0) detour->observedProtection = observed;
    if (!mapped_protection(page, ENTRY_PAGE_SIZE, ENTRY_RWX)) {
        sceKernelMprotect((void *)page, ENTRY_PAGE_SIZE, ENTRY_RX);
        return -3;
    }
    uint64_t expected;
    uint64_t replacement;
    memcpy(&expected, detour->plan.original, sizeof(expected));
    memcpy(&replacement, detour->plan.patch, sizeof(replacement));
    const int swapped = __atomic_compare_exchange_n((uint64_t *)detour->target, &expected, replacement, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    if (swapped) detour->installed = 1u;
    __builtin___clear_cache((char *)detour->target, (char *)detour->target + WINSHIPPING_MAC_ENTRY_SIZE);
    if (sceKernelMprotect((void *)page, ENTRY_PAGE_SIZE, ENTRY_RX) < 0 || !mapped_protection(page, ENTRY_PAGE_SIZE, ENTRY_RX)) return -4;
    return swapped ? 0 : -5;
}
