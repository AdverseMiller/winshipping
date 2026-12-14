#pragma once

#ifdef __cplusplus
extern "C" {
#endif

__attribute__((visibility("hidden"))) int shell_dispatch_is_pending(void);
__attribute__((visibility("hidden"))) int shell_dispatch_ui_thread_confirmed(void);
typedef void (*ShellDispatchCallback)(int onMainThread);
__attribute__((visibility("hidden"))) int shell_dispatch_callback_pending(ShellDispatchCallback callback);
__attribute__((visibility("hidden"))) int shell_dispatch_enqueue(ShellDispatchCallback callback, int requireConfirmed);
int shell_probe_enqueue_log(void);
int shell_probe_enqueue_bitmap(void);
int shell_probe_enqueue_hide_bitmap(void);

#ifdef __cplusplus
}
#endif
