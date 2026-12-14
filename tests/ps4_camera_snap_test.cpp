#include "platform/ps4/display/shell/runtime/CameraSnap.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CommandWire.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_map>

using namespace Winshipping::Ps4;
using Winshipping::Overlay::Vector3;

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto found = bytes.find(address + index);
            if (found == bytes.end()) return -1;
            output.data()[index] = found->second;
        }
        return 0;
    }
    int write(std::uint64_t, ConstBytes) override { return -1; }
    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes[address + index] = source[index];
    }
    std::unordered_map<std::uint64_t, std::uint8_t> bytes;
};

CameraSnapshot camera{};
Agent::ReflectedCall submitted{};
bool ready{};
unsigned submissions{};

}

namespace Winshipping::Ps4 {
std::optional<CameraSnapshot> probeCamera(ProcessMemory&, const WorldProbe&, std::string&) { return camera; }
}

extern "C" int shell_agent_submit_reflected(const void* request, std::size_t length) {
    if (length != sizeof(submitted)) return -1;
    std::memcpy(&submitted, request, length);
    ready = true;
    ++submissions;
    return 1;
}

extern "C" int shell_agent_take_reflected_result(void* result, std::size_t length, int* status) {
    if (!ready || length != sizeof(submitted)) return 0;
    std::memcpy(result, &submitted, length);
    *status = static_cast<int>(Agent::CallStatus::Ok);
    ready = false;
    return 1;
}

int main() {
    const auto zero = Shell::controlRotationToward(Vector3{0, 0, 100}, Vector3{100, 0, 100});
    assert(zero && std::abs(zero->pitch) < 0.01 && std::abs(zero->yaw) < 0.01);
    const auto diagonal = Shell::controlRotationToward(Vector3{0, 0, 100}, Vector3{100, 100, 200});
    assert(diagonal && diagonal->pitch > 30.0 && std::abs(diagonal->yaw - 45.0) < 0.01);
    assert(!Shell::controlRotationToward(Vector3{0, 0, 100}, Vector3{0, 0, 100}));
    assert(!Shell::controlRotationToward(Vector3{0, 0, 100}, Vector3{0, 0, 300}));
    assert(Shell::cameraFacesTarget(Winshipping::Overlay::CameraView{Vector3{0, 0, 100}, Winshipping::Overlay::Rotator{0, 0, 0}, 90}, Vector3{100, 0, 100}, 4.0));
    assert(!Shell::cameraFacesTarget(Winshipping::Overlay::CameraView{Vector3{0, 0, 100}, Winshipping::Overlay::Rotator{0, 20, 0}, 90}, Vector3{100, 0, 100}, 4.0));
    FixtureMemory memory;
    constexpr std::uint64_t imageBase = 0x400000;
    constexpr std::uint64_t controller = 0x140000;
    constexpr std::uint64_t pawn = 0x150000;
    constexpr std::uint64_t controllerClass = 0x160000;
    memory.put(controller + Offsets::ObjectClass, controllerClass);
    camera.localController = controller;
    camera.localPawn = pawn;
    camera.view = {Vector3{0, 0, 100}, Winshipping::Overlay::Rotator{0, 90, 0}, 90};
    const WorldProbe world{0, 0, 0x100000, 0x110000, 0};
    const auto now = std::chrono::steady_clock::now();
    Shell::CameraSnap snap;
    assert(snap.tick(memory, imageBase, world, controller, pawn, Vector3{100, 0, 100}, now) == Shell::CameraSnap::Result::Pending);
    assert(submissions == 1 && submitted.functionIndex == 0x76d && submitted.parameterSize == 0x18 && submitted.target == controller && submitted.guardClass == controllerClass);
    assert(snap.tick(memory, imageBase, world, controller, pawn, Vector3{100, 0, 100}, now + std::chrono::milliseconds(1)) == Shell::CameraSnap::Result::Pending);
    camera.view.rotation = {0, 0, 0};
    assert(snap.tick(memory, imageBase, world, controller, pawn, Vector3{100, 0, 100}, now + std::chrono::milliseconds(20)) == Shell::CameraSnap::Result::Ready);
    snap.reset();
    camera.view.rotation = {0, 90, 0};
    assert(snap.tick(memory, imageBase, world, controller, pawn, Vector3{100, 0, 100}, now) == Shell::CameraSnap::Result::Pending);
    assert(snap.tick(memory, imageBase, world, controller, pawn, Vector3{100, 0, 100}, now + std::chrono::milliseconds(1)) == Shell::CameraSnap::Result::Pending);
    assert(snap.tick(memory, imageBase, world, controller, pawn, Vector3{100, 0, 100}, now + std::chrono::milliseconds(1100)) == Shell::CameraSnap::Result::Failed);
}
