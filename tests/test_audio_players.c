#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aero_audio_list.h"

int aero_japan = 0;

void aero_run_sound_player(uint8_t* rdram, recomp_context* ctx);
void aero_run_sequence_player(uint8_t* rdram, recomp_context* ctx);
void aero_init_audio_events(uint8_t* rdram, recomp_context* ctx);
void aero_post_audio_event(uint8_t* rdram, recomp_context* ctx);
void aero_take_audio_event(uint8_t* rdram, recomp_context* ctx);

enum {
    RAM_SIZE = 0x800000,
    FRAME_TIME = 16000,
    START_TIME = 500000,
    CAPACITY = 4,
    TAKE_LIMIT = 100,
};

#define PLAYER ((gpr)(int32_t)0x80100000u)
#define RECORDS ((gpr)(int32_t)0x80101000u)
#define SOUNDS ((gpr)(int32_t)0x80102000u)
#define MESSAGE ((gpr)(int32_t)0x80103000u)
#define STACK ((gpr)(int32_t)0x80200000u)

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s %s, line %d: %s\n", aero_japan ? "jp" : "us", kind->name, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

typedef struct {
    const char* name;
    recomp_func_t* run;
    int32_t events, current, frame_time, next_delta, time;
    int16_t frame_event, marker_event;
    int32_t marker_result;
} Kind;

static const Kind k_kinds[] = {
    {"sound", aero_run_sound_player, 0x14, 0x28, 0x48, 0x4C, 0x50, 5, 3, 0},
    {"sequence", aero_run_sequence_player, 0x48, 0x38, 0x5C, 0x28, 0x1C, 9, 11, 0x7C},
};

static uint8_t ram[RAM_SIZE];
static const Kind* kind;
static unsigned takes;

static void copy_bytes(uint8_t* rdram, recomp_context* ctx) {
    for (uint32_t i = 0; i < (uint32_t)ctx->r6; ++i) {
        MEM_B(0, ADD32(ctx->r5, i)) = MEM_B(0, ADD32(ctx->r4, i));
    }
}

static void set_interrupt_mask(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = 1;
}

static void take_event(uint8_t* rdram, recomp_context* ctx) {
    if (++takes > TAKE_LIMIT) {
        fprintf(stderr, "%s %s: the player never returns\n", aero_japan ? "jp" : "us", kind->name);
        exit(1);
    }
    aero_take_audio_event(rdram, ctx);
}

recomp_func_t* get_function(int32_t address) {
    static const struct { uint32_t us, jp; recomp_func_t* function; } k_functions[] = {
        {0x8006A27Cu, 0x8006AD0Cu, aero_post_audio_event},
        {0x8006A3A0u, 0x8006AE30u, take_event},
        {0x8006AB10u, 0x8006B5A0u, set_interrupt_mask},
        {0x80074020u, 0x80074340u, copy_bytes},
    };
    for (unsigned i = 0; i < sizeof(k_functions) / sizeof(k_functions[0]); ++i) {
        if ((uint32_t)address == (aero_japan ? k_functions[i].jp : k_functions[i].us)) return k_functions[i].function;
    }
    fprintf(stderr, "%s %s: unexpected call to %08X\n", aero_japan ? "jp" : "us", kind->name, (uint32_t)address);
    exit(1);
}

static void prepare(void) {
    uint8_t* rdram = ram;
    memset(ram, 0, sizeof(ram));
    recomp_context ctx = {0};
    ctx.r4 = ADD32(PLAYER, kind->events);
    ctx.r5 = RECORDS;
    ctx.r6 = CAPACITY;
    aero_init_audio_events(rdram, &ctx);
    MEM_W(kind->frame_time, PLAYER) = FRAME_TIME;
    MEM_W(kind->time, PLAYER) = START_TIME;
    MEM_H(kind->current, PLAYER) = kind->frame_event;
}

static void post(int16_t type, int32_t value, int32_t delta) {
    uint8_t* rdram = ram;
    recomp_context ctx = {0};
    MEM_H(0x0, MESSAGE) = type;
    MEM_W(0x4, MESSAGE) = kind->marker_result != 0 ? value : (int32_t)SOUNDS;
    MEM_W(0x8, MESSAGE) = value << 16;
    MEM_W(0xC, MESSAGE) = 0;
    ctx.r4 = ADD32(PLAYER, kind->events);
    ctx.r5 = MESSAGE;
    ctx.r6 = delta;
    ctx.r29 = STACK;
    aero_post_audio_event(rdram, &ctx);
}

static int32_t handled_marker(void) {
    enum { SOUND_VOLUME = 0x2C };
    uint8_t* rdram = ram;
    return kind->marker_result != 0 ? MEM_W(kind->marker_result, PLAYER) : MEM_H(SOUND_VOLUME, SOUNDS);
}

static unsigned pending(void) {
    uint8_t* rdram = ram;
    unsigned count = 0;
    for (gpr event = MEM_W(kind->events + QUEUE_PENDING, PLAYER); event != 0; event = MEM_W(LIST_NEXT, event)) ++count;
    return count;
}

static void run(int32_t expected_delta, unsigned expected_takes, int16_t expected_type) {
    uint8_t* rdram = ram;
    recomp_context ctx = {0};
    const int32_t before = MEM_W(kind->time, PLAYER);
    ctx.r4 = PLAYER;
    ctx.r29 = STACK;
    takes = 0;
    kind->run(rdram, &ctx);
    CHECK((int32_t)ctx.r2 == expected_delta);
    CHECK(ctx.r29 == STACK);
    CHECK(takes == expected_takes);
    CHECK(MEM_W(kind->next_delta, PLAYER) == expected_delta);
    CHECK(MEM_W(kind->time, PLAYER) == before + expected_delta);
    CHECK(MEM_H(kind->current, PLAYER) == expected_type);
}

static void test_steady_frames(void) {
    prepare();
    for (int i = 0; i < 3; ++i) {
        run(FRAME_TIME, 1, kind->frame_event);
        CHECK(pending() == 0);
    }
}

static void test_queued_events_keep_their_order_and_times(void) {
    prepare();
    post(kind->marker_event, 11, 0);
    post(kind->marker_event, 22, 0);
    post(kind->marker_event, 33, 5000);
    run(5000, 3, kind->marker_event);
    CHECK(handled_marker() == 22);
    CHECK(pending() == 1);
    run(FRAME_TIME - 5000, 1, kind->frame_event);
    CHECK(handled_marker() == 33);
    CHECK(pending() == 0);
    run(FRAME_TIME, 1, kind->frame_event);
}

static void test_lost_frame_event_returns_when_the_queue_drains(void) {
    prepare();
    post(kind->marker_event, 11, 0);
    post(kind->marker_event, 22, 0);
    post(kind->marker_event, 33, 0);
    post(kind->marker_event, 44, 7000);
    run(7000, CAPACITY, kind->marker_event);
    CHECK(handled_marker() == 33);
    CHECK(pending() == 0);
    run(FRAME_TIME, 1, kind->frame_event);
    CHECK(handled_marker() == 44);
    CHECK(pending() == 0);
    post(kind->marker_event, 55, 1000);
    run(1000, 1, kind->marker_event);
    CHECK(pending() == 1);
    run(FRAME_TIME - 1000, 1, kind->frame_event);
    CHECK(handled_marker() == 55);
    run(FRAME_TIME, 1, kind->frame_event);
}

int main(int argc, char** argv) {
    if (argc != 2 || (strcmp(argv[1], "us") != 0 && strcmp(argv[1], "jp") != 0)) return 2;
    aero_japan = strcmp(argv[1], "jp") == 0;
    for (unsigned i = 0; i < sizeof(k_kinds) / sizeof(k_kinds[0]); ++i) {
        kind = &k_kinds[i];
        test_steady_frames();
        test_queued_events_keep_their_order_and_times();
        test_lost_frame_event_returns_when_the_queue_drains();
    }
    printf("audio_player_frame_event %s: OK\n", argv[1]);
    return 0;
}
