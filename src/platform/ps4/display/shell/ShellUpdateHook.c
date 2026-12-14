#include "ShellUpdateHook.h"
#include "ShellTarget.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct MonoDomain MonoDomain;
typedef struct MonoThread MonoThread;
typedef struct MonoImage MonoImage;
typedef struct MonoClass MonoClass;
typedef struct MonoMethod MonoMethod;
typedef struct MonoMethodSignature MonoMethodSignature;
typedef struct MonoType MonoType;

extern MonoDomain *mono_get_root_domain(void);
extern MonoThread *mono_thread_attach(MonoDomain *domain);
extern MonoImage *mono_image_loaded(const char *name);
extern MonoClass *mono_class_from_name(MonoImage *image, const char *nameSpace, const char *name);
extern MonoMethod *mono_class_get_method_from_name(MonoClass *klass, const char *name, int parameters);
extern MonoMethodSignature *mono_method_signature(MonoMethod *method);
extern uint32_t mono_signature_get_param_count(MonoMethodSignature *signature);
extern MonoType *mono_signature_get_return_type(MonoMethodSignature *signature);
extern int mono_type_get_type(MonoType *type);
extern void *mono_compile_method(MonoMethod *method);

enum { UpdatePrefixLength = 16, MonoTypeVoid = 1 };

static MonoMethod *find_update(void) {
    const char *const images[] = {"Sce.PlayStation.PUI", "Sce.PlayStation.PUI.dll", NULL};
    MonoMethod *match = NULL;
    for (size_t index = 0; images[index]; ++index) {
        MonoImage *image = mono_image_loaded(images[index]);
        MonoClass *klass = image ? mono_class_from_name(image, "Sce.PlayStation.PUI", "Application") : NULL;
        MonoMethod *method = klass ? mono_class_get_method_from_name(klass, "Update", 0) : NULL;
        if (!method) continue;
        if (match && match != method) return NULL;
        match = method;
    }
    return match;
}

static void log_entry(uintptr_t entry, const uint8_t bytes[UpdatePrefixLength]) {
    static const char digits[] = "0123456789abcdef";
    static const char prefix[] = "winshipping ShellUI Application.Update entry=0x";
    static const char separator[] = " bytes=";
    char line[sizeof(prefix) + sizeof(separator) + 16 + UpdatePrefixLength * 2 + 2];
    size_t used = 0;
    memcpy(line + used, prefix, sizeof(prefix) - 1);
    used += sizeof(prefix) - 1;
    for (int index = 15; index >= 0; --index) line[used++] = digits[(entry >> (index * 4)) & 15];
    memcpy(line + used, separator, sizeof(separator) - 1);
    used += sizeof(separator) - 1;
    for (size_t index = 0; index < UpdatePrefixLength; ++index) {
        line[used++] = digits[bytes[index] >> 4];
        line[used++] = digits[bytes[index] & 15];
    }
    line[used++] = '\n';
    line[used] = '\0';
    sceKernelDebugOutText(0, line);
}

int shell_probe_resolve_update_entry(uintptr_t *resolvedEntry) {
    if (!shell_target_is_shellui()) return -1;
    if (!resolvedEntry) return -9;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain)) return -2;
    MonoMethod *method = find_update();
    if (!method) return -3;
    MonoMethodSignature *signature = mono_method_signature(method);
    MonoType *returnType = signature ? mono_signature_get_return_type(signature) : NULL;
    if (!returnType || mono_signature_get_param_count(signature) != 0 || mono_type_get_type(returnType) != MonoTypeVoid) return -4;
    const uintptr_t entry = (uintptr_t)mono_compile_method(method);
    if (!entry) return -5;
    void *begin = NULL;
    void *end = NULL;
    int protection = 0;
    if (sceKernelQueryMemoryProtection((void *)entry, &begin, &end, &protection) != 0) return -6;
    if ((uintptr_t)begin > entry || (uintptr_t)end < entry || (uintptr_t)end - entry < UpdatePrefixLength || (protection & ORBIS_KERNEL_PROT_CPU_EXEC) == 0 || (protection & ORBIS_KERNEL_PROT_CPU_READ) == 0) return -7;
    uint8_t first[UpdatePrefixLength];
    uint8_t second[UpdatePrefixLength];
    volatile const uint8_t *code = (volatile const uint8_t *)entry;
    for (size_t index = 0; index < UpdatePrefixLength; ++index) first[index] = code[index];
    for (size_t index = 0; index < UpdatePrefixLength; ++index) second[index] = code[index];
    if (memcmp(first, second, sizeof(first)) != 0) return -8;
    *resolvedEntry = entry;
    return 0;
}

int shell_probe_inspect_update_entry(void) {
    uintptr_t entry = 0;
    const int result = shell_probe_resolve_update_entry(&entry);
    if (result != 0) return result;
    uint8_t first[UpdatePrefixLength];
    volatile const uint8_t *code = (volatile const uint8_t *)entry;
    for (size_t index = 0; index < UpdatePrefixLength; ++index) first[index] = code[index];
    log_entry(entry, first);
    return 0;
}
