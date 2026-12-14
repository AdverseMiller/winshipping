#include "EntryDetour.h"
#include "MacConfig.h"
#include "MacGate.h"
#include "MacTitleGuard.h"

#include <GoldHEN.h>

#include <orbis/libkernel.h>

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#define MAC_PUBLIC __attribute__((visibility("default")))

typedef int32_t (*GetMacFn)(void *, int32_t);

typedef struct WinshippingMacStats {
    uint32_t abiVersion;
    uint32_t phase;
    int32_t lastError;
    int32_t observedProtection;
    uint64_t calls;
    uint64_t replacements;
    uint64_t eosDiscoveries;
    uintptr_t ebootBase;
    uintptr_t eosBase;
    uintptr_t getter;
} WinshippingMacStats;

MAC_PUBLIC const char *g_pluginName = "winshipping_mac_title_hook";
MAC_PUBLIC const char *g_pluginDesc = "target-scoped libSceNet MAC result hook";
MAC_PUBLIC const char *g_pluginAuth = "Winshipping";
MAC_PUBLIC uint32_t g_pluginVersion = 0x00000100u;
MAC_PUBLIC WinshippingMacStats g_winshippingMacStats;

static WinshippingMacEntryDetour g_detour;
static WinshippingMacGate g_gate;

static int secure_random_bytes(void *context, uint8_t *buffer, size_t length) {
    (void)context;
    if (!buffer || !length) return -1;
    const int descriptor = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (descriptor < 0) return -1;
    size_t used = 0;
    while (used < length) {
        const ssize_t count = read(descriptor, buffer + used, length - used);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) { close(descriptor); return -1; }
        used += (size_t)count;
    }
    return close(descriptor);
}

static __attribute__((noinline, force_align_arg_pointer)) int32_t mac_getter_hook(void *output, int32_t length) {
    const uintptr_t returnAddress = (uintptr_t)__builtin_return_address(0);
    __atomic_add_fetch(&g_winshippingMacStats.calls, 1u, __ATOMIC_RELAXED);
    if (!__atomic_load_n(&g_gate.eosBase, __ATOMIC_ACQUIRE)) {
        const uintptr_t eosBase = winshipping_mac_eos_base_from_return(returnAddress);
        if (eosBase) {
            uintptr_t expected = 0;
            if (__atomic_compare_exchange_n(&g_gate.eosBase, &expected, eosBase, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
                __atomic_store_n(&g_winshippingMacStats.eosBase, eosBase, __ATOMIC_RELEASE);
                __atomic_add_fetch(&g_winshippingMacStats.eosDiscoveries, 1u, __ATOMIC_RELAXED);
            }
        }
    }
    const GetMacFn original = (GetMacFn)g_detour.trampoline;
    if (!original) return (int32_t)0x80020016u;
    const int32_t status = original(output, length);
    if (winshipping_mac_gate_apply(&g_gate, returnAddress, status, output, length)) __atomic_add_fetch(&g_winshippingMacStats.replacements, 1u, __ATOMIC_RELAXED);
    return status;
}

MAC_PUBLIC __attribute__((force_align_arg_pointer)) int plugin_load(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    g_winshippingMacStats.abiVersion = 1u;
    g_winshippingMacStats.phase = 1u;
    WinshippingMacTitle title;
    const int identified = winshipping_mac_title_identify(&title);
    if (identified != 0) { g_winshippingMacStats.lastError = identified; g_winshippingMacStats.phase = 4u; return 0; }
    WinshippingMacAddress address;
    if (winshipping_mac_config_load_or_create(WINSHIPPING_PS4_MAC_CONFIG_PATH, &address, secure_random_bytes, NULL) != 0) { g_winshippingMacStats.lastError = -20; g_winshippingMacStats.phase = 4u; return 0; }
    g_gate.ebootBase = title.ebootBase;
    memcpy(g_gate.replacement, address.bytes, sizeof(g_gate.replacement));
    g_gate.enabled = 1u;
    g_winshippingMacStats.ebootBase = title.ebootBase;
    g_winshippingMacStats.getter = title.getter;
    const int prepared = winshipping_mac_entry_detour_prepare(&g_detour, title.getter, (uintptr_t)mac_getter_hook);
    if (prepared != 0) { g_winshippingMacStats.lastError = prepared; g_winshippingMacStats.phase = 4u; return 0; }
    g_winshippingMacStats.phase = 2u;
    const int installed = winshipping_mac_entry_detour_install(&g_detour);
    g_winshippingMacStats.observedProtection = g_detour.observedProtection;
    if (installed != 0) { __atomic_store_n(&g_gate.enabled, 0u, __ATOMIC_RELEASE); g_winshippingMacStats.lastError = installed; g_winshippingMacStats.phase = 4u; return 0; }
    g_winshippingMacStats.phase = 3u;
    return 0;
}

MAC_PUBLIC int plugin_unload(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    return g_detour.installed ? -1 : 0;
}

int module_start(size_t argc, const void *argv) {
    (void)argc;
    (void)argv;
    return 0;
}

int module_stop(size_t argc, const void *argv) {
    (void)argc;
    (void)argv;
    return g_detour.installed ? -1 : 0;
}
