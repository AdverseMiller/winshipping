#include "SeedPng.h"

#include <orbis/libkernel.h>

#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "SeedPngData.inc"

static int verify_seed(void) {
    const int descriptor = sceKernelOpen(SHELL_TEXTURE_DIAG_SEED_PATH, O_RDONLY, 0);
    if (descriptor < 0) return -1;
    uint8_t buffer[256];
    size_t offset = 0;
    int result = 0;
    while (offset < sizeof(textureDiagSeedPng)) {
        const size_t wanted = sizeof(textureDiagSeedPng) - offset < sizeof(buffer) ? sizeof(textureDiagSeedPng) - offset : sizeof(buffer);
        const size_t count = sceKernelRead(descriptor, buffer, wanted);
        if (!count || count > wanted || memcmp(buffer, textureDiagSeedPng + offset, count) != 0) {
            result = -2;
            break;
        }
        offset += count;
    }
    if (result == 0 && sceKernelRead(descriptor, buffer, 1) != 0) result = -2;
    if (sceKernelClose(descriptor) != 0) result = -3;
    return result;
}

int shell_texture_diag_seed_ensure(void) {
    const int descriptor = sceKernelOpen(SHELL_TEXTURE_DIAG_SEED_PATH, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (descriptor < 0) return verify_seed();
    size_t offset = 0;
    int result = 0;
    while (offset < sizeof(textureDiagSeedPng)) {
        const size_t count = sceKernelWrite(descriptor, textureDiagSeedPng + offset, sizeof(textureDiagSeedPng) - offset);
        if (!count || count > sizeof(textureDiagSeedPng) - offset) {
            result = -4;
            break;
        }
        offset += count;
    }
    if (result == 0 && sceKernelFsync(descriptor) != 0) result = -5;
    if (sceKernelClose(descriptor) != 0) result = -6;
    if (result != 0) {
        sceKernelUnlink(SHELL_TEXTURE_DIAG_SEED_PATH);
        return result;
    }
    return verify_seed();
}
