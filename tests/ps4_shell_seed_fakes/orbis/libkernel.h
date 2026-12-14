#pragma once

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

int32_t sceKernelOpen(const char *path, int32_t flags, mode_t mode);
size_t sceKernelRead(int32_t descriptor, void *buffer, size_t length);
size_t sceKernelWrite(int32_t descriptor, const void *buffer, size_t length);
int32_t sceKernelFsync(int32_t descriptor);
int32_t sceKernelClose(int32_t descriptor);
int32_t sceKernelUnlink(const char *path);
