#pragma once

#include <stdint.h>

int hook_prologue_safe(uint64_t target);
int hook_target_external(uint64_t target, uint64_t self);
int hook_goldhen_fps_disabled(void);
