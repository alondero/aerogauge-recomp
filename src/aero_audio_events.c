#include "aero_libaudio.h"

enum { EVENT_BYTES = 16, NEVER = INT32_MAX };

void aero_remove_audio_events(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const int16_t type = (int16_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    gpr event = MEM_W(EVENT_QUEUE_PENDING_EVENTS, queue);
    while (event != 0) {
        const gpr next = MEM_W(LIST_NEXT, event);
        if (MEM_H(QUEUED_TYPE, event) == type) aero_queue_discard(rdram, queue, event);
        event = next;
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

static void insert_by_delta(uint8_t* rdram, gpr queue, gpr event, int32_t delta) {
    const int never = delta == NEVER;
    gpr previous = ADD32(queue, EVENT_QUEUE_PENDING_EVENTS);
    while (previous != 0) {
        const gpr next = MEM_W(LIST_NEXT, previous);
        if (next == 0) {
            MEM_W(QUEUED_DELTA, event) = never ? 0 : delta;
            aero_list_insert_after(rdram, event, previous);
            return;
        }
        const int32_t next_delta = MEM_W(QUEUED_DELTA, next);
        if (delta < next_delta) {
            MEM_W(QUEUED_DELTA, event) = delta;
            MEM_W(QUEUED_DELTA, next) = (int32_t)((uint32_t)MEM_W(QUEUED_DELTA, next) - (uint32_t)delta);
            aero_list_insert_after(rdram, event, previous);
            return;
        }
        delta = (int32_t)((uint32_t)delta - (uint32_t)next_delta);
        previous = next;
    }
}

void aero_post_audio_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr message = ctx->r5;
    const int32_t delta = (int32_t)ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    const gpr event = MEM_W(EVENT_QUEUE_FREE_EVENTS, queue);
    if (event != 0) {
        aero_list_unlink(rdram, event);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_copy_audio_bytes), message, ADD32(event, QUEUED_EVENT), EVENT_BYTES,
                        0);
        insert_by_delta(rdram, queue, event, delta);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_take_audio_event(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr message = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    const gpr event = MEM_W(EVENT_QUEUE_PENDING_EVENTS, queue);
    int32_t delta = 0;
    if (event != 0) {
        aero_list_unlink(rdram, event);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_copy_audio_bytes), ADD32(event, QUEUED_EVENT), message, EVENT_BYTES,
                        0);
        aero_list_insert_after(rdram, event, queue);
        delta = MEM_W(QUEUED_DELTA, event);
    } else {
        MEM_H(EVENT_TYPE, message) = EVENT_NONE;
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r2 = delta;
    ctx->r29 = caller_stack;
}

void aero_init_audio_events(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr events = ctx->r5;
    const int32_t count = (int32_t)ctx->r6;
    MEM_W(EVENT_QUEUE_COUNT, queue) = 0;
    MEM_W(EVENT_QUEUE_PENDING_EVENTS + LIST_NEXT, queue) = 0;
    MEM_W(EVENT_QUEUE_PENDING_EVENTS + LIST_PREVIOUS, queue) = 0;
    MEM_W(EVENT_QUEUE_FREE_EVENTS + LIST_NEXT, queue) = 0;
    MEM_W(EVENT_QUEUE_FREE_EVENTS + LIST_PREVIOUS, queue) = 0;
    for (int32_t i = 0; i < count; ++i) aero_list_insert_after(rdram, ADD32(events, i * QUEUED_EVENT_SIZE), queue);
}

void aero_discard_audio_events(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    const gpr mask = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), OS_IM_NONE, 0, 0, 0);
    gpr event = MEM_W(EVENT_QUEUE_PENDING_EVENTS, queue);
    while (event != 0) {
        const gpr next = MEM_W(LIST_NEXT, event);
        aero_list_unlink(rdram, event);
        aero_list_insert_after(rdram, event, queue);
        event = next;
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r29 = caller_stack;
}
