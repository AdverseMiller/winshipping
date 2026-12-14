#pragma once

#include "platform/ps4/display/ingame/FrameMailbox.hpp"
#include "platform/ps4/game/RuntimeSession.hpp"

namespace Winshipping::Ps4::Game {

RuntimeFrameSink makeFrameMailboxSink(Ingame::FrameMailbox& mailbox);

}
