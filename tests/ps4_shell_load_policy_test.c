#include "platform/ps4/display/shell/load/ShellLoadPolicy.h"

#include <assert.h>
#include <string.h>

int main(void) {
    ShellLoadSourceInfo source = {.pid = 45};
    memcpy(source.name, "ScePartyDaemon", sizeof("ScePartyDaemon"));
    memcpy(source.titleId, "NPXS21002", sizeof("NPXS21002"));
    assert(shell_load_source_matches(&source, 45));
    assert(!shell_load_source_matches(&source, 44));
    source.name[0] = 'X';
    assert(!shell_load_source_matches(&source, 45));
    source.name[0] = 'S';

    ShellLoadProcessEntry entries[3] = {{.pid = 45}, {.pid = 89}, {.pid = 73}};
    memcpy(entries[0].name, "ScePartyDaemon", sizeof("ScePartyDaemon"));
    memcpy(entries[1].name, "SceShellUI", sizeof("SceShellUI"));
    memcpy(entries[2].name, "eboot.bin", sizeof("eboot.bin"));
    assert(shell_load_find_unique_target(entries, 3) == 89);
    assert(shell_load_unique_target(entries, 3, 89));
    assert(!shell_load_unique_target(entries, 3, 90));
    entries[2] = entries[1];
    assert(shell_load_find_unique_target(entries, 3) == 0);
    assert(!shell_load_unique_target(entries, 3, 89));
    entries[2].pid = 90;
    assert(!shell_load_unique_target(entries, 3, 89));

    ShellLoadTargetInfo target = {.pid = 89};
    memcpy(target.name, "SceShellUI", sizeof("SceShellUI"));
    memcpy(target.titleId, "NPXS20001", sizeof("NPXS20001"));
    assert(shell_load_target_matches(&target, 89));
    target.titleId[4] = 'X';
    assert(!shell_load_target_matches(&target, 89));

    assert(shell_load_result_valid(0, 0, 1));
    assert(!shell_load_result_valid(0, 1, 1));
    assert(!shell_load_result_valid(-1, 0, 1));
    assert(!shell_load_result_valid(0, 0, 0));
    assert(!shell_load_result_valid(0, 0, UINT64_C(0xffffffff80020064)));
    assert(shell_unload_result_valid(0, 0, 0));
    assert(!shell_unload_result_valid(0, 1, 0));
    assert(!shell_unload_result_valid(-1, 0, 0));
    assert(!shell_unload_result_valid(0, 0, 1));
    return 0;
}
