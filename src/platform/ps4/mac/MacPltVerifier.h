#ifndef WINSHIPPING_PS4_MAC_PLT_VERIFIER_H
#define WINSHIPPING_PS4_MAC_PLT_VERIFIER_H

#include <stddef.h>
#include <stdint.h>

#define WINSHIPPING_MAC_PLT_MAX_RX_BYTES (256u * 1024u * 1024u)

#ifdef __cplusplus
extern "C" {
#endif

typedef enum WinshippingMacPltResult {
    WINSHIPPING_MAC_PLT_FOUND = 0,
    WINSHIPPING_MAC_PLT_INVALID_ARGUMENT = -1,
    WINSHIPPING_MAC_PLT_INVALID_RANGE = -2,
    WINSHIPPING_MAC_PLT_SCAN_LIMIT = -3,
    WINSHIPPING_MAC_PLT_AMBIGUOUS = -4,
    WINSHIPPING_MAC_PLT_NOT_FOUND = -5
} WinshippingMacPltResult;

/* The caller must supply one verified, continuously mapped title RX region and a validated title-owned read-only import slot. */
int winshipping_mac_plt_verify(uintptr_t rxBegin, size_t rxSize, uintptr_t slot, uintptr_t *stub);

#ifdef __cplusplus
}
#endif

#endif
