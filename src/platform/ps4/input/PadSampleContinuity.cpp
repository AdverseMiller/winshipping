#include "platform/ps4/input/PadSampleContinuity.hpp"

namespace Winshipping::Ps4::Input {

std::uint32_t PadSampleContinuity::update(const PadReadResult& sample, std::chrono::steady_clock::time_point now) {
    if (sample) {
        if (haveSample_ && (sample.user != user_ || sample.handle != handle_ || now < lastSuccess_)) clear();
        user_ = sample.user;
        handle_ = sample.handle;
        blockedButtons_ &= sample.state.buttons;
        buttons_ = sample.state.buttons & ~blockedButtons_;
        lastSuccess_ = now;
        haveSample_ = true;
        return buttons_;
    }
    if (sample.error == PadReadError::ReadFailed && haveSample_ && sample.user == user_ && sample.handle == handle_ && now >= lastSuccess_ && now - lastSuccess_ <= MaximumReadFailureHold) return buttons_;
    if (sample.error == PadReadError::ReadFailed && haveSample_ && sample.user == user_ && sample.handle == handle_ && now >= lastSuccess_) {
        blockedButtons_ |= buttons_;
        buttons_ = 0;
        return 0;
    }
    clear();
    return 0;
}

void PadSampleContinuity::clear() {
    user_ = -1;
    handle_ = -1;
    buttons_ = 0;
    blockedButtons_ = 0;
    lastSuccess_ = {};
    haveSample_ = false;
}

}
