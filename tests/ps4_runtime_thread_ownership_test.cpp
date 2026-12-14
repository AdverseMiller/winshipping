#include "platform/ps4/game/RuntimeThreadOwnership.hpp"

#include <cassert>

int main() {
    bool senderOwned = true;
    int joinCalls = 0;
    assert(!Winshipping::Ps4::Game::joinOwnedThread(senderOwned, [&] { ++joinCalls; return -1; }));
    assert(senderOwned && joinCalls == 1);
    assert(Winshipping::Ps4::Game::joinOwnedThread(senderOwned, [&] { ++joinCalls; return 0; }));
    assert(!senderOwned && joinCalls == 2);
    assert(Winshipping::Ps4::Game::joinOwnedThread(senderOwned, [&] { ++joinCalls; return -1; }));
    assert(joinCalls == 2);
}
