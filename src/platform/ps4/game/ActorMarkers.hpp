#pragma once

#include "app/MenuSettings.hpp"
#include "platform/OverlayBackend.hpp"
#include "platform/ps4/ActorPreview.hpp"
#include "ui/UiDrawList.hpp"

#include <cstddef>

namespace Winshipping::Ps4::Game {

// Every flag defaults off until the corresponding PS4 actor state has live in-match validation.
struct ActorMarkerReadiness {
    bool chests{};
    bool llamas{};
    bool vendingMachines{};
    bool vehicles{};
};

struct ActorMarkerDrawResult {
    std::size_t chests{};
    std::size_t llamas{};
    std::size_t vendingMachines{};
    std::size_t vehicles{};
};

ActorMarkerDrawResult drawActorPreviewMarkers(Vancar::Ui::UiDrawList& draw, const ActorProbeResult& actors, const ActorPreviewResult& preview, const MenuSettings& settings, OverlayViewport viewport, ActorMarkerReadiness readiness = {});

}
