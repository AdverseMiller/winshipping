#pragma once

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ShellAgentStats {
    uint64_t magic;
    uint64_t roundTrips;
    uint64_t failures;
    uint64_t lastRoundTripMicroseconds;
    uint64_t executions;
    int32_t status;
    int32_t connected;
} ShellAgentStats;

typedef struct ShellMacStatus {
    uint32_t abiVersion;
    uint32_t state;
    uint32_t installedMask;
    int32_t lastError;
    uint8_t realAddress[6];
    uint8_t replacementAddress[6];
    uint8_t realValid;
    uint8_t replacementValid;
    uint16_t observed;
    uint64_t calls;
    uint64_t replacements;
    uint64_t ebootCalls;
    uint64_t ebootReplacements;
    uint64_t eosCalls;
    uint64_t eosReplacements;
} ShellMacStatus;

extern ShellAgentStats g_shellAgentStats;
int shell_agent_start(void);
void shell_agent_stop(void);
void shell_agent_game_pid_changed(int pid);
int shell_agent_legacy_teleport_disabled(void);
int shell_agent_submit_reflected(const void* request, size_t length);
int shell_agent_take_reflected_result(void* result, size_t length, int* status);
void shell_agent_cancel_reflected(void);
int shell_agent_publish_latest(const void* request, size_t length);
int shell_agent_publish_latest_batch(const void* request, size_t length);
int shell_agent_publish_once_batch(const void* request, size_t length);
void shell_agent_clear_latest(void);
int shell_agent_get_mac_status(ShellMacStatus* status);

#ifdef __cplusplus
}
#endif
