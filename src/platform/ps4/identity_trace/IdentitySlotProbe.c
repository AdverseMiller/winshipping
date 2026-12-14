#include <stdint.h>

#include <GoldHEN.h>

#include <orbis/libkernel.h>

#include <stdio.h>
#include <string.h>

#define PROBE_PUBLIC __attribute__((visibility("default")))
#define EBOOT_DLSYM_SLOT_RVA 0x10cae010u
#define EOS_DLSYM_SLOT_RVA 0x169f2a8u

PROBE_PUBLIC const char *g_pluginName = "winshipping_identity_slot_probe";
PROBE_PUBLIC const char *g_pluginDesc = "Read-only target Dlsym import-slot validation";
PROBE_PUBLIC const char *g_pluginAuth = "Winshipping";
PROBE_PUBLIC uint32_t g_pluginVersion = 0x00000100;

typedef struct IdentitySlotProbeResult {
    uint32_t version;
    uint32_t moduleCount;
    uint32_t foundEos;
    uint32_t validSlots;
    uint64_t ebootBase;
    uint64_t eosBase;
    uint64_t ebootSlot;
    uint64_t eosSlot;
    uint64_t ebootTarget;
    uint64_t eosTarget;
} IdentitySlotProbeResult;

PROBE_PUBLIC IdentitySlotProbeResult g_identitySlotProbeResult;

static void probe_log(const char *stage, uint64_t value, int32_t status) {
    char line[160];
    const int length = snprintf(line, sizeof(line), "winshipping identity slot probe: %s value=0x%llx status=%d\n", stage, (unsigned long long)value, status);
    if (length > 0 && (size_t)length < sizeof(line)) sceKernelDebugOutText(0, line);
}

static int mapped_protection(uintptr_t address, size_t length, int32_t required) {
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    if (sceKernelQueryMemoryProtection((void *)address, &begin, &end, &protection) < 0) return 0;
    if ((uintptr_t)begin > address || (uintptr_t)end <= address || length > (uintptr_t)end - address) return 0;
    return (protection & required) == required;
}

static int read_slot(uintptr_t address, uint64_t *target) {
    if ((address & 7u) || !mapped_protection(address, sizeof(uint64_t), ORBIS_KERNEL_PROT_CPU_READ)) return 0;
    const uint64_t value = __atomic_load_n((const uint64_t *)address, __ATOMIC_ACQUIRE);
    if (!mapped_protection((uintptr_t)value, 1u, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return 0;
    *target = value;
    return 1;
}

static uintptr_t eos_base(void) {
    OrbisKernelModule handles[256] = {0};
    size_t available = 0;
    if (sceKernelGetModuleList(handles, sizeof(handles), &available) != 0 || available > 256u) return 0;
    g_identitySlotProbeResult.moduleCount = (uint32_t)available;
    for (size_t index = 0; index < available; ++index) {
        OrbisKernelModuleInfo info = {0};
        info.size = sizeof(info);
        if (sceKernelGetModuleInfo(handles[index], &info) != 0) continue;
        info.name[sizeof(info.name) - 1u] = '\0';
        if (!strstr(info.name, "eossdk-ps4-shipping.prx")) continue;
        if (info.segmentCount == 0u || info.segmentCount > 4u || info.segmentInfo[0].prot != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return 0;
        g_identitySlotProbeResult.foundEos = 1u;
        return (uintptr_t)info.segmentInfo[0].address;
    }
    return 0;
}

PROBE_PUBLIC __attribute__((force_align_arg_pointer)) int plugin_load(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    struct proc_info info = {0};
    probe_log("entered", 0, 0);
    if (sys_sdk_proc_info(&info) != 0 || memcmp(info.titleid, "CUSA07022", 9u) != 0 || info.titleid[9] != '\0' || memcmp(info.version, "05.28", 5u) != 0 || info.version[5] != '\0') return 0;
    g_identitySlotProbeResult.version = 1u;
    g_identitySlotProbeResult.ebootBase = info.base_address;
    g_identitySlotProbeResult.ebootSlot = info.base_address + EBOOT_DLSYM_SLOT_RVA;
    probe_log("eboot-base", info.base_address, 0);
    g_identitySlotProbeResult.eosBase = eos_base();
    g_identitySlotProbeResult.eosSlot = g_identitySlotProbeResult.eosBase ? g_identitySlotProbeResult.eosBase + EOS_DLSYM_SLOT_RVA : 0;
    probe_log("module-count", g_identitySlotProbeResult.moduleCount, g_identitySlotProbeResult.foundEos ? 0 : -1);
    const int ebootValid = read_slot((uintptr_t)g_identitySlotProbeResult.ebootSlot, &g_identitySlotProbeResult.ebootTarget);
    const int eosValid = g_identitySlotProbeResult.eosSlot && read_slot((uintptr_t)g_identitySlotProbeResult.eosSlot, &g_identitySlotProbeResult.eosTarget);
    probe_log("eboot-target", g_identitySlotProbeResult.ebootTarget, ebootValid ? 0 : -1);
    probe_log("eos-target", g_identitySlotProbeResult.eosTarget, eosValid ? 0 : -1);
    g_identitySlotProbeResult.validSlots = ebootValid && eosValid && g_identitySlotProbeResult.ebootTarget == g_identitySlotProbeResult.eosTarget;
    probe_log("matched", g_identitySlotProbeResult.validSlots, g_identitySlotProbeResult.validSlots ? 0 : -1);
    return 0;
}

PROBE_PUBLIC int plugin_unload(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    return 0;
}

int module_start(size_t argc, const void *argv) {
    (void)argc;
    (void)argv;
    return 0;
}

int module_stop(size_t argc, const void *argv) {
    (void)argc;
    (void)argv;
    return 0;
}
