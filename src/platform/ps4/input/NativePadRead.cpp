#include "platform/ps4/input/NativePadRead.hpp"

#include <orbis/Pad.h>
#include <orbis/UserService.h>

#include <mutex>

namespace Winshipping::Ps4::Input {
namespace {

static_assert(StandardPadPort == ORBIS_PAD_PORT_TYPE_STANDARD);
static_assert(SystemUser == ORBIS_USER_SERVICE_USER_ID_SYSTEM);

std::int32_t nativeReadState(std::int32_t handle, PadState* state) {
    if (!state) return -1;
    OrbisPadData data{};
    const std::int32_t result = scePadReadState(handle, &data);
    if (result != 0) return result;
    *state = PadState{data.buttons, data.connected != 0, data.timestamp};
    return 0;
}

std::int32_t nativeSelectUser(std::int32_t* output) { return resolvePreferredPadUser(sceUserServiceGetForegroundUser, sceUserServiceGetInitialUser, output); }

}

PadReadResult readNativePadOnce() {
    const PadReadCallbacks callbacks{nativeSelectUser, scePadGetHandle, nativeReadState};
    static std::mutex mutex;
    static PadReadSession session;
    std::lock_guard<std::mutex> lock(mutex);
    return session.read(callbacks);
}

}
