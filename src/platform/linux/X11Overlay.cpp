#include "platform/linux/X11Overlay.hpp"
#include "platform/linux/X11DirtyImage.hpp"

#include "overlay/BoxFrame.hpp"
#include "ui/UiDrawList.hpp"

#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xrender.h>
#include <X11/extensions/shape.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <string_view>
#include <vector>

namespace Winshipping::Linux {
namespace {

constexpr unsigned MaximumDimension = 8192;
constexpr std::uint64_t MaximumPixels = 16ULL * 1024 * 1024;
std::once_flag xErrorHandlerOnce;
std::atomic<Display*> overlayDisplay{};
XErrorHandler previousXErrorHandler{};

int handleXError(Display* display, XErrorEvent* event) {
    if (display == overlayDisplay.load(std::memory_order_acquire) && event && event->error_code == BadWindow) {
        switch (event->request_code) {
            case X_GetWindowAttributes:
            case X_QueryTree:
            case X_GetProperty:
            case X_TranslateCoords:
                return 0;
            default:
                break;
        }
    }
    if (previousXErrorHandler) return previousXErrorHandler(display, event);
    std::abort();
}

bool titleContains(std::string_view candidate, std::string_view wanted) {
    if (wanted.empty()) return false;
    const auto equalFolded = [](char left, char right) { return std::tolower(static_cast<unsigned char>(left)) == std::tolower(static_cast<unsigned char>(right)); };
    return std::search(candidate.begin(), candidate.end(), wanted.begin(), wanted.end(), equalFolded) != candidate.end();
}

bool windowTitleMatches(Display* display, Window window, Atom netWmName, Atom utf8String, std::string_view wanted) {
    Atom actualType{};
    int actualFormat{};
    unsigned long items{};
    unsigned long remaining{};
    unsigned char* bytes{};
    if (XGetWindowProperty(display, window, netWmName, 0, 128, False, utf8String, &actualType, &actualFormat, &items, &remaining, &bytes) == Success && bytes) {
        const bool matches = actualFormat == 8 && titleContains(std::string_view(reinterpret_cast<char*>(bytes), items), wanted);
        XFree(bytes);
        if (matches) return true;
    }
    char* name{};
    if (!XFetchName(display, window, &name) || !name) return false;
    const bool matches = titleContains(name, wanted);
    XFree(name);
    return matches;
}

Window findWindowByTitle(Display* display, Window parent, Window root, Atom netWmName, Atom utf8String, std::string_view title, unsigned depth, unsigned& budget) {
    if (!budget || depth > 8) return None;
    --budget;
    if (parent != root && windowTitleMatches(display, parent, netWmName, utf8String, title)) {
        XWindowAttributes attributes{};
        if (XGetWindowAttributes(display, parent, &attributes) && attributes.map_state == IsViewable) return parent;
    }
    Window foundRoot{};
    Window foundParent{};
    Window* children{};
    unsigned count{};
    if (!XQueryTree(display, parent, &foundRoot, &foundParent, &children, &count)) return None;
    Window found = None;
    for (unsigned index = count; index > 0 && !found; --index) found = findWindowByTitle(display, children[index - 1], root, netWmName, utf8String, title, depth + 1, budget);
    if (children) XFree(children);
    return found;
}

bool validSize(unsigned width, unsigned height) { return width && height && width <= MaximumDimension && height <= MaximumDimension && static_cast<std::uint64_t>(width) * height <= MaximumPixels; }

std::uint32_t argbPixel(std::uint32_t color) {
    // XRender ARGB32 compositors expect the color channels to be premultiplied by alpha.
    const std::uint32_t alpha = ((color >> 30U) & 3U) * 85U;
    const auto component = [alpha](std::uint32_t value) { return (((value * 255U + 511U) / 1023U) * alpha + 127U) / 255U; };
    return (alpha << 24U) | (component((color >> 20U) & 1023U) << 16U) | (component((color >> 10U) & 1023U) << 8U) | component(color & 1023U);
}

struct PixelSurface {
    std::uint32_t* pixels{};
    unsigned width{};
    unsigned height{};
};

void emitPixel(void* context, int x, int y, std::uint32_t color) {
    auto& surface = *static_cast<PixelSurface*>(context);
    if (x < 0 || y < 0 || static_cast<unsigned>(x) >= surface.width || static_cast<unsigned>(y) >= surface.height) return;
    surface.pixels[static_cast<std::size_t>(y) * surface.width + static_cast<unsigned>(x)] = argbPixel(color);
}

void emitSpan(void* context, int x, int y, unsigned length, std::uint32_t color) {
    auto& surface = *static_cast<PixelSurface*>(context);
    if (x < 0 || y < 0 || static_cast<unsigned>(x) >= surface.width || static_cast<unsigned>(y) >= surface.height || !length) return;
    const unsigned count = std::min(length, surface.width - static_cast<unsigned>(x));
    std::fill_n(surface.pixels + static_cast<std::size_t>(y) * surface.width + static_cast<unsigned>(x), count, argbPixel(color));
}

}

struct X11Overlay::State {
    mutable std::mutex mutex;
    Display* display{};
    Visual* visual{};
    int screen{};
    Window root{};
    Window window{};
    Window target{};
    Colormap colormap{};
    GC gc{};
    XImage* image{};
    Atom netWmName{};
    Atom utf8String{};
    std::string targetTitle;
    std::vector<std::uint32_t> pixels;
    std::vector<std::uint32_t> previousPixels;
    std::chrono::steady_clock::time_point nextSearch{};
    OverlayViewport size{};
    int left{};
    int top{};
    bool mapped{};
    bool previousValid{};

    void hide() {
        if (display && window && mapped) XUnmapWindow(display, window);
        mapped = false;
        previousValid = false;
        size = {};
    }

    void closeImage() {
        if (image) {
            // XImage borrows vector storage, so its destructor must not free the pixel buffer.
            image->data = nullptr;
            XDestroyImage(image);
            image = nullptr;
        }
        pixels.clear();
        previousPixels.clear();
        previousValid = false;
    }

    void close() {
        closeImage();
        if (display && gc) XFreeGC(display, gc);
        if (display && window) XDestroyWindow(display, window);
        if (display && colormap) XFreeColormap(display, colormap);
        if (display) {
            XSync(display, False);
            Display* closingDisplay = display;
            XCloseDisplay(display);
            overlayDisplay.compare_exchange_strong(closingDisplay, nullptr, std::memory_order_acq_rel);
        }
        display = nullptr;
        visual = nullptr;
        screen = 0;
        root = None;
        window = None;
        target = None;
        colormap = None;
        gc = nullptr;
        netWmName = None;
        utf8String = None;
        targetTitle.clear();
        nextSearch = {};
        size = {};
        left = 0;
        top = 0;
        mapped = false;
    }

    bool ensureWindow(int x, int y, unsigned width, unsigned height) {
        if (!validSize(width, height)) return false;
        if (!window) {
            colormap = XCreateColormap(display, root, visual, AllocNone);
            if (!colormap) return false;
            XSetWindowAttributes attributes{};
            attributes.override_redirect = True;
            attributes.colormap = colormap;
            attributes.background_pixel = 0;
            attributes.border_pixel = 0;
            window = XCreateWindow(display, root, x, y, width, height, 0, 32, InputOutput, visual, CWOverrideRedirect | CWColormap | CWBackPixel | CWBorderPixel, &attributes);
            if (!window) return false;
            XStoreName(display, window, "Winshipping Linux Overlay");
            gc = XCreateGC(display, window, 0, nullptr);
            if (!gc) return false;
            const XserverRegion empty = XFixesCreateRegion(display, nullptr, 0);
            if (!empty) return false;
            XFixesSetWindowShapeRegion(display, window, ShapeInput, 0, 0, empty);
            XFixesDestroyRegion(display, empty);
        }
        if (size.width != width || size.height != height) {
            closeImage();
            pixels.assign(static_cast<std::size_t>(width) * height, 0);
            previousPixels.assign(pixels.size(), 0);
            image = XCreateImage(display, visual, 32, ZPixmap, 0, reinterpret_cast<char*>(pixels.data()), width, height, 32, 0);
            if (!image || image->bytes_per_line != static_cast<int>(width * sizeof(std::uint32_t))) { closeImage(); return false; }
            XMoveResizeWindow(display, window, x, y, width, height);
            size = {width, height};
            left = x;
            top = y;
        } else if (left != x || top != y) {
            XMoveWindow(display, window, x, y);
            left = x;
            top = y;
        }
        if (!mapped) {
            XMapRaised(display, window);
            mapped = true;
        }
        return true;
    }

    bool updateTarget() {
        if (!display) return false;
        if (!target && !targetTitle.empty() && std::chrono::steady_clock::now() >= nextSearch) {
            unsigned budget = 4096;
            target = findWindowByTitle(display, root, root, netWmName, utf8String, targetTitle, 0, budget);
            nextSearch = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        }
        if (!target) { hide(); return false; }
        XWindowAttributes attributes{};
        Window child{};
        int x{};
        int y{};
        if (!XGetWindowAttributes(display, target, &attributes)) { hide(); target = None; return false; }
        if (attributes.map_state != IsViewable || !XTranslateCoordinates(display, target, root, 0, 0, &x, &y, &child) || !validSize(static_cast<unsigned>(attributes.width), static_cast<unsigned>(attributes.height))) { hide(); return false; }
        if (!ensureWindow(x, y, static_cast<unsigned>(attributes.width), static_cast<unsigned>(attributes.height))) { hide(); return false; }
        return true;
    }
};

X11Overlay::X11Overlay() : state_(std::make_unique<State>()) {}

X11Overlay::~X11Overlay() { stop(); }

bool X11Overlay::start(const std::string& targetTitle, std::string& error) {
    stop();
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (!XInitThreads()) { error = "X11 thread initialization failed"; return false; }
    std::call_once(xErrorHandlerOnce, [] { previousXErrorHandler = XSetErrorHandler(handleXError); });
    state_->display = XOpenDisplay(nullptr);
    if (!state_->display) { error = "cannot connect to the X11 display"; return false; }
    overlayDisplay.store(state_->display, std::memory_order_release);
    state_->screen = DefaultScreen(state_->display);
    state_->root = RootWindow(state_->display, state_->screen);
    int eventBase{};
    int errorBase{};
    if (!XRenderQueryExtension(state_->display, &eventBase, &errorBase) || !XFixesQueryExtension(state_->display, &eventBase, &errorBase)) { error = "XRender and XFixes are required for the transparent overlay"; state_->close(); return false; }
    int fixesMajor = 2;
    int fixesMinor = 0;
    if (!XFixesQueryVersion(state_->display, &fixesMajor, &fixesMinor) || fixesMajor < 2) { error = "XFixes 2.0 or newer is required for click-through input"; state_->close(); return false; }
    const std::string compositorName = "_NET_WM_CM_S" + std::to_string(state_->screen);
    if (XGetSelectionOwner(state_->display, XInternAtom(state_->display, compositorName.c_str(), False)) == None) { error = "an X11 compositing manager is required for ARGB transparency"; state_->close(); return false; }
    XVisualInfo query{};
    query.screen = state_->screen;
    query.depth = 32;
    query.c_class = TrueColor;
    int count{};
    XVisualInfo* matches = XGetVisualInfo(state_->display, VisualScreenMask | VisualDepthMask | VisualClassMask, &query, &count);
    for (int index = 0; matches && index < count; ++index) {
        const XRenderPictFormat* format = XRenderFindVisualFormat(state_->display, matches[index].visual);
        if (!format || format->type != PictTypeDirect || format->direct.alpha != 24 || format->direct.alphaMask != 0xff || format->direct.red != 16 || format->direct.redMask != 0xff || format->direct.green != 8 || format->direct.greenMask != 0xff || format->direct.blue != 0 || format->direct.blueMask != 0xff) continue;
        state_->visual = matches[index].visual;
        break;
    }
    if (matches) XFree(matches);
    if (!state_->visual) { error = "the X11 display has no standard 32-bit ARGB visual"; state_->close(); return false; }
    state_->netWmName = XInternAtom(state_->display, "_NET_WM_NAME", False);
    state_->utf8String = XInternAtom(state_->display, "UTF8_STRING", False);
    state_->targetTitle = targetTitle;
    error.clear();
    return true;
}

void X11Overlay::setTargetWindow(unsigned long window) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->target == static_cast<Window>(window)) return;
    state_->target = static_cast<Window>(window);
    state_->nextSearch = {};
    state_->hide();
}

unsigned long X11Overlay::targetWindow() const {
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->target;
}

bool X11Overlay::submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui, RgbColor visibleColor, RgbColor occludedColor, RgbColor downedColor, const Vancar::Ui::UiDrawList* menuUi) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (!state_->display) return false;
    if (!state_->updateTarget()) return true;
    std::fill(state_->pixels.begin(), state_->pixels.end(), 0U);
    PixelSurface surface{state_->pixels.data(), state_->size.width, state_->size.height};
    Vancar::Ui::UiDrawList boxUi;
    for (const auto& box : boxes) {
        const Overlay::ColoredBox colored = Overlay::stylePlayerBox(box, {visibleColor, occludedColor, downedColor});
        boxUi.addRectangle(colored.x, colored.y, colored.width, colored.height, 2, colored.color);
    }
    Vancar::Ui::rasterizeUiWithSpans(boxUi, surface.width, surface.height, &surface, emitPixel, emitSpan);
    if (ui) Vancar::Ui::rasterizeUiWithSpans(*ui, surface.width, surface.height, &surface, emitPixel, emitSpan);
    if (menuUi) Vancar::Ui::rasterizeUiWithSpans(*menuUi, surface.width, surface.height, &surface, emitPixel, emitSpan);
    const auto dirty = dirtyImageRectangles(state_->pixels.data(), state_->previousPixels.data(), surface.width, surface.height, state_->previousValid);
    for (const auto& rectangle : dirty) XPutImage(state_->display, state_->window, state_->gc, state_->image, rectangle.x, rectangle.y, rectangle.x, rectangle.y, rectangle.width, rectangle.height);
    copyDirtyImageRectangles(state_->previousPixels.data(), state_->pixels.data(), surface.width, dirty);
    state_->previousValid = true;
    XRaiseWindow(state_->display, state_->window);
    XFlush(state_->display);
    return true;
}

std::optional<OverlayViewport> X11Overlay::viewport() {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (!state_->updateTarget()) return std::nullopt;
    return state_->size;
}

bool X11Overlay::running() const {
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->display != nullptr;
}

void X11Overlay::stop() {
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->close();
}

}
