#ifndef WINSHIPPING_PS4_SHELL_UPDATE_CHAIN_H
#define WINSHIPPING_PS4_SHELL_UPDATE_CHAIN_H

#include <stddef.h>
#include <stdint.h>

enum { SHELL_UPDATE_CHAIN_BYTES = 16, SHELL_UPDATE_CHAIN_TARGET_OFFSET = 6 };

/* Read the target of the exact 16-byte absolute jump already installed at Application.Update. */
int shell_update_chain_decode_target(const uint8_t bytes[SHELL_UPDATE_CHAIN_BYTES], uintptr_t entry, uintptr_t *target);

/* Accept only the exact 16-byte absolute jump already installed at Application.Update. */
int shell_update_chain_validate(const uint8_t bytes[SHELL_UPDATE_CHAIN_BYTES], uintptr_t entry, uintptr_t expectedTarget);

/* The eight-byte jump destination must fit inside one cache line and one 16 KiB page. */
int shell_update_chain_target_is_atomic(uintptr_t entry);

/* Returns one on a successful atomic swap; observed receives the value found on failure. */
int shell_update_chain_swap(uintptr_t entry, uintptr_t expectedTarget, uintptr_t replacementTarget, uintptr_t *observed);

#endif
