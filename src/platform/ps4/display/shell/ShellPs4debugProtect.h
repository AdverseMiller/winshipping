#ifndef WINSHIPPING_PS4_SHELL_PS4DEBUG_PROTECT_H
#define WINSHIPPING_PS4_SHELL_PS4DEBUG_PROTECT_H

#include <stddef.h>
#include <stdint.h>

int shell_ps4debug_max_protect(uintptr_t address, size_t length, int protection);

#endif
