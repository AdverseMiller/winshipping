#pragma once

#include "ShellPadQueue.h"

#include <stdint.h>

int shell_pad_sampler_start(void);
void shell_pad_sampler_stop(void);
int shell_pad_sampler_take(ShellPadSample *sample);
int shell_pad_sampler_pending(void);
uint64_t shell_pad_sampler_successful_reads(void);
int32_t shell_pad_sampler_last_result(void);
