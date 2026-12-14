#ifndef WINSHIPPING_PS4_SHELL_MENU_TILE_BUFFERS_H
#define WINSHIPPING_PS4_SHELL_MENU_TILE_BUFFERS_H

#include <stddef.h>
#include <stdint.h>

typedef struct ShellMenuTileBuffers {
    uint8_t *upload;
    uint8_t *lastSuccessful;
    size_t size;
    int hasSuccessful;
} ShellMenuTileBuffers;

int shell_menu_tile_buffers_init(ShellMenuTileBuffers *buffers, size_t size);
void shell_menu_tile_buffers_release(ShellMenuTileBuffers *buffers);
int shell_menu_tile_buffers_changed(const ShellMenuTileBuffers *buffers);
void shell_menu_tile_buffers_commit(ShellMenuTileBuffers *buffers);

#endif
