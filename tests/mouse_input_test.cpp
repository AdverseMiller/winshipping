#include "platform/pc/input/EvdevMouse.hpp"
#include "input/MouseMotion.hpp"

#include <cassert>
#include <iostream>

int main() {
    MouseMotion motion;
    const MouseCounts full = motion.step(1.0, -1.0, 0.05);
    assert(full.x == -20 && full.y == -20);
    motion.reset();
    assert(motion.step(0.0, 0.02, 0.05).x == 0);
    assert(motion.step(0.0, 0.02, 0.05).x == 1);
    assert(motion.step(-100.0, 100.0, 0.05).x == 127);
    assert(motion.step(-100.0, 100.0, 0.05).y == 127);
    motion.reset();
    assert(motion.step(0.0, 0.0, 0.05).x == 0);
    assert(motion.step(0.0, 0.0, 0.0).y == 0);

    const auto paths = evdevInputPaths("<devices><input type='keyboard' bus='usb'/><input type='evdev'><source dev='/dev/input/by-id/mouse-one'/></input><input type=\"evdev\"><source dev=\"/dev/input/by-id/mouse-two\"/></input></devices>");
    assert(paths.size() == 2 && paths[0] == "/dev/input/by-id/mouse-one" && paths[1] == "/dev/input/by-id/mouse-two");
    std::cout << "winshipping mouse input tests passed\n";
}
