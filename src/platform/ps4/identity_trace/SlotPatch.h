#ifndef WINSHIPPING_PS4_IDENTITY_SLOT_PATCH_H
#define WINSHIPPING_PS4_IDENTITY_SLOT_PATCH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SlotPatch {
    uintptr_t address;
    uint64_t original;
    uint64_t replacement;
    uint32_t installed;
} SlotPatch;

int slot_patch_prepare(SlotPatch *patch, uintptr_t address, uint64_t expected, uint64_t replacement);
int slot_patch_install(SlotPatch *patch);
int slot_patch_restore(SlotPatch *patch);

#ifdef __cplusplus
}
#endif

#endif
