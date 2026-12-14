#include "ShellWidget.h"
#include "ShellTarget.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct MonoClass MonoClass;
typedef struct MonoMethod MonoMethod;
typedef struct MonoMethodSignature MonoMethodSignature;
typedef struct MonoType MonoType;
typedef struct MonoString MonoString;

extern MonoImage *mono_image_loaded(const char *name);
extern MonoClass *mono_class_from_name(MonoImage *image, const char *nameSpace, const char *name);
extern MonoClass *mono_class_get_parent(MonoClass *klass);
extern MonoClass *mono_class_from_mono_type(MonoType *type);
extern MonoClass *mono_get_string_class(void);
extern MonoClass *mono_object_get_class(MonoObject *object);
extern MonoMethod *mono_class_get_methods(MonoClass *klass, void **iterator);
extern const char *mono_method_get_name(MonoMethod *method);
extern uint32_t mono_method_get_flags(MonoMethod *method, uint32_t *implementationFlags);
extern MonoMethodSignature *mono_method_signature(MonoMethod *method);
extern uint32_t mono_signature_get_param_count(MonoMethodSignature *signature);
extern MonoType *mono_signature_get_params(MonoMethodSignature *signature, void **iterator);
extern MonoType *mono_signature_get_return_type(MonoMethodSignature *signature);
extern MonoString *mono_string_new(MonoDomain *domain, const char *text);
extern MonoObject *mono_runtime_invoke(MonoMethod *method, void *instance, void **arguments, MonoObject **exception);
extern uint32_t mono_gchandle_new(MonoObject *object, int pinned);
extern MonoObject *mono_gchandle_get_target(uint32_t handle);
extern void mono_gchandle_free(uint32_t handle);

static int class_is_a(MonoClass *actual, MonoClass *expected) {
    for (MonoClass *current = actual; current; current = mono_class_get_parent(current)) {
        if (current == expected) return 1;
    }
    return 0;
}

static MonoMethod *find_game_scene_method(MonoClass *manager, MonoClass *sceneClass, MonoClass *stringClass) {
    void *iterator = NULL;
    MonoMethod *method = NULL;
    MonoMethod *match = NULL;
    while ((method = mono_class_get_methods(manager, &iterator))) {
        const char *name = mono_method_get_name(method);
        if (!name || strcmp(name, "FindContainerSceneByPath") != 0) continue;
        const uint32_t flags = mono_method_get_flags(method, NULL);
        if ((flags & 7u) != 6u || (flags & 0x10u) == 0u) continue;
        MonoMethodSignature *signature = mono_method_signature(method);
        if (!signature || mono_signature_get_param_count(signature) != 1) continue;
        MonoType *returnType = mono_signature_get_return_type(signature);
        void *parameterIterator = NULL;
        MonoType *parameterType = mono_signature_get_params(signature, &parameterIterator);
        if (!returnType || !parameterType || !class_is_a(mono_class_from_mono_type(returnType), sceneClass) || mono_class_from_mono_type(parameterType) != stringClass) continue;
        if (match) return NULL;
        match = method;
    }
    return match;
}

static MonoMethod *find_root_widget_method(MonoClass *sceneClass, MonoClass *widgetClass) {
    MonoMethod *match = NULL;
    for (MonoClass *current = sceneClass; current; current = mono_class_get_parent(current)) {
        void *iterator = NULL;
        MonoMethod *method = NULL;
        while ((method = mono_class_get_methods(current, &iterator))) {
            const char *name = mono_method_get_name(method);
            if (!name || strcmp(name, "get_RootWidget") != 0) continue;
            const uint32_t flags = mono_method_get_flags(method, NULL);
            if ((flags & 7u) != 6u || (flags & 0x10u) != 0u) continue;
            MonoMethodSignature *signature = mono_method_signature(method);
            if (!signature || mono_signature_get_param_count(signature) != 0) continue;
            MonoType *returnType = mono_signature_get_return_type(signature);
            if (!returnType || mono_class_from_mono_type(returnType) != widgetClass) continue;
            if (match) return NULL;
            match = method;
        }
    }
    return match;
}

static MonoImage *loaded_image(const char *const *names) {
    for (size_t index = 0; names[index]; ++index) {
        MonoImage *image = mono_image_loaded(names[index]);
        if (image) return image;
    }
    return NULL;
}

uint32_t shell_widget_find_game_root_handle(MonoDomain *domain, MonoImage **puiImage) {
    if (!shell_target_is_shellui() || !domain || !puiImage) return 0;
    *puiImage = NULL;
    const char *const puiNames[] = {"Sce.PlayStation.PUI", "Sce.PlayStation.PUI.dll", NULL};
    const char *const appNames[] = {"app", "app.exe", NULL};
    MonoImage *pui = loaded_image(puiNames);
    MonoImage *application = loaded_image(appNames);
    if (!pui || !application) return 0;
    MonoClass *managerClass = mono_class_from_name(application, "Sce.Vsh.ShellUI.AppSystem", "LayerManager");
    MonoClass *sceneClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "Scene");
    MonoClass *widgetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "Widget");
    MonoClass *stringClass = mono_get_string_class();
    if (!managerClass || !sceneClass || !widgetClass || !stringClass) return 0;
    MonoMethod *findScene = find_game_scene_method(managerClass, sceneClass, stringClass);
    if (!findScene) return 0;
    MonoString *name = mono_string_new(domain, "Game");
    if (!name) return 0;
    uint32_t nameHandle = mono_gchandle_new((MonoObject *)name, 1);
    if (!nameHandle) return 0;
    void *arguments[] = {mono_gchandle_get_target(nameHandle)};
    MonoObject *exception = NULL;
    MonoObject *scene = mono_runtime_invoke(findScene, NULL, arguments, &exception);
    uint32_t sceneHandle = !exception && scene ? mono_gchandle_new(scene, 1) : 0;
    mono_gchandle_free(nameHandle);
    if (!sceneHandle) return 0;
    if (!class_is_a(mono_object_get_class(mono_gchandle_get_target(sceneHandle)), sceneClass)) {
        mono_gchandle_free(sceneHandle);
        return 0;
    }
    MonoMethod *getRootWidget = find_root_widget_method(mono_object_get_class(mono_gchandle_get_target(sceneHandle)), widgetClass);
    MonoObject *root = NULL;
    if (getRootWidget) root = mono_runtime_invoke(getRootWidget, mono_gchandle_get_target(sceneHandle), NULL, &exception);
    uint32_t rootHandle = getRootWidget && !exception && root ? mono_gchandle_new(root, 1) : 0;
    mono_gchandle_free(sceneHandle);
    if (!rootHandle) return 0;
    if (!class_is_a(mono_object_get_class(mono_gchandle_get_target(rootHandle)), widgetClass)) {
        mono_gchandle_free(rootHandle);
        return 0;
    }
    *puiImage = pui;
    return rootHandle;
}

int shell_widget_show(void) {
    return -11;
}

void shell_widget_hide(void) {
}

int shell_widget_has_handles(void) {
    return 0;
}
