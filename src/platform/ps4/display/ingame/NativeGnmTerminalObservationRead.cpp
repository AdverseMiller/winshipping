#include "platform/ps4/display/ingame/NativeGnmTerminalObservation.hpp"

#include "platform/ps4/display/ingame/NativeGnmSubmitReads.hpp"

namespace Winshipping::Ps4::Ingame {

NativeGnmTerminalTailReadOps makeNativeGnmTerminalTailReadOps() {
    const GnmSubmitReadOps native = makeNativeGnmSubmitReadOps();
    return {native.context, native.readable, native.read};
}

}
