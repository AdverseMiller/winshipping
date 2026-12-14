#pragma once

#include <stdint.h>

typedef struct ShellTextureDiagStats {
    uint64_t magic;
    uint64_t firstUploadMicroseconds;
    uint64_t lastUploadMicroseconds;
    uint64_t maxUploadMicroseconds;
    uint32_t state;
    uint32_t updates;
    uint32_t uploadFailures;
    uint32_t textureMemoryBytes;
    int32_t lastResult;
    uint32_t cleanupPending;
} ShellTextureDiagStats;

extern ShellTextureDiagStats g_shellTextureDiagStats;

__attribute__((visibility("hidden"))) int shell_texture_diag_update_on_ui_thread(uint64_t nowMicroseconds);
__attribute__((visibility("hidden"))) int shell_texture_diag_hide_on_ui_thread(void);
__attribute__((visibility("hidden"))) int shell_texture_diag_is_active(void);
__attribute__((visibility("hidden"))) int shell_texture_diag_is_done(void);
