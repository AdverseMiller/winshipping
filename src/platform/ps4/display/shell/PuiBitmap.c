#include "PuiBitmap.h"
#include "ShellUpdateHook.h"
#include "ShellTarget.h"
#include "ShellWidget.h"
#include "RetainedCanvas.h"
#include "MenuSeedPng.h"
#include "MenuTileBuffers.h"
#include "ShellMenuPlacement.h"
#include "ShellLog.h"
#include "../../transport/RasterWire.h"

#include <orbis/libkernel.h>

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef WINSHIPPING_SHELL_RETAINED_TEXTURE_EXPERIMENT
#define WINSHIPPING_SHELL_RETAINED_TEXTURE_EXPERIMENT 0
#endif

#ifndef WINSHIPPING_SHELL_MENU_MODE
#define WINSHIPPING_SHELL_MENU_MODE 0
#endif

#if WINSHIPPING_SHELL_RETAINED_TEXTURE_EXPERIMENT != 0 && WINSHIPPING_SHELL_RETAINED_TEXTURE_EXPERIMENT != 1
#error WINSHIPPING_SHELL_RETAINED_TEXTURE_EXPERIMENT must be 0 or 1
#endif

#ifndef WINSHIPPING_SHELL_MENU_SEED_PATH
#define WINSHIPPING_SHELL_MENU_SEED_PATH "/Temp/wsui-menu-seed-1920x1080.png"
#endif

typedef struct MonoMethod MonoMethod;
typedef struct MonoMethodSignature MonoMethodSignature;
typedef struct MonoType MonoType;
typedef struct MonoArray MonoArray;
typedef struct MonoThread MonoThread;
typedef struct MonoClass MonoClass;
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
extern MonoClass *mono_array_class_get(MonoClass *elementClass, uint32_t rank);
extern MonoClass *mono_get_byte_class(void);
extern MonoClass *mono_get_boolean_class(void);
extern MonoClass *mono_get_single_class(void);
extern MonoClass *mono_get_int32_class(void);
extern MonoClass *mono_get_string_class(void);
extern MonoClass *mono_get_uint32_class(void);
extern MonoClass *mono_get_uint64_class(void);
extern MonoClass *mono_get_void_class(void);
extern int mono_class_value_size(MonoClass *klass, int *alignment);
extern MonoClassField *mono_class_get_field_from_name(MonoClass *klass, const char *name);
extern uint32_t mono_field_get_flags(MonoClassField *field);
extern MonoType *mono_field_get_type(MonoClassField *field);
extern void mono_field_get_value(MonoObject *object, MonoClassField *field, void *value);
extern MonoObject *mono_field_get_value_object(MonoDomain *domain, MonoClassField *field, MonoObject *object);
extern void mono_field_set_value(MonoObject *object, MonoClassField *field, void *value);
extern void *mono_object_unbox(MonoObject *object);
extern MonoMethod *mono_class_get_methods(MonoClass *klass, void **iterator);
extern const char *mono_method_get_name(MonoMethod *method);
extern uint32_t mono_method_get_flags(MonoMethod *method, uint32_t *implementationFlags);
extern MonoMethodSignature *mono_method_signature(MonoMethod *method);
extern uint32_t mono_signature_get_param_count(MonoMethodSignature *signature);
extern MonoType *mono_signature_get_params(MonoMethodSignature *signature, void **iterator);
extern MonoType *mono_signature_get_return_type(MonoMethodSignature *signature);
extern MonoObject *mono_object_new(MonoDomain *domain, MonoClass *klass);
extern MonoString *mono_string_new(MonoDomain *domain, const char *value);
extern MonoArray *mono_array_new(MonoDomain *domain, MonoClass *elementClass, uintptr_t length);
extern char *mono_array_addr_with_size(MonoArray *array, int size, uintptr_t index);
extern MonoObject *mono_runtime_invoke(MonoMethod *method, void *instance, void **arguments, MonoObject **exception);
extern uint32_t mono_gchandle_new(MonoObject *object, int pinned);
extern MonoObject *mono_gchandle_get_target(uint32_t handle);
extern void mono_gchandle_free(uint32_t handle);

enum { SAMPLE_WIDTH = 16, SAMPLE_HEIGHT = 16, SAMPLE_CHANNELS = 4 };
enum { MENU_SEED_WIDTH = 1920, MENU_SEED_HEIGHT = 1080, MENU_CANVAS_WIDTH = 1920, MENU_CANVAS_HEIGHT = 1080, MENU_TILE_WIDTH = 960, MENU_TILE_HEIGHT = 540, MENU_TILE_COUNT = 4, MENU_ASSET_BUDGET = 40000000 };

#if WINSHIPPING_SHELL_MENU_MODE
static const char *const menuSeedPaths[MENU_TILE_COUNT] = {"/Temp/wsui-menu-seed-q0-960x540.png", "/Temp/wsui-menu-seed-q1-960x540.png", "/Temp/wsui-menu-seed-q2-960x540.png", "/Temp/wsui-menu-seed-q3-960x540.png"};
#endif

typedef struct MenuTile {
    ShellMenuTileBuffers pixels;
    uint32_t bufferHandle;
    uint32_t textureHandle;
    uint32_t assetHandle;
    uint32_t boxHandle;
    int appendAttempted;
} MenuTile;

static void fill_sample_rgba(uint8_t *pixels) {
    for (size_t y = 0; y < SAMPLE_HEIGHT; ++y) {
        for (size_t x = 0; x < SAMPLE_WIDTH; ++x) {
            const size_t offset = (y * SAMPLE_WIDTH + x) * SAMPLE_CHANNELS;
            const int border = x == 0 || y == 0 || x == SAMPLE_WIDTH - 1 || y == SAMPLE_HEIGHT - 1;
            const int cross = x == y || x + y == SAMPLE_WIDTH - 1;
            pixels[offset] = border ? 242 : cross ? 53 : 15;
            pixels[offset + 1] = border ? 184 : cross ? 206 : 25;
            pixels[offset + 2] = border ? 63 : cross ? 234 : 38;
            pixels[offset + 3] = 255;
        }
    }
}

static atomic_int bitmapActive;
static uint32_t rootHandle;
static uint32_t pixelHandle;
static uint32_t sparePixelHandle;
static uint32_t imageSizeHandle;
static uint32_t imageModeHandle;
static uint32_t imageHandle;
static uint32_t textureHandle;
static uint32_t assetHandle;
static uint32_t managerHandle;
static uint32_t boxHandle;
static int appendAttempted;
static MonoMethod *removeMethod;
static MonoMethod *parentMethod;
static MonoMethod *retainedImageConstructor;
static MonoMethod *retainedSetPixels;
static MonoMethod *retainedSetX;
static MonoMethod *retainedSetY;
static uint16_t retainedWidth;
static uint16_t retainedHeight;
static float menuCanvasX;
static float menuCanvasY;
static int retainedUpdatesDisabled;
static uint64_t lastRasterSequence;
static uint8_t *canvasPixels;
static size_t canvasCapacity;
static MenuTile menuTiles[MENU_TILE_COUNT];
static int menuTilesActive;

static int class_is_a(MonoClass *actual, MonoClass *expected) {
    for (MonoClass *current = actual; current; current = mono_class_get_parent(current)) {
        if (current == expected) return 1;
    }
    return 0;
}

static int method_matches(MonoMethod *method, int expectStatic, MonoClass *returnClass, size_t parameterCount, MonoClass *const *parameters) {
    if (!method) return 0;
    const uint32_t flags = mono_method_get_flags(method, NULL);
    if ((flags & 7u) != 6u || ((flags & 0x10u) != 0u) != (expectStatic != 0)) return 0;
    MonoMethodSignature *signature = mono_method_signature(method);
    if (!signature || mono_signature_get_param_count(signature) != parameterCount) return 0;
    MonoType *returnType = mono_signature_get_return_type(signature);
    if (!returnType || mono_class_from_mono_type(returnType) != returnClass) return 0;
    void *iterator = NULL;
    for (size_t index = 0; index < parameterCount; ++index) {
        MonoType *parameter = mono_signature_get_params(signature, &iterator);
        if (!parameter || mono_class_from_mono_type(parameter) != parameters[index]) return 0;
    }
    return 1;
}

static MonoMethod *find_method(MonoClass *klass, const char *name, int searchParents, int expectStatic, MonoClass *returnClass, size_t parameterCount, MonoClass *const *parameters) {
    for (MonoClass *current = klass; current; current = searchParents ? mono_class_get_parent(current) : NULL) {
        void *iterator = NULL;
        MonoMethod *method = NULL;
        while ((method = mono_class_get_methods(current, &iterator))) {
            const char *actualName = mono_method_get_name(method);
            if (actualName && strcmp(actualName, name) == 0 && method_matches(method, expectStatic, returnClass, parameterCount, parameters)) return method;
        }
    }
    return NULL;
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
        if (!signature || mono_signature_get_param_count(signature) != 0) continue;
        MonoType *returnType = mono_signature_get_return_type(signature);
        if (!returnType || mono_class_from_mono_type(returnType) != textureClass || match) return NULL;
        match = method;
    }
    return match;
}

static int invoke_checked(MonoMethod *method, MonoObject *instance, void **arguments, MonoObject **result) {
    MonoObject *exception = NULL;
    MonoObject *value = mono_runtime_invoke(method, instance, arguments, &exception);
    if (exception) return 0;
    if (result) *result = value;
    return 1;
}

#if WINSHIPPING_SHELL_MENU_MODE
static void set_menu_canvas_origin_on_ui_thread(MonoClass *widgetClass, MonoClass *floatClass) {
    menuCanvasX = 0.0f;
    menuCanvasY = 0.0f;
    MonoObject *root = rootHandle ? mono_gchandle_get_target(rootHandle) : NULL;
    MonoMethod *getWidth = find_method(widgetClass, "get_Width", 1, 0, floatClass, 0, NULL);
    MonoMethod *getHeight = find_method(widgetClass, "get_Height", 1, 0, floatClass, 0, NULL);
    MonoObject *widthResult = NULL;
    MonoObject *heightResult = NULL;
    if (!root || !getWidth || !getHeight || !invoke_checked(getWidth, root, NULL, &widthResult) || !invoke_checked(getHeight, root, NULL, &heightResult) || !widthResult || !heightResult) {
        sceKernelDebugOutText(0, "winshipping ShellUI menu: root size unavailable; canvas origin is zero\n");
        return;
    }
    const float *width = mono_object_unbox(widthResult);
    const float *height = mono_object_unbox(heightResult);
    if (!width || !height || !shell_menu_placement_for_root(*width, *height, &menuCanvasX, &menuCanvasY)) {
        sceKernelDebugOutText(0, "winshipping ShellUI menu: root size unsupported; canvas origin is zero\n");
        return;
    }
    shell_log_number("winshipping ShellUI menu: root width=", (int)*width);
    shell_log_number("winshipping ShellUI menu: root height=", (int)*height);
    shell_log_number("winshipping ShellUI menu: canvas x=", (int)menuCanvasX);
    shell_log_number("winshipping ShellUI menu: canvas y=", (int)menuCanvasY);
}
#endif

static MonoImage *loaded_core_image(void) {
    const char *const names[] = {"Sce.PlayStation.Core", "Sce.PlayStation.Core.dll", NULL};
    for (size_t index = 0; names[index]; ++index) {
        MonoImage *image = mono_image_loaded(names[index]);
        if (image) return image;
    }
    return NULL;
}

static void release_handles(void) {
    for (size_t index = 0; index < MENU_TILE_COUNT; ++index) {
        MenuTile *tile = &menuTiles[index];
        if (tile->boxHandle) mono_gchandle_free(tile->boxHandle);
        if (tile->assetHandle) mono_gchandle_free(tile->assetHandle);
        if (tile->textureHandle) mono_gchandle_free(tile->textureHandle);
        if (tile->bufferHandle) mono_gchandle_free(tile->bufferHandle);
        shell_menu_tile_buffers_release(&tile->pixels);
        memset(tile, 0, sizeof(*tile));
    }
    if (boxHandle) mono_gchandle_free(boxHandle);
    if (assetHandle) mono_gchandle_free(assetHandle);
    if (managerHandle) mono_gchandle_free(managerHandle);
    if (textureHandle) mono_gchandle_free(textureHandle);
    if (imageHandle) mono_gchandle_free(imageHandle);
    if (imageSizeHandle) mono_gchandle_free(imageSizeHandle);
    if (imageModeHandle) mono_gchandle_free(imageModeHandle);
    if (pixelHandle) mono_gchandle_free(pixelHandle);
    if (sparePixelHandle) mono_gchandle_free(sparePixelHandle);
    if (rootHandle) mono_gchandle_free(rootHandle);
    boxHandle = 0;
    assetHandle = 0;
    managerHandle = 0;
    textureHandle = 0;
    imageHandle = 0;
    imageSizeHandle = 0;
    imageModeHandle = 0;
    pixelHandle = 0;
    sparePixelHandle = 0;
    rootHandle = 0;
    appendAttempted = 0;
    removeMethod = NULL;
    parentMethod = NULL;
    retainedImageConstructor = NULL;
    retainedSetPixels = NULL;
    retainedSetX = NULL;
    retainedSetY = NULL;
    retainedWidth = 0;
    retainedHeight = 0;
    menuCanvasX = 0.0f;
    menuCanvasY = 0.0f;
    free(canvasPixels);
    canvasPixels = NULL;
    canvasCapacity = 0;
    menuTilesActive = 0;
    atomic_store(&bitmapActive, 0);
}

static int prepare_canvas(const ShellRetainedCanvas *layout, const uint8_t *pixels, size_t length, uint16_t width, uint16_t height) {
    const size_t canvasLength = (size_t)layout->width * layout->height * SAMPLE_CHANNELS;
    if (canvasLength > canvasCapacity) {
        uint8_t *next = realloc(canvasPixels, canvasLength);
        if (!next) return 0;
        canvasPixels = next;
        canvasCapacity = canvasLength;
    }
    if (layout->pixelX == 0 && layout->pixelY == 0 && width == layout->width && height == layout->height && length == canvasLength) {
        memcpy(canvasPixels, pixels, canvasLength);
        return 1;
    }
    return shell_retained_canvas_copy(layout, pixels, length, width, height, canvasPixels, canvasLength);
}

int shell_bitmap_is_active(void) {
    return atomic_load(&bitmapActive);
}

int shell_probe_hide_bitmap_on_ui_thread(void) {
    if (!shell_target_is_shellui()) return -1;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain) || !mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    if (!atomic_load(&bitmapActive)) return 0;
    if (menuTilesActive) {
        for (size_t index = 0; index < MENU_TILE_COUNT; ++index) {
            MenuTile *tile = &menuTiles[index];
            if (!tile->appendAttempted) continue;
            MonoObject *box = tile->boxHandle ? mono_gchandle_get_target(tile->boxHandle) : NULL;
            if (!box || !removeMethod || !parentMethod) return -3;
            MonoObject *parent = NULL;
            if (!invoke_checked(parentMethod, box, NULL, &parent)) return -4;
            if (parent && !invoke_checked(removeMethod, box, NULL, NULL)) return -4;
            if (!invoke_checked(parentMethod, box, NULL, &parent) || parent) return -5;
            tile->appendAttempted = 0;
        }
    }
    if (appendAttempted) {
        MonoObject *box = boxHandle ? mono_gchandle_get_target(boxHandle) : NULL;
        if (!box || !removeMethod || !parentMethod) return -3;
        if (!invoke_checked(removeMethod, box, NULL, NULL)) return -4;
        MonoObject *parent = NULL;
        if (!invoke_checked(parentMethod, box, NULL, &parent) || parent) return -5;
    }
    release_handles();
    sceKernelDebugOutText(0, "winshipping ShellUI bitmap probe: removed and released roots on Mono main thread\n");
    return 0;
}

static int show_pixels_on_ui_thread(const uint8_t *sourcePixels, size_t sourceLength, uint16_t imageWidth, uint16_t imageHeight, float screenX, float screenY) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain) || !mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    if (!sourcePixels || imageWidth == 0 || imageHeight == 0 || sourceLength != (size_t)imageWidth * imageHeight * SAMPLE_CHANNELS || sourceLength > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return -6;
    int expected = 0;
    if (!atomic_compare_exchange_strong(&bitmapActive, &expected, 1)) return -3;
    int result = -4;
    MonoImage *pui = NULL;
    rootHandle = shell_widget_find_game_root_handle(domain, &pui);
    if (!rootHandle || !pui) {
        result = SHELL_BITMAP_ROOT_UNAVAILABLE;
        goto fail;
    }
    MonoImage *core = loaded_core_image();
    if (!core) goto fail;
    MonoClass *imageClass = mono_class_from_name(core, "Sce.PlayStation.Core.Imaging", "Image");
    MonoClass *imageModeClass = mono_class_from_name(core, "Sce.PlayStation.Core.Imaging", "ImageMode");
    MonoClass *imageSizeClass = mono_class_from_name(core, "Sce.PlayStation.Core.Imaging", "ImageSize");
    MonoClass *textureClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture");
    MonoClass *texture2dClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture2D");
    MonoClass *assetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "ImageAsset");
    MonoClass *boxClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "ImageBox");
    MonoClass *widgetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "Widget");
    MonoClass *widgetBaseClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "WidgetBase");
    MonoClass *byteClass = mono_get_byte_class();
    MonoClass *byteArrayClass = byteClass ? mono_array_class_get(byteClass, 1) : NULL;
    MonoClass *boolClass = mono_get_boolean_class();
    MonoClass *floatClass = mono_get_single_class();
    MonoClass *intClass = mono_get_int32_class();
    MonoClass *voidClass = mono_get_void_class();
    int modeAlignment = 0;
    int sizeAlignment = 0;
    if (!imageClass || !imageModeClass || !imageSizeClass || !textureClass || !texture2dClass || !assetClass || !boxClass || !widgetClass || !widgetBaseClass || !byteArrayClass || !boolClass || !floatClass || !intClass || !voidClass || mono_class_value_size(imageModeClass, &modeAlignment) != 4 || mono_class_value_size(imageSizeClass, &sizeAlignment) != 8 || !class_is_a(texture2dClass, textureClass) || !class_is_a(boxClass, widgetClass) || !class_is_a(mono_object_get_class(mono_gchandle_get_target(rootHandle)), widgetClass)) goto fail;
    MonoClassField *rgbaField = mono_class_get_field_from_name(imageModeClass, "Rgba");
    MonoClassField *widthField = mono_class_get_field_from_name(imageSizeClass, "Width");
    MonoClassField *heightField = mono_class_get_field_from_name(imageSizeClass, "Height");
    if (!rgbaField || !widthField || !heightField || (mono_field_get_flags(rgbaField) & 0x57u) != 0x56u || (mono_field_get_flags(widthField) & 0x17u) != 0x06u || (mono_field_get_flags(heightField) & 0x17u) != 0x06u || mono_class_from_mono_type(mono_field_get_type(rgbaField)) != imageModeClass || mono_class_from_mono_type(mono_field_get_type(widthField)) != intClass || mono_class_from_mono_type(mono_field_get_type(heightField)) != intClass) goto fail;
    MonoClass *const imageParameters[] = {imageModeClass, imageSizeClass, byteArrayClass};
    MonoClass *const textureParameters[] = {imageClass, boolClass};
    MonoClass *const assetParameters[] = {textureClass};
    MonoClass *const boxImageParameters[] = {assetClass};
    MonoClass *const floatParameters[] = {floatClass};
    MonoClass *const childParameters[] = {widgetClass};
    MonoClass *const setPixelsParameters[] = {intClass, imageClass};
    MonoMethod *imageConstructor = find_method(imageClass, ".ctor", 0, 0, voidClass, 3, imageParameters);
    MonoMethod *textureConstructor = find_method(texture2dClass, ".ctor", 0, 0, voidClass, 2, textureParameters);
    MonoMethod *assetConstructor = find_method(assetClass, ".ctor", 0, 0, voidClass, 1, assetParameters);
    MonoMethod *boxConstructor = find_method(boxClass, ".ctor", 0, 0, voidClass, 0, NULL);
    MonoMethod *setImage = find_method(boxClass, "set_Image", 0, 0, voidClass, 1, boxImageParameters);
    MonoMethod *setX = find_method(boxClass, "set_X", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setY = find_method(boxClass, "set_Y", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setWidth = find_method(boxClass, "set_Width", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setHeight = find_method(boxClass, "set_Height", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *append = find_method(widgetClass, "AppendChild", 0, 0, voidClass, 1, childParameters);
    MonoMethod *setPixels = find_method(texture2dClass, "SetPixels", 0, 0, voidClass, 2, setPixelsParameters);
    removeMethod = find_method(widgetClass, "RemoveFromParent", 0, 0, voidClass, 0, NULL);
    parentMethod = find_method(widgetClass, "get_ParentBase", 0, 0, widgetBaseClass, 0, NULL);
    if (!imageConstructor || !textureConstructor || !assetConstructor || !boxConstructor || !setImage || !setX || !setY || !setWidth || !setHeight || !append || !removeMethod || !parentMethod) goto fail;
    MonoArray *pixels = mono_array_new(domain, byteClass, sourceLength);
    if (!pixels) goto fail;
    pixelHandle = mono_gchandle_new((MonoObject *)pixels, 1);
    if (!pixelHandle) goto fail;
    char *pixelBytes = mono_array_addr_with_size((MonoArray *)mono_gchandle_get_target(pixelHandle), 1, 0);
    if (!pixelBytes) goto fail;
    memcpy(pixelBytes, sourcePixels, sourceLength);
    MonoObject *modeObject = mono_field_get_value_object(domain, rgbaField, NULL);
    if (!modeObject) goto fail;
    imageModeHandle = mono_gchandle_new(modeObject, 1);
    if (!imageModeHandle || mono_object_get_class(mono_gchandle_get_target(imageModeHandle)) != imageModeClass) goto fail;
    void *modeBytes = mono_object_unbox(mono_gchandle_get_target(imageModeHandle));
    if (!modeBytes) goto fail;
    uint32_t rgbaMode = 0;
    memcpy(&rgbaMode, modeBytes, sizeof(rgbaMode));
    MonoObject *imageSize = mono_object_new(domain, imageSizeClass);
    if (!imageSize) goto fail;
    imageSizeHandle = mono_gchandle_new(imageSize, 1);
    if (!imageSizeHandle) goto fail;
    int widthValue = imageWidth;
    int heightValue = imageHeight;
    int checkedWidth = 0;
    int checkedHeight = 0;
    mono_field_set_value(mono_gchandle_get_target(imageSizeHandle), widthField, &widthValue);
    mono_field_set_value(mono_gchandle_get_target(imageSizeHandle), heightField, &heightValue);
    mono_field_get_value(mono_gchandle_get_target(imageSizeHandle), widthField, &checkedWidth);
    mono_field_get_value(mono_gchandle_get_target(imageSizeHandle), heightField, &checkedHeight);
    if (checkedWidth != imageWidth || checkedHeight != imageHeight) goto fail;
    void *sizeBytes = mono_object_unbox(mono_gchandle_get_target(imageSizeHandle));
    if (!sizeBytes) goto fail;
    MonoObject *image = mono_object_new(domain, imageClass);
    if (!image) goto fail;
    imageHandle = mono_gchandle_new(image, 1);
    if (!imageHandle) goto fail;
    void *imageArguments[] = {&rgbaMode, sizeBytes, mono_gchandle_get_target(pixelHandle)};
    if (!invoke_checked(imageConstructor, mono_gchandle_get_target(imageHandle), imageArguments, NULL)) goto fail;
    MonoObject *texture = mono_object_new(domain, texture2dClass);
    if (!texture) goto fail;
    textureHandle = mono_gchandle_new(texture, 1);
    if (!textureHandle) goto fail;
    uint8_t mipmaps = 0;
    void *textureArguments[] = {mono_gchandle_get_target(imageHandle), &mipmaps};
    if (!invoke_checked(textureConstructor, mono_gchandle_get_target(textureHandle), textureArguments, NULL)) goto fail;
    MonoObject *asset = mono_object_new(domain, assetClass);
    if (!asset) goto fail;
    assetHandle = mono_gchandle_new(asset, 1);
    if (!assetHandle) goto fail;
    void *assetArguments[] = {mono_gchandle_get_target(textureHandle)};
    if (!invoke_checked(assetConstructor, mono_gchandle_get_target(assetHandle), assetArguments, NULL)) goto fail;
    MonoObject *box = mono_object_new(domain, boxClass);
    if (!box) goto fail;
    boxHandle = mono_gchandle_new(box, 1);
    if (!boxHandle || !invoke_checked(boxConstructor, mono_gchandle_get_target(boxHandle), NULL, NULL)) goto fail;
    float x = screenX;
    float y = screenY;
    float width = imageWidth;
    float height = imageHeight;
    void *xArguments[] = {&x};
    void *yArguments[] = {&y};
    void *widthArguments[] = {&width};
    void *heightArguments[] = {&height};
    void *setImageArguments[] = {mono_gchandle_get_target(assetHandle)};
    if (!invoke_checked(setX, mono_gchandle_get_target(boxHandle), xArguments, NULL) || !invoke_checked(setY, mono_gchandle_get_target(boxHandle), yArguments, NULL) || !invoke_checked(setWidth, mono_gchandle_get_target(boxHandle), widthArguments, NULL) || !invoke_checked(setHeight, mono_gchandle_get_target(boxHandle), heightArguments, NULL) || !invoke_checked(setImage, mono_gchandle_get_target(boxHandle), setImageArguments, NULL)) goto fail;
    void *appendArguments[] = {mono_gchandle_get_target(boxHandle)};
    appendAttempted = 1;
    if (!invoke_checked(append, mono_gchandle_get_target(rootHandle), appendArguments, NULL)) {
        result = -5;
        goto fail;
    }
    retainedImageConstructor = imageConstructor;
    retainedSetPixels = setPixels;
    retainedSetX = setX;
    retainedSetY = setY;
    retainedWidth = imageWidth;
    retainedHeight = imageHeight;
    sceKernelDebugOutText(0, "winshipping ShellUI bitmap probe: ImageBox appended to Game root\n");
    return 0;
fail:
    if (!appendAttempted) release_handles();
    return result;
}

#if !WINSHIPPING_SHELL_MENU_MODE
static int show_file_backed_canvas_on_ui_thread(const uint8_t *sourcePixels, size_t sourceLength) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain) || !mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    if (!sourcePixels || sourceLength != (size_t)MENU_SEED_WIDTH * MENU_SEED_HEIGHT * SAMPLE_CHANNELS) return -6;
    int expected = 0;
    if (!atomic_compare_exchange_strong(&bitmapActive, &expected, 1)) return -3;
    int result = -40;
    MonoImage *pui = NULL;
    rootHandle = shell_widget_find_game_root_handle(domain, &pui);
    if (!rootHandle || !pui) {
        result = SHELL_BITMAP_ROOT_UNAVAILABLE;
        goto fail;
    }
    MonoImage *core = loaded_core_image();
    if (!core) goto fail;
    MonoClass *managerClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "AssetManager");
    MonoClass *assetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "ImageAsset");
    MonoClass *boxClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "ImageBox");
    MonoClass *widgetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "Widget");
    MonoClass *widgetBaseClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "WidgetBase");
    MonoClass *textureClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture");
    MonoClass *texture2dClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture2D");
    MonoClass *imageClass = mono_class_from_name(core, "Sce.PlayStation.Core.Imaging", "Image");
    MonoClass *imageModeClass = mono_class_from_name(core, "Sce.PlayStation.Core.Imaging", "ImageMode");
    MonoClass *imageSizeClass = mono_class_from_name(core, "Sce.PlayStation.Core.Imaging", "ImageSize");
    MonoClass *stringClass = mono_get_string_class();
    MonoClass *uintClass = mono_get_uint32_class();
    MonoClass *floatClass = mono_get_single_class();
    MonoClass *intClass = mono_get_int32_class();
    MonoClass *voidClass = mono_get_void_class();
    MonoClass *byteClass = mono_get_byte_class();
    MonoClass *byteArrayClass = byteClass ? mono_array_class_get(byteClass, 1) : NULL;
    int modeAlignment = 0;
    int sizeAlignment = 0;
    if (!managerClass || !assetClass || !boxClass || !widgetClass || !widgetBaseClass || !textureClass || !texture2dClass || !imageClass || !imageModeClass || !imageSizeClass || !stringClass || !uintClass || !floatClass || !intClass || !voidClass || !byteArrayClass || mono_class_value_size(imageModeClass, &modeAlignment) != 4 || mono_class_value_size(imageSizeClass, &sizeAlignment) != 8 || !class_is_a(texture2dClass, textureClass) || !class_is_a(boxClass, widgetClass) || !class_is_a(mono_object_get_class(mono_gchandle_get_target(rootHandle)), widgetClass)) goto fail;
    MonoClass *const managerParameters[] = {stringClass, uintClass};
    MonoClass *const assetPathParameters[] = {stringClass};
    MonoClass *const boxImageParameters[] = {assetClass};
    MonoClass *const floatParameters[] = {floatClass};
    MonoClass *const childParameters[] = {widgetClass};
    MonoClass *const imageParameters[] = {imageModeClass, imageSizeClass, byteArrayClass};
    MonoClass *const setPixelsParameters[] = {intClass, imageClass};
    MonoMethod *managerConstructor = find_method(managerClass, ".ctor", 0, 0, voidClass, 2, managerParameters);
    MonoMethod *loadImageAsset = find_method(managerClass, "LoadImageAsset", 0, 0, assetClass, 1, assetPathParameters);
    MonoMethod *getWidth = find_method(assetClass, "get_Width", 0, 0, intClass, 0, NULL);
    MonoMethod *getHeight = find_method(assetClass, "get_Height", 0, 0, intClass, 0, NULL);
    MonoMethod *getTexture = find_internal_texture_getter(assetClass, textureClass);
    MonoMethod *imageConstructor = find_method(imageClass, ".ctor", 0, 0, voidClass, 3, imageParameters);
    MonoMethod *setPixels = find_method(texture2dClass, "SetPixels", 0, 0, voidClass, 2, setPixelsParameters);
    MonoMethod *boxConstructor = find_method(boxClass, ".ctor", 0, 0, voidClass, 0, NULL);
    MonoMethod *setImage = find_method(boxClass, "set_Image", 0, 0, voidClass, 1, boxImageParameters);
    MonoMethod *setX = find_method(boxClass, "set_X", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setY = find_method(boxClass, "set_Y", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setWidth = find_method(boxClass, "set_Width", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setHeight = find_method(boxClass, "set_Height", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *append = find_method(widgetClass, "AppendChild", 0, 0, voidClass, 1, childParameters);
    removeMethod = find_method(widgetClass, "RemoveFromParent", 0, 0, voidClass, 0, NULL);
    parentMethod = find_method(widgetClass, "get_ParentBase", 0, 0, widgetBaseClass, 0, NULL);
    if (!managerConstructor || !loadImageAsset || !getWidth || !getHeight || !getTexture || !imageConstructor || !setPixels || !boxConstructor || !setImage || !setX || !setY || !setWidth || !setHeight || !append || !removeMethod || !parentMethod) goto fail;
#if WINSHIPPING_SHELL_MENU_MODE
    set_menu_canvas_origin_on_ui_thread(widgetClass, floatClass);
#endif
    MonoObject *manager = mono_object_new(domain, managerClass);
    if (!manager || !(managerHandle = mono_gchandle_new(manager, 1))) goto fail;
    MonoString *managerName = mono_string_new(domain, "Winshipping.Menu.AssetManager");
    if (!managerName) goto fail;
    uint32_t nameHandle = mono_gchandle_new((MonoObject *)managerName, 1);
    if (!nameHandle) goto fail;
    uint32_t budget = MENU_ASSET_BUDGET;
    void *constructorArguments[] = {mono_gchandle_get_target(nameHandle), &budget};
    const int constructed = invoke_checked(managerConstructor, mono_gchandle_get_target(managerHandle), constructorArguments, NULL);
    mono_gchandle_free(nameHandle);
    if (!constructed) goto fail;
    if (shell_menu_seed_ensure(WINSHIPPING_SHELL_MENU_SEED_PATH) != 0) goto fail;
    MonoString *path = mono_string_new(domain, WINSHIPPING_SHELL_MENU_SEED_PATH);
    if (!path) goto fail;
    uint32_t pathHandle = mono_gchandle_new((MonoObject *)path, 1);
    if (!pathHandle) goto fail;
    void *loadArguments[] = {mono_gchandle_get_target(pathHandle)};
    MonoObject *asset = NULL;
    const int loaded = invoke_checked(loadImageAsset, mono_gchandle_get_target(managerHandle), loadArguments, &asset);
    mono_gchandle_free(pathHandle);
    if (!loaded || !asset || !(assetHandle = mono_gchandle_new(asset, 1))) goto fail;
    MonoObject *widthObject = NULL;
    MonoObject *heightObject = NULL;
    if (!invoke_checked(getWidth, asset, NULL, &widthObject) || !widthObject) goto fail;
    int *widthValue = mono_object_unbox(widthObject);
    if (!widthValue || *widthValue != MENU_SEED_WIDTH) goto fail;
    if (!invoke_checked(getHeight, asset, NULL, &heightObject) || !heightObject) goto fail;
    int *heightValue = mono_object_unbox(heightObject);
    if (!heightValue || *heightValue != MENU_SEED_HEIGHT) goto fail;
    MonoObject *texture = NULL;
    if (!invoke_checked(getTexture, asset, NULL, &texture) || !texture || !class_is_a(mono_object_get_class(texture), texture2dClass) || !(textureHandle = mono_gchandle_new(texture, 1))) goto fail;
    MonoClassField *rgbaField = mono_class_get_field_from_name(imageModeClass, "Rgba");
    MonoClassField *widthField = mono_class_get_field_from_name(imageSizeClass, "Width");
    MonoClassField *heightField = mono_class_get_field_from_name(imageSizeClass, "Height");
    if (!rgbaField || !widthField || !heightField || (mono_field_get_flags(rgbaField) & 0x57u) != 0x56u || (mono_field_get_flags(widthField) & 0x17u) != 0x06u || (mono_field_get_flags(heightField) & 0x17u) != 0x06u || mono_class_from_mono_type(mono_field_get_type(rgbaField)) != imageModeClass || mono_class_from_mono_type(mono_field_get_type(widthField)) != intClass || mono_class_from_mono_type(mono_field_get_type(heightField)) != intClass) goto fail;
    MonoArray *pixels = mono_array_new(domain, byteClass, sourceLength);
    if (!pixels || !(pixelHandle = mono_gchandle_new((MonoObject *)pixels, 1))) goto fail;
    char *pixelBytes = mono_array_addr_with_size((MonoArray *)mono_gchandle_get_target(pixelHandle), 1, 0);
    if (!pixelBytes) goto fail;
    memcpy(pixelBytes, sourcePixels, sourceLength);
    MonoObject *mode = mono_field_get_value_object(domain, rgbaField, NULL);
    if (!mode || !(imageModeHandle = mono_gchandle_new(mode, 1))) goto fail;
    MonoObject *size = mono_object_new(domain, imageSizeClass);
    if (!size || !(imageSizeHandle = mono_gchandle_new(size, 1))) goto fail;
    int imageWidth = MENU_SEED_WIDTH;
    int imageHeight = MENU_SEED_HEIGHT;
    mono_field_set_value(mono_gchandle_get_target(imageSizeHandle), widthField, &imageWidth);
    mono_field_set_value(mono_gchandle_get_target(imageSizeHandle), heightField, &imageHeight);
    int checkedWidth = 0;
    int checkedHeight = 0;
    mono_field_get_value(mono_gchandle_get_target(imageSizeHandle), widthField, &checkedWidth);
    mono_field_get_value(mono_gchandle_get_target(imageSizeHandle), heightField, &checkedHeight);
    if (checkedWidth != MENU_SEED_WIDTH || checkedHeight != MENU_SEED_HEIGHT) goto fail;
    void *modeBytes = mono_object_unbox(mono_gchandle_get_target(imageModeHandle));
    void *sizeBytes = mono_object_unbox(mono_gchandle_get_target(imageSizeHandle));
    if (!modeBytes || !sizeBytes) goto fail;
    uint32_t rgbaMode = 0;
    memcpy(&rgbaMode, modeBytes, sizeof(rgbaMode));
    MonoObject *image = mono_object_new(domain, imageClass);
    if (!image || !(imageHandle = mono_gchandle_new(image, 1))) goto fail;
    void *imageArguments[] = {&rgbaMode, sizeBytes, mono_gchandle_get_target(pixelHandle)};
    if (!invoke_checked(imageConstructor, mono_gchandle_get_target(imageHandle), imageArguments, NULL)) goto fail;
    MonoArray *sparePixels = mono_array_new(domain, byteClass, sourceLength);
    if (!sparePixels || !(sparePixelHandle = mono_gchandle_new((MonoObject *)sparePixels, 1))) goto fail;
    char *spareBytes = mono_array_addr_with_size((MonoArray *)mono_gchandle_get_target(sparePixelHandle), 1, 0);
    if (!spareBytes) goto fail;
    memcpy(spareBytes, sourcePixels, sourceLength);
    MonoObject *box = mono_object_new(domain, boxClass);
    if (!box || !(boxHandle = mono_gchandle_new(box, 1)) || !invoke_checked(boxConstructor, mono_gchandle_get_target(boxHandle), NULL, NULL)) goto fail;
    float x = menuCanvasX;
    float y = menuCanvasY;
    float boxWidth = MENU_SEED_WIDTH;
    float boxHeight = MENU_SEED_HEIGHT;
    void *xArguments[] = {&x};
    void *yArguments[] = {&y};
    void *widthArguments[] = {&boxWidth};
    void *heightArguments[] = {&boxHeight};
    void *setImageArguments[] = {mono_gchandle_get_target(assetHandle)};
    if (!invoke_checked(setX, mono_gchandle_get_target(boxHandle), xArguments, NULL) || !invoke_checked(setY, mono_gchandle_get_target(boxHandle), yArguments, NULL) || !invoke_checked(setWidth, mono_gchandle_get_target(boxHandle), widthArguments, NULL) || !invoke_checked(setHeight, mono_gchandle_get_target(boxHandle), heightArguments, NULL) || !invoke_checked(setImage, mono_gchandle_get_target(boxHandle), setImageArguments, NULL)) goto fail;
    void *appendArguments[] = {mono_gchandle_get_target(boxHandle)};
    appendAttempted = 1;
    if (!invoke_checked(append, mono_gchandle_get_target(rootHandle), appendArguments, NULL)) {
        result = -5;
        goto fail;
    }
    int mipLevel = 0;
    void *pixelArguments[] = {&mipLevel, mono_gchandle_get_target(imageHandle)};
    if (!invoke_checked(setPixels, mono_gchandle_get_target(textureHandle), pixelArguments, NULL)) goto fail;
    retainedImageConstructor = imageConstructor;
    retainedSetPixels = setPixels;
    retainedSetX = setX;
    retainedSetY = setY;
    retainedWidth = MENU_SEED_WIDTH;
    retainedHeight = MENU_SEED_HEIGHT;
    sceKernelDebugOutText(0, "winshipping ShellUI menu canvas: file-backed texture attached\n");
    return 0;
fail:
    if (!appendAttempted) release_handles();
    return result;
}
#endif

#if WINSHIPPING_SHELL_MENU_MODE
static int copy_menu_tile(const uint8_t *sourcePixels, size_t sourceLength, size_t index, uint8_t *destination) {
    const size_t tileBytes = (size_t)MENU_TILE_WIDTH * MENU_TILE_HEIGHT * SAMPLE_CHANNELS;
    if (!sourcePixels || !destination || sourceLength != (size_t)MENU_CANVAS_WIDTH * MENU_CANVAS_HEIGHT * SAMPLE_CHANNELS || index >= MENU_TILE_COUNT) return 0;
    const size_t firstX = (index % 2u) * MENU_TILE_WIDTH;
    const size_t firstY = (index / 2u) * MENU_TILE_HEIGHT;
    const size_t rowBytes = tileBytes / MENU_TILE_HEIGHT;
    for (size_t row = 0; row < MENU_TILE_HEIGHT; ++row) memcpy(destination + row * rowBytes, sourcePixels + ((firstY + row) * MENU_CANVAS_WIDTH + firstX) * SAMPLE_CHANNELS, rowBytes);
    return 1;
}

static int create_menu_tile_on_ui_thread(MonoDomain *domain, MonoClass *assetClass, MonoClass *boxClass, MonoClass *texture2dClass, MonoClass *bufferClass, MonoClassField *addressField, MonoClassField *sizeField, MonoMethod *loadImageAsset, MonoMethod *getWidth, MonoMethod *getHeight, MonoMethod *getTexture, MonoMethod *boxConstructor, MonoMethod *setImage, MonoMethod *setX, MonoMethod *setY, MonoMethod *setWidth, MonoMethod *setHeight, MonoMethod *append, MonoMethod *setPixels, const uint8_t *sourcePixels, size_t sourceLength, size_t index) {
    MenuTile *tile = &menuTiles[index];
    const size_t tileBytes = (size_t)MENU_TILE_WIDTH * MENU_TILE_HEIGHT * SAMPLE_CHANNELS;
    if (!shell_menu_tile_buffers_init(&tile->pixels, tileBytes) || shell_menu_tile_seed_ensure(menuSeedPaths[index]) != 0 || !copy_menu_tile(sourcePixels, sourceLength, index, tile->pixels.upload)) return -1;
    MonoString *path = mono_string_new(domain, menuSeedPaths[index]);
    if (!path) return -1;
    uint32_t pathHandle = mono_gchandle_new((MonoObject *)path, 1);
    if (!pathHandle) return -1;
    void *loadArguments[] = {mono_gchandle_get_target(pathHandle)};
    MonoObject *asset = NULL;
    const int loaded = invoke_checked(loadImageAsset, mono_gchandle_get_target(managerHandle), loadArguments, &asset);
    mono_gchandle_free(pathHandle);
    if (!loaded || !asset || !(tile->assetHandle = mono_gchandle_new(asset, 1))) return -1;
    MonoObject *widthObject = NULL;
    MonoObject *heightObject = NULL;
    if (!invoke_checked(getWidth, asset, NULL, &widthObject) || !widthObject || !invoke_checked(getHeight, asset, NULL, &heightObject) || !heightObject) return -1;
    int *widthValue = mono_object_unbox(widthObject);
    int *heightValue = mono_object_unbox(heightObject);
    if (!widthValue || !heightValue || *widthValue != MENU_TILE_WIDTH || *heightValue != MENU_TILE_HEIGHT) return -1;
    MonoObject *texture = NULL;
    if (!invoke_checked(getTexture, asset, NULL, &texture) || !texture || !class_is_a(mono_object_get_class(texture), texture2dClass)) return -1;
    for (size_t previous = 0; previous < index; ++previous) if (texture == mono_gchandle_get_target(menuTiles[previous].textureHandle)) return -1;
    if (!(tile->textureHandle = mono_gchandle_new(texture, 1))) return -1;
    MonoObject *buffer = mono_object_new(domain, bufferClass);
    if (!buffer || !(tile->bufferHandle = mono_gchandle_new(buffer, 1))) return -1;
    uint64_t address = (uint64_t)(uintptr_t)tile->pixels.upload;
    uint32_t size = (uint32_t)tileBytes;
    mono_field_set_value(mono_gchandle_get_target(tile->bufferHandle), addressField, &address);
    mono_field_set_value(mono_gchandle_get_target(tile->bufferHandle), sizeField, &size);
    uint64_t checkedAddress = 0;
    uint32_t checkedSize = 0;
    mono_field_get_value(mono_gchandle_get_target(tile->bufferHandle), addressField, &checkedAddress);
    mono_field_get_value(mono_gchandle_get_target(tile->bufferHandle), sizeField, &checkedSize);
    if (checkedAddress != address || checkedSize != size) return -1;
    MonoObject *box = mono_object_new(domain, boxClass);
    if (!box || !(tile->boxHandle = mono_gchandle_new(box, 1)) || !invoke_checked(boxConstructor, mono_gchandle_get_target(tile->boxHandle), NULL, NULL)) return -1;
    float x = menuCanvasX + (float)((index % 2u) * MENU_TILE_WIDTH);
    float y = menuCanvasY + (float)((index / 2u) * MENU_TILE_HEIGHT);
    float width = MENU_TILE_WIDTH;
    float height = MENU_TILE_HEIGHT;
    void *xArguments[] = {&x};
    void *yArguments[] = {&y};
    void *widthArguments[] = {&width};
    void *heightArguments[] = {&height};
    void *setImageArguments[] = {mono_gchandle_get_target(tile->assetHandle)};
    if (!invoke_checked(setX, mono_gchandle_get_target(tile->boxHandle), xArguments, NULL) || !invoke_checked(setY, mono_gchandle_get_target(tile->boxHandle), yArguments, NULL) || !invoke_checked(setWidth, mono_gchandle_get_target(tile->boxHandle), widthArguments, NULL) || !invoke_checked(setHeight, mono_gchandle_get_target(tile->boxHandle), heightArguments, NULL) || !invoke_checked(setImage, mono_gchandle_get_target(tile->boxHandle), setImageArguments, NULL)) return -1;
    void *appendArguments[] = {mono_gchandle_get_target(tile->boxHandle)};
    tile->appendAttempted = 1;
    if (!invoke_checked(append, mono_gchandle_get_target(rootHandle), appendArguments, NULL)) return -1;
    int mipLevel = 0;
    void *bufferBytes = mono_object_unbox(mono_gchandle_get_target(tile->bufferHandle));
    if (!bufferBytes) return -1;
    void *pixelArguments[] = {&mipLevel, bufferBytes};
    if (!invoke_checked(setPixels, mono_gchandle_get_target(tile->textureHandle), pixelArguments, NULL)) return -1;
    shell_menu_tile_buffers_commit(&tile->pixels);
    return 0;
}

static int show_tiled_menu_canvas_on_ui_thread(const uint8_t *sourcePixels, size_t sourceLength) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain) || !mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    if (!sourcePixels || sourceLength != (size_t)MENU_CANVAS_WIDTH * MENU_CANVAS_HEIGHT * SAMPLE_CHANNELS) return -6;
    int expected = 0;
    if (!atomic_compare_exchange_strong(&bitmapActive, &expected, 1)) return -3;
    menuTilesActive = 1;
    int result = -40;
    MonoImage *pui = NULL;
    rootHandle = shell_widget_find_game_root_handle(domain, &pui);
    if (!rootHandle || !pui) { result = SHELL_BITMAP_ROOT_UNAVAILABLE; goto fail; }
    MonoImage *core = loaded_core_image();
    if (!core) goto fail;
    MonoClass *managerClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "AssetManager");
    MonoClass *assetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "ImageAsset");
    MonoClass *boxClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "ImageBox");
    MonoClass *widgetClass = mono_class_from_name(pui, "Sce.PlayStation.PUI.UI2", "Widget");
    MonoClass *widgetBaseClass = mono_class_from_name(pui, "Sce.PlayStation.PUI", "WidgetBase");
    MonoClass *textureClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture");
    MonoClass *texture2dClass = mono_class_from_name(core, "Sce.PlayStation.Core.Graphics", "Texture2D");
    MonoClass *bufferClass = mono_class_from_name(core, "Sce.PlayStation.Core", "UnmanagedBuffer");
    MonoClass *stringClass = mono_get_string_class();
    MonoClass *uintClass = mono_get_uint32_class();
    MonoClass *ulongClass = mono_get_uint64_class();
    MonoClass *floatClass = mono_get_single_class();
    MonoClass *intClass = mono_get_int32_class();
    MonoClass *voidClass = mono_get_void_class();
    int bufferAlignment = 0;
    if (!managerClass || !assetClass || !boxClass || !widgetClass || !widgetBaseClass || !textureClass || !texture2dClass || !bufferClass || !stringClass || !uintClass || !ulongClass || !floatClass || !intClass || !voidClass || mono_class_value_size(bufferClass, &bufferAlignment) < 12 || !class_is_a(texture2dClass, textureClass) || !class_is_a(boxClass, widgetClass) || !class_is_a(mono_object_get_class(mono_gchandle_get_target(rootHandle)), widgetClass)) goto fail;
    MonoClass *const managerParameters[] = {stringClass, uintClass};
    MonoClass *const assetPathParameters[] = {stringClass};
    MonoClass *const boxImageParameters[] = {assetClass};
    MonoClass *const floatParameters[] = {floatClass};
    MonoClass *const childParameters[] = {widgetClass};
    MonoClass *const setPixelsParameters[] = {intClass, bufferClass};
    MonoMethod *managerConstructor = find_method(managerClass, ".ctor", 0, 0, voidClass, 2, managerParameters);
    MonoMethod *loadImageAsset = find_method(managerClass, "LoadImageAsset", 0, 0, assetClass, 1, assetPathParameters);
    MonoMethod *getWidth = find_method(assetClass, "get_Width", 0, 0, intClass, 0, NULL);
    MonoMethod *getHeight = find_method(assetClass, "get_Height", 0, 0, intClass, 0, NULL);
    MonoMethod *getTexture = find_internal_texture_getter(assetClass, textureClass);
    MonoMethod *setPixels = find_method(texture2dClass, "SetPixels", 0, 0, voidClass, 2, setPixelsParameters);
    MonoMethod *boxConstructor = find_method(boxClass, ".ctor", 0, 0, voidClass, 0, NULL);
    MonoMethod *setImage = find_method(boxClass, "set_Image", 0, 0, voidClass, 1, boxImageParameters);
    MonoMethod *setX = find_method(boxClass, "set_X", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setY = find_method(boxClass, "set_Y", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setWidth = find_method(boxClass, "set_Width", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *setHeight = find_method(boxClass, "set_Height", 1, 0, voidClass, 1, floatParameters);
    MonoMethod *append = find_method(widgetClass, "AppendChild", 0, 0, voidClass, 1, childParameters);
    removeMethod = find_method(widgetClass, "RemoveFromParent", 0, 0, voidClass, 0, NULL);
    parentMethod = find_method(widgetClass, "get_ParentBase", 0, 0, widgetBaseClass, 0, NULL);
    if (!managerConstructor || !loadImageAsset || !getWidth || !getHeight || !getTexture || !setPixels || !boxConstructor || !setImage || !setX || !setY || !setWidth || !setHeight || !append || !removeMethod || !parentMethod) goto fail;
    MonoClassField *addressField = mono_class_get_field_from_name(bufferClass, "address");
    MonoClassField *sizeField = mono_class_get_field_from_name(bufferClass, "size");
    if (!addressField || !sizeField || mono_class_from_mono_type(mono_field_get_type(addressField)) != ulongClass || mono_class_from_mono_type(mono_field_get_type(sizeField)) != uintClass) goto fail;
    set_menu_canvas_origin_on_ui_thread(widgetClass, floatClass);
    MonoObject *manager = mono_object_new(domain, managerClass);
    if (!manager || !(managerHandle = mono_gchandle_new(manager, 1))) goto fail;
    MonoString *managerName = mono_string_new(domain, "Winshipping.Menu.TiledAssetManager");
    if (!managerName) goto fail;
    uint32_t nameHandle = mono_gchandle_new((MonoObject *)managerName, 1);
    if (!nameHandle) goto fail;
    uint32_t budget = MENU_ASSET_BUDGET;
    void *constructorArguments[] = {mono_gchandle_get_target(nameHandle), &budget};
    const int constructed = invoke_checked(managerConstructor, mono_gchandle_get_target(managerHandle), constructorArguments, NULL);
    mono_gchandle_free(nameHandle);
    if (!constructed) goto fail;
    for (size_t index = 0; index < MENU_TILE_COUNT; ++index) {
        if (create_menu_tile_on_ui_thread(domain, assetClass, boxClass, texture2dClass, bufferClass, addressField, sizeField, loadImageAsset, getWidth, getHeight, getTexture, boxConstructor, setImage, setX, setY, setWidth, setHeight, append, setPixels, sourcePixels, sourceLength, index) != 0) goto fail;
    }
    retainedSetPixels = setPixels;
    retainedWidth = MENU_CANVAS_WIDTH;
    retainedHeight = MENU_CANVAS_HEIGHT;
    sceKernelDebugOutText(0, "winshipping ShellUI menu canvas: four retained tiles attached\n");
    return 0;
fail:
    if (shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
    return result;
}

static int update_tiled_menu_canvas_on_ui_thread(const uint8_t *sourcePixels, size_t sourceLength) {
    if (!atomic_load(&bitmapActive) || !menuTilesActive || !retainedSetPixels) return -8;
    if (!mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    for (size_t index = 0; index < MENU_TILE_COUNT; ++index) {
        MenuTile *tile = &menuTiles[index];
        if (!copy_menu_tile(sourcePixels, sourceLength, index, tile->pixels.upload)) return -8;
        const int changed = shell_menu_tile_buffers_changed(&tile->pixels);
        if (changed < 0) return -8;
        if (!changed) continue;
        MonoObject *texture = tile->textureHandle ? mono_gchandle_get_target(tile->textureHandle) : NULL;
        MonoObject *buffer = tile->bufferHandle ? mono_gchandle_get_target(tile->bufferHandle) : NULL;
        if (!texture || !buffer) return -8;
        int mipLevel = 0;
        void *bufferBytes = mono_object_unbox(buffer);
        if (!bufferBytes) return -8;
        void *pixelArguments[] = {&mipLevel, bufferBytes};
        if (!invoke_checked(retainedSetPixels, texture, pixelArguments, NULL)) return -8;
        shell_menu_tile_buffers_commit(&tile->pixels);
    }
    return 0;
}
#endif

static int update_pixels_on_ui_thread(const uint8_t *sourcePixels, size_t sourceLength, float screenX, float screenY) {
    if (!sourcePixels || !sourceLength || sourceLength != (size_t)retainedWidth * retainedHeight * SAMPLE_CHANNELS || !atomic_load(&bitmapActive) || !retainedImageConstructor || !retainedSetPixels || !retainedSetX || !retainedSetY) return -8;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    MonoObject *oldImage = imageHandle ? mono_gchandle_get_target(imageHandle) : NULL;
    MonoObject *texture = textureHandle ? mono_gchandle_get_target(textureHandle) : NULL;
    MonoObject *box = boxHandle ? mono_gchandle_get_target(boxHandle) : NULL;
    MonoObject *mode = imageModeHandle ? mono_gchandle_get_target(imageModeHandle) : NULL;
    MonoObject *size = imageSizeHandle ? mono_gchandle_get_target(imageSizeHandle) : NULL;
    MonoClass *byteClass = mono_get_byte_class();
    MonoClass *imageClass = oldImage ? mono_object_get_class(oldImage) : NULL;
    if (!imageClass || !texture || !box || !mode || !size || !byteClass) return -8;
    if (sparePixelHandle) {
        MonoArray *sparePixels = (MonoArray *)mono_gchandle_get_target(sparePixelHandle);
        char *spareBytes = sparePixels ? mono_array_addr_with_size(sparePixels, 1, 0) : NULL;
        if (!spareBytes) return -8;
        memcpy(spareBytes, sourcePixels, sourceLength);
        void *modeBytes = mono_object_unbox(mode);
        void *sizeBytes = mono_object_unbox(size);
        if (!modeBytes || !sizeBytes) return -8;
        uint32_t rgbaMode = 0;
        memcpy(&rgbaMode, modeBytes, sizeof(rgbaMode));
        MonoObject *nextImage = mono_object_new(domain, imageClass);
        if (!nextImage) return -8;
        uint32_t nextImageHandle = mono_gchandle_new(nextImage, 1);
        if (!nextImageHandle) return -8;
        void *imageArguments[] = {&rgbaMode, sizeBytes, mono_gchandle_get_target(sparePixelHandle)};
        if (!invoke_checked(retainedImageConstructor, mono_gchandle_get_target(nextImageHandle), imageArguments, NULL)) {
            mono_gchandle_free(nextImageHandle);
            return -8;
        }
        int mipLevel = 0;
        void *setPixelsArguments[] = {&mipLevel, mono_gchandle_get_target(nextImageHandle)};
        if (!invoke_checked(retainedSetPixels, texture, setPixelsArguments, NULL)) {
            mono_gchandle_free(nextImageHandle);
            return -8;
        }
        float x = screenX;
        float y = screenY;
        void *xArguments[] = {&x};
        void *yArguments[] = {&y};
        if (!invoke_checked(retainedSetX, box, xArguments, NULL) || !invoke_checked(retainedSetY, box, yArguments, NULL)) {
            mono_gchandle_free(nextImageHandle);
            return -8;
        }
        const uint32_t previousPixelHandle = pixelHandle;
        mono_gchandle_free(imageHandle);
        pixelHandle = sparePixelHandle;
        imageHandle = nextImageHandle;
        sparePixelHandle = previousPixelHandle;
        return 0;
    }
    void *modeBytes = mono_object_unbox(mode);
    void *sizeBytes = mono_object_unbox(size);
    if (!modeBytes || !sizeBytes) return -8;
    uint32_t rgbaMode = 0;
    memcpy(&rgbaMode, modeBytes, sizeof(rgbaMode));
    uint32_t nextPixelHandle = 0;
    uint32_t nextImageHandle = 0;
    MonoArray *pixels = mono_array_new(domain, byteClass, sourceLength);
    if (!pixels) goto fail;
    nextPixelHandle = mono_gchandle_new((MonoObject *)pixels, 1);
    if (!nextPixelHandle) goto fail;
    MonoArray *rootedPixels = (MonoArray *)mono_gchandle_get_target(nextPixelHandle);
    if (!rootedPixels) goto fail;
    char *pixelBytes = mono_array_addr_with_size(rootedPixels, 1, 0);
    if (!pixelBytes) goto fail;
    memcpy(pixelBytes, sourcePixels, sourceLength);
    MonoObject *image = mono_object_new(domain, imageClass);
    if (!image) goto fail;
    nextImageHandle = mono_gchandle_new(image, 1);
    if (!nextImageHandle) goto fail;
    MonoObject *rootedImage = mono_gchandle_get_target(nextImageHandle);
    if (!rootedImage) goto fail;
    void *imageArguments[] = {&rgbaMode, sizeBytes, mono_gchandle_get_target(nextPixelHandle)};
    if (!invoke_checked(retainedImageConstructor, rootedImage, imageArguments, NULL)) goto fail;
    int mipLevel = 0;
    void *setPixelsArguments[] = {&mipLevel, rootedImage};
    if (!invoke_checked(retainedSetPixels, texture, setPixelsArguments, NULL)) goto fail;
    float x = screenX;
    float y = screenY;
    void *xArguments[] = {&x};
    void *yArguments[] = {&y};
    if (!invoke_checked(retainedSetX, box, xArguments, NULL) || !invoke_checked(retainedSetY, box, yArguments, NULL)) goto fail;
    mono_gchandle_free(imageHandle);
    mono_gchandle_free(pixelHandle);
    imageHandle = nextImageHandle;
    pixelHandle = nextPixelHandle;
    return 0;
fail:
    if (nextImageHandle) mono_gchandle_free(nextImageHandle);
    if (nextPixelHandle) mono_gchandle_free(nextPixelHandle);
    return -8;
}

int shell_probe_show_bitmap_on_ui_thread(void) {
    uint8_t sample[SAMPLE_WIDTH * SAMPLE_HEIGHT * SAMPLE_CHANNELS];
    fill_sample_rgba(sample);
    return show_pixels_on_ui_thread(sample, sizeof(sample), SAMPLE_WIDTH, SAMPLE_HEIGHT, 24.0f, 116.0f);
}

int shell_probe_show_raster_on_ui_thread(const void *frame, size_t frameLength) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    MonoDomain *domain = mono_get_root_domain();
    if (!domain || !mono_thread_attach(domain) || !mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    WinshippingPs4RasterHeader header;
    if (winshipping_ps4_validate_raster_frame(frame, frameLength, lastRasterSequence, &header) != WINSHIPPING_PS4_RASTER_NONE) return -6;
    if (header.pixelBytes == 0) {
        if (atomic_load(&bitmapActive) && shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
        lastRasterSequence = header.sequence;
        return 0;
    }
    const uint8_t *pixels = (const uint8_t *)frame + sizeof(header);
    if (header.viewportWidth == MENU_SEED_WIDTH && header.viewportHeight == MENU_SEED_HEIGHT) {
#if WINSHIPPING_SHELL_MENU_MODE
        if (header.contentX != 0 || header.contentY != 0 || header.contentWidth != MENU_CANVAS_WIDTH || header.contentHeight != MENU_CANVAS_HEIGHT) return -6;
        if (atomic_load(&bitmapActive) && menuTilesActive && retainedSetPixels) {
            const int updated = update_tiled_menu_canvas_on_ui_thread(pixels, header.pixelBytes);
            if (updated == 0) lastRasterSequence = header.sequence;
            return updated;
        }
        if (atomic_load(&bitmapActive) && shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
        const int result = show_tiled_menu_canvas_on_ui_thread(pixels, header.pixelBytes);
        if (result == 0) lastRasterSequence = header.sequence;
        return result;
#else
        ShellRetainedCanvas layout = {0, 0, MENU_SEED_WIDTH, MENU_SEED_HEIGHT, header.contentX, header.contentY, 0};
        if (!prepare_canvas(&layout, pixels, header.pixelBytes, header.contentWidth, header.contentHeight)) return -8;
        if (atomic_load(&bitmapActive) && managerHandle && retainedSetPixels) {
            const int updated = update_pixels_on_ui_thread(canvasPixels, (size_t)MENU_SEED_WIDTH * MENU_SEED_HEIGHT * SAMPLE_CHANNELS, menuCanvasX, menuCanvasY);
            if (updated == 0) {
                lastRasterSequence = header.sequence;
                return 0;
            }
            if (shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
            return updated;
        }
        if (atomic_load(&bitmapActive) && shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
        const int result = show_file_backed_canvas_on_ui_thread(canvasPixels, (size_t)MENU_SEED_WIDTH * MENU_SEED_HEIGHT * SAMPLE_CHANNELS);
        if (result == 0) lastRasterSequence = header.sequence;
        return result;
#endif
    }
    if (WINSHIPPING_SHELL_RETAINED_TEXTURE_EXPERIMENT && !retainedUpdatesDisabled) {
        ShellRetainedRect rect = {header.viewportWidth, header.viewportHeight, header.contentX, header.contentY, header.contentWidth, header.contentHeight};
        ShellRetainedCanvas layout;
        if (!shell_retained_canvas_plan(rect, atomic_load(&bitmapActive) ? retainedWidth : 0, atomic_load(&bitmapActive) ? retainedHeight : 0, &layout)) return -8;
        if (atomic_load(&bitmapActive) && layout.reusable && retainedSetPixels) {
            if (!prepare_canvas(&layout, pixels, header.pixelBytes, header.contentWidth, header.contentHeight)) return -8;
            const int updated = update_pixels_on_ui_thread(canvasPixels, (size_t)layout.width * layout.height * SAMPLE_CHANNELS, layout.x, layout.y);
            if (updated == 0) {
                lastRasterSequence = header.sequence;
                return 0;
            }
            retainedUpdatesDisabled = 1;
            if (shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
            return updated;
        }
        if (atomic_load(&bitmapActive) && shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
        if (!prepare_canvas(&layout, pixels, header.pixelBytes, header.contentWidth, header.contentHeight)) return -8;
        const int result = show_pixels_on_ui_thread(canvasPixels, (size_t)layout.width * layout.height * SAMPLE_CHANNELS, layout.width, layout.height, layout.x, layout.y);
        if (result == 0) lastRasterSequence = header.sequence;
        return result;
    }
    if (atomic_load(&bitmapActive) && shell_probe_hide_bitmap_on_ui_thread() != 0) return -7;
    const int result = show_pixels_on_ui_thread(pixels, header.pixelBytes, header.contentWidth, header.contentHeight, header.contentX, header.contentY);
    if (result == 0) lastRasterSequence = header.sequence;
    return result;
}

int shell_bitmap_show_received_frame_on_ui_thread(void *frame, size_t frameLength) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    if (!mono_thread_current() || mono_thread_current() != mono_thread_get_main()) return -2;
    if (lastRasterSequence == UINT64_MAX || winshipping_ps4_validate_raster_frame(frame, frameLength, 0, NULL) != WINSHIPPING_PS4_RASTER_NONE) return -6;
    WinshippingPs4RasterHeader header;
    memcpy(&header, frame, sizeof(header));
    header.sequence = lastRasterSequence + 1;
    memcpy(frame, &header, sizeof(header));
    return shell_probe_show_raster_on_ui_thread(frame, frameLength);
}
