#include "sdk_kernel.h"

#define EMPTY_THREAD_QUEUE AERO_GUEST(0x80094870u, 0x80092340u)
#define HARDWARE_EVENTS    AERO_GUEST(0x801AAB10u, 0x801A7B30u)
#define TIMER_LIST         AERO_GUEST(0x80094BE0u, 0x80092720u)
#define SYSTEM_TIME        AERO_GUEST(0x801AD330u, 0x801AB150u)
#define LAST_COUNT         AERO_GUEST(0x801AD338u, 0x801AB158u)
#define LAST_TIMER_COUNT   AERO_GUEST(0x801AD340u, 0x801AB160u)
#define INSERT_TIMER       AERO_ADDR(0x80076F98u, 0x80077E58u)
#define SET_COMPARE        AERO_ADDR(0x8007B830u, 0x8007B3C0u)

enum {
    QUEUE_RECEIVERS = 0x00,
    QUEUE_SENDERS = 0x04,
    QUEUE_COUNT = 0x08,
    QUEUE_FIRST = 0x0C,
    QUEUE_CAPACITY = 0x10,
    QUEUE_MESSAGES = 0x14,
    QUEUE_UNAVAILABLE = -1,

    TIMER_NEXT = 0x00,
    TIMER_PREVIOUS = 0x04,
    TIMER_INTERVAL = 0x08,
    TIMER_REMAINING = 0x10,
    TIMER_QUEUE = 0x18,
    TIMER_MESSAGE = 0x1C,
};

void sdk_osCreateMesgQueue(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    MEM_W(QUEUE_RECEIVERS, queue) = (int32_t)EMPTY_THREAD_QUEUE;
    MEM_W(QUEUE_SENDERS, queue) = (int32_t)EMPTY_THREAD_QUEUE;
    MEM_W(QUEUE_COUNT, queue) = 0;
    MEM_W(QUEUE_FIRST, queue) = 0;
    MEM_W(QUEUE_CAPACITY, queue) = (int32_t)ctx->r6;
    MEM_W(QUEUE_MESSAGES, queue) = (int32_t)ctx->r5;
}

static int32_t wrap_slot(int32_t slot, int32_t capacity, uint32_t trap) {
    if (capacity == 0) do_break(trap);
    if (capacity == -1 && slot == INT32_MIN) do_break(trap + 0x18);
    return capacity == -1 ? 0 : slot % capacity;
}

static gpr message_slot(uint8_t* rdram, gpr queue, int32_t slot) {
    return ADD32(MEM_W(QUEUE_MESSAGES, queue), S32((uint32_t)slot << 2));
}

static void wake_waiting_thread(uint8_t* rdram, recomp_context* ctx, gpr threads) {
    if (MEM_W(THREAD_NEXT, MEM_W(0, threads)) == 0) return;
    const gpr thread = sdk_call_1(rdram, ctx, POP_THREAD, threads);
    sdk_call_1(rdram, ctx, SDK_OS_START_THREAD, thread);
}

static int wait_for_room(uint8_t* rdram, recomp_context* ctx, gpr queue, int32_t flag) {
    while (MEM_W(QUEUE_COUNT, queue) >= MEM_W(QUEUE_CAPACITY, queue)) {
        if (flag != OS_MESG_BLOCK) return 0;
        suspend_running_thread(rdram, ctx, ADD32(queue, QUEUE_SENDERS), THREAD_WAITING);
    }
    return 1;
}

static void append_message(uint8_t* rdram, gpr queue, int32_t message) {
    const int32_t first = MEM_W(QUEUE_FIRST, queue);
    const int32_t last = S32((uint32_t)first + (uint32_t)MEM_W(QUEUE_COUNT, queue));
    const int32_t slot = wrap_slot(last, MEM_W(QUEUE_CAPACITY, queue), AERO_ADDR(0x800687A8u, 0x80069238u));
    MEM_W(0, message_slot(rdram, queue, slot)) = message;
}

static void prepend_message(uint8_t* rdram, gpr queue, int32_t message) {
    const int32_t capacity = MEM_W(QUEUE_CAPACITY, queue);
    const int32_t before = S32((uint32_t)MEM_W(QUEUE_FIRST, queue) + (uint32_t)capacity - 1);
    MEM_W(QUEUE_FIRST, queue) = wrap_slot(before, capacity, AERO_ADDR(0x8006FDF8u, 0x800702F8u));
    MEM_W(0, message_slot(rdram, queue, MEM_W(QUEUE_FIRST, queue))) = message;
}

typedef void StoreMessage(uint8_t* rdram, gpr queue, int32_t message);

static gpr send_message(uint8_t* rdram, recomp_context* ctx, StoreMessage* store) {
    const gpr queue = ctx->r4;
    const int32_t message = (int32_t)ctx->r5;
    const int32_t flag = (int32_t)ctx->r6;
    const gpr status = disable_interrupts(rdram, ctx);
    if (!wait_for_room(rdram, ctx, queue, flag)) {
        restore_interrupts(rdram, ctx, status);
        return QUEUE_UNAVAILABLE;
    }
    store(rdram, queue, message);
    MEM_W(QUEUE_COUNT, queue) = S32((uint32_t)MEM_W(QUEUE_COUNT, queue) + 1);
    wake_waiting_thread(rdram, ctx, ADD32(queue, QUEUE_RECEIVERS));
    restore_interrupts(rdram, ctx, status);
    return 0;
}

void sdk_osSendMesg(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    ctx->r2 = send_message(rdram, ctx, append_message);
    ctx->r29 = caller_stack;
}

void sdk_osJamMesg(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    ctx->r2 = send_message(rdram, ctx, prepend_message);
    ctx->r29 = caller_stack;
}

static gpr receive_message(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr target = ctx->r5;
    const int32_t flag = (int32_t)ctx->r6;
    const gpr status = disable_interrupts(rdram, ctx);
    while (MEM_W(QUEUE_COUNT, queue) == 0) {
        if (flag == OS_MESG_NOBLOCK) {
            restore_interrupts(rdram, ctx, status);
            return QUEUE_UNAVAILABLE;
        }
        suspend_running_thread(rdram, ctx, ADD32(queue, QUEUE_RECEIVERS), THREAD_WAITING);
    }
    if (target != 0) MEM_W(0, target) = MEM_W(0, message_slot(rdram, queue, MEM_W(QUEUE_FIRST, queue)));
    const int32_t next = S32((uint32_t)MEM_W(QUEUE_FIRST, queue) + 1);
    MEM_W(QUEUE_FIRST, queue) = wrap_slot(next, MEM_W(QUEUE_CAPACITY, queue), AERO_ADDR(0x80066158u, 0x80066BE8u));
    MEM_W(QUEUE_COUNT, queue) = S32((uint32_t)MEM_W(QUEUE_COUNT, queue) - 1);
    wake_waiting_thread(rdram, ctx, ADD32(queue, QUEUE_SENDERS));
    restore_interrupts(rdram, ctx, status);
    return 0;
}

void sdk_osRecvMesg(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    ctx->r2 = receive_message(rdram, ctx);
    ctx->r29 = caller_stack;
}

void sdk_osSetEventMesg(uint8_t* rdram, recomp_context* ctx) {
    enum { EVENT_SIZE = 8, EVENT_QUEUE = 0, EVENT_MESSAGE = 4 };
    const gpr event = ADD32(HARDWARE_EVENTS, S32((uint32_t)ctx->r4 * EVENT_SIZE));
    const int32_t queue = (int32_t)ctx->r5;
    const int32_t message = (int32_t)ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(EVENT_QUEUE, event) = queue;
    MEM_W(EVENT_MESSAGE, event) = message;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osGetTime(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    const gpr status = disable_interrupts(rdram, ctx);
    const uint32_t count = (uint32_t)sdk_call(rdram, ctx, SDK_OS_GET_COUNT);
    const uint32_t elapsed = count - (uint32_t)MEM_W(0, LAST_COUNT);
    const uint64_t time = sdk_load_u64(rdram, SYSTEM_TIME, 0) + elapsed;
    restore_interrupts(rdram, ctx, status);
    ctx->r2 = S32(time >> 32);
    ctx->r3 = S32(time);
    ctx->r29 = caller_stack;
}

void sdk_osSetTime(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t cycles = (uint32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(0, LAST_TIMER_COUNT) = (int32_t)sdk_call(rdram, ctx, SDK_OS_GET_COUNT);
    sdk_call_1(rdram, ctx, SET_COMPARE, S32((uint32_t)MEM_W(0, LAST_TIMER_COUNT) + cycles));
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osSetTimer(uint8_t* rdram, recomp_context* ctx) {
    const gpr timer = ctx->r4;
    const uint64_t countdown = (uint64_t)(uint32_t)ctx->r6 << 32 | (uint32_t)ctx->r7;
    const uint64_t interval = sdk_load_u64(rdram, ctx->r29, 0x10);
    const int32_t queue = MEM_W(0x18, ctx->r29);
    const int32_t message = MEM_W(0x1C, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    MEM_W(TIMER_NEXT, timer) = 0;
    MEM_W(TIMER_PREVIOUS, timer) = 0;
    sdk_store_u64(rdram, timer, TIMER_INTERVAL, interval);
    sdk_store_u64(rdram, timer, TIMER_REMAINING, countdown != 0 ? countdown : interval);
    MEM_W(TIMER_QUEUE, timer) = queue;
    MEM_W(TIMER_MESSAGE, timer) = message;
    sdk_call_1(rdram, ctx, INSERT_TIMER, timer);
    if (MEM_W(TIMER_NEXT, MEM_W(0, TIMER_LIST)) == (int32_t)timer) {
        sdk_call_2(rdram, ctx, SDK_OS_SET_TIME, ctx->r2, ctx->r3);
    }
    ctx->r2 = 0;
    ctx->r29 = caller_stack;
}
