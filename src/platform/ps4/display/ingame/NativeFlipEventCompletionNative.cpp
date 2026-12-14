#include "platform/ps4/display/ingame/NativeFlipEventCompletion.hpp"

#include <orbis/_types/errors.h>
#include <orbis/_types/kernel.h>
#include <orbis/_types/video.h>
#include <orbis/libkernel.h>

extern "C" std::int32_t sceVideoOutAddFlipEvent(OrbisKernelEqueue queue, std::int32_t handle, void* data);
extern "C" std::int32_t sceVideoOutDeleteFlipEvent(OrbisKernelEqueue queue, std::int32_t handle);
extern "C" std::int32_t sceVideoOutGetEventId(const OrbisKernelEvent* event);
extern "C" std::int32_t sceVideoOutGetEventData(const OrbisKernelEvent* event, std::int64_t* data);
extern "C" std::int32_t sceVideoOutGetFlipStatus(std::int32_t handle, OrbisVideoOutFlipStatus* status);

namespace Winshipping::Ps4::Ingame {
namespace {

bool createQueue(void*, std::uint64_t& output) {
    OrbisKernelEqueue queue{};
    if (sceKernelCreateEqueue(&queue, "winship_flip") != 0 || !queue) return false;
    output = queue;
    return true;
}

bool addFlipEvent(void*, std::uint64_t queue, std::uint32_t handle) { return sceVideoOutAddFlipEvent(static_cast<OrbisKernelEqueue>(queue), static_cast<std::int32_t>(handle), nullptr) == 0; }

void deleteFlipEvent(void*, std::uint64_t queue, std::uint32_t handle) { sceVideoOutDeleteFlipEvent(static_cast<OrbisKernelEqueue>(queue), static_cast<std::int32_t>(handle)); }

void deleteQueue(void*, std::uint64_t queue) { sceKernelDeleteEqueue(static_cast<OrbisKernelEqueue>(queue)); }

NativeFlipEventSample pollEvent(void*, std::uint64_t queue, NativeFlipEventRecord& output) {
    OrbisKernelEvent event{};
    OrbisKernelUseconds timeout{};
    std::int32_t count{};
    const std::int32_t result = sceKernelWaitEqueue(static_cast<OrbisKernelEqueue>(queue), &event, 1, &count, &timeout);
    if (result == 0 && count == 1) {
        const NativeFlipEventSample eventKind = classifyNativeVideoOutEventId(sceVideoOutGetEventId(&event));
        if (eventKind != NativeFlipEventSample::Signaled) return eventKind;
        std::int64_t flipArg{};
        if (sceVideoOutGetEventData(&event, &flipArg) != 0) return NativeFlipEventSample::Error;
        output.flipArg = flipArg;
        return NativeFlipEventSample::Signaled;
    }
    if (result == 0 && count == 0) return NativeFlipEventSample::None;
    if (result == static_cast<std::int32_t>(ORBIS_KERNEL_ERROR_ETIMEDOUT) || result == static_cast<std::int32_t>(ORBIS_KERNEL_ERROR_EAGAIN)) return NativeFlipEventSample::None;
    return NativeFlipEventSample::Error;
}

bool readStatus(void*, std::uint32_t handle, NativeFlipStatus& output) {
    OrbisVideoOutFlipStatus status{};
    if (sceVideoOutGetFlipStatus(static_cast<std::int32_t>(handle), &status) != 0) return false;
    output = {status.num, status.flipArg, status.currentBuffer, status.numGpuFlipPending, status.numFlipPending};
    return true;
}

}

NativeFlipEventOps makeNativeFlipEventOps() { return {nullptr, createQueue, addFlipEvent, deleteFlipEvent, deleteQueue, pollEvent, readStatus}; }

}
