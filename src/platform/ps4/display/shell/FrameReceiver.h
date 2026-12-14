#pragma once

#ifdef __cplusplus
extern "C" {
#endif

__attribute__((visibility("hidden"))) int shell_receiver_is_active(void);
__attribute__((visibility("hidden"))) int shell_receiver_update_on_ui_thread(void);
int shell_probe_receiver_start(void);
int shell_probe_receiver_stop(void);

#ifdef __cplusplus
}
#endif
