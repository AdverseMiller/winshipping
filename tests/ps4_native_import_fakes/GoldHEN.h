#pragma once

#include <cstdint>

extern "C" {

struct proc_info {
    int pid;
    char name[40];
    char path[64];
    char titleid[16];
    char contentid[64];
    char version[6];
    std::uint64_t base_address;
} __attribute__((packed));

struct proc_rw {
    std::uint64_t address;
    void* data;
    std::uint64_t length;
    std::uint64_t write_flags;
} __attribute__((packed));

int sys_sdk_proc_info(proc_info*);
int sys_sdk_proc_rw(proc_rw*);

}
