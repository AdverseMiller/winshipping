#include "platform/ps4/display/shell/runtime/ShellGameSession.h"

#include "platform/ps4/display/shell/runtime/RemoteGame.hpp"

#include <chrono>
#include <new>

namespace {

Winshipping::Ps4::Shell::RemoteGame* game;

}

extern "C" int shell_game_create(void) {
    if (game) return 0;
    game = new(std::nothrow) Winshipping::Ps4::Shell::RemoteGame(Winshipping::Ps4::Shell::nativeRemoteTargetOps());
    if (!game) __atomic_store_n(&g_shellGameReadStats.state, -99, __ATOMIC_RELEASE);
    return game ? 0 : -1;
}

extern "C" void shell_game_destroy(void) {
    delete game;
    game = nullptr;
}

extern "C" int shell_game_tick(const void* menuSettings) {
    if (!game || !menuSettings) return -1;
    const auto& settings = *static_cast<const MenuSettings*>(menuSettings);
    return game->tick(settings, OverlayViewport{1920u, 1080u}, std::chrono::steady_clock::now()) ? 1 : 0;
}

extern "C" int shell_game_attached(void) {
    return game && game->attached() ? 1 : 0;
}

extern "C" int shell_game_pid(void) { return __atomic_load_n(&g_shellGameReadStats.pid, __ATOMIC_ACQUIRE); }

extern "C" int shell_game_manual_teleport_status(void) {
    return game ? static_cast<int>(game->manualTeleportStatus()) : static_cast<int>(WINSHIPPING_MANUAL_WAIT_MATCH);
}

extern "C" int shell_game_boat_projectile_status(void) { return game ? static_cast<int>(game->boatProjectileStatus()) : static_cast<int>(Winshipping::Ps4::Shell::BoatProjectileStatus::WaitMatch); }
extern "C" int shell_game_cannon_no_sweep_status(void) { return game ? static_cast<int>(game->cannonNoSweepStatus()) : static_cast<int>(Winshipping::Ps4::Shell::CannonNoSweepStatus::WaitMatch); }

extern "C" const void* shell_game_draw_list(void) {
    return game ? &game->drawList() : nullptr;
}
