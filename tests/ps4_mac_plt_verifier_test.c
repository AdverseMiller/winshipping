#include "platform/ps4/mac/MacPltVerifier.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

_Alignas(8) static unsigned char image[512];

static void encode_relative(size_t instruction, size_t length, size_t target, size_t displacementOffset) {
    const int64_t difference = (int64_t)target - (int64_t)(instruction + length);
    assert(difference >= INT32_MIN && difference <= INT32_MAX);
    const int32_t displacement = (int32_t)difference;
    memcpy(image + instruction + displacementOffset, &displacement, sizeof(displacement));
}

static void add_stub(size_t offset, size_t slot) {
    image[offset] = 0xffu;
    image[offset + 1u] = 0x25u;
    encode_relative(offset, 6u, slot, 2u);
}

static void add_call(size_t offset, size_t stub) {
    image[offset] = 0xe8u;
    encode_relative(offset, 5u, stub, 1u);
}

static void valid_forward_reference(void) {
    memset(image, 0x90, sizeof(image));
    add_stub(80u, 400u);
    add_call(20u, 80u);
    uintptr_t result = 0u;
    assert(winshipping_mac_plt_verify((uintptr_t)image, 256u, (uintptr_t)(image + 400u), &result) == WINSHIPPING_MAC_PLT_FOUND);
    assert(result == (uintptr_t)(image + 80u));
}

static void valid_negative_reference(void) {
    memset(image, 0x90, sizeof(image));
    add_stub(140u, 0u);
    add_call(80u, 140u);
    uintptr_t result = 0u;
    assert(winshipping_mac_plt_verify((uintptr_t)(image + 64u), 256u, (uintptr_t)image, &result) == WINSHIPPING_MAC_PLT_FOUND);
    assert(result == (uintptr_t)(image + 140u));
}

static void rejects_missing_or_ambiguous_import(void) {
    memset(image, 0x90, sizeof(image));
    add_stub(80u, 400u);
    uintptr_t result = 17u;
    assert(winshipping_mac_plt_verify((uintptr_t)image, 256u, (uintptr_t)(image + 400u), &result) == WINSHIPPING_MAC_PLT_NOT_FOUND);
    assert(result == 0u);
    add_call(20u, 81u);
    assert(winshipping_mac_plt_verify((uintptr_t)image, 256u, (uintptr_t)(image + 400u), &result) == WINSHIPPING_MAC_PLT_NOT_FOUND);
    add_call(20u, 80u);
    add_stub(120u, 400u);
    assert(winshipping_mac_plt_verify((uintptr_t)image, 256u, (uintptr_t)(image + 400u), &result) == WINSHIPPING_MAC_PLT_AMBIGUOUS);
    assert(result == 0u);
}

static void rejects_untrusted_ranges(void) {
    memset(image, 0x90, sizeof(image));
    add_stub(80u, 400u);
    add_call(20u, 80u);
    uintptr_t result = 17u;
    assert(winshipping_mac_plt_verify((uintptr_t)image, 256u, (uintptr_t)(image + 80u), &result) == WINSHIPPING_MAC_PLT_INVALID_RANGE);
    assert(result == 0u);
    assert(winshipping_mac_plt_verify((uintptr_t)image, WINSHIPPING_MAC_PLT_MAX_RX_BYTES + 1u, (uintptr_t)(image + 400u), &result) == WINSHIPPING_MAC_PLT_SCAN_LIMIT);
    assert(winshipping_mac_plt_verify(UINTPTR_MAX - 10u, 64u, (uintptr_t)(image + 400u), &result) == WINSHIPPING_MAC_PLT_INVALID_RANGE);
    assert(winshipping_mac_plt_verify((uintptr_t)image, 256u, (uintptr_t)(image + 400u), NULL) == WINSHIPPING_MAC_PLT_INVALID_ARGUMENT);
}

int main(void) {
    valid_forward_reference();
    valid_negative_reference();
    rejects_missing_or_ambiguous_import();
    rejects_untrusted_ranges();
    return 0;
}
