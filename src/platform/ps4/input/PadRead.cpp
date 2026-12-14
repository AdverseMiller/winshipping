#include "platform/ps4/input/PadRead.hpp"

#include "platform/ps4/input/PadInput.hpp"

namespace Winshipping::Ps4::Input {

std::int32_t resolvePreferredPadUser(std::int32_t (*foregroundUser)(std::int32_t*), std::int32_t (*initialUser)(std::int32_t*), std::int32_t* output) {
    if (!output) return -1;
    *output = -1;
    std::int32_t candidate{-1};
    if (foregroundUser && foregroundUser(&candidate) == 0 && candidate >= 0 && candidate != SystemUser) { *output = candidate; return 0; }
    candidate = -1;
    if (initialUser && initialUser(&candidate) == 0 && candidate >= 0 && candidate != SystemUser) { *output = candidate; return 0; }
    return -1;
}

PadReadResult PadReadSession::read(const PadReadCallbacks& callbacks) {
    PadReadResult result;
    if (!callbacks.selectUser || !callbacks.getHandle || !callbacks.readState) { reset(); return result; }
    if (callbacks.selectUser(&result.user) != 0 || result.user < 0 || result.user == SystemUser) { reset(); result.error = PadReadError::UserUnavailable; return result; }
    if (result.user != user_ || handle_ < 0) {
        reset();
        result.handle = callbacks.getHandle(result.user, StandardPadPort, 0);
        if (result.handle < 0) { result.error = PadReadError::HandleUnavailable; return result; }
        user_ = result.user;
        handle_ = result.handle;
    } else result.handle = handle_;
    if (callbacks.readState(result.handle, &result.state) != 0) { reset(); result.error = PadReadError::ReadFailed; return result; }
    if (!result.state.connected) { reset(); result.error = PadReadError::Disconnected; return result; }
    result.translated = translatePadButtons(result.state.buttons);
    result.error = PadReadError::None;
    return result;
}

void PadReadSession::reset() {
    user_ = -1;
    handle_ = -1;
}

PadReadResult readPadOnce(const PadReadCallbacks& callbacks) {
    PadReadSession session;
    return session.read(callbacks);
}

}
