#include "RetainedTextureProbe.h"
#include "SeedPng.h"
#include "../ShellLog.h"
#include "../ShellTarget.h"
#include "../ShellUpdateHook.h"
#include "../ShellWidget.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct MonoThread MonoThread;
typedef struct MonoClass MonoClass;
typedef struct MonoMethod MonoMethod;
typedef struct MonoMethodSignature MonoMethodSignature;
typedef struct MonoType MonoType;
typedef struct MonoClassField MonoClassField;
typedef struct MonoString MonoString;

extern MonoDomain *mono_get_root_domain(void);
extern MonoThread *mono_thread_attach(MonoDomain *domain);
extern MonoThread *mono_thread_current(void);
extern MonoThread *mono_thread_get_main(void);
extern MonoImage *mono_image_loaded(const char *name);
extern MonoClass *mono_class_from_name(MonoImage *image, const char *nameSpace, const char *name);
extern MonoClass *mono_class_get_parent(MonoClass *klass);
extern MonoClass *mono_class_from_mono_type(MonoType *type);
extern MonoClass *mono_object_get_class(MonoObject *object);
extern MonoClass *mono_get_int32_class(void);
extern MonoClass *mono_get_uint32_class(void);
extern MonoClass *mono_get_uint64_class(void);
extern MonoClass *mono_get_single_class(void);
extern MonoClass *mono_get_string_class(void);
extern MonoClass *mono_get_void_class(void);
extern MonoMethod *mono_class_get_methods(MonoClass *klass, void **iterator);
extern const char *mono_method_get_name(MonoMethod *method);
extern uint32_t mono_method_get_flags(MonoMethod *method, uint32_t *implementationFlags);
extern MonoMethodSignature *mono_method_signature(MonoMethod *method);
extern uint32_t mono_signature_get_param_count(MonoMethodSignature *signature);
extern MonoType *mono_signature_get_params(MonoMethodSignature *signature, void **iterator);
extern MonoType *mono_signature_get_return_type(MonoMethodSignature *signature);
extern MonoClassField *mono_class_get_field_from_name(MonoClass *klass, const char *name);
extern MonoType *mono_field_get_type(MonoClassField *field);
extern void mono_field_get_value(MonoObject *object, MonoClassField *field, void *value);
extern void mono_field_set_value(MonoObject *object, MonoClassField *field, void *value);
extern int mono_class_value_size(MonoClass *klass, int *alignment);
extern void *mono_object_unbox(MonoObject *object);
extern MonoObject *mono_object_new(MonoDomain *domain, MonoClass *klass);
extern MonoString *mono_string_new(MonoDomain *domain, const char *value);
extern MonoObject *mono_runtime_invoke(MonoMethod *method, void *instance, void **arguments, MonoObject **exception);
extern uint32_t mono_gchandle_new(MonoObject *object, int pinned);
extern MonoObject *mono_gchandle_get_target(uint32_t handle);
extern void mono_gchandle_free(uint32_t handle);

enum { ProbeWidth = 256, ProbeHeight = 128, ProbeChannels = 4, ProbeBytes = ProbeWidth * ProbeHeight * ProbeChannels, ProbeAssetBudget = 8 * 1024 * 1024, ProbeMaxUpdates = 120, ProbeIntervalMicroseconds = 100000, ProbeRootRetryMicroseconds = 1000000, ProbeRootAttempts = 5 };
enum { ProbePending = 0, ProbeRunning = 1, ProbeComplete = 2, ProbeFailed = 3 };

__attribute__((visibility("default"))) ShellTextureDiagStats g_shellTextureDiagStats = {.magic = UINT64_C(0x5753544558543031), .state = ProbePending, .lastResult = -9999};

static uint8_t pixels[ProbeBytes];
static uint32_t rootHandle;
static uint32_t managerHandle;
static uint32_t bufferHandle;
static uint32_t textureHandle;
static uint32_t assetHandle;
static uint32_t boxHandle;
static uint64_t nextUpdateMicroseconds;
static uint32_t rootAttempts;
static int appendAttempted;
static MonoMethod *setPixelsMethod;
static MonoMethod *removeMethod;
static MonoMethod *parentMethod;

static int class_is_a(MonoClass *actual, MonoClass *expected) {
    for (MonoClass *current = actual; current; current = mono_class_get_parent(current)) {
        if (current == expected) return 1;
    }
    return 0;
}

static MonoMethod *find_internal_texture_getter(MonoClass *assetClass, MonoClass *textureClass) {
    void *iterator = NULL;
    MonoMethod *method = NULL;
    MonoMethod *match = NULL;
    while ((method = mono_class_get_methods(assetClass, &iterator))) {
        const char *name = mono_method_get_name(method);
        if (!name || strcmp(name, "get_Texture") != 0) continue;
        const uint32_t flags = mono_method_get_flags(method, NULL);
        if ((flags & 7u) != 3u || (flags & 0x10u) != 0u) continue;
        MonoMethodSignature *signature = mono_method_signature(method);
        MonoType *returnType = signature ? mono_signature_get_return_type(signature) : NULL;
        if (!returnType || mono_signature_get_param_count(signature) != 0 || mono_class_from_mono_type(returnType) != textureClass || match) return NULL;
        match = method;
    }
    return match;
}

static MonoMethod *find_method(MonoClass *klass, const char *name, int searchParents, int expectStatic, MonoClass *returnClass, size_t parameterCount, MonoClass *const *parameters) {
    for (MonoClass *current = klass; current; current = searchParents ? mono_class_get_parent(current) : NULL) {
        void *iterator = NULL;
        MonoMethod *method = NULL;
        while ((method = mono_class_get_methods(current, &iterator))) {
            const char *actualName = mono_method_get_name(method);
            if (!actualName || strcmp(actualName, name) != 0) continue;
            const uint32_t flags = mono_method_get_flags(method, NULL);
            if ((flags & 7u) != 6u || ((flags & 0x10u) != 0u) != (expectStatic != 0)) continue;
            MonoMethodSignature *signature = mono_method_signature(method);
            if (!signature || mono_signature_get_param_count(signature) != parameterCount) continue;
            MonoType *returnType = mono_signature_get_return_type(signature);
            if (!returnType || mono_class_from_mono_type(returnType) != returnClass) continue;
            void *parameterIterator = NULL;
            size_t index = 0;
            for (; index < parameterCount; ++index) {
                MonoType *parameter = mono_signature_get_params(signature, &parameterIterator);
                if (!parameter || mono_class_from_mono_type(parameter) != parameters[index]) break;
            }
            if (index == parameterCount) return method;
        }
    }
    return NULL;
}

static int invoke_checked(MonoMethod *method, MonoObject *instance, void **arguments, MonoObject **result) {
    MonoObject *exception = NULL;
    MonoObject *value = mono_runtime_invoke(method, instance, arguments, &exception);
    if (exception) return 0;
    if (result) *result = value;
    return 1;
}

static MonoImage *loaded_core_image(void) {
    const char *const names[] = {"Sce.PlayStation.Core", "Sce.PlayStation.Core.dll", NULL};
    for (size_t index = 0; names[index]; ++index) {
        MonoImage *image = mono_image_loaded(names[index]);
        if (image) return image;
    }
    return NULL;
}

static void release_handles(void) {
    if (boxHandle) mono_gchandle_free(boxHandle);
    if (assetHandle) mono_gchandle_free(assetHandle);
    if (textureHandle) mono_gchandle_free(textureHandle);
    if (bufferHandle) mono_gchandle_free(bufferHandle);
    if (managerHandle) mono_gchandle_free(managerHandle);
    if (rootHandle) mono_gchandle_free(rootHandle);
    boxHandle = 0;
    assetHandle = 0;
    textureHandle = 0;
    bufferHandle = 0;
    managerHandle = 0;
    rootHandle = 0;
    appendAttempted = 0;
    __atomic_store_n(&g_shellTextureDiagStats.cleanupPending, 0, __ATOMIC_RELEASE);
}

static int remove_and_release_on_ui_thread(void) {
    if (appendAttempted && boxHandle) {
        MonoObject *box = mono_gchandle_get_target(boxHandle);
        MonoObject *parent = NULL;
        if (!box || !removeMethod || !parentMethod || !invoke_checked(removeMethod, box, NULL, NULL) || !invoke_checked(parentMethod, box, NULL, &parent) || parent) return -61;
    }
    release_handles();
    return 0;
}

static void fill_pattern(uint32_t frame) {
    memset(pixels, 0, sizeof(pixels));
    const uint32_t barX = (frame * 5u) % (ProbeWidth - 12u);
    for (uint32_t y = 0; y < ProbeHeight; ++y) {
        for (uint32_t x = 0; x < ProbeWidth; ++x) {
            const int border = x < 2u || y < 2u || x >= ProbeWidth - 2u || y >= ProbeHeight - 2u;
            const int bar = x >= barX && x < barX + 12u;
            if (!border && !bar) continue;
            const size_t offset = ((size_t)y * ProbeWidth + x) * ProbeChannels;
            pixels[offset] = border ? 239 : 32;
            pixels[offset + 1] = border ? 173 : 209;
            pixels[offset + 2] = border ? 48 : 235;
            pixels[offset + 3] = 255;
        }
    }
}

static int start_on_ui_thread(void) {
    __atomic_store_n(&g_shellTextureDiagStats.cleanupPending, 1, __ATOMIC_RELEASE);
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain) || !mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -10;
    MonoImage *pui = NULL;
    rootHandle = shell_widget_find_game_root_handle(domain, &pui);
    if (!rootHandle || !pui) return -9;
    MonoImage *core = loaded_core_image();
    if (!core) return -11;
    MonoClass *textureClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture");
    MonoClass *texture2dClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture2D");
    MonoClass *pixelBufferClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "PixelBuffer");
    MonoClass *bufferClass = mono_class_from_name(core, "Sce.PlayStation.Core", "UnmanagedBuffer");
    MonoClass *managerClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "AssetManager");
    MonoClass *assetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "ImageAsset");
    MonoClass *boxClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "ImageBox");
    MonoClass *widgetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "Widget");
    MonoClass *widgetBaseClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "WidgetBase");
    MonoClass *intClass = mono_get_int32_class();
    MonoClass *uintClass = mono_get_uint32_class();
    MonoClass *ulongClass = mono_get_uint64_class();
    MonoClass *floatClass = mono_get_single_class();
    MonoClass *stringClass = mono_get_string_class();
    MonoClass *voidClass = mono_get_void_class();
    int alignment = 0;
    if (!textureClass || !texture2dClass || !pixelBufferClass || !bufferClass || !managerClass || !assetClass || !boxClass || !widgetClass || !widgetBaseClass || !intClass || !uintClass || !ulongClass || !floatClass || !stringClass || !voidClass || !class_is_a(texture2dClass, textureClass) || !class_is_a(texture2dClass, pixelBufferClass) || !class_is_a(boxClass, widgetClass) || !class_is_a(mono_object_get_class(mono_gchandle_get_target(rootHandle)), widgetClass) || mono_class_value_size(bufferClass, &alignment) < 12) return -12;
    MonoClass *const managerParameters[] = {stringClass, uintClass};
    MonoClass *const pathParameters[] = {stringClass};
    MonoClass *const bufferParameters[] = {intClass, bufferClass};
    MonoClass *const assetImageParameters[] = {assetClass};
    MonoClass *const floatParameters[] = {floatClass};
    MonoClass *const childParameters[] = {widgetClass};
    MonoMethod *managerConstructor = find_method(managerClass, ".ctor", 0, 0, voidClass, 2, managerParameters);
    MonoMethod *loadImageAsset = find_method(managerClass, "LoadImageAsset", 0, 0, assetClass, 1, pathParameters);
    MonoMethod *getWidth = find_method(assetClass, "get_Width", 0, 0, intClass, 0, NULL);
    MonoMethod *getHeight = find_method(assetClass, "get_Height", 0, 0, intClass, 0, NULL);
    MonoMethod *getTexture = find_internal_texture_getter(assetClass, textureClass);
    MonoMethod *boxConstructor = find_method(boxClass, ".ctor", 0, 0, voidClass, 0, NULL);
    MonoMethod *setImage = find_method(boxClass, "set_Image", 0, 0, voidClass, 1, assetImageParameters);
    MonoMethod *setX = find_method(widgetClass, "set_X", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setY = find_method(widgetClass, "set_Y", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setWidth = find_method(widgetClass, "set_Width", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setHeight = find_method(widgetClass, "set_Height", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *append = find_method(widgetClass, "AppendChild", 0, 0, voidClass, 1, childParameters);
    removeMethod = find_method(widgetClass, "RemoveFromParent", 0, 0, voidClass, 0, NULL);
    parentMethod = find_method(widgetClass, "get_ParentBase", 0, 0, widgetBaseClass, 0, NULL);
    setPixelsMethod = find_method(texture2dClass, "SetPixels", 0, 0, voidClass, 2, bufferParameters);
    MonoMethod *getMemorySize = find_method(pixelBufferClass, "GetMemorySize", 0, 0, intClass, 0, NULL);
    if (!managerConstructor || !loadImageAsset || !getWidth || !getHeight || !getTexture || !boxConstructor || !setImage || !setX || !setY || !setWidth || !setHeight || !append || !removeMethod || !parentMethod || !setPixelsMethod) return -13;
    MonoClassField *addressField = mono_class_get_field_from_name(bufferClass, "address");
    MonoClassField *sizeField = mono_class_get_field_from_name(bufferClass, "size");
    if (!addressField || !sizeField || mono_class_from_mono_type(mono_field_get_type(addressField)) != ulongClass || mono_class_from_mono_type(mono_field_get_type(sizeField)) != uintClass) return -14;
    fill_pattern(0);
    MonoObject *buffer = mono_object_new(domain, bufferClass);
    if (!buffer || !(bufferHandle = mono_gchandle_new(buffer, 1))) return -17;
    uint64_t address = (uint64_t)(uintptr_t)pixels;
    uint32_t size = sizeof(pixels);
    mono_field_set_value(mono_gchandle_get_target(bufferHandle), addressField, &address);
    mono_field_set_value(mono_gchandle_get_target(bufferHandle), sizeField, &size);
    uint64_t checkedAddress = 0;
    uint32_t checkedSize = 0;
    mono_field_get_value(mono_gchandle_get_target(bufferHandle), addressField, &checkedAddress);
    mono_field_get_value(mono_gchandle_get_target(bufferHandle), sizeField, &checkedSize);
    if (checkedAddress != address || checkedSize != size) return -18;
    if (shell_texture_diag_seed_ensure() != 0) return -19;
    MonoObject *manager = mono_object_new(domain, managerClass);
    if (!manager || !(managerHandle = mono_gchandle_new(manager, 1))) return -20;
    MonoString *managerName = mono_string_new(domain, "Winshipping.TextureDiag.AssetManager.V2");
    if (!managerName) return -21;
    const uint32_t managerNameHandle = mono_gchandle_new((MonoObject *)managerName, 1);
    if (!managerNameHandle) return -21;
    uint32_t budget = ProbeAssetBudget;
    void *managerArguments[] = {mono_gchandle_get_target(managerNameHandle), &budget};
    const int managerCreated = invoke_checked(managerConstructor, manager, managerArguments, NULL);
    mono_gchandle_free(managerNameHandle);
    if (!managerCreated) return -22;
    MonoString *path = mono_string_new(domain, SHELL_TEXTURE_DIAG_SEED_PATH);
    if (!path) return -23;
    const uint32_t pathHandle = mono_gchandle_new((MonoObject *)path, 1);
    if (!pathHandle) return -23;
    void *loadArguments[] = {mono_gchandle_get_target(pathHandle)};
    MonoObject *asset = NULL;
    const int loaded = invoke_checked(loadImageAsset, manager, loadArguments, &asset);
    mono_gchandle_free(pathHandle);
    if (!loaded || !asset || !(assetHandle = mono_gchandle_new(asset, 1))) return -24;
    MonoObject *widthResult = NULL;
    MonoObject *heightResult = NULL;
    if (!invoke_checked(getWidth, asset, NULL, &widthResult) || !widthResult || !mono_object_unbox(widthResult)) return -25;
    const int assetWidth = *(int *)mono_object_unbox(widthResult);
    if (!invoke_checked(getHeight, asset, NULL, &heightResult) || !heightResult || !mono_object_unbox(heightResult)) return -25;
    if (assetWidth != ProbeWidth || *(int *)mono_object_unbox(heightResult) != ProbeHeight) return -26;
    MonoObject *texture = NULL;
    if (!invoke_checked(getTexture, asset, NULL, &texture) || !texture || !class_is_a(mono_object_get_class(texture), texture2dClass) || !(textureHandle = mono_gchandle_new(texture, 1))) return -27;
    int memorySize = 0;
    MonoObject *memorySizeResult = NULL;
    if (getMemorySize && invoke_checked(getMemorySize, texture, NULL, &memorySizeResult) && memorySizeResult && mono_object_unbox(memorySizeResult)) memorySize = *(int *)mono_object_unbox(memorySizeResult);
    if (memorySize > 0) __atomic_store_n(&g_shellTextureDiagStats.textureMemoryBytes, (uint32_t)memorySize, __ATOMIC_RELEASE);
    MonoObject *box = mono_object_new(domain, boxClass);
    if (!box || !(boxHandle = mono_gchandle_new(box, 1)) || !invoke_checked(boxConstructor, box, NULL, NULL)) return -25;
    float x = 40.0f;
    float y = 80.0f;
    float boxWidth = ProbeWidth;
    float boxHeight = ProbeHeight;
    void *xArguments[] = {&x};
    void *yArguments[] = {&y};
    void *widthArguments[] = {&boxWidth};
    void *heightArguments[] = {&boxHeight};
    void *imageArguments[] = {mono_gchandle_get_target(assetHandle)};
    if (!invoke_checked(setX, box, xArguments, NULL) || !invoke_checked(setY, box, yArguments, NULL) || !invoke_checked(setWidth, box, widthArguments, NULL) || !invoke_checked(setHeight, box, heightArguments, NULL) || !invoke_checked(setImage, box, imageArguments, NULL)) return -26;
    void *appendArguments[] = {mono_gchandle_get_target(boxHandle)};
    appendAttempted = 1;
    __atomic_store_n(&g_shellTextureDiagStats.cleanupPending, 1, __ATOMIC_RELEASE);
    if (!invoke_checked(append, mono_gchandle_get_target(rootHandle), appendArguments, NULL)) return -27;
    __atomic_store_n(&g_shellTextureDiagStats.state, ProbeRunning, __ATOMIC_RELEASE);
    shell_log_number("winshipping texture diag: per-texture memory bytes=", memorySize);
    sceKernelDebugOutText(0, "winshipping texture diag: retained ImageBox attached\n");
    return 0;
}

int shell_texture_diag_hide_on_ui_thread(void) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    const uint32_t wasFailed = __atomic_load_n(&g_shellTextureDiagStats.state, __ATOMIC_ACQUIRE) == ProbeFailed;
    const int result = remove_and_release_on_ui_thread();
    if (result != 0 || !wasFailed) __atomic_store_n(&g_shellTextureDiagStats.lastResult, result, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellTextureDiagStats.state, result == 0 && !wasFailed ? ProbeComplete : ProbeFailed, __ATOMIC_RELEASE);
    if (result == 0) sceKernelDebugOutText(0, "winshipping texture diag: widget removed and Mono roots released\n");
    else shell_log_number("winshipping texture diag: cleanup failed=", result);
    return result;
}

int shell_texture_diag_update_on_ui_thread(uint64_t nowMicroseconds) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    uint32_t state = __atomic_load_n(&g_shellTextureDiagStats.state, __ATOMIC_ACQUIRE);
    if (state == ProbeComplete) return 0;
    if (state == ProbeFailed) {
        if (__atomic_load_n(&g_shellTextureDiagStats.cleanupPending, __ATOMIC_ACQUIRE) && nowMicroseconds >= nextUpdateMicroseconds) {
            nextUpdateMicroseconds = nowMicroseconds + ProbeRootRetryMicroseconds;
            return remove_and_release_on_ui_thread();
        }
        return 0;
    }
    if (nowMicroseconds < nextUpdateMicroseconds) return 0;
    if (state == ProbePending) {
        const int result = start_on_ui_thread();
        __atomic_store_n(&g_shellTextureDiagStats.lastResult, result, __ATOMIC_RELEASE);
        if (result == -9 && ++rootAttempts < ProbeRootAttempts) {
            release_handles();
            nextUpdateMicroseconds = nowMicroseconds + ProbeRootRetryMicroseconds;
            return 0;
        }
        if (result != 0) {
            __atomic_store_n(&g_shellTextureDiagStats.state, ProbeFailed, __ATOMIC_RELEASE);
            shell_log_number("winshipping texture diag: create failed=", result);
            const int cleanup = remove_and_release_on_ui_thread();
            if (cleanup != 0) shell_log_number("winshipping texture diag: create cleanup failed=", cleanup);
            return result;
        }
        state = ProbeRunning;
    }
    const uint32_t nextFrame = __atomic_load_n(&g_shellTextureDiagStats.updates, __ATOMIC_RELAXED);
    fill_pattern(nextFrame);
    MonoObject *texture = textureHandle ? mono_gchandle_get_target(textureHandle) : NULL;
    MonoObject *buffer = bufferHandle ? mono_gchandle_get_target(bufferHandle) : NULL;
    void *bufferData = buffer ? mono_object_unbox(buffer) : NULL;
    if (!texture || !bufferData || !setPixelsMethod) {
        __atomic_store_n(&g_shellTextureDiagStats.state, ProbeFailed, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellTextureDiagStats.lastResult, -30, __ATOMIC_RELEASE);
        const int cleanup = remove_and_release_on_ui_thread();
        if (cleanup != 0) shell_log_number("winshipping texture diag: missing upload state cleanup failed=", cleanup);
        return -30;
    }
    int level = 0;
    void *arguments[] = {&level, bufferData};
    const uint64_t before = sceKernelGetProcessTime();
    const int uploaded = invoke_checked(setPixelsMethod, texture, arguments, NULL);
    const uint64_t after = sceKernelGetProcessTime();
    const uint64_t elapsed = after >= before ? after - before : 0;
    __atomic_store_n(&g_shellTextureDiagStats.lastUploadMicroseconds, elapsed, __ATOMIC_RELEASE);
    uint64_t maximum = __atomic_load_n(&g_shellTextureDiagStats.maxUploadMicroseconds, __ATOMIC_ACQUIRE);
    while (elapsed > maximum && !__atomic_compare_exchange_n(&g_shellTextureDiagStats.maxUploadMicroseconds, &maximum, elapsed, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {}
    if (!uploaded) {
        __atomic_add_fetch(&g_shellTextureDiagStats.uploadFailures, 1, __ATOMIC_ACQ_REL);
        __atomic_store_n(&g_shellTextureDiagStats.state, ProbeFailed, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellTextureDiagStats.lastResult, -31, __ATOMIC_RELEASE);
        shell_log_number("winshipping texture diag: SetPixels failed after updates=", (int)nextFrame);
        const int cleanup = remove_and_release_on_ui_thread();
        if (cleanup != 0) shell_log_number("winshipping texture diag: upload cleanup failed=", cleanup);
        return -31;
    }
    if (nextFrame == 0) __atomic_store_n(&g_shellTextureDiagStats.firstUploadMicroseconds, elapsed, __ATOMIC_RELEASE);
    const uint32_t updates = __atomic_add_fetch(&g_shellTextureDiagStats.updates, 1, __ATOMIC_ACQ_REL);
    __atomic_store_n(&g_shellTextureDiagStats.lastResult, 0, __ATOMIC_RELEASE);
    if (updates == 1 || updates % 10 == 0) {
        shell_log_number("winshipping texture diag: successful SetPixels updates=", (int)updates);
        shell_log_number("winshipping texture diag: last upload microseconds=", (int)(elapsed > INT32_MAX ? INT32_MAX : elapsed));
    }
    nextUpdateMicroseconds = nowMicroseconds + ProbeIntervalMicroseconds;
    if (updates >= ProbeMaxUpdates) return shell_texture_diag_hide_on_ui_thread();
    return 0;
}

int shell_texture_diag_is_active(void) { return __atomic_load_n(&g_shellTextureDiagStats.cleanupPending, __ATOMIC_ACQUIRE) != 0; }
int shell_texture_diag_is_done(void) { return __atomic_load_n(&g_shellTextureDiagStats.state, __ATOMIC_ACQUIRE) >= ProbeComplete && !shell_texture_diag_is_active(); }
