#define _GNU_SOURCE 1

#include "platform/ps4/mac/EntryDetour.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>

enum { PAGE_SIZE = 0x4000, MAX_MAPPINGS = 4 };

typedef struct Mapping {
    void *begin;
    size_t length;
    int protection;
} Mapping;

static Mapping g_mappings[MAX_MAPPINGS];
static int g_failWriteProtect;

static Mapping *mapping_for(uintptr_t address) {
    for (size_t index = 0; index < MAX_MAPPINGS; ++index) {
        const uintptr_t begin = (uintptr_t)g_mappings[index].begin;
        if (begin && address >= begin && address - begin < g_mappings[index].length) return &g_mappings[index];
    }
    return NULL;
}

static void register_mapping(void *address, size_t length, int protection) {
    for (size_t index = 0; index < MAX_MAPPINGS; ++index) {
        if (!g_mappings[index].begin) { g_mappings[index] = (Mapping){address, length, protection}; return; }
    }
    assert(0);
}

int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection) {
    Mapping *mapping = mapping_for((uintptr_t)address);
    if (!mapping) return -1;
    *begin = mapping->begin;
    *end = (uint8_t *)mapping->begin + mapping->length;
    *protection = mapping->protection;
    return 0;
}

int32_t sceKernelMmap(void *address, size_t length, int32_t protection, int32_t flags, int32_t descriptor, off_t offset, void **mapped) {
    (void)address;
    (void)descriptor;
    (void)offset;
    if (flags != 0x1002) return -1;
    void *allocation = mmap(NULL, length, protection, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (allocation == MAP_FAILED) return -1;
    register_mapping(allocation, length, protection);
    *mapped = allocation;
    return 0;
}

int32_t sceKernelMprotect(const void *address, size_t length, int32_t protection) {
    Mapping *mapping = mapping_for((uintptr_t)address);
    if (!mapping || mapping->begin != address || mapping->length != length) return -1;
    if (g_failWriteProtect && (protection & PROT_WRITE)) return -1;
    if (mprotect((void *)address, length, protection) != 0) return -1;
    mapping->protection = protection;
    return 0;
}

int32_t sceKernelMunmap(void *address, size_t length) {
    Mapping *mapping = mapping_for((uintptr_t)address);
    if (!mapping || mapping->begin != address || mapping->length != length) return -1;
    if (munmap(address, length) != 0) return -1;
    *mapping = (Mapping){0};
    return 0;
}

int main(void) {
    static const uint8_t original[] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0xb8, 0x07, 0x00, 0x00, 0x00, 0x41, 0x5e, 0x41, 0x5f, 0x5d, 0xc3};
    static const uint8_t replacement[] = {0xb8, 0x2a, 0x00, 0x00, 0x00, 0xc3};
    void *allocation = mmap(NULL, PAGE_SIZE * 2u, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(allocation != MAP_FAILED);
    const uintptr_t aligned = ((uintptr_t)allocation + PAGE_SIZE - 1u) & ~((uintptr_t)PAGE_SIZE - 1u);
    const size_t prefix = aligned - (uintptr_t)allocation;
    const size_t suffix = (uintptr_t)allocation + PAGE_SIZE * 2u - aligned - PAGE_SIZE;
    if (prefix) assert(munmap(allocation, prefix) == 0);
    if (suffix) assert(munmap((void *)(aligned + PAGE_SIZE), suffix) == 0);
    void *page = (void *)aligned;
    register_mapping(page, PAGE_SIZE, PROT_READ | PROT_WRITE);
    memcpy(page, original, sizeof(original));
    memcpy((uint8_t *)page + 0x100u, replacement, sizeof(replacement));
    assert(sceKernelMprotect(page, PAGE_SIZE, PROT_READ | PROT_EXEC) == 0);
    int (*target)(void) = (int (*)(void))page;
    assert(target() == 7);

    WinshippingMacEntryDetour detour = {0};
    assert(winshipping_mac_entry_detour_prepare(&detour, (uintptr_t)page, (uintptr_t)page + 0x100u) == 0);
    int (*trampoline)(void) = (int (*)(void))detour.trampoline;
    assert(trampoline() == 7);
    g_failWriteProtect = 1;
    assert(winshipping_mac_entry_detour_install(&detour) == -3);
    assert(target() == 7 && detour.installed == 0u);
    g_failWriteProtect = 0;
    assert(winshipping_mac_entry_detour_install(&detour) == 0);
    assert(detour.installed == 1u && mapping_for((uintptr_t)page)->protection == (PROT_READ | PROT_EXEC));
    assert(target() == 42);
    assert(trampoline() == 7);
    assert(sceKernelMunmap(detour.trampoline, PAGE_SIZE) == 0);
    assert(sceKernelMunmap(page, PAGE_SIZE) == 0);
    return 0;
}
