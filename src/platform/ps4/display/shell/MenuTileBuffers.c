#include "MenuTileBuffers.h"

#include <stdlib.h>
#include <string.h>

int shell_menu_tile_buffers_init(ShellMenuTileBuffers *buffers, size_t size) {
    if (!buffers || !size || buffers->upload || buffers->lastSuccessful) return 0;
    uint8_t *upload = malloc(size);
    if (!upload) return 0;
    uint8_t *lastSuccessful = malloc(size);
    if (!lastSuccessful) {
        free(upload);
        return 0;
    }
    buffers->upload = upload;
    buffers->lastSuccessful = lastSuccessful;
    buffers->size = size;
    buffers->hasSuccessful = 0;
    return 1;
}

void shell_menu_tile_buffers_release(ShellMenuTileBuffers *buffers) {
    if (!buffers) return;
    free(buffers->upload);
    free(buffers->lastSuccessful);
    memset(buffers, 0, sizeof(*buffers));
}

int shell_menu_tile_buffers_changed(const ShellMenuTileBuffers *buffers) {
    if (!buffers || !buffers->upload || !buffers->lastSuccessful || !buffers->size) return -1;
    return !buffers->hasSuccessful || memcmp(buffers->upload, buffers->lastSuccessful, buffers->size) != 0;
}

void shell_menu_tile_buffers_commit(ShellMenuTileBuffers *buffers) {
    if (!buffers || !buffers->upload || !buffers->lastSuccessful || !buffers->size) return;
    memcpy(buffers->lastSuccessful, buffers->upload, buffers->size);
    buffers->hasSuccessful = 1;
}
