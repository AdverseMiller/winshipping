#include "PuiDispatch.h"
#include "FrameReceiver.h"
#include "PuiBitmap.h"
#include "ShellTarget.h"
#include "ShellLog.h"

#include <orbis/libkernel.h>

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

typedef struct MonoDomain MonoDomain;
typedef struct MonoImage MonoImage;
typedef struct MonoClass MonoClass;
typedef struct MonoMethod MonoMethod;
typedef struct MonoMethodSignature MonoMethodSignature;
typedef struct MonoType MonoType;
typedef struct MonoObject MonoObject;
typedef struct MonoThread MonoThread;

extern MonoDomain *mono_get_root_domain(void);
extern MonoThread *mono_thread_attach(MonoDomain *domain);
extern MonoThread *mono_thread_current(void);
extern MonoThread *mono_thread_get_main(void);
extern MonoImage *mono_image_loaded(const char *name);
extern MonoImage *mono_get_corlib(void);
extern MonoClass *mono_class_from_name(MonoImage *image, const char *nameSpace, const char *name);
extern MonoClass *mono_class_get_parent(MonoClass *klass);
extern MonoClass *mono_class_from_mono_type(MonoType *type);
extern MonoMethod *mono_class_get_method_from_name(MonoClass *klass, const char *name, int parameters);
extern MonoMethodSignature *mono_method_signature(MonoMethod *method);
extern uint32_t mono_method_get_flags(MonoMethod *method, uint32_t *implementationFlags);
extern uint32_t mono_signature_get_param_count(MonoMethodSignature *signature);
extern MonoType *mono_signature_get_params(MonoMethodSignature *signature, void **iterator);
extern MonoType *mono_signature_get_return_type(MonoMethodSignature *signature);
extern MonoType *mono_class_get_type(MonoClass *klass);
extern MonoObject *mono_type_get_object(MonoDomain *domain, MonoType *type);
extern MonoClass *mono_object_get_class(MonoObject *object);
extern MonoObject *mono_runtime_invoke(MonoMethod *method, void *instance, void **arguments, MonoObject **exception);
extern uint32_t mono_gchandle_new(MonoObject *object, int pinned);
extern MonoObject *mono_gchandle_get_target(uint32_t handle);
extern void mono_gchandle_free(uint32_t handle);

static atomic_int dispatchState;
static atomic_uint delegateHandle;
static atomic_int confirmedMainThread;
static _Atomic(ShellDispatchCallback) pendingCallback;

static int matches_signature(MonoMethod *method, int expectStatic, MonoClass *returnClass, size_t parameterCount, MonoClass *const *parameters) {
    if (!method) return 0;
    const uint32_t flags = mono_method_get_flags(method, NULL);
    if ((flags & 7u) != 6u || ((flags & 0x10u) != 0u) != (expectStatic != 0)) return 0;
    MonoMethodSignature *signature = mono_method_signature(method);
    if (!signature || mono_signature_get_param_count(signature) != parameterCount) return 0;
    MonoType *result = mono_signature_get_return_type(signature);
    if (!result || mono_class_from_mono_type(result) != returnClass) return 0;
    void *iterator = NULL;
    for (size_t index = 0; index < parameterCount; ++index) {
        MonoType *parameter = mono_signature_get_params(signature, &iterator);
        if (!parameter || mono_class_from_mono_type(parameter) != parameters[index]) return 0;
    }
    return 1;
}

static int invoke_checked(MonoMethod *method, MonoObject *instance, void **arguments, MonoObject **result) {
    MonoObject *exception = NULL;
    MonoObject *value = mono_runtime_invoke(method, instance, arguments, &exception);
    if (exception) return 0;
    if (result) *result = value;
    return 1;
}

static MonoImage *loaded_pui_image(void) {
    const char *const names[] = {"Sce.PlayStation.PUI", "Sce.PlayStation.PUI.dll", "Sce.PlayStation.HighLevel.UI2", "Sce.PlayStation.HighLevel.UI2.dll", NULL};
    for (size_t index = 0; names[index]; ++index) {
        MonoImage *image = mono_image_loaded(names[index]);
        if (image) return image;
    }
    return NULL;
}

static void release_delegate(void) {
    const uint32_t handle = atomic_exchange(&delegateHandle, 0);
    if (handle) mono_gchandle_free(handle);
}

static void shell_log_action(int matched) {
    sceKernelDebugOutText(0, matched ? "winshipping ShellUI dispatch: callback ran; Mono main thread match=1; no widget created\n" : "winshipping ShellUI dispatch: callback ran; Mono main thread match=0; no widget created\n");
}

static void shell_bitmap_action(int matched) {
    if (!matched) {
        sceKernelDebugOutText(0, "winshipping ShellUI bitmap probe: callback missed Mono main thread; no widget created\n");
        return;
    }
    const int result = shell_probe_show_bitmap_on_ui_thread();
    shell_log_number("winshipping ShellUI bitmap probe: manual show result=", result);
}

static void shell_hide_bitmap_action(int matched) {
    if (!matched) {
        sceKernelDebugOutText(0, "winshipping ShellUI bitmap probe: hide callback missed Mono main thread; bitmap retained\n");
        return;
    }
    const int result = shell_probe_hide_bitmap_on_ui_thread();
    shell_log_number("winshipping ShellUI bitmap probe: manual hide result=", result);
}

static __attribute__((force_align_arg_pointer)) void shell_dispatch_callback(void) {
    int expected = 2;
    if (!atomic_compare_exchange_strong(&dispatchState, &expected, 3)) return;
    MonoThread *current = mono_thread_current();
    MonoThread *main = mono_thread_get_main();
    const int matched = current && main && current == main;
    if (matched) atomic_store(&confirmedMainThread, 1);
    ShellDispatchCallback callback = atomic_exchange(&pendingCallback, NULL);
    if (callback) callback(matched);
    release_delegate();
    atomic_store(&dispatchState, 0);
    shell_receiver_after_dispatch(matched);
}

int shell_dispatch_is_pending(void) {
    return atomic_load(&dispatchState) != 0;
}

int shell_dispatch_ui_thread_confirmed(void) {
    return atomic_load(&confirmedMainThread);
}

int shell_dispatch_callback_pending(ShellDispatchCallback callback) {
    return callback && atomic_load(&pendingCallback) == callback;
}

int shell_dispatch_enqueue(ShellDispatchCallback callback, int requireConfirmed) {
    if (!shell_target_is_shellui()) return -1;
    if (!callback || (requireConfirmed && !shell_dispatch_ui_thread_confirmed())) return -11;
    int expected = 0;
    if (!atomic_compare_exchange_strong(&dispatchState, &expected, 1)) return -2;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain)) {
        atomic_store(&dispatchState, 0);
        return -3;
    }
    MonoImage *pui = loaded_pui_image();
    MonoImage *corlib = mono_get_corlib();
    if (!pui || !corlib) {
        atomic_store(&dispatchState, 0);
        return -4;
    }
    MonoClass *applicationClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "Application");
    MonoClass *sceneBaseClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "SceneBase");
    MonoClass *widgetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "Widget");
    MonoClass *marshalClass = mono_class_from_name(corlib, "System.Runtime.InteropServices", "Marshal");
    MonoClass *actionClass = mono_class_from_name(corlib, "System", "Action");
    MonoClass *delegateClass = mono_class_from_name(corlib, "System", "Delegate");
    MonoClass *typeClass = mono_class_from_name(corlib, "System", "Type");
    MonoClass *intPtrClass = mono_class_from_name(corlib, "System", "IntPtr");
    MonoClass *voidClass = mono_class_from_name(corlib, "System", "Void");
    if (!applicationClass || !sceneBaseClass || !widgetClass || !marshalClass || !actionClass || !delegateClass || !typeClass || !intPtrClass || !voidClass) {
        atomic_store(&dispatchState, 0);
        return -5;
    }
    MonoMethod *getInstance = mono_class_get_method_from_name(applicationClass, "get_Instance", 0);
    MonoMethod *getRootScene = mono_class_get_method_from_name(applicationClass, "get_RootScene", 0);
    MonoMethod *enqueue = mono_class_get_method_from_name(applicationClass, "EnqueueEventAction", 2);
    MonoMethod *getDelegate = mono_class_get_method_from_name(marshalClass, "GetDelegateForFunctionPointer", 2);
    MonoClass *const enqueueParameters[] = {widgetClass, actionClass};
    MonoClass *const marshalParameters[] = {intPtrClass, typeClass};
    if (!matches_signature(getInstance, 1, applicationClass, 0, NULL) || !matches_signature(getRootScene, 0, sceneBaseClass, 0, NULL) || !matches_signature(enqueue, 0, voidClass, 2, enqueueParameters) || !matches_signature(getDelegate, 1, delegateClass, 2, marshalParameters)) {
        atomic_store(&dispatchState, 0);
        return -6;
    }
    MonoObject *application = NULL;
    if (!invoke_checked(getInstance, NULL, NULL, &application) || !application) {
        atomic_store(&dispatchState, 0);
        return -7;
    }
    const uint32_t applicationHandle = mono_gchandle_new(application, 1);
    if (!applicationHandle) {
        atomic_store(&dispatchState, 0);
        return -8;
    }
    int result = -9;
    int enqueueAttempted = 0;
    MonoObject *scene = NULL;
    if (!invoke_checked(getRootScene, mono_gchandle_get_target(applicationHandle), NULL, &scene) || !scene) goto out_application;
    MonoClass *sceneClass = mono_object_get_class(scene);
    MonoMethod *getRootWidget = NULL;
    for (MonoClass *current = sceneClass; current; current = mono_class_get_parent(current)) {
        getRootWidget = mono_class_get_method_from_name(current, "get_RootWidget", 0);
        if (getRootWidget) break;
    }
    if (!matches_signature(getRootWidget, 0, widgetClass, 0, NULL)) goto out_application;
    const uint32_t sceneHandle = mono_gchandle_new(scene, 1);
    if (!sceneHandle) goto out_application;
    MonoObject *widget = NULL;
    if (!invoke_checked(getRootWidget, mono_gchandle_get_target(sceneHandle), NULL, &widget) || !widget) goto out_scene;
    const uint32_t widgetHandle = mono_gchandle_new(widget, 1);
    if (!widgetHandle) goto out_scene;
    MonoType *actionType = mono_class_get_type(actionClass);
    MonoObject *typeObject = actionType ? mono_type_get_object(domain, actionType) : NULL;
    if (!typeObject) goto out_widget;
    uintptr_t callbackAddress = (uintptr_t)&shell_dispatch_callback;
    void *delegateArguments[] = {&callbackAddress, typeObject};
    MonoObject *action = NULL;
    if (!invoke_checked(getDelegate, NULL, delegateArguments, &action) || !action || mono_object_get_class(action) != actionClass) goto out_widget;
    const uint32_t handle = mono_gchandle_new(action, 1);
    if (!handle) goto out_widget;
    atomic_store(&pendingCallback, callback);
    atomic_store(&delegateHandle, handle);
    atomic_store(&dispatchState, 2);
    void *enqueueArguments[] = {mono_gchandle_get_target(widgetHandle), mono_gchandle_get_target(handle)};
    enqueueAttempted = 1;
    if (!invoke_checked(enqueue, mono_gchandle_get_target(applicationHandle), enqueueArguments, NULL)) {
        result = -10;
        goto out_widget;
    }
    result = 0;
out_widget:
    mono_gchandle_free(widgetHandle);
out_scene:
    mono_gchandle_free(sceneHandle);
out_application:
    mono_gchandle_free(applicationHandle);
    if (result != 0 && !enqueueAttempted) {
        atomic_store(&pendingCallback, NULL);
        atomic_store(&dispatchState, 0);
    }
    return result;
}

int shell_probe_enqueue_log(void) {
    return shell_dispatch_enqueue(shell_log_action, 0);
}

int shell_probe_enqueue_bitmap(void) {
    return shell_dispatch_enqueue(shell_bitmap_action, 1);
}

int shell_probe_enqueue_hide_bitmap(void) {
    return shell_dispatch_enqueue(shell_hide_bitmap_action, 1);
}
