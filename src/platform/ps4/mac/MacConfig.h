#ifndef WINSHIPPING_PS4_MAC_CONFIG_H
#define WINSHIPPING_PS4_MAC_CONFIG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WINSHIPPING_PS4_MAC_CONFIG_PATH "/data/GoldHEN/winshipping/mac.ini"

typedef struct WinshippingMacAddress {
    uint8_t bytes[6];
} WinshippingMacAddress;

typedef int (*WinshippingMacRandomBytes)(void *context, uint8_t *buffer, size_t length);

/* Returns zero only after an existing or newly persisted MAC has been validated. The output is zeroed on failure. */
int winshipping_mac_config_load_or_create(const char *path, WinshippingMacAddress *output, WinshippingMacRandomBytes random_bytes, void *context);

#ifdef __cplusplus
}
#endif

#endif
