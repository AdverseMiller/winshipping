#include "platform/ps4/display/shell/ShellUpdateChain.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static _Alignas(64) uint8_t entryBytes[128];

static void make_jump(uintptr_t entry, uintptr_t target) {
    static const uint8_t templateBytes[SHELL_UPDATE_CHAIN_BYTES] = {0xff, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x90, 0x90};
    memcpy((void *)entry, templateBytes, sizeof(templateBytes));
    memcpy((void *)(entry + SHELL_UPDATE_CHAIN_TARGET_OFFSET), &target, sizeof(target));
}

int main(void) {
    const uintptr_t entry = (uintptr_t)entryBytes;
    const uintptr_t goldhen = UINT64_C(0x9a000f160);
    const uintptr_t ours = UINT64_C(0x8a0001230);
    uintptr_t observed = 0;
    make_jump(entry, goldhen);
    uintptr_t decoded = 0;
    assert(shell_update_chain_decode_target(entryBytes, entry, &decoded) && decoded == goldhen);
    assert(!shell_update_chain_decode_target(entryBytes, entry, NULL));
    assert(shell_update_chain_validate(entryBytes, entry, goldhen));
    assert(!shell_update_chain_validate(entryBytes, entry, ours));
    assert(shell_update_chain_swap(entry, goldhen, ours, &observed));
    assert(observed == goldhen);
    assert(shell_update_chain_validate(entryBytes, entry, ours));
    assert(!shell_update_chain_swap(entry, goldhen, ours, &observed));
    assert(observed == ours);
    assert(shell_update_chain_swap(entry, ours, goldhen, &observed));
    assert(shell_update_chain_validate(entryBytes, entry, goldhen));
    assert(entryBytes[0] == 0xff && entryBytes[1] == 0x25 && entryBytes[14] == 0x90 && entryBytes[15] == 0x90);

    entryBytes[0] = 0xe9;
    assert(!shell_update_chain_decode_target(entryBytes, entry, &decoded));
    assert(!shell_update_chain_validate(entryBytes, entry, goldhen));
    entryBytes[0] = 0xff;
    entryBytes[15] = 0xcc;
    assert(!shell_update_chain_validate(entryBytes, entry, goldhen));
    entryBytes[15] = 0x90;
    assert(!shell_update_chain_validate(entryBytes, entry, 0));
    assert(!shell_update_chain_validate(entryBytes, entry, entry));
    assert(!shell_update_chain_target_is_atomic(entry + 51));
    assert(!shell_update_chain_swap(entry + 51, goldhen, ours, &observed));
    return 0;
}
