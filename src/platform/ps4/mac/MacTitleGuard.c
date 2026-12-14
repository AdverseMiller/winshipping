#include "MacTitleGuard.h"

#include <GoldHEN.h>
#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define EBOOT_MAC_SLOT_RVA 0x10cadd90u
#define EBOOT_MAC_CALL_RVA 0x714c08u
#define BUILD_STRING_RVA 0x0d4c119cu
#define EOS_RETURN_RVA 0x43a548u
#define EOS_SIGNATURE_RVA 0x2000u

static const char g_expectedContentId[] = "UP1477-CUSA07022_00-FORTNITETESTING1";
static const char g_expectedBuild[] = "++Fortnite+Release-43.11-CL-60687381";
static const uint8_t g_ebootCall[5] = {0xe8, 0x23, 0xf3, 0xc6, 0x0c};
static const uint8_t g_eosSignature[32] = {0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18, 0x48, 0x8b, 0x05, 0xbb, 0xcb, 0x69, 0x01, 0x49, 0x89, 0xd7, 0x49, 0x89, 0xfe, 0x49, 0x89, 0xf4, 0x31, 0xdb};

static int readable_region(uintptr_t address, size_t length, int executable) {
    if (address > UINTPTR_MAX - length) return 0;
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    if (sceKernelQueryMemoryProtection((void *)address, &begin, &end, &protection) < 0) return 0;
    if ((uintptr_t)begin > address || (uintptr_t)end < address + length) return 0;
    if (!(protection & ORBIS_KERNEL_PROT_CPU_READ)) return 0;
    return !executable || (protection & ORBIS_KERNEL_PROT_CPU_EXEC);
}

static int expected_build(uintptr_t base) {
    const uintptr_t address = base + BUILD_STRING_RVA;
    if (base > UINTPTR_MAX - BUILD_STRING_RVA || !readable_region(address, sizeof(g_expectedBuild) * 2u, 0)) return 0;
    for (size_t index = 0; index < sizeof(g_expectedBuild); ++index) {
        const uint8_t *pair = (const uint8_t *)(address + index * 2u);
        if (pair[0] != (uint8_t)g_expectedBuild[index] || pair[1] != 0u) return 0;
    }
    return 1;
}

static int target_is_sce_net(uintptr_t address) {
    OrbisKernelVirtualQueryInfo query = {0};
    if (sceKernelVirtualQuery((const void *)address, 0, &query, sizeof(query)) < 0) return 0;
    char name[sizeof(query.name) + 1u];
    memcpy(name, query.name, sizeof(query.name));
    name[sizeof(query.name)] = '\0';
    return strstr(name, "libSceNet.sprx") != NULL;
}

int winshipping_mac_title_identify(WinshippingMacTitle *title) {
    if (!title) return -1;
    memset(title, 0, sizeof(*title));
    struct proc_info info = {0};
    if (sys_sdk_proc_info(&info) != 0 || info.pid <= 0) return -2;
    if (memcmp(info.name, "eboot.bin", sizeof("eboot.bin")) != 0 || memcmp(info.titleid, "CUSA07022", sizeof("CUSA07022")) != 0 || memcmp(info.version, "05.28", sizeof("05.28")) != 0 || memcmp(info.contentid, g_expectedContentId, sizeof(g_expectedContentId)) != 0) return -3;
    const uintptr_t base = (uintptr_t)info.base_address;
    if (base < 0x10000u || (base & 0xfffu) || base > UINTPTR_MAX - EBOOT_MAC_SLOT_RVA || base > UINTPTR_MAX - EBOOT_MAC_CALL_RVA || !expected_build(base)) return -4;
    const uintptr_t call = base + EBOOT_MAC_CALL_RVA;
    const uintptr_t slot = base + EBOOT_MAC_SLOT_RVA;
    if (!readable_region(call, sizeof(g_ebootCall), 1) || memcmp((const void *)call, g_ebootCall, sizeof(g_ebootCall)) != 0 || !readable_region(slot, sizeof(uintptr_t), 0)) return -5;
    uintptr_t getter;
    memcpy(&getter, (const void *)slot, sizeof(getter));
    if (!getter || !readable_region(getter, 17u, 1) || !target_is_sce_net(getter)) return -6;
    title->ebootBase = base;
    title->getter = getter;
    return 0;
}

uintptr_t winshipping_mac_eos_base_from_return(uintptr_t returnAddress) {
    if (returnAddress < EOS_RETURN_RVA) return 0;
    const uintptr_t base = returnAddress - EOS_RETURN_RVA;
    if (base < 0x10000u || (base & 0xfffu) || base > UINTPTR_MAX - EOS_SIGNATURE_RVA) return 0;
    const uintptr_t signature = base + EOS_SIGNATURE_RVA;
    if (!readable_region(signature, sizeof(g_eosSignature), 1)) return 0;
    return memcmp((const void *)signature, g_eosSignature, sizeof(g_eosSignature)) == 0 ? base : 0;
}
