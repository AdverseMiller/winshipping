#pragma once

#include "platform/ps4/game/RuntimeSession.hpp"

namespace Winshipping::Ps4::Game {

class RuntimePresenterRegistration {
  public:
    bool configure(RuntimeFrameSink sink, OverlayViewport viewport, bool running);
    bool ready() const;
    RuntimeFrameSink sink() const { return sink_; }
    OverlayViewport viewport() const { return viewport_; }

  private:
    RuntimeFrameSink sink_{};
    OverlayViewport viewport_{};
};

bool validRuntimeViewport(OverlayViewport viewport);

}
