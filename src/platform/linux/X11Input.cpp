#include "platform/linux/X11Input.hpp"

#include <X11/XKBlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

#include <algorithm>
#include <array>
#include <utility>

namespace Winshipping::Platform::Linux {

X11Input::~X11Input() {
    if (display_) XCloseDisplay(display_);
}

bool X11Input::initialize(std::string& error) {
    error.clear();
    if (display_) return true;
    display_ = XOpenDisplay(nullptr);
    if (!display_) { error = "cannot open X11 display"; return false; }
    root_ = DefaultRootWindow(display_);
    int eventBase = 0, errorBase = 0, major = 0, minor = 0;
    xtestAvailable_ = XTestQueryExtension(display_, &eventBase, &errorBase, &major, &minor) != 0;
    return true;
}

bool X11Input::keysymDown(const char keymap[32], KeySym symbol) const {
    const KeyCode code = XKeysymToKeycode(display_, symbol);
    return code && (keymap[code >> 3] & (1 << (code & 7)));
}

bool X11Input::targetFocused() const {
    if (!display_ || !targetWindow_) return false;
    Window focused = None;
    int revert = 0;
    XGetInputFocus(display_, &focused, &revert);
    if (focused == None || focused == PointerRoot) return false;
    for (Window current = focused; current && current != root_;) {
        if (current == targetWindow_) return true;
        Window treeRoot = None, parent = None, *children = nullptr;
        unsigned count = 0;
        if (!XQueryTree(display_, current, &treeRoot, &parent, &children, &count)) return false;
        if (children) XFree(children);
        if (parent == current) break;
        current = parent;
    }
    return false;
}

void X11Input::poll() {
    state_.down.fill(0);
    state_.pointerAvailable = false;
    if (!display_ || !targetFocused()) return;

    char keymap[32]{};
    XQueryKeymap(display_, keymap);
    constexpr std::array<std::pair<std::uint8_t, KeySym>, 25> keys{{
        {0x08, XK_BackSpace}, {0x09, XK_Tab}, {0x0D, XK_Return}, {0x1B, XK_Escape}, {0x20, XK_space},
        {0x21, XK_Prior}, {0x22, XK_Next}, {0x23, XK_End}, {0x24, XK_Home},
        {0x25, XK_Left}, {0x26, XK_Up}, {0x27, XK_Right}, {0x28, XK_Down},
        {0x2D, XK_Insert}, {0x2E, XK_Delete}, {0xA0, XK_Shift_L}, {0xA1, XK_Shift_R},
        {0xA2, XK_Control_L}, {0xA3, XK_Control_R}, {0xA4, XK_Alt_L}, {0xA5, XK_Alt_R},
        {0x6A, XK_KP_Multiply}, {0x6B, XK_KP_Add}, {0x6D, XK_KP_Subtract}, {0x6F, XK_KP_Divide}
    }};
    for (const auto& [virtualKey, symbol] : keys) state_.down[virtualKey] = keysymDown(keymap, symbol) ? 1 : 0;
    for (unsigned index = 0; index < 26; ++index) state_.down[0x41 + index] = keysymDown(keymap, XK_a + index) ? 1 : 0;
    for (unsigned index = 0; index < 10; ++index) state_.down[0x30 + index] = keysymDown(keymap, XK_0 + index) ? 1 : 0;
    for (unsigned index = 0; index < 12; ++index) state_.down[0x70 + index] = keysymDown(keymap, XK_F1 + index) ? 1 : 0;
    state_.down[0x0D] |= keysymDown(keymap, XK_KP_Enter) ? 1 : 0;
    state_.down[0x10] = (state_.down[0xA0] || state_.down[0xA1]) ? 1 : 0;
    state_.down[0x11] = (state_.down[0xA2] || state_.down[0xA3]) ? 1 : 0;
    state_.down[0x12] = (state_.down[0xA4] || state_.down[0xA5]) ? 1 : 0;

    Window pointerRoot = None, pointerChild = None;
    int rootX = 0, rootY = 0, childX = 0, childY = 0;
    unsigned mask = 0;
    if (!XQueryPointer(display_, root_, &pointerRoot, &pointerChild, &rootX, &rootY, &childX, &childY, &mask)) return;
    Window translatedChild = None;
    int originX = 0, originY = 0;
    if (!XTranslateCoordinates(display_, targetWindow_, root_, 0, 0, &originX, &originY, &translatedChild)) return;
    state_.pointerX = rootX - originX;
    state_.pointerY = rootY - originY;
    state_.pointerAvailable = true;
    state_.down[0x01] = (mask & Button1Mask) ? 1 : 0;
    state_.down[0x02] = (mask & Button3Mask) ? 1 : 0;
    state_.down[0x04] = (mask & Button2Mask) ? 1 : 0;
    state_.down[0x05] = (mask & Button4Mask) ? 1 : 0;
    state_.down[0x06] = (mask & Button5Mask) ? 1 : 0;
}

bool X11Input::mouseReady() const {
    return xtestAvailable_ && targetFocused();
}

bool X11Input::sendAimMovement(double pitchDegrees, double yawDegrees, double degreesPerCount) {
    if (!mouseReady()) { mouseMotion_.reset(); return false; }
    const MouseCounts counts = mouseMotion_.step(pitchDegrees, yawDegrees, degreesPerCount);
    if (!counts.x && !counts.y) return true;
    if (!XTestFakeRelativeMotionEvent(display_, counts.x, counts.y, CurrentTime)) { mouseMotion_.reset(); return false; }
    XFlush(display_);
    return true;
}

}
