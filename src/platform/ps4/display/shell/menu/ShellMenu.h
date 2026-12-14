#pragma once

#include <stddef.h>
#include <stdint.h>
#include "../runtime/ShellAgentClient.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The input mask is the native OrbisPadData.buttons mask. The shared PS4 ControlMenu owns appearance and navigation. All functions run on one worker thread. */
int shell_menu_create(void);
void shell_menu_destroy(void);
int shell_menu_input(uint32_t buttons);
int shell_menu_input_delayed(uint32_t buttons, uint64_t ageMicroseconds);
uint16_t shell_menu_refresh_rate_hz(void);
int shell_menu_cannon_chest_teleport(void);
int shell_menu_player_avoidance_meters(void);
int shell_menu_avoid_rare_chests(void);
int shell_menu_teleport_test_mode(void);
int shell_menu_teleport_delay_floor_ms(void);
int shell_menu_teleport_delay_ceiling_ms(void);
int shell_menu_cannon_flight_speed_centimeters_per_second(void);
int shell_menu_vehicle_fly_debug(void);
int shell_menu_set_cannon_agent_status(int status);
int shell_menu_set_manual_teleport_status(int status);
int shell_menu_set_boat_projectile_status(int status);
int shell_menu_set_cannon_no_sweep_status(int status);
int shell_menu_set_mac_status(const ShellMacStatus* status);
const void* shell_menu_effective_settings(void);
int shell_menu_set_game_attached(int attached);
void shell_menu_set_world_draw_list(const void* drawList);
int shell_menu_render_rgba(uint8_t *pixels, size_t length, uint32_t width, uint32_t height);

#ifdef __cplusplus
}
#endif
