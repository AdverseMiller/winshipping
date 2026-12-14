#ifndef WINSHIPPING_PS4_MAC_GATE_H
#define WINSHIPPING_PS4_MAC_GATE_H

#include <stdint.h>

typedef struct WinshippingMacGate {
    uintptr_t ebootBase;
    uintptr_t eosBase;
    uint8_t replacement[6];
    uint8_t enabled;
} WinshippingMacGate;

int winshipping_mac_gate_apply(const WinshippingMacGate *gate, uintptr_t returnAddress, int32_t originalStatus, void *output, int32_t interfaceIndex);

#endif
