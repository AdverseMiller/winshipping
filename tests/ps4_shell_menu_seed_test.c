#define _POSIX_C_SOURCE 200809L

#include "../src/platform/ps4/display/shell/MenuSeedPng.h"

#include <assert.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char realPath[PATH_MAX];

static const char *translate_path(const char *path) {
    assert(strcmp(path, "/Temp/wsui-menu-seed-1920x1080.png") == 0);
    return realPath;
}

int32_t sceKernelOpen(const char *path, int32_t flags, mode_t mode) {
    return open(translate_path(path), flags, mode);
}

size_t sceKernelRead(int32_t descriptor, void *buffer, size_t length) {
    return (size_t)read(descriptor, buffer, length);
}

size_t sceKernelWrite(int32_t descriptor, const void *buffer, size_t length) {
    return (size_t)write(descriptor, buffer, length);
}

int32_t sceKernelFsync(int32_t descriptor) {
    return fsync(descriptor);
}

int32_t sceKernelClose(int32_t descriptor) {
    return close(descriptor);
}

int32_t sceKernelUnlink(const char *path) {
    return unlink(translate_path(path));
}

int main(void) {
    char directory[] = "/tmp/winshipping-menu-seed-XXXXXX";
    assert(mkdtemp(directory));
    assert(snprintf(realPath, sizeof(realPath), "%s/seed.png", directory) > 0);
    assert(shell_menu_seed_ensure("/Temp/wsui-menu-seed-1920x1080.png") == 0);
    assert(shell_menu_seed_ensure("/Temp/wsui-menu-seed-1920x1080.png") == 0);
    struct stat metadata;
    assert(stat(realPath, &metadata) == 0);
    assert(metadata.st_size == 8130);
    assert((metadata.st_mode & 0777) == 0600);
    int descriptor = open(realPath, O_RDWR);
    assert(descriptor >= 0);
    uint8_t dimensions[8];
    const uint8_t expectedDimensions[8] = {0, 0, 7, 128, 0, 0, 4, 56};
    assert(pread(descriptor, dimensions, sizeof(dimensions), 16) == (ssize_t)sizeof(dimensions));
    assert(memcmp(dimensions, expectedDimensions, sizeof(dimensions)) == 0);
    const uint8_t damaged = 0;
    assert(pwrite(descriptor, &damaged, 1, 0) == 1);
    assert(close(descriptor) == 0);
    assert(shell_menu_seed_ensure("/Temp/wsui-menu-seed-1920x1080.png") != 0);
    descriptor = open(realPath, O_RDONLY);
    assert(descriptor >= 0);
    uint8_t firstByte = 0;
    assert(read(descriptor, &firstByte, 1) == 1 && firstByte == damaged);
    assert(close(descriptor) == 0);
    assert(unlink(realPath) == 0);
    assert(shell_menu_seed_ensure("/Temp/wsui-menu-seed-1920x1080.png") == 0);
    assert(shell_menu_seed_ensure("/tmp/seed.png") != 0);
    assert(shell_menu_seed_ensure("/Temp/../seed.png") != 0);
    assert(unlink(realPath) == 0);
    assert(rmdir(directory) == 0);
    puts("ps4 ShellUI menu seed: ok");
}
