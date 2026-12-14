#define WINSHIPPING_SHELL_AUTO_TEST 1
#define WINSHIPPING_SHELL_AUTO_RECEIVER 0

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "../src/platform/ps4/display/shell/Entry.c"

static int targetValid = 1;
static int uniqueInstance = 1;
static int activeHook;
static int installResult = -7;
static int joinCalls;
static int sleepCalls;
static void *(*workerEntry)(void *);

int shell_target_is_shellui(void) { return targetValid; }
int shell_probe_is_unique_instance(void) { return uniqueInstance; }
int shell_update_hook_is_active(void) { return activeHook; }
int shell_update_hook_is_ui_thread(void) { return 0; }
int shell_probe_auto_install_update_chain(void) { if (installResult == 0) activeHook = 1; return installResult; }
int shell_receiver_is_active(void) { return 0; }
int shell_widget_has_handles(void) { return 0; }
int shell_bitmap_is_active(void) { return 0; }
int shell_widget_show(void) { return 0; }
void shell_widget_hide(void) {}
void shell_log_number(const char *prefix, int result) { assert(prefix && result == installResult); }
int32_t sceKernelDebugOutText(int32_t channel, const char *text, ...) { assert(channel == 0 && text); return 0; }
int32_t sceKernelUsleep(unsigned int microseconds) { assert(microseconds == 1000000); ++sleepCalls; return 0; }
int32_t scePthreadCreate(OrbisPthread *thread, const OrbisPthreadAttr *attributes, void *(*entry)(void *), void *argument, const char *name) { assert(thread && !attributes && entry && !argument && name); *thread = (void *)1; workerEntry = entry; return 0; }
int32_t scePthreadJoin(OrbisPthread thread, void **result) { assert(thread == (void *)1 && !result); ++joinCalls; return 0; }

int main(void) {
    assert(module_start(0, NULL) == 0);
    assert(plugin_load(0, NULL) == 0);
    assert(plugin_unload(0, NULL) == -2);
    assert(module_stop(0, NULL) == -2);
    assert(workerEntry);
    workerEntry(NULL);
    assert(sleepCalls == 1);
    assert(plugin_unload(0, NULL) == 0);
    assert(joinCalls == 1);
    assert(module_stop(0, NULL) == 0);

    installResult = 0;
    assert(module_start(0, NULL) == 0);
    workerEntry(NULL);
    assert(plugin_unload(0, NULL) == -2);
    assert(module_stop(0, NULL) == -2);
    assert(joinCalls == 2);
    return 0;
}
