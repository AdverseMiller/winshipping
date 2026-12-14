#include "FrameEventMailbox.h"

#include <stdint.h>
#include <stdlib.h>

struct ShellFrameEventNode {
    uint64_t revision;
    ShellOwnedFrame *frame;
};

static void release_node(ShellFrameEventNode *node) {
    if (!node) return;
    shell_frame_free(node->frame);
    free(node);
}

void shell_frame_event_mailbox_init(ShellFrameEventMailbox *mailbox) {
    if (!mailbox) return;
    atomic_init(&mailbox->latest, NULL);
    atomic_init(&mailbox->nextRevision, 0);
    atomic_init(&mailbox->clearRevision, 0);
}

int shell_frame_event_mailbox_publish_frame(ShellFrameEventMailbox *mailbox, ShellOwnedFrame *frame) {
    if (!mailbox || !frame) {
        shell_frame_free(frame);
        return 0;
    }
    ShellFrameEventNode *node = malloc(sizeof(*node));
    if (!node) {
        shell_frame_free(frame);
        return 0;
    }
    const uint64_t previous = atomic_load(&mailbox->nextRevision);
    if (previous == UINT64_MAX) {
        free(node);
        shell_frame_free(frame);
        return 0;
    }
    node->revision = atomic_fetch_add(&mailbox->nextRevision, 1) + 1;
    node->frame = frame;
    release_node(atomic_exchange(&mailbox->latest, node));
    return 1;
}

uint64_t shell_frame_event_mailbox_publish_clear(ShellFrameEventMailbox *mailbox) {
    if (!mailbox) return 0;
    const uint64_t previous = atomic_load(&mailbox->nextRevision);
    if (previous == UINT64_MAX) return 0;
    const uint64_t revision = atomic_fetch_add(&mailbox->nextRevision, 1) + 1;
    atomic_store(&mailbox->clearRevision, revision);
    release_node(atomic_exchange(&mailbox->latest, NULL));
    return revision;
}

ShellFrameEvent shell_frame_event_mailbox_take(ShellFrameEventMailbox *mailbox, uint64_t lastAppliedRevision) {
    ShellFrameEvent result = {SHELL_FRAME_EVENT_NONE, lastAppliedRevision, NULL};
    if (!mailbox) return result;
    ShellFrameEventNode *node = atomic_exchange(&mailbox->latest, NULL);
    const uint64_t clearRevision = atomic_load(&mailbox->clearRevision);
    if (node && node->revision > clearRevision && node->revision > lastAppliedRevision) {
        result.kind = SHELL_FRAME_EVENT_FRAME;
        result.revision = node->revision;
        result.frame = node->frame;
        node->frame = NULL;
    } else if (clearRevision > lastAppliedRevision) {
        result.kind = SHELL_FRAME_EVENT_CLEAR;
        result.revision = clearRevision;
    }
    release_node(node);
    return result;
}

void shell_frame_event_release(ShellFrameEvent *event) {
    if (!event) return;
    shell_frame_free(event->frame);
    event->frame = NULL;
    event->kind = SHELL_FRAME_EVENT_NONE;
}

void shell_frame_event_mailbox_drain(ShellFrameEventMailbox *mailbox) {
    if (!mailbox) return;
    release_node(atomic_exchange(&mailbox->latest, NULL));
}
