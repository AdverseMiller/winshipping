#include "MacGate.h"

#include <stddef.h>
#include <string.h>

#define EBOOT_MAC_RETURN_RVA ((uintptr_t)0x714c0du)
#define EOS_MAC_RETURN_RVA ((uintptr_t)0x43a548u)

static int caller_matches(uintptr_t base, uintptr_t returnRva, uintptr_t returnAddress) {
    if (base < 0x10000u || (base & 0xfffu) != 0u || returnRva > UINTPTR_MAX - base) return 0;
    return returnAddress == base + returnRva;
}

int winshipping_mac_gate_apply(const WinshippingMacGate *gate, uintptr_t returnAddress, int32_t originalStatus, void *output, int32_t interfaceIndex) {
    if (!gate || !__atomic_load_n(&gate->enabled, __ATOMIC_ACQUIRE) || !output || interfaceIndex != 0 || originalStatus != 0) return 0;
    if ((gate->replacement[0] & 0x03u) != 0x02u) return 0;
    const uintptr_t eosBase = __atomic_load_n(&gate->eosBase, __ATOMIC_ACQUIRE);
    if (!caller_matches(gate->ebootBase, EBOOT_MAC_RETURN_RVA, returnAddress) && !caller_matches(eosBase, EOS_MAC_RETURN_RVA, returnAddress)) return 0;
    memcpy(output, gate->replacement, sizeof(gate->replacement));
    return 1;
}
