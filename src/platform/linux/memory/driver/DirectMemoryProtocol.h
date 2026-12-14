#pragma once

#include <linux/ioctl.h>
#include <linux/types.h>

#define WSMEM_MAX_BATCH 1024U
#define WSMEM_MAX_TRANSFER (1U << 20)

struct wsmem_span {
    __u64 address;
    __u32 offset;
    __u32 size;
};

struct wsmem_batch {
    __u64 spans;
    __u64 data;
    __u32 count;
    __u32 size;
};

#define WSMEM_BIND _IOW('W', 0x40, __s32)
#define WSMEM_READ _IOW('W', 0x41, struct wsmem_batch)
#define WSMEM_WRITE _IOW('W', 0x42, struct wsmem_batch)
