#ifndef WINSHIPPING_PS4_MAC_TITLE_GUARD_H
#define WINSHIPPING_PS4_MAC_TITLE_GUARD_H

#include <stdint.h>

typedef struct WinshippingMacTitle {
    uintptr_t ebootBase;
    uintptr_t getter;
} WinshippingMacTitle;

int winshipping_mac_title_identify(WinshippingMacTitle *title);
uintptr_t winshipping_mac_eos_base_from_return(uintptr_t returnAddress);

#endif
