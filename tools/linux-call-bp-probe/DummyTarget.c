#define _GNU_SOURCE
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <unistd.h>

struct dummy_payload {
    uint64_t input;
    uint64_t output;
    uint64_t calls_seen;
};

static volatile uint64_t dummy_calls;

__attribute__((ms_abi, noinline)) void dummy_entry(void *object, void *function, struct dummy_payload *payload) {
    if ((uintptr_t)object == 0x11112222 && (uintptr_t)function == 0x33334444) {
        payload->output = payload->input ^ 0x6d5a4b3c2e1f0987ULL;
        payload->calls_seen = ++dummy_calls;
    }
}

extern char dummy_window_start;
extern char dummy_window_end;

__attribute__((naked, noinline)) void dummy_window(void) {
    __asm__ volatile (".global dummy_window_start\n"
                      "dummy_window_start:\n"
                      "mov $1000000, %ecx\n"
                      "1: dec %ecx\n"
                      "jnz 1b\n"
                      ".global dummy_window_end\n"
                      "dummy_window_end:\n"
                      "ret\n");
}

__attribute__((naked, noinline)) void dummy_spin(void) {
    __asm__ volatile (".byte 0xeb, 0xfe\n");
}

static void print_stack_mapping(void *stack_address) {
    FILE *maps = fopen("/proc/self/maps", "r");
    char line[512];
    unsigned long low;
    unsigned long high;
    char permissions[5];

    if (!maps) {
        perror("/proc/self/maps");
        exit(1);
    }
    while (fgets(line, sizeof(line), maps)) {
        if (sscanf(line, "%lx-%lx %4s", &low, &high, permissions) != 3) continue;
        if ((uintptr_t)stack_address >= low && (uintptr_t)stack_address < high) {
            printf("stack_low=0x%lx stack_high=0x%lx permissions=%s\n", low, high, permissions);
            fclose(maps);
            return;
        }
    }
    fclose(maps);
    fprintf(stderr, "stack mapping missing\n");
    exit(1);
}

int main(void) {
    unsigned long stack_mark = 0;

    printf("tid=%ld entry=%p safe_start=%p safe_end=%p spin=%p\n", syscall(SYS_gettid), dummy_entry, &dummy_window_start, &dummy_window_end, dummy_spin);
    print_stack_mapping(&stack_mark);
    fflush(stdout);
    for (;;) dummy_window();
}
