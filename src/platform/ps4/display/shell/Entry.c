#include "ShellWidget.h"
#include "ShellTarget.h"
#include "PuiBitmap.h"
#if !WINSHIPPING_SHELL_MENU_MODE && !WINSHIPPING_SHELL_TEXTURE_DIAG
#include "FrameReceiver.h"
#endif
#if WINSHIPPING_SHELL_TEXTURE_DIAG
#include "diag/RetainedTextureProbe.h"
#endif
#include "ShellSingleton.h"
#include "ShellUpdateHook.h"
#include "ShellLog.h"
#include "ShellMenuBridge.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>

#ifndef WINSHIPPING_SHELL_AUTO_TEST
#define WINSHIPPING_SHELL_AUTO_TEST 0
#endif
#ifndef WINSHIPPING_SHELL_AUTO_RECEIVER
#define WINSHIPPING_SHELL_AUTO_RECEIVER 0
#endif
#ifndef WINSHIPPING_SHELL_MENU_MODE
#define WINSHIPPING_SHELL_MENU_MODE 0
#endif
#ifndef WINSHIPPING_SHELL_TEXTURE_DIAG
#define WINSHIPPING_SHELL_TEXTURE_DIAG 0
#endif

#if WINSHIPPING_SHELL_AUTO_TEST != 0 && WINSHIPPING_SHELL_AUTO_TEST != 1
#error WINSHIPPING_SHELL_AUTO_TEST must be 0 or 1
#endif
#if WINSHIPPING_SHELL_AUTO_RECEIVER != 0 && WINSHIPPING_SHELL_AUTO_RECEIVER != 1
#error WINSHIPPING_SHELL_AUTO_RECEIVER must be 0 or 1
#endif
#if WINSHIPPING_SHELL_AUTO_RECEIVER && !WINSHIPPING_SHELL_AUTO_TEST
#error WINSHIPPING_SHELL_AUTO_RECEIVER requires WINSHIPPING_SHELL_AUTO_TEST
#endif
#if WINSHIPPING_SHELL_MENU_MODE && (!WINSHIPPING_SHELL_AUTO_TEST || WINSHIPPING_SHELL_AUTO_RECEIVER)
#error WINSHIPPING_SHELL_MENU_MODE requires automatic update install and no raster receiver
#endif
#if WINSHIPPING_SHELL_TEXTURE_DIAG && (!WINSHIPPING_SHELL_AUTO_TEST || WINSHIPPING_SHELL_AUTO_RECEIVER || WINSHIPPING_SHELL_MENU_MODE)
#error WINSHIPPING_SHELL_TEXTURE_DIAG requires automatic update install and no menu or raster receiver
#endif

#if WINSHIPPING_SHELL_TEXTURE_DIAG
const char *g_pluginName = "winshipping_shell_texture_diag";
const char *g_pluginDesc = "Bounded retained ShellUI texture diagnostic";
#elif WINSHIPPING_SHELL_MENU_MODE
const char *g_pluginName = "winshipping_shellui_menu";
const char *g_pluginDesc = "Independent disconnected Winshipping menu";
#else
const char *g_pluginName = "winshipping_shellui_probe";
const char *g_pluginDesc = "Manual PUI raster receiver probe";
#endif
const char *g_pluginAuth = "Winshipping";
uint32_t g_pluginVersion = 0x00000100;
__attribute__((visibility("default"))) int32_t g_shellUpdateWorkerResult = -9999;

static int moduleReady;

#if WINSHIPPING_SHELL_AUTO_TEST
static atomic_int updateWorkerState;
static OrbisPthread updateWorker;

static __attribute__((force_align_arg_pointer)) void *update_worker(void *unused) {
    (void)unused;
    __atomic_store_n(&g_shellUpdateWorkerResult, -9998, __ATOMIC_RELEASE);
    sceKernelUsleep(1000000);
    int result = shell_probe_auto_install_update_chain();
    __atomic_store_n(&g_shellUpdateWorkerResult, result, __ATOMIC_RELEASE);
    shell_log_number("winshipping ShellUI update: delayed install result=", result);
#if WINSHIPPING_SHELL_MENU_MODE
    if (result == 0) {
        const int menuResult = shell_menu_bridge_start();
        if (menuResult != 0) {
            result = menuResult - 200;
            __atomic_store_n(&g_shellUpdateWorkerResult, result, __ATOMIC_RELEASE);
        }
        shell_log_number("winshipping ShellUI menu: bridge start result=", menuResult);
    }
#endif
#if WINSHIPPING_SHELL_TEXTURE_DIAG
    if (result == 0) {
        int finished = 0;
        for (int attempt = 0; attempt < 1500; ++attempt) {
            if (shell_texture_diag_is_done()) { finished = 1; break; }
            sceKernelUsleep(20000);
        }
        if (!finished && shell_texture_diag_is_active()) {
            shell_probe_request_bitmap_hide();
            for (int attempt = 0; attempt < 100; ++attempt) {
                if (!shell_texture_diag_is_active()) break;
                sceKernelUsleep(20000);
            }
        }
        if (shell_texture_diag_is_active()) result = -251;
        else {
            const int restore = shell_probe_remove_update_chain();
            result = restore == 0 ? finished ? 0 : -250 : restore - 260;
            shell_log_number("winshipping texture diag: hook restore result=", restore);
        }
        __atomic_store_n(&g_shellUpdateWorkerResult, result, __ATOMIC_RELEASE);
    }
#endif
#if WINSHIPPING_SHELL_AUTO_RECEIVER
    if (result == 0) {
        for (int attempt = 0; attempt < 500; ++attempt) {
            if (shell_update_hook_has_ui_thread_proof() && __atomic_load_n(&g_shellUpdateHookStats.firstImageAttempted, __ATOMIC_ACQUIRE) && __atomic_load_n(&g_shellUpdateHookStats.lastBitmapResult, __ATOMIC_ACQUIRE) == 0) {
                const int receiverResult = shell_probe_receiver_start();
                __atomic_store_n(&g_shellUpdateHookStats.receiverStartResult, receiverResult, __ATOMIC_RELEASE);
                shell_log_number("winshipping ShellUI update: delayed receiver result=", receiverResult);
                break;
            }
            sceKernelUsleep(10000);
        }
    }
#endif
    atomic_store(&updateWorkerState, 2);
    return NULL;
}

static int update_worker_can_unload(void) {
    const int state = atomic_load(&updateWorkerState);
    if (state == 1) return 0;
    if (state == 2) {
        if (scePthreadJoin(updateWorker, NULL) != 0) return 0;
        atomic_store(&updateWorkerState, 3);
    }
    return 1;
}
#endif

static int shell_probe_unload_status(void) {
    if (!shell_target_is_shellui()) return -1;
#if WINSHIPPING_SHELL_AUTO_TEST
    if (!update_worker_can_unload()) return -2;
#endif
#if WINSHIPPING_SHELL_MENU_MODE || WINSHIPPING_SHELL_TEXTURE_DIAG
    if (!shell_update_hook_is_quiescent()) return -2;
#else
    if (shell_update_hook_is_active()) return -2;
#endif
#if !WINSHIPPING_SHELL_MENU_MODE && !WINSHIPPING_SHELL_TEXTURE_DIAG
    if (shell_receiver_is_active()) return -2;
#endif
    if (shell_widget_has_handles() || shell_bitmap_is_active()) return -2;
#if WINSHIPPING_SHELL_TEXTURE_DIAG
    if (shell_texture_diag_is_active()) return -2;
#endif
    return 0;
}

#if !WINSHIPPING_SHELL_TEXTURE_DIAG
int shell_probe_identity(void) { return 0; }
#endif
#if WINSHIPPING_SHELL_TEXTURE_DIAG
int shell_texture_diag_identity(void) { return 0; }
#endif
#if WINSHIPPING_SHELL_MENU_MODE
int shell_menu_identity(void) { return 0; }
#endif

__attribute__((force_align_arg_pointer)) int module_start(size_t args, const void *argp) {
    (void)args;
    (void)argp;
    moduleReady = 0;
    __atomic_store_n(&g_shellUpdateWorkerResult, -9999, __ATOMIC_RELEASE);
    if (!shell_target_is_shellui()) {
        __atomic_store_n(&g_shellUpdateWorkerResult, -1001, __ATOMIC_RELEASE);
        sceKernelDebugOutText(0, "winshipping ShellUI widget probe: module_start rejected identity\n");
        return -1;
    }
    if (!shell_probe_is_unique_instance()) {
        __atomic_store_n(&g_shellUpdateWorkerResult, -1002, __ATOMIC_RELEASE);
        sceKernelDebugOutText(0, "winshipping ShellUI widget probe: module_start rejected duplicate or unverifiable module list\n");
        return -2;
    }
    moduleReady = 1;
#if WINSHIPPING_SHELL_AUTO_TEST
    atomic_store(&updateWorkerState, 1);
    if (scePthreadCreate(&updateWorker, NULL, update_worker, NULL, "winship_shell_update") != 0) {
        atomic_store(&updateWorkerState, 0);
        __atomic_store_n(&g_shellUpdateWorkerResult, -1003, __ATOMIC_RELEASE);
        moduleReady = 0;
        return -3;
    }
#endif
#if WINSHIPPING_SHELL_TEXTURE_DIAG
    sceKernelDebugOutText(0, "winshipping ShellUI texture diagnostic: bounded test scheduled\n");
#elif WINSHIPPING_SHELL_MENU_MODE
    sceKernelDebugOutText(0, "winshipping ShellUI menu: disconnected menu startup scheduled\n");
#else
    sceKernelDebugOutText(0, "winshipping ShellUI widget probe: manual diagnostics and receiver controls ready; neither started\n");
#endif
    return 0;
}

__attribute__((force_align_arg_pointer)) int plugin_load(int argc, char *argv[]) {
    (void)argc;
    (void)argv;
    if (!moduleReady || !shell_target_is_shellui() || !shell_probe_is_unique_instance()) return -1;
    return 0;
}

__attribute__((force_align_arg_pointer)) int plugin_unload(int argc, char *argv[]) {
    (void)argc;
    (void)argv;
    const int status = shell_probe_unload_status();
#if WINSHIPPING_SHELL_MENU_MODE
    if (status == 0) {
        shell_menu_bridge_stop();
        shell_menu_bridge_release();
    }
#endif
    return status;
}

__attribute__((force_align_arg_pointer)) int module_stop(size_t args, const void *argp) {
    (void)args;
    (void)argp;
    const int unloadStatus = shell_probe_unload_status();
    if (unloadStatus == -1) {
        sceKernelDebugOutText(0, "winshipping ShellUI widget probe: module_stop rejected identity\n");
        return -1;
    }
    if (unloadStatus != 0) {
        sceKernelDebugOutText(0, "winshipping ShellUI widget probe: module_stop refused active resources\n");
        return -2;
    }
#if WINSHIPPING_SHELL_MENU_MODE
    shell_menu_bridge_stop();
    shell_menu_bridge_release();
#endif
    moduleReady = 0;
    sceKernelDebugOutText(0, "winshipping ShellUI widget probe: stopped\n");
    return 0;
}

int shell_probe_show_on_ui_thread(void) {
    if (!shell_target_is_shellui()) return -1;
    if (!shell_update_hook_is_ui_thread()) return -2;
    return shell_widget_show();
}

void shell_probe_hide_on_ui_thread(void) {
    if (!shell_target_is_shellui()) return;
    shell_widget_hide();
}
