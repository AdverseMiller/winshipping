#pragma once

#include "platform/ps4/display/ingame/FrameMailbox.hpp"
#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"

#include <memory>
#include <mutex>

namespace Winshipping::Ps4::Game {

struct NativeIngamePresenterOwnership {
    std::shared_ptr<Ingame::FrameMailbox> mailbox{};
    std::shared_ptr<Ingame::GnmFramePresenter> presenter{};

    explicit operator bool() const { return mailbox && presenter && presenter->usesMailbox(*mailbox); }
};

// The retained pair and callback code must remain mapped until process exit.
// A successful retain is deliberately irreversible, including if later setup fails.
class NativeIngamePresenterLifetime {
public:
    bool retain(const NativeIngamePresenterOwnership& current, NativeIngamePresenterOwnership& output) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == State::UnloadApproved || !current) return false;
        if (state_ == State::Pinned && (retained_.mailbox.get() != current.mailbox.get() || retained_.presenter.get() != current.presenter.get())) return false;
        retained_ = current;
        state_ = State::Pinned;
        output = retained_;
        return true;
    }

    bool approveUnload(bool allRetired) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == State::Pinned || !allRetired) return false;
        state_ = State::UnloadApproved;
        return true;
    }

    bool unloadApproved() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return state_ == State::UnloadApproved;
    }

    bool pinned() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return state_ == State::Pinned;
    }

private:
    enum class State { Open, Pinned, UnloadApproved };
    mutable std::mutex mutex_;
    State state_{State::Open};
    NativeIngamePresenterOwnership retained_{};
};

}
