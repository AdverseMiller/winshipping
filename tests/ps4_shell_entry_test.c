#include <assert.h>
#include <stddef.h>
#include <stdint.h>

int module_start(size_t args, const void *argp);
int module_stop(size_t args, const void *argp);
int plugin_load(int argc, char *argv[]);
int plugin_unload(int argc, char *argv[]);

static int targetValid = 1;
static int uniqueInstance = 1;
static int activeHook;
static int activeReceiver;
static int activeWidget;
static int activeBitmap;
static int showCalls;
static int hideCalls;

int32_t sceKernelDebugOutText(int32_t channel, const char *text, ...) {
    (void)channel;
    (void)text;
    return 0;
}

int shell_target_is_shellui(void) { return targetValid; }
int shell_probe_is_unique_instance(void) { return uniqueInstance; }
int shell_update_hook_is_active(void) { return activeHook; }
int shell_update_hook_is_ui_thread(void) { return 0; }
int shell_receiver_is_active(void) { return activeReceiver; }
int shell_widget_has_handles(void) { return activeWidget; }
int shell_bitmap_is_active(void) { return activeBitmap; }
int shell_widget_show(void) { ++showCalls; return 0; }
void shell_widget_hide(void) { ++hideCalls; }

int main(void) {
    assert(plugin_load(0, NULL) == -1);
    targetValid = 0;
    assert(module_start(0, NULL) == -1);
    assert(plugin_load(0, NULL) == -1);
    targetValid = 1;
    uniqueInstance = 0;
    assert(module_start(0, NULL) == -2);
    assert(plugin_load(0, NULL) == -1);
    uniqueInstance = 1;
    assert(module_start(0, NULL) == 0);
    assert(plugin_load(0, NULL) == 0);
    targetValid = 0;
    assert(plugin_unload(0, NULL) == -1);
    assert(module_stop(0, NULL) == -1);
    targetValid = 1;
    activeHook = 1;
    assert(plugin_unload(0, NULL) == -2);
    assert(module_stop(0, NULL) == -2);
    activeHook = 0;
    activeReceiver = 1;
    assert(plugin_unload(0, NULL) == -2);
    activeReceiver = 0;
    activeWidget = 1;
    assert(plugin_unload(0, NULL) == -2);
    activeWidget = 0;
    activeBitmap = 1;
    assert(plugin_unload(0, NULL) == -2);
    activeBitmap = 0;
    assert(plugin_unload(0, NULL) == 0);
    assert(module_stop(0, NULL) == 0);
    assert(plugin_load(0, NULL) == -1);
    assert(showCalls == 0 && hideCalls == 0);
    return 0;
}
