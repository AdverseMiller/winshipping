#include "platform/ps4/display/shell/ShellUpdateHook.h"

#include <orbis/libkernel.h>

#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct MonoDomain { int unused; } MonoDomain;
typedef struct MonoThread { int unused; } MonoThread;
typedef struct MonoImage { int unused; } MonoImage;
typedef struct MonoClass { int unused; } MonoClass;
typedef struct MonoMethod { int unused; } MonoMethod;
typedef struct MonoMethodSignature { int unused; } MonoMethodSignature;
typedef struct MonoType { int unused; } MonoType;

static MonoDomain domain;
static MonoThread thread;
static MonoImage image;
static MonoImage otherImage;
static MonoClass klass;
static MonoClass otherClass;
static MonoMethod method;
static MonoMethod otherMethod;
static MonoMethodSignature signature;
static MonoType returnType;
static uint8_t code[32] = {0xf3, 0x0f, 0x1e, 0xfa, 0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x10, 0x90, 0x90, 0x90, 0x90};
static char lastLine[160];
static int targetValid = 1;
static int imagePresent = 1;
static int conflictingImage;
static int argumentCount = 0;
static int returnKind = 1;
static int codeProtection = 5;
static int compileCalls;

int shell_update_hook_is_active(void) { return 0; }
int shell_update_hook_has_ui_thread_proof(void) { return 0; }
int shell_update_hook_is_ui_thread(void) { return 0; }

int shell_target_is_shellui(void) { return targetValid; }
MonoDomain *mono_get_root_domain(void) { return &domain; }
MonoThread *mono_thread_attach(MonoDomain *value) { return value == &domain ? &thread : NULL; }
MonoImage *mono_image_loaded(const char *name) { if (!imagePresent) return NULL; if (strcmp(name, "Sce.PlayStation.PUI") == 0) return &image; return conflictingImage && strcmp(name, "Sce.PlayStation.PUI.dll") == 0 ? &otherImage : NULL; }
MonoClass *mono_class_from_name(MonoImage *value, const char *nameSpace, const char *name) { if (strcmp(nameSpace, "Sce.PlayStation.PUI") != 0 || strcmp(name, "Application") != 0) return NULL; if (value == &image) return &klass; return value == &otherImage ? &otherClass : NULL; }
MonoMethod *mono_class_get_method_from_name(MonoClass *value, const char *name, int parameters) { if (strcmp(name, "Update") != 0 || parameters != 0) return NULL; if (value == &klass) return &method; return value == &otherClass ? &otherMethod : NULL; }
MonoMethodSignature *mono_method_signature(MonoMethod *value) { return value == &method ? &signature : NULL; }
uint32_t mono_signature_get_param_count(MonoMethodSignature *value) { return value == &signature ? (uint32_t)argumentCount : UINT32_MAX; }
MonoType *mono_signature_get_return_type(MonoMethodSignature *value) { return value == &signature ? &returnType : NULL; }
int mono_type_get_type(MonoType *value) { return value == &returnType ? returnKind : -1; }
void *mono_compile_method(MonoMethod *value) { ++compileCalls; return value == &method ? code : NULL; }

int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection) {
    if (address != code) return -1;
    *begin = code;
    *end = code + sizeof(code);
    *protection = codeProtection;
    return 0;
}

int32_t sceKernelDebugOutText(int32_t channel, const char *line, ...) {
    assert(channel == 0);
    assert(strlen(line) < sizeof(lastLine));
    strcpy(lastLine, line);
    return 0;
}

int main(void) {
    assert(!shell_update_hook_is_active());
    assert(!shell_update_hook_has_ui_thread_proof());
    assert(!shell_update_hook_is_ui_thread());
    assert(shell_probe_inspect_update_entry() == 0);
    assert(compileCalls == 1);
    assert(strncmp(lastLine, "winshipping ShellUI Application.Update entry=0x", sizeof("winshipping ShellUI Application.Update entry=0x") - 1) == 0);
    assert(strstr(lastLine, "f30f1efa554889e54883ec1090909090") != NULL);
    assert(lastLine[strlen(lastLine) - 1] == '\n');

    targetValid = 0;
    assert(shell_probe_inspect_update_entry() == -1);
    assert(compileCalls == 1);
    targetValid = 1;
    imagePresent = 0;
    assert(shell_probe_inspect_update_entry() == -3);
    imagePresent = 1;
    conflictingImage = 1;
    assert(shell_probe_inspect_update_entry() == -3);
    assert(compileCalls == 1);
    conflictingImage = 0;
    argumentCount = 1;
    assert(shell_probe_inspect_update_entry() == -4);
    assert(compileCalls == 1);
    argumentCount = 0;
    returnKind = 8;
    assert(shell_probe_inspect_update_entry() == -4);
    returnKind = 1;
    codeProtection = 1;
    assert(shell_probe_inspect_update_entry() == -7);
    assert(compileCalls == 2);
    return 0;
}
