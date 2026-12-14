#include "Offsets.hpp"
#include "app/MenuSettings.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/ActorProbe.hpp"
#include "platform/ps4/ActorPreview.hpp"
#include "platform/ps4/Ps4ProcessMemory.hpp"
#include "platform/ps4/PlayerProbe.hpp"
#include "platform/ps4/PlayerPreview.hpp"
#include "platform/ps4/PickupProbe.hpp"
#include "platform/ps4/PickupPreview.hpp"
#include "platform/ps4/PlayerContextProbe.hpp"
#include "platform/ps4/MeshBoundsProbe.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "platform/ps4/display/Ps4OverlayBackend.hpp"
#include "platform/ps4/input/PadMenuSession.hpp"
#include "ui/ControlMenu.hpp"
#include "ui/ItemIconCatalog.hpp"
#include "ui/ItemOverlay.hpp"
#include "ui/UiDrawList.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool sharedUiSmoke() {
    Winshipping::Ps4::Ps4OverlayBackend display;
    if (display.running() || display.viewport()) return false;
    MenuSettings effective;
    MenuSettings persistent = effective;
    Winshipping::Ps4::Input::PadMenuSession menu;
    const OverlayViewport viewport{1280, 720};
    if (!menu.update(Winshipping::Ps4::Input::PadButton::Options | Winshipping::Ps4::Input::PadButton::TouchPad, viewport, std::chrono::steady_clock::now(), effective, persistent, {}).changed || !menu.visible() || menu.frame().empty()) return false;
    Winshipping::Ui::ItemIconCatalog icons;
    Vancar::Ui::UiDrawList draw;
    Winshipping::Ui::drawItemMarkers(draw, icons, {{"Shield Potion", Unreal::ItemRarity::Rare, 20.0, 640, 360, 1}}, viewport.width, viewport.height);
    draw.appendFrom(menu.frame());
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(viewport.width) * viewport.height);
    const auto store = [](void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * 1280 + x) = color; };
    Vancar::Ui::rasterizeUi(draw, viewport.width, viewport.height, &pixels, store);
    return std::any_of(pixels.begin(), pixels.end(), [](std::uint32_t value) { return value != 0; });
}

const char* actorKindName(Winshipping::Ps4::ActorKind kind) {
    switch (kind) {
        case Winshipping::Ps4::ActorKind::Chest: return "chest";
        case Winshipping::Ps4::ActorKind::Llama: return "llama";
        case Winshipping::Ps4::ActorKind::VendingMachine: return "vending";
        case Winshipping::Ps4::ActorKind::Vehicle: return "vehicle";
    }
    return "unknown";
}

}

int main(int argc, char** argv) {
    std::string host;
    std::string titleId{"CUSA07022"};
    std::string packageVersion{"05.28"};
    std::uint16_t port{744};
    bool uiSmoke{};
    bool playersProbe{};
    bool boxPreview{};
    bool playerContext{};
    bool meshBounds{};
    bool pickupsProbe{};
    bool pickupPreview{};
    std::size_t pickupLimit{128};
    bool actorsProbe{};
    bool actorPreview{};
    std::size_t actorLimit{256};
    for (int index = 1; index < argc; ++index) {
        const std::string option = argv[index];
        if (option == "--host" && index + 1 < argc) host = argv[++index];
        else if (option == "--title" && index + 1 < argc) titleId = argv[++index];
        else if (option == "--package-version" && index + 1 < argc) packageVersion = argv[++index];
        else if (option == "--port" && index + 1 < argc) {
            const long value = std::strtol(argv[++index], nullptr, 10);
            if (value <= 0 || value > 65535) { std::cerr << "invalid port\n"; return 2; }
            port = static_cast<std::uint16_t>(value);
        } else if (option == "--ui-smoke") uiSmoke = true;
        else if (option == "--players") playersProbe = true;
        else if (option == "--box-preview") { playersProbe = true; boxPreview = true; }
        else if (option == "--player-context") { playersProbe = true; playerContext = true; }
        else if (option == "--mesh-bounds") { playersProbe = true; meshBounds = true; }
        else if (option == "--pickups") pickupsProbe = true;
        else if (option == "--pickup-preview") { pickupsProbe = true; pickupPreview = true; }
        else if (option == "--actors") actorsProbe = true;
        else if (option == "--actor-preview") { actorsProbe = true; actorPreview = true; }
        else if (option == "--actor-limit" && index + 1 < argc) {
            const long value = std::strtol(argv[++index], nullptr, 10);
            if (value <= 0 || value > 4096) { std::cerr << "actor limit must be between 1 and 4096\n"; return 2; }
            actorLimit = static_cast<std::size_t>(value);
        }
        else if (option == "--pickup-limit" && index + 1 < argc) {
            const long value = std::strtol(argv[++index], nullptr, 10);
            if (value <= 0 || value > 4096) { std::cerr << "pickup limit must be between 1 and 4096\n"; return 2; }
            pickupLimit = static_cast<std::size_t>(value);
        } else { std::cerr << "usage: winshipping-ps4-host-probe [--ui-smoke] [--players] [--box-preview] [--player-context] [--mesh-bounds] [--pickups] [--pickup-preview] [--pickup-limit 1..4096] [--actors] [--actor-preview] [--actor-limit 1..4096] [--host ADDRESS] [--title CUSA07022] [--package-version 05.28] [--port 744]\n"; return 2; }
    }
    if (static_cast<int>(playersProbe) + static_cast<int>(pickupsProbe) + static_cast<int>(actorsProbe) > 1) { std::cerr << "choose one PS4 snapshot mode per run\n"; return 2; }
    if (!sharedUiSmoke()) { std::cerr << "shared menu and item renderer failed\n"; return 1; }
    if (uiSmoke) { std::cout << "host-side shared menu and item raster test passed\n"; return 0; }
    if (host.empty()) { std::cerr << "PS4 host is required\n"; return 2; }
    if (meshBounds && (titleId != "CUSA07022" || packageVersion != "05.28")) { std::cerr << "PS4 mesh bounds probe is pinned to CUSA07022 package 05.28\n"; return 2; }
    std::string error;
    auto memory = Winshipping::Ps4::Ps4ProcessMemory::attachForeground(host, port, titleId, error);
    if (!memory) { std::cerr << error << '\n'; return 1; }
    if (memory->process().version != packageVersion) { std::cerr << "PS4 package version is " << memory->process().version << ", expected " << packageVersion << '\n'; return 1; }
    if (meshBounds && memory->process().name != "eboot.bin") { std::cerr << "PS4 mesh bounds probe requires target eboot.bin\n"; return 1; }
    const auto world = Winshipping::Ps4::probeWorld(*memory, memory->imageBase(), error);
    if (!world) { std::cerr << error << '\n'; return 1; }
    std::cout << "PS4 world=0x" << std::hex << world->world << " game_state=0x" << world->gameState << std::dec << " player_states=" << world->playerStates << '\n';
    std::array<std::uint8_t, 32> image{};
    if (memory->read(memory->imageBase(), MutableBytes{image}) != 0) { std::cerr << memory->lastError() << '\n'; return 1; }
    std::cout << "PS4 target " << memory->process().titleId << " PID " << memory->process().pid << " image 0x" << std::hex << memory->imageBase() << std::dec << " connected; host-side shared UI raster test passed\n";
    if (actorsProbe) {
        const auto actors = Winshipping::Ps4::probeActors(*memory, memory->imageBase(), *world, error, actorLimit);
        if (!actors) { std::cerr << error << '\n'; return 1; }
        const auto confirmedWorld = Winshipping::Ps4::probeWorld(*memory, memory->imageBase(), error);
        if (!confirmedWorld || confirmedWorld->world != world->world || confirmedWorld->gameState != world->gameState) { std::cerr << "PS4 world changed during actor probe\n"; return 1; }
        std::cout << "PS4 actor snapshot: levels=" << actors->levels << " scanned=" << actors->scannedActors << " selected=" << actors->actors.size() << " unreadable=" << actors->unreadableActors << " skipped_state=" << actors->skippedState << " truncated=" << actors->truncated << " array_drift=" << actors->arrayDrifted << " llama_class_validated=" << actors->llamaClassValidated << " vending_rarity=unknown no_display=1\n";
        for (const auto& actor : actors->actors) {
            std::cout << "  actor=0x" << std::hex << actor.actor << " class=0x" << actor.type << std::dec << " kind=" << actorKindName(actor.kind) << " class_name=\"" << actor.className << "\" searched=" << actor.searched << " buried=" << actor.buried << " occupied=" << actor.occupied;
            if (actor.rareChest) std::cout << " rare_chest=" << *actor.rareChest;
            if (actor.llamaSpawnOffset) std::cout << " llama_spawn_offset=" << *actor.llamaSpawnOffset;
            if (actor.relativePosition) std::cout << " relative_location=(" << actor.relativePosition->x << ',' << actor.relativePosition->y << ',' << actor.relativePosition->z << ") unattached=" << actor.unattached;
            std::cout << '\n';
        }
        if (actorPreview) {
            const auto camera = Winshipping::Ps4::probeCamera(*memory, *world, error);
            if (!camera) { std::cerr << error << '\n'; return 1; }
            constexpr OverlayViewport previewViewport{1920, 1080};
            const auto preview = Winshipping::Ps4::projectActorPreview(*memory, *actors, *camera, previewViewport);
            std::cout << "PS4 actor preview: viewport=1920x1080 projected=" << preview.markers.size() << " stale_skipped=" << preview.staleSkipped << " state_skipped=" << preview.stateSkipped << " attached_skipped=" << preview.attachedSkipped << " invalid_position_skipped=" << preview.positionSkipped << " projection_skipped=" << preview.projectionSkipped << " offscreen_skipped=" << preview.offscreenSkipped << " no_display=1\n";
            for (const auto& marker : preview.markers) std::cout << "  preview actor=0x" << std::hex << marker.actor << std::dec << " kind=" << actorKindName(marker.kind) << " class_name=\"" << marker.className << "\" position=(" << marker.x << ',' << marker.y << ") distance=" << marker.distanceMeters << "m\n";
        }
        return actors->actors.empty() ? 3 : 0;
    }
    if (pickupsProbe) {
        const auto pickups = Winshipping::Ps4::probePickups(*memory, memory->imageBase(), *world, error, pickupLimit);
        if (!pickups) { std::cerr << error << '\n'; return 1; }
        const auto confirmedWorld = Winshipping::Ps4::probeWorld(*memory, memory->imageBase(), error);
        if (!confirmedWorld || confirmedWorld->world != world->world || confirmedWorld->gameState != world->gameState) { std::cerr << "PS4 world changed during pickup probe\n"; return 1; }
        std::cout << "PS4 pickup snapshot: levels=" << pickups->levels << " actors_scanned=" << pickups->scannedActors << " pickup_classes=" << pickups->pickupActors << " resolved=" << pickups->pickups.size() << " unreadable=" << pickups->unreadableActors << " unknown_names=" << pickups->unknownNames << " unknown_rarities=" << pickups->unknownRarities << " truncated=" << pickups->truncated << " array_drift=" << pickups->arrayDrifted << '\n';
        for (const auto& pickup : pickups->pickups) {
            std::cout << "  pickup=0x" << std::hex << pickup.actor << " definition=0x" << pickup.definition << std::dec << " name=\"" << pickup.name << "\" rarity=";
            if (pickup.rarity) std::cout << static_cast<unsigned>(*pickup.rarity);
            else std::cout << "unknown";
            std::cout << " is_weapon=" << pickup.isWeapon;
            if (pickup.relativePosition) std::cout << " relative_location=(" << pickup.relativePosition->x << ',' << pickup.relativePosition->y << ',' << pickup.relativePosition->z << ") unattached=" << pickup.unattached;
            std::cout << '\n';
        }
        if (pickupPreview) {
            const auto camera = Winshipping::Ps4::probeCamera(*memory, *world, error);
            if (!camera) { std::cerr << error << '\n'; return 1; }
            constexpr OverlayViewport previewViewport{1920, 1080};
            const auto preview = Winshipping::Ps4::projectPickupPreview(*memory, *pickups, *camera, previewViewport);
            Vancar::Ui::UiDrawList draw;
            Winshipping::Ui::ItemIconCatalog icons;
            Winshipping::Ui::drawItemMarkers(draw, icons, preview.markers, previewViewport.width, previewViewport.height);
            std::cout << "PS4 pickup preview: viewport=1920x1080 projected=" << preview.markers.size() << " stale_skipped=" << preview.staleSkipped << " attached_skipped=" << preview.attachedSkipped << " invalid_position_skipped=" << preview.invalidPositionSkipped << " projection_skipped=" << preview.projectionSkipped << " offscreen_skipped=" << preview.offscreenSkipped << " render_commands=" << draw.commands().size() << " no_display=1\n";
            for (const auto& marker : preview.markers) std::cout << "  preview pickup=0x" << std::hex << marker.actor << std::dec << " name=\"" << marker.name << "\" position=(" << marker.x << ',' << marker.y << ") distance=" << marker.distanceMeters << "m\n";
            return preview.markers.empty() ? 3 : 0;
        }
        return pickups->pickups.empty() ? 3 : 0;
    }
    if (playersProbe) {
        const auto players = Winshipping::Ps4::probePlayers(*memory, *world, error);
        if (!players) { std::cerr << error << '\n'; return 1; }
        const auto confirmedWorld = Winshipping::Ps4::probeWorld(*memory, memory->imageBase(), error);
        if (!confirmedWorld || confirmedWorld->world != world->world || confirmedWorld->gameState != world->gameState) { std::cerr << "PS4 world changed during player probe\n"; return 1; }
        std::cout << "PS4 player snapshot: states=" << players->rawCount << " states_at_end=" << players->finalCount << " states_now=" << confirmedWorld->playerStates << " resolved_pawns=" << players->resolvedPawns << " invalid_states=" << players->invalidStates << " unreadable_states=" << players->unreadableStates << " invalid_pawns=" << players->invalidPawns << " unreadable_pawns=" << players->unreadablePawns << " unavailable_roots=" << players->unreadableRoots << " array_drift=" << (players->arrayDrifted || confirmedWorld->playerStates != static_cast<std::int32_t>(players->finalCount)) << '\n';
        for (const auto& player : players->players) {
            if (!player.pawn) continue;
            std::cout << "  state=0x" << std::hex << player.playerState << " pawn=0x" << player.pawn << " root=0x" << player.root << " mesh=0x" << player.mesh << std::dec << " team=" << static_cast<unsigned>(player.team) << " downed=" << ((player.dbnoFlags & Offsets::PlayerPawnDbnoMask) != 0);
            if (player.relativePosition) std::cout << " relative_location=(" << player.relativePosition->x << ',' << player.relativePosition->y << ',' << player.relativePosition->z << ')';
            std::cout << '\n';
        }
        if (playerContext) {
            const auto camera = Winshipping::Ps4::probeCamera(*memory, *world, error);
            if (!camera) { std::cerr << error << '\n'; return 1; }
            const auto context = Winshipping::Ps4::probePlayerContext(*memory, *camera, *players, error);
            if (!context) { std::cerr << error << '\n'; return 1; }
            const auto finalWorld = Winshipping::Ps4::probeWorld(*memory, memory->imageBase(), error);
            if (!finalWorld || finalWorld->world != world->world || finalWorld->gameState != world->gameState) { std::cerr << "PS4 world changed during player context probe\n"; return 1; }
            if (context->localTeam) std::cout << "PS4 local team candidate: state=0x" << std::hex << context->localTeam->playerState << std::dec << " team=" << static_cast<unsigned>(context->localTeam->team) << " in_player_array=" << context->localTeam->inPlayerArray << " array_team_matches=" << context->localTeam->arrayTeamMatches << " pawn_matches=" << (context->localTeam->pawnMatches ? (*context->localTeam->pawnMatches ? "yes" : "no") : "unknown") << '\n';
            else std::cout << "PS4 local team candidate: unavailable (controller PlayerState is null)\n";
            std::cout << "PS4 mesh render-state candidates: sampled=" << context->meshes.size() << " attempted=" << context->meshAttempts << " stale=" << context->staleMeshes << " unreadable=" << context->unreadableMeshes << " source=reflected_skinned_mesh_flags visibility_unverified=1\n";
            for (const auto& mesh : context->meshes) std::cout << "  pawn=0x" << std::hex << mesh.pawn << " mesh=0x" << mesh.mesh << std::dec << " flags=0x" << std::hex << static_cast<unsigned>(mesh.flags) << std::dec << " recently_rendered=" << mesh.recentlyRendered << " screen_render_state=" << mesh.usesScreenRenderState << '\n';
        }
        if (meshBounds) {
            const auto bounds = Winshipping::Ps4::probeMeshBounds(*memory, *players, error);
            if (!bounds) { std::cerr << error << '\n'; return 1; }
            const auto finalWorld = Winshipping::Ps4::probeWorld(*memory, memory->imageBase(), error);
            if (!finalWorld || finalWorld->world != world->world || finalWorld->gameState != world->gameState || !memory->verifyIdentity(error)) { std::cerr << "PS4 world or foreground process changed during mesh bounds probe\n"; return 1; }
            std::cout << "PS4 mesh bounds candidates: attempted=" << bounds->attempted << " accepted=" << bounds->candidates.size() << " missing_position=" << bounds->missingPosition << " stale=" << bounds->stale << " unreadable=" << bounds->unreadable << " attached=" << bounds->attached << " world_flag_unset=" << bounds->worldFlagUnset << " implausible=" << bounds->implausible << " changed=" << bounds->changed << " geometry_unverified=1 no_display=1\n";
            for (const auto& candidate : bounds->candidates) std::cout << "  pawn=0x" << std::hex << candidate.pawn << " mesh=0x" << candidate.mesh << std::dec << " root=(" << candidate.root.x << ',' << candidate.root.y << ',' << candidate.root.z << ") bounds_origin=(" << candidate.origin.x << ',' << candidate.origin.y << ',' << candidate.origin.z << ") extent=(" << candidate.extent.x << ',' << candidate.extent.y << ',' << candidate.extent.z << ") radius=" << candidate.sphereRadius << " origin_from_root=" << candidate.originFromRoot << "cm\n";
            if (!boxPreview) return bounds->candidates.empty() ? 3 : 0;
        }
        if (boxPreview) {
            const auto camera = Winshipping::Ps4::probeCamera(*memory, *world, error);
            if (!camera) { std::cerr << error << '\n'; return 1; }
            constexpr OverlayViewport previewViewport{1920, 1080};
            const auto preview = Winshipping::Ps4::projectPlayerPreview(*memory, *players, *camera, previewViewport);
            const auto finalWorld = Winshipping::Ps4::probeWorld(*memory, memory->imageBase(), error);
            if (!finalWorld || finalWorld->world != world->world || finalWorld->gameState != world->gameState) { std::cerr << "PS4 world changed during box preview\n"; return 1; }
            std::cout << "PS4 box preview: viewport=1920x1080 camera_fov=" << camera->view.fov << " projected=" << preview.boxes.size() << " local_skipped=" << preview.localSkipped << " stale_skipped=" << preview.staleSkipped << " attached_skipped=" << preview.attachedSkipped << " capsule_rejected=" << preview.capsuleRejected << " projection_rejected=" << preview.projectionRejected << " offscreen_skipped=" << preview.offscreenSkipped << " visibility=unknown no_display=1\n";
            for (const auto& candidate : preview.boxes) std::cout << "  preview pawn=0x" << std::hex << candidate.box.actor << std::dec << " team=" << static_cast<unsigned>(candidate.team) << " downed=" << candidate.box.downed << " box=(" << candidate.box.x << ',' << candidate.box.y << ',' << candidate.box.width << ',' << candidate.box.height << ") capsule=(" << candidate.capsuleHalfHeight << ',' << candidate.capsuleRadius << ") distance=" << candidate.distance << '\n';
            return preview.boxes.empty() ? 3 : 0;
        }
        return players->resolvedPawns ? 0 : 3;
    }
    if (!Offsets::Complete) { std::cerr << "PS4 target offset profile is incomplete; actor scanning and on-console overlay are disabled\n"; return 3; }
    std::cerr << "PS4 runtime display backend is unavailable\n";
    return 3;
}
