#ifndef WINSHIPPING_PS4_IDENTITY_TEST_LIBKERNEL_H
#define WINSHIPPING_PS4_IDENTITY_TEST_LIBKERNEL_H

#include <stdint.h>

#define ORBIS_KERNEL_PROT_CPU_READ 1
#define ORBIS_KERNEL_PROT_CPU_WRITE 2
#define ORBIS_KERNEL_PROT_CPU_EXEC 4

int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection);
int32_t sceKernelMprotect(void *address, uint64_t length, int32_t protection);

#endif
