#include "platform/ps4/display/shell/FrameEventMailbox.h"

#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static atomic_uint freedFrames;
static atomic_uint allocatedFrames;

typedef struct StressContext {
    ShellFrameEventMailbox mailbox;
    atomic_int producerDone;
} StressContext;

void shell_frame_free(ShellOwnedFrame *frame) {
    if (!frame) return;
    atomic_fetch_add(&freedFrames, 1);
    free(frame);
}

static ShellOwnedFrame *new_frame(uint8_t value) {
    ShellOwnedFrame *frame = malloc(sizeof(*frame) + 1);
    assert(frame);
    frame->length = 1;
    frame->bytes[0] = value;
    atomic_fetch_add(&allocatedFrames, 1);
    return frame;
}

static void *stress_producer(void *argument) {
    StressContext *context = argument;
    for (unsigned index = 0; index < 10000; ++index) {
        assert(shell_frame_event_mailbox_publish_frame(&context->mailbox, new_frame((uint8_t)index)));
        if (index % 17 == 0) assert(shell_frame_event_mailbox_publish_clear(&context->mailbox));
    }
    atomic_store(&context->producerDone, 1);
    return NULL;
}

static void *stress_consumer(void *argument) {
    StressContext *context = argument;
    uint64_t lastRevision = 0;
    while (!atomic_load(&context->producerDone) || atomic_load(&context->mailbox.latest)) {
        ShellFrameEvent event = shell_frame_event_mailbox_take(&context->mailbox, lastRevision);
        if (event.kind == SHELL_FRAME_EVENT_NONE) {
            sched_yield();
            continue;
        }
        assert(event.revision > lastRevision);
        lastRevision = event.revision;
        shell_frame_event_release(&event);
    }
    return NULL;
}

int main(void) {
    ShellFrameEventMailbox mailbox;
    shell_frame_event_mailbox_init(&mailbox);

    assert(shell_frame_event_mailbox_publish_frame(&mailbox, new_frame(1)));
    assert(shell_frame_event_mailbox_publish_frame(&mailbox, new_frame(2)));
    assert(atomic_load(&freedFrames) == 1);
    ShellFrameEvent event = shell_frame_event_mailbox_take(&mailbox, 0);
    assert(event.kind == SHELL_FRAME_EVENT_FRAME && event.revision == 2 && event.frame && event.frame->bytes[0] == 2);
    shell_frame_event_release(&event);
    assert(atomic_load(&freedFrames) == 2 && event.frame == NULL);
    assert(shell_frame_event_mailbox_take(&mailbox, 2).kind == SHELL_FRAME_EVENT_NONE);

    assert(shell_frame_event_mailbox_publish_frame(&mailbox, new_frame(3)));
    assert(shell_frame_event_mailbox_publish_clear(&mailbox) == 4);
    assert(atomic_load(&freedFrames) == 3);
    event = shell_frame_event_mailbox_take(&mailbox, 2);
    assert(event.kind == SHELL_FRAME_EVENT_CLEAR && event.revision == 4 && event.frame == NULL);
    assert(shell_frame_event_mailbox_take(&mailbox, 4).kind == SHELL_FRAME_EVENT_NONE);

    assert(shell_frame_event_mailbox_publish_clear(&mailbox) == 5);
    assert(shell_frame_event_mailbox_publish_frame(&mailbox, new_frame(6)));
    event = shell_frame_event_mailbox_take(&mailbox, 4);
    assert(event.kind == SHELL_FRAME_EVENT_FRAME && event.revision == 6 && event.frame->bytes[0] == 6);
    shell_frame_event_release(&event);
    assert(atomic_load(&freedFrames) == 4);

    assert(shell_frame_event_mailbox_publish_frame(&mailbox, new_frame(7)));
    shell_frame_event_mailbox_drain(&mailbox);
    assert(atomic_load(&freedFrames) == 5);
    assert(shell_frame_event_mailbox_take(&mailbox, 7).kind == SHELL_FRAME_EVENT_NONE);

    atomic_store(&mailbox.nextRevision, UINT64_MAX);
    assert(!shell_frame_event_mailbox_publish_frame(&mailbox, new_frame(8)));
    assert(shell_frame_event_mailbox_publish_clear(&mailbox) == 0);
    assert(atomic_load(&freedFrames) == 6);

    StressContext stress;
    shell_frame_event_mailbox_init(&stress.mailbox);
    atomic_init(&stress.producerDone, 0);
    pthread_t producer;
    pthread_t consumer;
    assert(pthread_create(&producer, NULL, stress_producer, &stress) == 0);
    assert(pthread_create(&consumer, NULL, stress_consumer, &stress) == 0);
    assert(pthread_join(producer, NULL) == 0);
    assert(pthread_join(consumer, NULL) == 0);
    shell_frame_event_mailbox_drain(&stress.mailbox);
    assert(atomic_load(&freedFrames) == atomic_load(&allocatedFrames));

    puts("PS4 ShellUI frame event mailbox tests passed");
    return 0;
}
