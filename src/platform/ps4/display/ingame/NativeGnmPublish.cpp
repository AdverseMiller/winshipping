#include "platform/ps4/display/ingame/NativeGnmPublish.hpp"

#include "platform/ps4/display/ingame/NativeGnmMemory.hpp"

#include <orbis/GnmDriver.h>

namespace Winshipping::Ps4::Ingame {
namespace {

bool verifyGpuMapping(void*, const GnmMemoryView& view) {
    const GnmMemoryOps memory = makeNativeGnmMemoryOps();
    return memory.verifyGpuMapping && memory.verifyGpuMapping(memory.context, view.cpuAddress, view.usableBytes, GnmCpuGpuReadWrite);
}

void flushGarlic(void*) { sceGnmFlushGarlic(); }

}

GnmPublishOps makeNativeGnmPublishOps() { return {nullptr, verifyGpuMapping, flushGarlic}; }

}
