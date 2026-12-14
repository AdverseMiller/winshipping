#pragma once

#ifdef __cplusplus
extern "C" {
#endif

int shell_game_create(void);
void shell_game_destroy(void);
int shell_game_tick(const void* menuSettings);
int shell_game_attached(void);
int shell_game_pid(void);
int shell_game_manual_teleport_status(void);
int shell_game_boat_projectile_status(void);
int shell_game_cannon_no_sweep_status(void);
const void* shell_game_draw_list(void);

#ifdef __cplusplus
}
#endif
