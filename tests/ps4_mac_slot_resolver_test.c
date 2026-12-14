#include "platform/ps4/mac/MacSlotResolver.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

#define TEST_GETTER ((uintptr_t)0x80028b800u)

static void put_pointer(uint8_t *bytes, size_t offset, uintptr_t value) { memcpy(bytes + offset, &value, sizeof(value)); }

static void finds_unique_slot_in_read_only_fixture(void) {
    _Alignas(uintptr_t) uint8_t storage[64] = {0};
    const WinshippingMacSlotRegion regions[] = {{(uintptr_t)storage, sizeof(storage)}};
    uintptr_t slot = UINTPTR_MAX;
    put_pointer(storage, 16u, TEST_GETTER);
    assert(winshipping_mac_slot_resolve(regions, 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_FOUND);
    assert(slot == (uintptr_t)(storage + 16u));
}

static void finds_slot_after_unaligned_region_start(void) {
    _Alignas(uintptr_t) uint8_t storage[64] = {0};
    const WinshippingMacSlotRegion regions[] = {{(uintptr_t)(storage + 1u), 31u}, {(uintptr_t)(storage + 40u), 16u}};
    uintptr_t slot = UINTPTR_MAX;
    put_pointer(storage, 8u, TEST_GETTER);
    assert(winshipping_mac_slot_resolve(regions, 2u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_FOUND);
    assert(slot == (uintptr_t)(storage + 8u));
}

static void resolves_eboot_and_eos_independently(void) {
    _Alignas(uintptr_t) uint8_t ebootData[48] = {0};
    _Alignas(uintptr_t) uint8_t eosData[48] = {0};
    const WinshippingMacSlotRegion eboot[] = {{(uintptr_t)ebootData, sizeof(ebootData)}};
    const WinshippingMacSlotRegion eos[] = {{(uintptr_t)eosData, sizeof(eosData)}};
    uintptr_t ebootSlot = 0u;
    uintptr_t eosSlot = 0u;
    put_pointer(ebootData, 16u, TEST_GETTER);
    put_pointer(eosData, 24u, TEST_GETTER);
    assert(winshipping_mac_slot_resolve(eboot, 1u, TEST_GETTER, &ebootSlot) == WINSHIPPING_MAC_SLOT_FOUND);
    assert(winshipping_mac_slot_resolve(eos, 1u, TEST_GETTER, &eosSlot) == WINSHIPPING_MAC_SLOT_FOUND);
    assert(ebootSlot == (uintptr_t)(ebootData + 16u));
    assert(eosSlot == (uintptr_t)(eosData + 24u));
    assert(ebootSlot != eosSlot);
}

static void ignores_partial_pointer_and_other_values(void) {
    _Alignas(uintptr_t) uint8_t storage[32] = {0};
    const WinshippingMacSlotRegion regions[] = {{(uintptr_t)storage, 23u}};
    uintptr_t slot = UINTPTR_MAX;
    put_pointer(storage, 0u, TEST_GETTER + 1u);
    put_pointer(storage, 16u, TEST_GETTER);
    assert(winshipping_mac_slot_resolve(regions, 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_NOT_FOUND);
    assert(slot == 0u);
}

static void rejects_duplicate_candidates_in_one_or_multiple_regions(void) {
    _Alignas(uintptr_t) uint8_t storage[48] = {0};
    uintptr_t slot = UINTPTR_MAX;
    put_pointer(storage, 8u, TEST_GETTER);
    put_pointer(storage, 24u, TEST_GETTER);
    const WinshippingMacSlotRegion oneRegion[] = {{(uintptr_t)storage, sizeof(storage)}};
    assert(winshipping_mac_slot_resolve(oneRegion, 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_AMBIGUOUS);
    assert(slot == 0u);
    const WinshippingMacSlotRegion twoRegions[] = {{(uintptr_t)storage, 16u}, {(uintptr_t)(storage + 16u), 32u}};
    slot = UINTPTR_MAX;
    assert(winshipping_mac_slot_resolve(twoRegions, 2u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_AMBIGUOUS);
    assert(slot == 0u);
}

static void enforces_bounded_scans_and_regions(void) {
    _Alignas(uintptr_t) uint8_t storage[16] = {0};
    uintptr_t slot = UINTPTR_MAX;
    const WinshippingMacSlotRegion huge[] = {{(uintptr_t)storage, WINSHIPPING_MAC_SLOT_MAX_SCAN_BYTES + 1u}};
    assert(winshipping_mac_slot_resolve(huge, 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_SCAN_LIMIT);
    assert(slot == 0u);
    WinshippingMacSlotRegion many[WINSHIPPING_MAC_SLOT_MAX_REGIONS + 1u] = {{0}};
    assert(winshipping_mac_slot_resolve(many, WINSHIPPING_MAC_SLOT_MAX_REGIONS + 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_INVALID_ARGUMENT);
    assert(slot == 0u);
}

static void rejects_invalid_ranges_and_arguments(void) {
    _Alignas(uintptr_t) uint8_t storage[16] = {0};
    const WinshippingMacSlotRegion region[] = {{(uintptr_t)storage, sizeof(storage)}};
    uintptr_t slot = UINTPTR_MAX;
    assert(winshipping_mac_slot_resolve(region, 1u, 0u, &slot) == WINSHIPPING_MAC_SLOT_INVALID_ARGUMENT);
    assert(slot == 0u);
    assert(winshipping_mac_slot_resolve(NULL, 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_INVALID_ARGUMENT);
    assert(slot == 0u);
    assert(winshipping_mac_slot_resolve(region, 1u, TEST_GETTER, NULL) == WINSHIPPING_MAC_SLOT_INVALID_ARGUMENT);
    const WinshippingMacSlotRegion overflow[] = {{UINTPTR_MAX - 3u, 8u}};
    slot = UINTPTR_MAX;
    assert(winshipping_mac_slot_resolve(overflow, 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_INVALID_REGION);
    assert(slot == 0u);
    const WinshippingMacSlotRegion empty[] = {{(uintptr_t)storage, 0u}};
    slot = UINTPTR_MAX;
    assert(winshipping_mac_slot_resolve(empty, 1u, TEST_GETTER, &slot) == WINSHIPPING_MAC_SLOT_INVALID_REGION);
    assert(slot == 0u);
}

int main(void) {
    finds_unique_slot_in_read_only_fixture();
    finds_slot_after_unaligned_region_start();
    resolves_eboot_and_eos_independently();
    ignores_partial_pointer_and_other_values();
    rejects_duplicate_candidates_in_one_or_multiple_regions();
    enforces_bounded_scans_and_regions();
    rejects_invalid_ranges_and_arguments();
    return 0;
}
