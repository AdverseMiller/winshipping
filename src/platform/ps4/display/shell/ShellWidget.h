#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MonoDomain MonoDomain;
typedef struct MonoImage MonoImage;
typedef struct MonoObject MonoObject;

__attribute__((visibility("hidden"))) uint32_t shell_widget_find_game_root_handle(MonoDomain *domain, MonoImage **puiImage);
__attribute__((visibility("hidden"))) int shell_widget_show(void);
__attribute__((visibility("hidden"))) void shell_widget_hide(void);
__attribute__((visibility("hidden"))) int shell_widget_has_handles(void);
int shell_probe_show_on_ui_thread(void);
void shell_probe_hide_on_ui_thread(void);

#ifdef __cplusplus
}
#endif
