#include "platform/ps4/game/FrameMailboxSink.hpp"

namespace Winshipping::Ps4::Game {
namespace {

bool openMailbox(void* context, OverlayViewport viewport) { return static_cast<Ingame::FrameMailbox*>(context)->open(viewport); }

bool publishMailbox(void* context, const std::uint8_t* bytes, std::size_t length) { return static_cast<Ingame::FrameMailbox*>(context)->publish(bytes, length); }

void closeMailbox(void* context) { static_cast<Ingame::FrameMailbox*>(context)->close(); }

}

RuntimeFrameSink makeFrameMailboxSink(Ingame::FrameMailbox& mailbox) { return {&mailbox, openMailbox, publishMailbox, closeMailbox}; }

}
