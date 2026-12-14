#include <stddef.h>
#include <stdint.h>
#include <orbis/GnmDriver.h>
#include <orbis/Pad.h>
#include <orbis/VideoOut.h>

const char *g_pluginName = "winshipping_display_link_probe";
const char *g_pluginDesc = "PS4 rendering and controller import probe";
const char *g_pluginAuth = "Winshipping";
uint32_t g_pluginVersion = 0x00000100;

int module_start(size_t args, const void *argp) {
    (void)args;
    (void)argp;
    return 0;
}

int module_stop(size_t args, const void *argp) {
    (void)args;
    (void)argp;
    return 0;
}

int winshipping_import_probe(int videoHandle, int padHandle, OrbisPadData *pad) {
    if (scePadReadState(padHandle, pad) < 0) return -1;
    if (sceGnmSubmitAndFlipCommandBuffers(0, NULL, NULL, NULL, NULL, (uint32_t)videoHandle, 0, 0, 0) < 0) return -1;
    return sceVideoOutSubmitFlip(videoHandle, 0, 0, 0);
}
