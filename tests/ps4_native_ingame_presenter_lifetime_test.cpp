#include "platform/ps4/game/NativeIngamePresenterLifetime.hpp"

#include <atomic>
#include <cassert>
#include <memory>
#include <thread>

int main() {
    using namespace Winshipping::Ps4;
    auto mailbox = std::make_shared<Ingame::FrameMailbox>();
    auto presenter = std::make_shared<Ingame::GnmFramePresenter>(*mailbox, 1u, 7u);
    auto otherMailbox = std::make_shared<Ingame::FrameMailbox>();
    auto otherPresenter = std::make_shared<Ingame::GnmFramePresenter>(*otherMailbox, 1u, 8u);
    Game::NativeIngamePresenterOwnership first{mailbox, presenter};
    Game::NativeIngamePresenterOwnership mismatched{otherMailbox, presenter};
    const Game::NativeIngamePresenterOwnership second{otherMailbox, otherPresenter};
    assert(first && second && !mismatched);

    Game::NativeIngamePresenterLifetime lifetime;
    Game::NativeIngamePresenterOwnership retained;
    assert(!lifetime.approveUnload(false));
    assert(!lifetime.retain(mismatched, retained) && !retained);
    assert(lifetime.retain(first, retained) && lifetime.pinned() && retained.mailbox.get() == mailbox.get() && retained.presenter.get() == presenter.get());
    assert(lifetime.retain(first, retained));
    assert(!lifetime.retain(second, retained));
    assert(!lifetime.approveUnload(true) && !lifetime.unloadApproved());
    std::weak_ptr<Ingame::FrameMailbox> weakMailbox = mailbox;
    std::weak_ptr<Ingame::GnmFramePresenter> weakPresenter = presenter;
    retained = {};
    first = {};
    mismatched = {};
    mailbox.reset();
    presenter.reset();
    assert(!weakMailbox.expired() && !weakPresenter.expired());

    Game::NativeIngamePresenterLifetime unloadFirst;
    assert(unloadFirst.approveUnload(true) && unloadFirst.unloadApproved() && !unloadFirst.pinned());
    assert(!unloadFirst.retain(second, retained) && !retained);

    for (unsigned iteration = 0; iteration < 100u; ++iteration) {
        Game::NativeIngamePresenterLifetime racing;
        Game::NativeIngamePresenterOwnership raceOutput;
        std::atomic<bool> start{false};
        bool pinned{};
        bool unloaded{};
        std::thread pinThread([&] { while (!start.load(std::memory_order_acquire)) {} pinned = racing.retain(second, raceOutput); });
        std::thread unloadThread([&] { while (!start.load(std::memory_order_acquire)) {} unloaded = racing.approveUnload(true); });
        start.store(true, std::memory_order_release);
        pinThread.join();
        unloadThread.join();
        assert(pinned != unloaded && racing.unloadApproved() == unloaded);
        if (pinned) assert(raceOutput.mailbox.get() == otherMailbox.get() && raceOutput.presenter.get() == otherPresenter.get());
        else assert(!raceOutput);
    }
}
