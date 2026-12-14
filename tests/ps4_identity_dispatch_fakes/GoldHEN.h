#ifndef WINSHIPPING_PS4_IDENTITY_DISPATCH_GOLDHEN_H
#define WINSHIPPING_PS4_IDENTITY_DISPATCH_GOLDHEN_H

#include <stdint.h>

struct proc_info {
    char titleid[16];
    char version[6];
    uint64_t base_address;
};

int sys_sdk_proc_info(struct proc_info *info);

#endif
