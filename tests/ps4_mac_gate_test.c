#include "platform/ps4/mac/MacGate.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static WinshippingMacGate fixture(void) {
    WinshippingMacGate gate = {0};
    gate.ebootBase = 0x400000u;
    gate.eosBase = 0x802bc000u;
    const uint8_t replacement[6] = {0x02u, 0x11u, 0x22u, 0x33u, 0x44u, 0x55u};
    memcpy(gate.replacement, replacement, sizeof(replacement));
    gate.enabled = 1u;
    return gate;
}

static void accepts_only_exact_title_callers(void) {
    const WinshippingMacGate gate = fixture();
    const uint8_t original[8] = {0x90u, 0x91u, 0x92u, 0x93u, 0x94u, 0x95u, 0xaau, 0xbbu};
    uint8_t output[8];
    memcpy(output, original, sizeof(output));
    assert(winshipping_mac_gate_apply(&gate, gate.ebootBase + 0x714c0du, 0, output, 0) == 1);
    assert(memcmp(output, gate.replacement, 6u) == 0);
    assert(output[6] == original[6] && output[7] == original[7]);
    memcpy(output, original, sizeof(output));
    assert(winshipping_mac_gate_apply(&gate, gate.eosBase + 0x43a548u, 0, output, 0) == 1);
    assert(memcmp(output, gate.replacement, 6u) == 0);
    memcpy(output, original, sizeof(output));
    assert(winshipping_mac_gate_apply(&gate, gate.ebootBase + 0x714c0cu, 0, output, 0) == 0);
    assert(memcmp(output, original, sizeof(output)) == 0);
    assert(winshipping_mac_gate_apply(&gate, gate.eosBase + 0x43a549u, 0, output, 0) == 0);
    assert(memcmp(output, original, sizeof(output)) == 0);
}

static void preserves_original_result_on_failure(void) {
    WinshippingMacGate gate = fixture();
    const uint8_t original[6] = {0xa0u, 0xa1u, 0xa2u, 0xa3u, 0xa4u, 0xa5u};
    uint8_t output[6];
    const uintptr_t caller = gate.ebootBase + 0x714c0du;
    memcpy(output, original, sizeof(output));
    assert(winshipping_mac_gate_apply(&gate, caller, -1, output, 0) == 0);
    assert(memcmp(output, original, sizeof(output)) == 0);
    assert(winshipping_mac_gate_apply(&gate, caller, 0, output, 1) == 0);
    assert(memcmp(output, original, sizeof(output)) == 0);
    assert(winshipping_mac_gate_apply(&gate, caller, 0, output, -1) == 0);
    assert(memcmp(output, original, sizeof(output)) == 0);
    assert(winshipping_mac_gate_apply(&gate, caller, 0, NULL, 0) == 0);
    gate.enabled = 0u;
    assert(winshipping_mac_gate_apply(&gate, caller, 0, output, 0) == 0);
    assert(memcmp(output, original, sizeof(output)) == 0);
    gate.enabled = 1u;
    gate.replacement[0] = 0x00u;
    assert(winshipping_mac_gate_apply(&gate, caller, 0, output, 0) == 0);
    assert(memcmp(output, original, sizeof(output)) == 0);
}

static void rejects_missing_or_invalid_module_bases(void) {
    WinshippingMacGate gate = fixture();
    uint8_t output[6] = {0};
    gate.ebootBase = 0u;
    gate.eosBase = 0u;
    assert(winshipping_mac_gate_apply(&gate, 0x714c0du, 0, output, 0) == 0);
    gate.ebootBase = UINTPTR_MAX & ~(uintptr_t)0xfffu;
    assert(winshipping_mac_gate_apply(&gate, gate.ebootBase, 0, output, 0) == 0);
    gate.ebootBase = 0x400001u;
    assert(winshipping_mac_gate_apply(&gate, gate.ebootBase + 0x714c0du, 0, output, 0) == 0);
}

int main(void) {
    accepts_only_exact_title_callers();
    preserves_original_result_on_failure();
    rejects_missing_or_invalid_module_bases();
    return 0;
}
