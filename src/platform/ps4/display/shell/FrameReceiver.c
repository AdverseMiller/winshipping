#include "FrameReceiver.h"
#include "FrameEventMailbox.h"
#include "FrameRead.h"
#include "PuiBitmap.h"
#include "ShellTarget.h"
#include "ShellLog.h"
#include "ShellUpdateHook.h"

#include <orbis/Net.h>
#include <orbis/libkernel.h>

#include <sys/socket.h>
#include <sys/time.h>

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

enum { RECEIVER_PORT = 35679, RECEIVER_STOPPED = 0, RECEIVER_STARTING = 1, RECEIVER_RUNNING = 2, RECEIVER_STOPPING = 3 };
enum { FRAME_DEADLINE_US = 2000000 };

typedef struct LoopbackAddress {
    uint8_t length;
    uint8_t family;
    uint16_t port;
    uint32_t address;
    uint8_t padding[8];
} LoopbackAddress;

typedef struct SocketRead {
    OrbisNetId socket;
    uint64_t deadline;
} SocketRead;

_Static_assert(sizeof(LoopbackAddress) == sizeof(OrbisNetSockaddr), "PS4 loopback address layout changed");

static atomic_int receiverState;
static atomic_int stopRequested;
static atomic_int listenerSocket = ATOMIC_VAR_INIT(-1);
static atomic_int clientSocket = ATOMIC_VAR_INIT(-1);
static ShellFrameEventMailbox frameMailbox = {ATOMIC_VAR_INIT(NULL), ATOMIC_VAR_INIT(0), ATOMIC_VAR_INIT(0)};
static uint64_t lastAppliedRevision;
static OrbisPthread receiverThread;

static void close_socket(atomic_int *slot) {
    const int socket = atomic_exchange(slot, -1);
    if (socket >= 0) sceNetSocketClose(socket);
}

static int set_timeouts(OrbisNetId socket) {
    const struct timeval timeout = {0, 500000};
    return sceNetSetsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 && sceNetSetsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0;
}

static OrbisNetId open_listener(void) {
    const OrbisNetId socket = sceNetSocket("winshipping-shell-rx", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_STREAM, 0);
    if (socket < 0) return -1;
    const int reuse = 1;
    const LoopbackAddress address = {sizeof(LoopbackAddress), ORBIS_NET_AF_INET, sceNetHtons(RECEIVER_PORT), sceNetHtonl(UINT32_C(0x7f000001)), {0}};
    if (sceNetSetsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != 0 || !set_timeouts(socket) || sceNetBind(socket, (const OrbisNetSockaddr *)&address, sizeof(address)) != 0 || sceNetListen(socket, 1) != 0) {
        sceNetSocketClose(socket);
        return -1;
    }
    return socket;
}

static int32_t read_some(void *context, void *bytes, size_t length) {
    SocketRead *source = context;
    if (!source || atomic_load(&stopRequested) || sceKernelGetProcessTime() >= source->deadline) return -1;
    return sceNetRecv(source->socket, bytes, length, 0);
}

static void receive_client(OrbisNetId socket) {
    uint64_t lastSequence = 0;
    for (;;) {
        if (atomic_load(&stopRequested)) break;
        SocketRead source = {socket, sceKernelGetProcessTime() + FRAME_DEADLINE_US};
        ShellOwnedFrame *frame = NULL;
        uint64_t sequence = lastSequence;
        int empty = 0;
        const int result = shell_frame_read(read_some, &source, lastSequence, 1, &frame, &sequence, &empty);
        if (result < 0) {
            if (result != SHELL_FRAME_READ_IO || !atomic_load(&stopRequested)) shell_log_number("winshipping ShellUI receiver: frame stream ended result=", result);
            break;
        }
        lastSequence = sequence;
        if (atomic_load(&stopRequested)) {
            shell_frame_free(frame);
            break;
        }
        if (empty) {
            shell_frame_free(frame);
            (void)shell_frame_event_mailbox_publish_clear(&frameMailbox);
            continue;
        }
        if (!shell_frame_event_mailbox_publish_frame(&frameMailbox, frame)) {
            sceKernelDebugOutText(0, "winshipping ShellUI receiver: latest-frame mailbox unavailable; closing stream\n");
            break;
        }
    }
}

static void *receiver_worker(void *unused) {
    (void)unused;
    while (!atomic_load(&stopRequested)) {
        const int listener = atomic_load(&listenerSocket);
        if (listener < 0) break;
        const OrbisNetId socket = sceNetAccept(listener, NULL, NULL);
        if (socket < 0) {
            if (!atomic_load(&stopRequested)) sceKernelUsleep(10000);
            continue;
        }
        if (atomic_load(&stopRequested) || !set_timeouts(socket)) {
            sceNetSocketClose(socket);
            continue;
        }
        atomic_store(&clientSocket, socket);
        if (!atomic_load(&stopRequested)) receive_client(socket);
        close_socket(&clientSocket);
        if (!atomic_load(&stopRequested)) (void)shell_frame_event_mailbox_publish_clear(&frameMailbox);
    }
    return NULL;
}

int shell_receiver_is_active(void) {
    return atomic_load(&receiverState) != RECEIVER_STOPPED || atomic_load(&frameMailbox.latest) != NULL;
}

int shell_receiver_update_on_ui_thread(void) {
    if (!shell_target_is_shellui() || !shell_update_hook_is_ui_thread()) return -1;
    ShellFrameEvent event = shell_frame_event_mailbox_take(&frameMailbox, lastAppliedRevision);
    if (event.kind == SHELL_FRAME_EVENT_NONE) return 0;
    if (event.kind == SHELL_FRAME_EVENT_CLEAR) {
        const int result = shell_probe_hide_bitmap_on_ui_thread();
        if (result == 0) lastAppliedRevision = event.revision;
        else shell_log_number("winshipping ShellUI receiver: bitmap removal failed result=", result);
        return result;
    }
    const int result = shell_bitmap_show_received_frame_on_ui_thread(event.frame->bytes, event.frame->length);
    if (result != 0) {
        shell_log_number("winshipping ShellUI receiver: frame render failed result=", result);
        if (shell_bitmap_is_active()) (void)shell_probe_hide_bitmap_on_ui_thread();
    }
    lastAppliedRevision = event.revision;
    shell_frame_event_release(&event);
    return result;
}

int shell_probe_receiver_start(void) {
    if (!shell_target_is_shellui()) return -1;
    if (!shell_update_hook_has_ui_thread_proof()) return -2;
    int expected = RECEIVER_STOPPED;
    if (!atomic_compare_exchange_strong(&receiverState, &expected, RECEIVER_STARTING)) return -3;
    atomic_store(&stopRequested, 0);
    const OrbisNetId listener = open_listener();
    if (listener < 0) {
        atomic_store(&receiverState, RECEIVER_STOPPED);
        return -4;
    }
    atomic_store(&listenerSocket, listener);
    if (scePthreadCreate(&receiverThread, NULL, receiver_worker, NULL, "winship_shell_rx") != 0) {
        close_socket(&listenerSocket);
        atomic_store(&receiverState, RECEIVER_STOPPED);
        return -5;
    }
    atomic_store(&receiverState, RECEIVER_RUNNING);
    sceKernelDebugOutText(0, "winshipping ShellUI receiver: listening on loopback port 35679\n");
    return 0;
}

int shell_probe_receiver_stop(void) {
    if (!shell_target_is_shellui()) return -1;
    int expected = RECEIVER_RUNNING;
    if (!atomic_compare_exchange_strong(&receiverState, &expected, RECEIVER_STOPPING)) return expected == RECEIVER_STOPPED ? 0 : -2;
    atomic_store(&stopRequested, 1);
    close_socket(&listenerSocket);
    close_socket(&clientSocket);
    if (scePthreadJoin(receiverThread, NULL) != 0) return -4;
    atomic_store(&receiverState, RECEIVER_STOPPED);
    (void)shell_frame_event_mailbox_publish_clear(&frameMailbox);
    sceKernelDebugOutText(0, "winshipping ShellUI receiver: worker stopped; UI clear pending\n");
    return shell_bitmap_is_active() ? 1 : 0;
}
