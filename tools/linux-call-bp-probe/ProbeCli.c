#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "../../src/platform/linux/call/CallProtocol.h"

struct dummy_payload {
    uint64_t input;
    uint64_t output;
    uint64_t calls_seen;
};

#define WSCALL_MAX_BENCH_CALLS 30U

static int response_abi_ok(const struct ws_call_request *request) { return request->abi_version == WSCALL_ABI_VERSION && request->abi_size == sizeof(*request); }

static uint64_t parse_number(const char *value) {
    char *end;
    uint64_t number;

    errno = 0;
    number = strtoull(value, &end, 0);
    if (errno || end == value || *end) {
        fprintf(stderr, "invalid number: %s\n", value);
        exit(2);
    }
    return number;
}

static void print_result(const struct ws_call_request *request) {
    unsigned int index;

    printf("stage=%u status=%d captures=%u restores=%u xstate=%u injected_ns=%" PRIu64 " completed_ns=%" PRIu64 "\n", request->stage, request->status, request->capture_checks, request->restore_checks, request->xstate_size, (uint64_t)request->injected_ns, (uint64_t)request->completed_ns);
    printf("entry_handler_ns=%u return_handler_ns=%u entry_disable=%d return_disable=%d\n", request->entry_handler_ns, request->return_handler_ns, request->entry_disable_status, request->return_disable_status);
    if (request->completed_ns > request->injected_ns) printf("call_park_us=%.2f\n", (request->completed_ns - request->injected_ns) / 1000.0);
    if (request->entry_hit_ns > request->armed_ns) printf("armed_to_entry_ms=%.3f\n", (request->entry_hit_ns - request->armed_ns) / 1000000.0);
    printf("last_rip=0x%" PRIx64 " last_sp=0x%" PRIx64 " samples=%u overflow=%u\n", (uint64_t)request->last_rip, (uint64_t)request->last_sp, request->sample_count, request->sample_overflow);
    for (index = 0; index < request->sample_count; index++) printf("sample[%u]=0x%" PRIx64 " count=%u\n", index, (uint64_t)request->samples[index].rip, request->samples[index].count);
    if (request->parameter_size == sizeof(struct dummy_payload) && request->object == 0x11112222 && request->function == 0x33334444) {
        const struct dummy_payload *payload = (const struct dummy_payload *)request->parameters;
        printf("payload_input=0x%" PRIx64 " output=0x%" PRIx64 " calls=%" PRIu64 "\n", payload->input, payload->output, payload->calls_seen);
    } else if (request->parameter_size == 24) {
        double vector[3];

        memcpy(vector, request->parameters, sizeof(vector));
        printf("return_vector=(%.9f, %.9f, %.9f)\n", vector[0], vector[1], vector[2]);
    }
}

static int compare_u64(const void *left, const void *right) {
    uint64_t first = *(const uint64_t *)left;
    uint64_t second = *(const uint64_t *)right;

    return first > second ? 1 : first < second ? -1 : 0;
}

static void print_bench_metric(const char *name, const uint64_t *samples, unsigned int count) {
    uint64_t sorted[WSCALL_MAX_BENCH_CALLS];
    unsigned int p50 = (50 * count + 99) / 100 - 1;
    unsigned int p95 = (95 * count + 99) / 100 - 1;

    memcpy(sorted, samples, count * sizeof(*sorted));
    qsort(sorted, count, sizeof(*sorted), compare_u64);
    printf("%s p50=%" PRIu64 " p95=%" PRIu64 " max=%" PRIu64 "\n", name, sorted[p50], sorted[p95], sorted[count - 1]);
}

static int run_getter_benchmark(int device, struct ws_call_request *request, unsigned int count) {
    uint64_t entry_handlers[WSCALL_MAX_BENCH_CALLS];
    uint64_t return_handlers[WSCALL_MAX_BENCH_CALLS];
    uint64_t parked[WSCALL_MAX_BENCH_CALLS];
    uint64_t armed_to_entry[WSCALL_MAX_BENCH_CALLS];
    unsigned int index;

    for (index = 0; index < count; index++) {
        double vector[3];

        memset(request->parameters, 0, request->parameter_size);
        if (ioctl(device, WSCALL_RUN, request)) {
            fprintf(stderr, "getter benchmark call %u: %s\n", index + 1, strerror(errno));
            return 1;
        }
        if (!response_abi_ok(request)) { fprintf(stderr, "getter benchmark call %u: driver ABI mismatch\n", index + 1); return 1; }
        memcpy(vector, request->parameters, sizeof(vector));
        if (request->stage != WS_CALL_DONE || request->status || request->entry_disable_status || request->return_disable_status || request->completed_ns <= request->injected_ns || request->entry_hit_ns <= request->armed_ns || vector[0] < 0.99 || vector[0] > 1.01 || vector[1] < 0.99 || vector[1] > 1.01 || vector[2] < 0.99 || vector[2] > 1.01) {
            fprintf(stderr, "getter benchmark call %u failed validation\n", index + 1);
            print_result(request);
            return 1;
        }
        entry_handlers[index] = request->entry_handler_ns;
        return_handlers[index] = request->return_handler_ns;
        parked[index] = request->completed_ns - request->injected_ns;
        armed_to_entry[index] = request->entry_hit_ns - request->armed_ns;
    }
    printf("bench_getter_calls=%u expected_vector=(1,1,1)\n", count);
    print_bench_metric("entry_handler_ns", entry_handlers, count);
    print_bench_metric("return_handler_ns", return_handlers, count);
    print_bench_metric("injection_to_restore_ns", parked, count);
    print_bench_metric("armed_to_entry_ns", armed_to_entry, count);
    return 0;
}

static void usage(const char *program) {
    fprintf(stderr, "usage: %s dry TID SAFE_START SAFE_END STACK_LOW STACK_HIGH [MAX_CHECKS] [MANAGER]\n", program);
    fprintf(stderr, "       %s call TID ENTRY SAFE_START SAFE_END SPIN STACK_LOW STACK_HIGH [MAX_CHECKS] [TIMEOUT_MS]\n", program);
    fprintf(stderr, "       %s status\n", program);
    fprintf(stderr, "       %s retry\n", program);
    fprintf(stderr, "       %s getter TID ENTRY OBJECT FUNCTION SAFE_START SAFE_END MANAGER SPIN STACK_LOW STACK_HIGH [TIMEOUT_MS]\n", program);
    fprintf(stderr, "       %s bench-getter COUNT TID ENTRY OBJECT FUNCTION SAFE_START SAFE_END MANAGER SPIN STACK_LOW STACK_HIGH [TIMEOUT_MS]\n", program);
    exit(2);
}

int main(int argc, char **argv) {
    struct ws_call_request request = {0};
    struct dummy_payload *payload = (struct dummy_payload *)request.parameters;
    int device;
    int result = 0;

    if (argc < 2) usage(argv[0]);
    request.abi_version = WSCALL_ABI_VERSION;
    request.abi_size = sizeof(request);
    device = open("/dev/winshipping_call_bp_probe", O_RDONLY | O_CLOEXEC);
    if (device < 0) {
        perror("open device");
        return 1;
    }
    if (!strcmp(argv[1], "status")) {
        if (argc != 2) usage(argv[0]);
        result = ioctl(device, WSCALL_STATUS, &request);
    } else if (!strcmp(argv[1], "retry")) {
        if (argc != 2) usage(argv[0]);
        result = ioctl(device, WSCALL_RETRY, &request);
    } else if (!strcmp(argv[1], "dry")) {
        if (argc != 7 && argc != 8 && argc != 9) usage(argv[0]);
        request.flags = WSCALL_DRY_RUN | WSCALL_ENTRY_BP;
        request.tid = parse_number(argv[2]);
        request.safe_rip_start = parse_number(argv[3]);
        request.safe_rip_end = parse_number(argv[4]);
        request.expected_stack_low = parse_number(argv[5]);
        request.expected_stack_high = parse_number(argv[6]);
        request.max_capture_checks = argc >= 8 ? parse_number(argv[7]) : 32;
        request.expected_manager = argc == 9 ? parse_number(argv[8]) : 0;
        request.timeout_ms = 5000;
        result = ioctl(device, WSCALL_RUN, &request);
    } else if (!strcmp(argv[1], "call")) {
        if (argc != 9 && argc != 10 && argc != 11) usage(argv[0]);
        request.flags = WSCALL_ENTRY_BP | WSCALL_RETURN_BP;
        request.tid = parse_number(argv[2]);
        request.entry = parse_number(argv[3]);
        request.safe_rip_start = parse_number(argv[4]);
        request.safe_rip_end = parse_number(argv[5]);
        request.spin = parse_number(argv[6]);
        request.expected_stack_low = parse_number(argv[7]);
        request.expected_stack_high = parse_number(argv[8]);
        request.max_capture_checks = argc >= 10 ? parse_number(argv[9]) : 32;
        request.object = 0x11112222;
        request.function = 0x33334444;
        request.parameter_size = sizeof(*payload);
        payload->input = 0x123456789abcdef0ULL;
        request.timeout_ms = argc == 11 ? parse_number(argv[10]) : 5000;
        result = ioctl(device, WSCALL_RUN, &request);
    } else if (!strcmp(argv[1], "getter")) {
        if (argc != 12 && argc != 13) usage(argv[0]);
        request.flags = WSCALL_ENTRY_BP | WSCALL_RETURN_BP;
        request.tid = parse_number(argv[2]);
        request.entry = parse_number(argv[3]);
        request.object = parse_number(argv[4]);
        request.function = parse_number(argv[5]);
        request.safe_rip_start = parse_number(argv[6]);
        request.safe_rip_end = parse_number(argv[7]);
        request.expected_manager = parse_number(argv[8]);
        request.spin = parse_number(argv[9]);
        request.expected_stack_low = parse_number(argv[10]);
        request.expected_stack_high = parse_number(argv[11]);
        request.timeout_ms = argc == 13 ? parse_number(argv[12]) : 2000;
        if (!request.expected_manager) usage(argv[0]);
        request.parameter_size = 24;
        result = ioctl(device, WSCALL_RUN, &request);
    } else if (!strcmp(argv[1], "bench-getter")) {
        unsigned int count;

        if (argc != 13 && argc != 14) usage(argv[0]);
        count = parse_number(argv[2]);
        if (!count || count > WSCALL_MAX_BENCH_CALLS) usage(argv[0]);
        request.flags = WSCALL_ENTRY_BP | WSCALL_RETURN_BP;
        request.tid = parse_number(argv[3]);
        request.entry = parse_number(argv[4]);
        request.object = parse_number(argv[5]);
        request.function = parse_number(argv[6]);
        request.safe_rip_start = parse_number(argv[7]);
        request.safe_rip_end = parse_number(argv[8]);
        request.expected_manager = parse_number(argv[9]);
        request.spin = parse_number(argv[10]);
        request.expected_stack_low = parse_number(argv[11]);
        request.expected_stack_high = parse_number(argv[12]);
        request.timeout_ms = argc == 14 ? parse_number(argv[13]) : 2000;
        request.parameter_size = 24;
        if (request.expected_manager != 0x7ff3be3f2dc0ULL || request.tid != 4155962 || request.entry != 0x149658902ULL || request.object != 0x7ffa7e293c00ULL || request.function != 0x1573cf7c0ULL || request.safe_rip_start != 0x1445a0dd0ULL || request.safe_rip_end != 0x1445a1500ULL || request.spin != 0x140107e2eULL || request.expected_stack_low != 0x12000 || request.expected_stack_high != 0x110000) {
            fprintf(stderr, "bench-getter accepts only the currently validated portal GetActorScale3D call\n");
            close(device);
            return 2;
        }
        result = run_getter_benchmark(device, &request, count);
        close(device);
        return result;
    } else {
        usage(argv[0]);
    }
    if (result) {
        perror("ioctl");
        close(device);
        return 1;
    }
    if (!response_abi_ok(&request)) { fprintf(stderr, "driver ABI mismatch\n"); close(device); return 1; }
    print_result(&request);
    close(device);
    return request.status ? 1 : 0;
}
