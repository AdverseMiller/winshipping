#include "PuiInventory.h"
#include "ShellTarget.h"
#include "ShellLog.h"

#include <orbis/libkernel.h>

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct MonoDomain MonoDomain;
typedef struct MonoImage MonoImage;
typedef struct MonoClass MonoClass;
typedef struct MonoMethod MonoMethod;
typedef struct MonoProperty MonoProperty;
typedef struct MonoObject MonoObject;
typedef struct MonoThread MonoThread;

extern MonoDomain *mono_get_root_domain(void);
extern MonoThread *mono_thread_attach(MonoDomain *domain);
extern MonoThread *mono_thread_current(void);
extern MonoThread *mono_thread_get_main(void);
extern MonoImage *mono_image_loaded(const char *name);
extern MonoImage *mono_get_corlib(void);
extern MonoClass *mono_class_from_name(MonoImage *image, const char *nameSpace, const char *name);
extern MonoMethod *mono_class_get_method_from_name(MonoClass *klass, const char *name, int parameters);
extern MonoProperty *mono_class_get_property_from_name(MonoClass *klass, const char *name);
extern MonoMethod *mono_property_get_get_method(MonoProperty *property);
extern MonoObject *mono_runtime_invoke(MonoMethod *method, void *instance, void **arguments, MonoObject **exception);
extern MonoClass *mono_object_get_class(MonoObject *object);
extern const char *mono_class_get_name(MonoClass *klass);
extern const char *mono_class_get_namespace(MonoClass *klass);

static MonoImage *loaded_pui_image(void) {
    const char *const names[] = {"Sce.PlayStation.PUI", "Sce.PlayStation.PUI.dll", "Sce.PlayStation.HighLevel.UI2", "Sce.PlayStation.HighLevel.UI2.dll", NULL};
    for (size_t index = 0; names[index]; ++index) {
        MonoImage *image = mono_image_loaded(names[index]);
        if (image) return image;
    }
    return NULL;
}

int shell_probe_inspect_context(void) {
    if (!shell_target_is_shellui()) return -7;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain)) return -1;
    MonoThread *currentThread = mono_thread_current();
    MonoThread *mainThread = mono_thread_get_main();
    shell_log_number("winshipping PUI inventory: Mono main thread match=", currentThread && mainThread ? currentThread == mainThread : -1);
    MonoImage *pui = loaded_pui_image();
    if (!pui) { sceKernelDebugOutText(0, "winshipping PUI inventory: loaded PUI image missing\n"); return -2; }
    MonoClass *sync = mono_class_from_name(pui, "Sce.PlayStation.PUI", "UISynchronizationContext");
    MonoClass *application = mono_class_from_name(pui, "Sce.PlayStation.PUI", "Application");
    MonoClass *image = mono_class_from_name(pui, "Sce.PlayStation.PUI", "UIImage");
    MonoClass *asset = mono_class_from_name(pui, "Sce.PlayStation.PUI", "ImageAsset");
    MonoClass *imageBox = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "ImageBox");
    const bool methodsPresent = sync && application && image && asset && imageBox && mono_class_get_method_from_name(sync, "Post", 2) && mono_class_get_method_from_name(application, "get_Instance", 0) && mono_class_get_method_from_name(application, "EnqueueEventAction", 2) && mono_class_get_method_from_name(image, "Create", 2) && mono_class_get_method_from_name(imageBox, "set_Image", 1);
    shell_log_number("winshipping PUI inventory: expected classes/method counts=", methodsPresent ? 1 : 0);
    if (!methodsPresent) return -3;
    MonoImage *corlib = mono_get_corlib();
    MonoClass *contextClass = corlib ? mono_class_from_name(corlib, "System.Threading", "SynchronizationContext") : NULL;
    MonoProperty *current = contextClass ? mono_class_get_property_from_name(contextClass, "Current") : NULL;
    MonoMethod *getter = current ? mono_property_get_get_method(current) : NULL;
    if (!getter) return -4;
    MonoObject *exception = NULL;
    MonoObject *context = mono_runtime_invoke(getter, NULL, NULL, &exception);
    if (exception || !context) { sceKernelDebugOutText(0, "winshipping PUI inventory: current thread has no usable context\n"); return -5; }
    MonoClass *actual = mono_object_get_class(context);
    const char *name = actual ? mono_class_get_name(actual) : NULL;
    const char *nameSpace = actual ? mono_class_get_namespace(actual) : NULL;
    if (!name || !nameSpace || strcmp(name, "UISynchronizationContext") || strcmp(nameSpace, "Sce.PlayStation.PUI")) {
        sceKernelDebugOutText(0, "winshipping PUI inventory: current context is not PUI UISynchronizationContext; Post disabled\n");
        return -6;
    }
    sceKernelDebugOutText(0, "winshipping PUI inventory: UI context is present on this thread; Post remains disabled\n");
    return 0;
}
