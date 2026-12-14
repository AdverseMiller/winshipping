#include "platform/ps4/game/NativeOneShotActivation.hpp"

#include "platform/ps4/display/ingame/NativeGnmMemory.hpp"
#include "platform/ps4/display/ingame/NativeGnmPublish.hpp"

namespace Winshipping::Ps4::Game {

NativeOneShotActivationReport activateNativeIngameOneShotNative(const NativeOneShotActivationRequest& request) {
    return activateNativeIngameOneShot(request, {Ingame::makeNativeGnmMemoryOps(), Ingame::makeNativeGnmPublishOps(), Ingame::makeNativeIngameImportInstallOps(), Ingame::makeNativeFlipEventOps()});
}

}
