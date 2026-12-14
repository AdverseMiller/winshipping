#ifndef WINSHIPPING_TEST_ORBIS_LIBKERNEL_H
#define WINSHIPPING_TEST_ORBIS_LIBKERNEL_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define ORBIS_KERNEL_PROT_CPU_READ 1
#define ORBIS_KERNEL_PROT_CPU_WRITE 2
#define ORBIS_KERNEL_PROT_CPU_EXEC 4

int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection);
int32_t sceKernelMmap(void *address, size_t length, int32_t protection, int32_t flags, int32_t descriptor, off_t offset, void **mapped);
int32_t sceKernelMprotect(const void *address, size_t length, int32_t protection);
int32_t sceKernelMunmap(void *address, size_t length);

#endif
