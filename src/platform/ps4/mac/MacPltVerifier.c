#include "MacPltVerifier.h"

#include <string.h>

static int relative_target(uintptr_t instruction, size_t length, int32_t displacement, uintptr_t *target) {
    if (instruction > UINTPTR_MAX - length) return 0;
    const uintptr_t next = instruction + length;
    if (displacement >= 0) {
        if ((uintptr_t)displacement > UINTPTR_MAX - next) return 0;
        *target = next + (uintptr_t)displacement;
        return 1;
    }
    const uintptr_t magnitude = (uintptr_t)(-(int64_t)displacement);
    if (magnitude > next) return 0;
    *target = next - magnitude;
    return 1;
}

int winshipping_mac_plt_verify(uintptr_t rxBegin, size_t rxSize, uintptr_t slot, uintptr_t *stub) {
    if (stub) *stub = 0u;
    if (!stub || !rxBegin || !slot || rxSize < 6u || (slot & (sizeof(uintptr_t) - 1u))) return WINSHIPPING_MAC_PLT_INVALID_ARGUMENT;
    if (rxSize > WINSHIPPING_MAC_PLT_MAX_RX_BYTES) return WINSHIPPING_MAC_PLT_SCAN_LIMIT;
    if (rxSize > UINTPTR_MAX - rxBegin) return WINSHIPPING_MAC_PLT_INVALID_RANGE;
    if (slot >= rxBegin && slot < rxBegin + rxSize) return WINSHIPPING_MAC_PLT_INVALID_RANGE;

    const unsigned char *bytes = (const unsigned char *)rxBegin;
    uintptr_t foundStub = 0u;
    size_t offset = 0u;
    while (offset <= rxSize - 6u) {
        const unsigned char *found = memchr(bytes + offset, 0xff, rxSize - offset - 5u);
        if (!found) break;
        offset = (size_t)(found - bytes);
        if (bytes[offset + 1u] == 0x25u) {
            int32_t displacement = 0;
            uintptr_t target = 0u;
            memcpy(&displacement, bytes + offset + 2u, sizeof(displacement));
            if (relative_target(rxBegin + offset, 6u, displacement, &target) && target == slot) {
                if (foundStub) return WINSHIPPING_MAC_PLT_AMBIGUOUS;
                foundStub = rxBegin + offset;
            }
        }
        ++offset;
    }
    if (!foundStub) return WINSHIPPING_MAC_PLT_NOT_FOUND;

    offset = 0u;
    while (offset <= rxSize - 5u) {
        const unsigned char *found = memchr(bytes + offset, 0xe8, rxSize - offset - 4u);
        if (!found) break;
        offset = (size_t)(found - bytes);
        int32_t displacement = 0;
        uintptr_t target = 0u;
        memcpy(&displacement, bytes + offset + 1u, sizeof(displacement));
        if (relative_target(rxBegin + offset, 5u, displacement, &target) && target == foundStub) {
            *stub = foundStub;
            return WINSHIPPING_MAC_PLT_FOUND;
        }
        ++offset;
    }
    return WINSHIPPING_MAC_PLT_NOT_FOUND;
}
