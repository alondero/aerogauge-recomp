#ifndef AERO_AUDIO_LIST_H
#define AERO_AUDIO_LIST_H

#include "aero_guest.h"

enum { LIST_NEXT = 0x00, LIST_PREVIOUS = 0x04 };

static inline void aero_list_unlink(uint8_t* rdram, gpr node) {
    const gpr next = MEM_W(LIST_NEXT, node);
    if (next != 0) MEM_W(LIST_PREVIOUS, next) = MEM_W(LIST_PREVIOUS, node);
    const gpr previous = MEM_W(LIST_PREVIOUS, node);
    if (previous != 0) MEM_W(LIST_NEXT, previous) = MEM_W(LIST_NEXT, node);
}

static inline void aero_list_insert_after(uint8_t* rdram, gpr node, gpr previous) {
    const int32_t following = MEM_W(LIST_NEXT, previous);
    MEM_W(LIST_PREVIOUS, node) = (int32_t)previous;
    MEM_W(LIST_NEXT, node) = following;
    const gpr next = MEM_W(LIST_NEXT, previous);
    if (next != 0) MEM_W(LIST_PREVIOUS, next) = (int32_t)node;
    MEM_W(LIST_NEXT, previous) = (int32_t)node;
}

enum {
    EVENT_QUEUE_FREE_EVENTS = 0x00,
    EVENT_QUEUE_PENDING_EVENTS = 0x08,
    EVENT_QUEUE_COUNT = 0x10,
    QUEUED_DELTA = 0x08,
    QUEUED_TYPE = 0x0C,
    QUEUED_EVENT = 0x0C,
    QUEUED_EVENT_SIZE = 0x1C,
};

static inline void aero_queue_discard(uint8_t* rdram, gpr queue, gpr event) {
    const gpr next = MEM_W(LIST_NEXT, event);
    if (next != 0) {
        MEM_W(QUEUED_DELTA, next) =
            (int32_t)((uint32_t)MEM_W(QUEUED_DELTA, next) + (uint32_t)MEM_W(QUEUED_DELTA, event));
    }
    aero_list_unlink(rdram, event);
    aero_list_insert_after(rdram, event, queue);
}

#endif
