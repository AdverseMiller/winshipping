#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include <sys/wait.h>
#include <unistd.h>

namespace {

Window findOverlay(Display* display, Window root) {
    Window treeRoot{}, parent{}, *children{};
    unsigned count{};
    if (!XQueryTree(display, root, &treeRoot, &parent, &children, &count)) return None;
    Window result = None;
    for (unsigned index = 0; index < count; ++index) {
        char* name{};
        if (XFetchName(display, children[index], &name) && name && std::strcmp(name, "Winshipping Linux Overlay") == 0) result = children[index];
        if (name) XFree(name);
        if (result) break;
    }
    if (children) XFree(children);
    return result;
}

std::size_t coloredPixels(Display* display, Window window) {
    XWindowAttributes attributes{};
    if (!XGetWindowAttributes(display, window, &attributes)) return 0;
    XImage* image = XGetImage(display, window, 0, 0, static_cast<unsigned>(attributes.width), static_cast<unsigned>(attributes.height), AllPlanes, ZPixmap);
    if (!image) return 0;
    std::size_t count{};
    for (int y = 0; y < attributes.height; ++y) {
        for (int x = 0; x < attributes.width; ++x) if ((XGetPixel(image, x, y) >> 24U) != 0) ++count;
    }
    XDestroyImage(image);
    return count;
}

}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Display* display = XOpenDisplay(nullptr);
    if (!display) { std::fprintf(stderr, "X11 display unavailable\n"); return 2; }
    Window root = DefaultRootWindow(display);
    Window target = XCreateSimpleWindow(display, root, 20, 20, 640, 480, 0, 0, 0x223344);
    XStoreName(display, target, "UE5 Test Target");
    XMapRaised(display, target);
    XSetInputFocus(display, target, RevertToParent, CurrentTime);
    XSync(display, False);

    const pid_t child = fork();
    if (child == 0) {
        char id[32];
        std::snprintf(id, sizeof(id), "0x%lx", target);
        execl(argv[1], argv[1], "--overlay-only", "--window-id", id, static_cast<char*>(nullptr));
        _exit(127);
    }
    if (child < 0) { XDestroyWindow(display, target); XCloseDisplay(display); return 2; }

    Window overlay = None;
    for (unsigned attempt = 0; attempt < 50 && !overlay; ++attempt) {
        overlay = findOverlay(display, root);
        if (!overlay) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (!overlay) { std::fprintf(stderr, "overlay window did not appear\n"); kill(child, SIGTERM); waitpid(child, nullptr, 0); XDestroyWindow(display, target); XCloseDisplay(display); return 1; }
    const std::size_t before = coloredPixels(display, overlay);
    const KeyCode shift = XKeysymToKeycode(display, XK_Shift_R);
    XTestFakeKeyEvent(display, shift, True, CurrentTime);
    XFlush(display);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    XTestFakeKeyEvent(display, shift, False, CurrentTime);
    XFlush(display);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const std::size_t after = coloredPixels(display, overlay);
    kill(child, SIGTERM);
    waitpid(child, nullptr, 0);
    XDestroyWindow(display, target);
    XCloseDisplay(display);
    if (before != 0 || after < 1000) { std::fprintf(stderr, "unexpected overlay pixels: before=%zu after=%zu\n", before, after); return 1; }
    std::printf("Linux X11 overlay smoke passed: %zu menu pixels\n", after);
    return 0;
}
