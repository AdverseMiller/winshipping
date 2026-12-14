#pragma once

#include <stdint.h>

typedef struct ShellMenuBridgeStats {
    uint64_t magic;
    uint64_t framesBuilt;
    uint64_t framesApplied;
    uint64_t lastBuildMicroseconds;
    uint64_t maxBuildMicroseconds;
    uint64_t lastApplyMicroseconds;
    uint64_t maxApplyMicroseconds;
    uint64_t padSamples;
    int32_t state;
    int32_t lastRenderResult;
    int32_t lastApplyResult;
    int32_t lastPadResult;
} ShellMenuBridgeStats;

extern ShellMenuBridgeStats g_shellMenuBridgeStats;

typedef struct ShellMenuWorkerTiming {
    uint64_t magic;
    uint64_t loops;
    uint64_t sceneTicks;
    uint64_t lastWorkMicroseconds;
    uint64_t maxWorkMicroseconds;
    uint64_t lastSleepRequestedMicroseconds;
    uint64_t lastSleepActualMicroseconds;
    uint64_t maxSleepActualMicroseconds;
    uint64_t lastSceneGapMicroseconds;
    uint64_t maxSceneGapMicroseconds;
} ShellMenuWorkerTiming;

extern ShellMenuWorkerTiming g_shellMenuWorkerTiming;

int shell_menu_bridge_start(void);
void shell_menu_bridge_stop(void);
void shell_menu_bridge_release(void);
int shell_menu_bridge_update_on_ui_thread(void);
