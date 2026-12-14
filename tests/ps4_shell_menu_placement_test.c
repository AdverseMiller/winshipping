#include "platform/ps4/display/shell/ShellMenuPlacement.h"

#include <assert.h>

int main(void) {
    float x = -1.0f;
    float y = -1.0f;
    assert(shell_menu_placement_for_root(1920.0f, 1080.0f, &x, &y));
    assert(x == 0.0f && y == 0.0f);
    assert(shell_menu_placement_for_root(3840.0f, 2160.0f, &x, &y));
    assert(x == 960.0f && y == 540.0f);
    assert(!shell_menu_placement_for_root(0.0f, 0.0f, &x, &y));
    assert(!shell_menu_placement_for_root(1280.0f, 720.0f, &x, &y));
    assert(!shell_menu_placement_for_root(1280.0f, 720.0f, 0, &y));
    return 0;
}
