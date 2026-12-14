#include "HookSafety.h"

#include <HDE64.h>

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int has_control_flow(const hde64s *instruction) {
    if (instruction->flags & F_RELATIVE) return 1;
    if (instruction->opcode >= 0x70 && instruction->opcode <= 0x7f) return 1;
    if (instruction->opcode >= 0xe0 && instruction->opcode <= 0xeb) return 1;
    if (instruction->opcode >= 0xc2 && instruction->opcode <= 0xcf) return 1;
    if (instruction->opcode == 0xff && (instruction->modrm_reg == 2 || instruction->modrm_reg == 3 || instruction->modrm_reg == 4 || instruction->modrm_reg == 5)) return 1;
    if (instruction->opcode == 0x0f && instruction->opcode2 >= 0x80 && instruction->opcode2 <= 0x8f) return 1;
    return 0;
}

int hook_prologue_safe(uint64_t target) {
    if (!target) return 0;
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    if (sceKernelQueryMemoryProtection((void *)(uintptr_t)target, &begin, &end, &protection) < 0) return 0;
    if (!(protection & ORBIS_KERNEL_PROT_CPU_READ) || !(protection & ORBIS_KERNEL_PROT_CPU_EXEC)) return 0;
    if ((uintptr_t)begin > target || (uintptr_t)end <= target || (uintptr_t)end - target < 32u) return 0;
    size_t copied = 0;
    while (copied < 14u) {
        hde64s instruction;
        const unsigned length = hde64_disasm((void *)(uintptr_t)(target + copied), &instruction);
        if (!length || length > 15u || instruction.flags & F_ERROR) return 0;
        if (has_control_flow(&instruction)) return 0;
        if ((instruction.flags & F_MODRM) && instruction.modrm_mod == 0 && instruction.modrm_rm == 5) return 0;
        copied += length;
    }
    return 1;
}

int hook_target_external(uint64_t target, uint64_t self) {
    if (!target || !self) return 0;
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    if (sceKernelQueryMemoryProtection((void *)(uintptr_t)self, &begin, &end, &protection) < 0) return 0;
    if ((uintptr_t)begin > self || (uintptr_t)end <= self) return 0;
    return target < (uintptr_t)begin || target >= (uintptr_t)end;
}

static char *trim_ascii(char *text) {
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    char *end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) *--end = '\0';
    return text;
}

int hook_goldhen_fps_disabled(void) {
    FILE *file = fopen("/data/GoldHEN/config.ini", "r");
    if (!file) return 0;
    char line[256];
    int inGameOverlay = 0;
    int found = 0;
    int disabled = 0;
    while (fgets(line, sizeof(line), file)) {
        const size_t length = strlen(line);
        if (length == sizeof(line) - 1u && line[length - 1u] != '\n' && !feof(file)) {
            int character;
            while ((character = fgetc(file)) != '\n' && character != EOF) {}
            continue;
        }
        char *entry = trim_ascii(line);
        if (!*entry || *entry == ';' || *entry == '#') continue;
        if (*entry == '[') {
            inGameOverlay = strcmp(entry, "[GameOverlay]") == 0;
            continue;
        }
        if (!inGameOverlay) continue;
        char *equals = strchr(entry, '=');
        if (!equals) continue;
        *equals = '\0';
        if (strcmp(trim_ascii(entry), "FPS_Enabled") != 0) continue;
        if (found) { disabled = 0; break; }
        found = 1;
        disabled = strcmp(trim_ascii(equals + 1), "0") == 0;
    }
    fclose(file);
    return found && disabled;
}
