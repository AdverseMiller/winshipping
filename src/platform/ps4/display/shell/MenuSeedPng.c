#include "MenuSeedPng.h"

#include <orbis/libkernel.h>

#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "MenuSeedPngData.inc"
#include "MenuTileSeedPngData.inc"

static int verify_seed(const char *path, const uint8_t *source, size_t length) {
    const int descriptor = sceKernelOpen(path, O_RDONLY, 0);
    if (descriptor < 0) return -1;
    uint8_t buffer[256];
    size_t offset = 0;
    int result = 0;
    while (offset < length) {
        const size_t wanted = length - offset < sizeof(buffer) ? length - offset : sizeof(buffer);
        const size_t count = sceKernelRead(descriptor, buffer, wanted);
        if (!count || count > wanted || memcmp(buffer, source + offset, count) != 0) {
            result = -2;
            break;
        }
        offset += count;
    }
    if (result == 0 && sceKernelRead(descriptor, buffer, 1) != 0) result = -2;
    if (sceKernelClose(descriptor) != 0) result = -3;
    return result;
}

static int ensure_seed(const char *path, const uint8_t *source, size_t length) {
    if (!path || strncmp(path, "/Temp/", 6) != 0 || strstr(path, "..")) return -1;
    const int descriptor = sceKernelOpen(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (descriptor < 0) return verify_seed(path, source, length);
    size_t offset = 0;
    int result = 0;
    while (offset < length) {
        const size_t count = sceKernelWrite(descriptor, source + offset, length - offset);
        if (!count || count > length - offset) {
            result = -2;
            break;
        }
        offset += count;
    }
    if (result == 0 && sceKernelFsync(descriptor) != 0) result = -3;
    if (sceKernelClose(descriptor) != 0) result = -4;
    if (result != 0) {
        sceKernelUnlink(path);
        return result;
    }
    return verify_seed(path, source, length);
}

int shell_menu_seed_ensure(const char *path) { return ensure_seed(path, menuSeedPng, sizeof(menuSeedPng)); }
int shell_menu_tile_seed_ensure(const char *path) { return ensure_seed(path, menuTileSeedPng, sizeof(menuTileSeedPng)); }
