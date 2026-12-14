#pragma once

#include "FrameRead.h"

#include <stdatomic.h>
#include <stdint.h>

typedef struct ShellFrameEventNode ShellFrameEventNode;

typedef enum ShellFrameEventKind {
    SHELL_FRAME_EVENT_NONE = 0,
    SHELL_FRAME_EVENT_FRAME = 1,
    SHELL_FRAME_EVENT_CLEAR = 2
} ShellFrameEventKind;

typedef struct ShellFrameEvent {
    ShellFrameEventKind kind;
    uint64_t revision;
    ShellOwnedFrame *frame;
} ShellFrameEvent;

typedef struct ShellFrameEventMailbox {
    _Atomic(ShellFrameEventNode *) latest;
    atomic_uint_fast64_t nextRevision;
    atomic_uint_fast64_t clearRevision;
} ShellFrameEventMailbox;

/* One producer publishes at a time; the UI thread takes events. Publishing always takes ownership of frame. */
void shell_frame_event_mailbox_init(ShellFrameEventMailbox *mailbox);
int shell_frame_event_mailbox_publish_frame(ShellFrameEventMailbox *mailbox, ShellOwnedFrame *frame);
uint64_t shell_frame_event_mailbox_publish_clear(ShellFrameEventMailbox *mailbox);
ShellFrameEvent shell_frame_event_mailbox_take(ShellFrameEventMailbox *mailbox, uint64_t lastAppliedRevision);
void shell_frame_event_release(ShellFrameEvent *event);
void shell_frame_event_mailbox_drain(ShellFrameEventMailbox *mailbox);
