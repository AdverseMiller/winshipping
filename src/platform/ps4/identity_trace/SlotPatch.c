#include "SlotPatch.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>

#define SLOT_PAGE_SIZE 0x4000u
#define SLOT_READ ORBIS_KERNEL_PROT_CPU_READ
#define SLOT_READ_WRITE (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE)
#define SLOT_READ_EXEC (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)

static int mapped_protection(uintptr_t address, size_t length, int32_t required) {
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    if (sceKernelQueryMemoryProtection((void *)address, &begin, &end, &protection) < 0) return 0;
    if ((uintptr_t)begin > address || (uintptr_t)end <= address || length > (uintptr_t)end - address) return 0;
    return protection == required;
}

int slot_patch_prepare(SlotPatch *patch, uintptr_t address, uint64_t expected, uint64_t replacement) {
    if (!patch || !address || (address & 7u) || !expected || !replacement || expected == replacement) return -1;
    const uintptr_t page = address & ~((uintptr_t)SLOT_PAGE_SIZE - 1u);
    if (address > page + SLOT_PAGE_SIZE - sizeof(uint64_t) || !mapped_protection(page, SLOT_PAGE_SIZE, SLOT_READ) || !mapped_protection((uintptr_t)expected, 1u, SLOT_READ_EXEC)) return -2;
    if (__atomic_load_n((const uint64_t *)address, __ATOMIC_ACQUIRE) != expected) return -3;
    patch->address = address;
    patch->original = expected;
    patch->replacement = replacement;
    patch->installed = 0u;
    return 0;
}

int slot_patch_install(SlotPatch *patch) {
    if (!patch || !patch->address || patch->installed) return -1;
    const uintptr_t page = patch->address & ~((uintptr_t)SLOT_PAGE_SIZE - 1u);
    if (sceKernelMprotect((void *)page, SLOT_PAGE_SIZE, SLOT_READ_WRITE) < 0) return -2;
    if (!mapped_protection(page, SLOT_PAGE_SIZE, SLOT_READ_WRITE)) {
        sceKernelMprotect((void *)page, SLOT_PAGE_SIZE, SLOT_READ);
        return -3;
    }
    uint64_t expected = patch->original;
    const int swapped = __atomic_compare_exchange_n((uint64_t *)patch->address, &expected, patch->replacement, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    if (swapped) patch->installed = 1u;
    const int restored = sceKernelMprotect((void *)page, SLOT_PAGE_SIZE, SLOT_READ) >= 0 && mapped_protection(page, SLOT_PAGE_SIZE, SLOT_READ);
    if (!restored) return -4;
    return swapped ? 0 : -5;
}

int slot_patch_restore(SlotPatch *patch) {
    if (!patch || !patch->address || !patch->installed) return -1;
    const uintptr_t page = patch->address & ~((uintptr_t)SLOT_PAGE_SIZE - 1u);
    if (!mapped_protection(page, SLOT_PAGE_SIZE, SLOT_READ_WRITE)) {
        if (!mapped_protection(page, SLOT_PAGE_SIZE, SLOT_READ) || sceKernelMprotect((void *)page, SLOT_PAGE_SIZE, SLOT_READ_WRITE) < 0) return -2;
    }
    if (!mapped_protection(page, SLOT_PAGE_SIZE, SLOT_READ_WRITE)) return -3;
    uint64_t expected = patch->replacement;
    const int swapped = __atomic_compare_exchange_n((uint64_t *)patch->address, &expected, patch->original, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    if (swapped) patch->installed = 0u;
    const int restored = sceKernelMprotect((void *)page, SLOT_PAGE_SIZE, SLOT_READ) >= 0 && mapped_protection(page, SLOT_PAGE_SIZE, SLOT_READ);
    if (!restored) return -4;
    return swapped ? 0 : -5;
}
