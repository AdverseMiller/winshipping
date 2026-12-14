#include "../src/platform/ps4/display/shell/MenuTileBuffers.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static size_t allocationCalls;
static size_t releaseCalls;
static size_t failAtAllocation;

void *__real_malloc(size_t size);
void __real_free(void *memory);

void *__wrap_malloc(size_t size) {
    ++allocationCalls;
    if (allocationCalls == failAtAllocation) return NULL;
    return __real_malloc(size);
}

void __wrap_free(void *memory) {
    if (memory) ++releaseCalls;
    __real_free(memory);
}

int main(void) {
    ShellMenuTileBuffers buffers = {0};
    assert(shell_menu_tile_buffers_changed(&buffers) < 0);
    assert(!shell_menu_tile_buffers_init(NULL, 32));
    assert(!shell_menu_tile_buffers_init(&buffers, 0));
    failAtAllocation = allocationCalls + 2;
    assert(!shell_menu_tile_buffers_init(&buffers, 32));
    assert(!buffers.upload && !buffers.lastSuccessful && !buffers.size);
    assert(releaseCalls == 1);
    failAtAllocation = 0;
    assert(shell_menu_tile_buffers_init(&buffers, 32));
    assert(!shell_menu_tile_buffers_init(&buffers, 32));
    assert(buffers.size == 32 && !buffers.hasSuccessful);
    memset(buffers.upload, 0x42, buffers.size);
    const size_t allocationBaseline = allocationCalls;
    assert(shell_menu_tile_buffers_changed(&buffers));
    shell_menu_tile_buffers_commit(&buffers);
    assert(!shell_menu_tile_buffers_changed(&buffers));
    buffers.upload[7] = 0x99;
    assert(shell_menu_tile_buffers_changed(&buffers));
    assert(buffers.lastSuccessful[7] == 0x42);
    assert(shell_menu_tile_buffers_changed(&buffers));
    shell_menu_tile_buffers_commit(&buffers);
    assert(buffers.lastSuccessful[7] == 0x99);
    assert(!shell_menu_tile_buffers_changed(&buffers));
    assert(allocationCalls == allocationBaseline);
    shell_menu_tile_buffers_release(&buffers);
    assert(!buffers.upload && !buffers.lastSuccessful && !buffers.size && !buffers.hasSuccessful);
    assert(releaseCalls == 3);
    shell_menu_tile_buffers_release(&buffers);
    assert(releaseCalls == 3);
    puts("ps4 ShellUI menu tile buffers: ok");
    return 0;
}
