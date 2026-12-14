#pragma once

namespace Winshipping::Ps4::Game {

template <class Join>
bool joinOwnedThread(bool& owned, Join join) {
    if (!owned) return true;
    if (join() != 0) return false;
    owned = false;
    return true;
}

}
