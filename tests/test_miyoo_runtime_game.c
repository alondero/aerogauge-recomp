#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "recomp.h"
#include "funcs.h"
#include "aero_hle.h"

#define BOOT func_80000400
#define MAIN_ENTRY 0x80000450u
#define MAIN func_80000450
#define SCHED_ENTRY 0x800005C0u
#define SCHED func_800005C0
#define AUDIO_ENTRY 0x80000610u
#define AUDIO func_80000610

#define MAIN_THREAD 0x80100000u
#define SCHED_THREAD 0x80100200u
#define AUDIO_THREAD 0x80100400u
#define SCHED_Q 0x80101000u
#define AUDIO_Q 0x80101100u
#define DONE_Q 0x80101200u
#define PI_Q 0x80101300u
#define SI_Q 0x80101400u
#define TIMER_Q 0x80101500u
#define SCRATCH 0x80102000u
#define TASK 0x80103000u
#define DISPLAY_LIST 0x80104000u
#define SOUND 0x80105000u
#define FRAME0 0x80200000u
#define FRAME1 0x80240000u
#define SCHEDULER 0x80106000u
#define AUDIO_TASK 0x80103100u
#define SOUND_PLAYER 0x80107000u
#define EVENTS 0x80107100u

#define MSG_VI 1u
#define MSG_RCP 2u
#define MSG_TASK 3u
#define FRAMES 30

void hh_aero_sched_entry(recomp_context *ctx);
void hh_aero_take_event_entry(recomp_context *ctx);

static unsigned sound_buffers, longest_length, vi_messages, drawing, main_ran_while_drawing, sound_while_drawing,
    tasks_while_drawing;

static uint32_t rd32(uint32_t a) { return *(volatile uint32_t *)(uintptr_t)a; }
static void wr32(uint32_t a, uint32_t v) { *(volatile uint32_t *)(uintptr_t)a = v; }
static uint16_t rd16(uint32_t a) { return *(volatile uint16_t *)(uintptr_t)(a ^ 2); }
static uint8_t rd8(uint32_t a) { return *(volatile uint8_t *)(uintptr_t)(a ^ 3); }
static void wr8(uint32_t a, uint8_t v) { *(volatile uint8_t *)(uintptr_t)(a ^ 3) = v; }

#define CHECK(name, cond) printf("%s %s\n", (cond) ? "PASS" : "FAIL", name)

static uint32_t call(recomp_func_t *fn, recomp_context *ctx, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    ctx->r4 = (gpr)(int32_t)a0;
    ctx->r5 = (gpr)(int32_t)a1;
    ctx->r6 = (gpr)(int32_t)a2;
    ctx->r7 = (gpr)(int32_t)a3;
    fn((uint8_t *)0x80000000u, ctx);
    return (uint32_t)ctx->r2;
}

static void stack_arg(recomp_context *ctx, unsigned offset, uint32_t value) {
    wr32((uint32_t)ctx->r29 + offset, value);
}

static void queue(recomp_context *ctx, uint32_t q, uint32_t count) {
    call(hle_osCreateMesgQueue, ctx, q, q + 0x20, count, 0);
}

static uint32_t receive(recomp_context *ctx, uint32_t q) {
    call(hle_osRecvMesg, ctx, q, SCRATCH + 0xF00, 1, 0);
    return rd32(SCRATCH + 0xF00);
}

static void start_thread(recomp_context *ctx, uint32_t thread, uint32_t id, uint32_t entry, uint32_t sp, uint32_t pri) {
    stack_arg(ctx, 16, sp);
    stack_arg(ctx, 20, pri);
    call(hle_osCreateThread, ctx, thread, id, entry, 0);
    call(hle_osStartThread, ctx, thread, 0, 0, 0);
}

void BOOT(uint8_t *rdram, recomp_context *ctx) {
    ctx->r29 = (gpr)(int32_t)0x80110000u;
    CHECK("boot_memory_size", rd32(0x80000318u) == 0x800000u);
    CHECK("cartridge_copied", rd32(0x80000400u) == 0x00010203u);
    call(hle___osInitialize_common, ctx, 0, 0, 0, 0);
    start_thread(ctx, MAIN_THREAD, 40, MAIN_ENTRY, 0x80120000u, 10);
}

void SCHED(uint8_t *rdram, recomp_context *ctx) {
    unsigned waiting = 0, yielding = 0, mixing = 0;
    wr32(AUDIO_TASK, 2);
    for (;;) {
        const uint32_t message = receive(ctx, SCHED_Q);
        if (message == MSG_VI) {
            vi_messages++;
            call(hle_osSendMesg, ctx, AUDIO_Q, MSG_VI, 0, 0);
            if (waiting == 2 && !yielding && !mixing) {
                yielding = 1;
                call(hle_osSpTaskYield, ctx, 0, 0, 0, 0);
            }
        } else if (message == MSG_RCP && mixing) {
            mixing = 0;
            tasks_while_drawing++;
            call(hle_osSpTaskLoad, ctx, TASK, 0, 0, 0);
            call(hle_osSpTaskStartGo, ctx, TASK, 0, 0, 0);
        } else if (message == MSG_RCP && yielding && call(hle_osSpTaskYielded, ctx, TASK, 0, 0, 0) == 1) {
            yielding = 0;
            mixing = 1;
            call(hle_osSpTaskLoad, ctx, AUDIO_TASK, 0, 0, 0);
            call(hle_osSpTaskStartGo, ctx, AUDIO_TASK, 0, 0, 0);
        } else if (message == MSG_TASK) {
            waiting = 2;
            drawing = 1;
            call(hle_osSpTaskLoad, ctx, TASK, 0, 0, 0);
            call(hle_osSpTaskStartGo, ctx, TASK, 0, 0, 0);
        } else if (message == MSG_RCP && waiting) {
            yielding = 0;
            if (--waiting == 0) {
                drawing = 0;
                call(hle_osSendMesg, ctx, DONE_Q, 1, 0, 0);
            }
        }
    }
}

void AUDIO(uint8_t *rdram, recomp_context *ctx) {
    call(hle_osAiSetFrequency, ctx, 22050, 0, 0, 0);
    for (;;) {
        receive(ctx, AUDIO_Q);
        const uint32_t length = call(hle_osAiGetLength, ctx, 0, 0, 0, 0);
        if (length > longest_length) longest_length = length;
        if (call(hle_osAiSetNextBuffer, ctx, SOUND, 1472, 0, 0) == 0) {
            sound_buffers++;
            if (drawing) sound_while_drawing++;
        }
    }
}

static void devices(recomp_context *ctx) {
    uint32_t i;
    int same = 1;

    stack_arg(ctx, 16, SCRATCH + 0x100);
    stack_arg(ctx, 20, 0x400);
    stack_arg(ctx, 24, PI_Q);
    call(hle_osPiStartDma, ctx, SCRATCH, 0, 0, 0x100000);
    CHECK("cartridge_read_message", receive(ctx, PI_Q) == SCRATCH);
    for (i = 0; i < 0x400; i++) same &= rd8(SCRATCH + 0x100 + i) == (uint8_t)(i * 7);
    CHECK("cartridge_read_bytes", same);

    call(hle_osContInit, ctx, SI_Q, SCRATCH, SCRATCH + 4, 0);
    CHECK("one_controller_with_a_pak", rd8(SCRATCH) == 1 && rd16(SCRATCH + 4) == 5 && rd8(SCRATCH + 6) == 1 && rd8(SCRATCH + 7) == 0);
    CHECK("other_ports_empty", rd8(SCRATCH + 11) != 0 && rd8(SCRATCH + 15) != 0 && rd8(SCRATCH + 19) != 0);

    for (i = 0; i < 16; i++) wr8(SCRATCH + i, (uint8_t)(0xA0 + i));
    CHECK("eeprom_present", call(hle_osEepromProbe, ctx, SI_Q, 0, 0, 0) == 1);
    CHECK("eeprom_write", call(hle_osEepromLongWrite, ctx, SI_Q, 4, SCRATCH, 16) == 0);
    call(hle_osEepromRead, ctx, SI_Q, 5, SCRATCH + 0x40, 0);
    CHECK("eeprom_read", rd32(SCRATCH + 0x40) == 0xA8A9AAABu && rd32(SCRATCH + 0x44) == 0xACADAEAFu);

    CHECK("pak_only_in_port_1", call(aero_pak_status, ctx, 0, 0, 0, 0) == 0 && call(aero_pak_status, ctx, 0, 1, 0, 0) == 1);
    CHECK("pak_formatted", call(aero_pak_read, ctx, 0, 0, 1, SCRATCH + 0x80) == 0 && rd8(SCRATCH + 0x81) == 0x2A);
    stack_arg(ctx, 16, 0);
    CHECK("pak_label_write_ignored", call(aero_pak_write, ctx, 0, 0, 1, SCRATCH) == 0);
    call(aero_pak_read, ctx, 0, 0, 1, SCRATCH + 0x80);
    CHECK("pak_label_kept", rd8(SCRATCH + 0x81) == 0x2A);
    stack_arg(ctx, 16, 1);
    call(aero_pak_write, ctx, 0, 0, 2, SCRATCH);
    call(aero_pak_read, ctx, 0, 0, 2, SCRATCH + 0x80);
    CHECK("pak_forced_label_write", rd32(SCRATCH + 0x80) == 0xA0A1A2A3u);
    call(aero_pak_write, ctx, 0, 0, 100, SCRATCH);
    call(aero_pak_read, ctx, 0, 0, 100, SCRATCH + 0x80);
    CHECK("pak_round_trip", rd32(SCRATCH + 0x8C) == 0xACADAEAFu);
    CHECK("pak_bounds", call(aero_pak_read, ctx, 0, 0, 1024, SCRATCH) == 4 && call(aero_pak_write, ctx, 0, 0, 1025, SCRATCH) == 4
          && call(aero_pak_read, ctx, 0, 0, 100, 0x807FFFF0u) == 4);
    CHECK("no_rumble_motor", call(hle_osMotorInit, ctx, SI_Q, SCRATCH, 0, 0) == 11);

    wr32(SCHEDULER + 0x264, TASK);
    wr32(SCHEDULER + 0x280, 0);
    ctx->r4 = (gpr)(int32_t)SCHEDULER;
    hh_aero_sched_entry(ctx);
    CHECK("audio_backlog_restarted", rd32(SCHEDULER + 0x280) == 1);
    wr32(SCHEDULER + 0x264, 0);
    wr32(SCHEDULER + 0x280, 0);
    hh_aero_sched_entry(ctx);
    CHECK("empty_audio_list_left_alone", rd32(SCHEDULER + 0x280) == 0);
}

static void sound_events(recomp_context *ctx, const char *name, uint32_t handler, uint32_t queue, uint32_t frame_time,
                         uint32_t frame_event) {
    const uint32_t q = SOUND_PLAYER + queue, first = EVENTS, second = EVENTS + 0x1C;
    uint32_t i;
    for (i = 0; i < 0x200; i += 4) wr32(SOUND_PLAYER + i, 0);
    wr32(SOUND_PLAYER + 8, handler);
    wr32(SOUND_PLAYER + frame_time, 16000);
    wr32(q, first);
    wr32(first, second);
    wr32(first + 4, q);
    wr32(second + 4, first);
    ctx->r4 = (gpr)(int32_t)q;
    hh_aero_take_event_entry(ctx);
    printf("%s %s_lost_frame_event_returns\n",
           rd32(q + 8) == first && rd32(first) == 0 && rd32(first + 4) == q + 8 && rd32(first + 8) == 16000
           && rd16(first + 12) == frame_event && rd32(q) == second && rd32(second + 4) == q ? "PASS" : "FAIL", name);
    hh_aero_take_event_entry(ctx);
    printf("%s %s_waiting_event_left_alone\n", rd32(q + 8) == first && rd32(q) == second ? "PASS" : "FAIL", name);
    wr32(q + 8, 0);
    wr32(SOUND_PLAYER + 8, handler + 4);
    hh_aero_take_event_entry(ctx);
    printf("%s %s_other_queues_left_alone\n", rd32(q + 8) == 0 && rd32(q) == second ? "PASS" : "FAIL", name);
}

static void clocks(recomp_context *ctx) {
    uint32_t before;
    call(hle_osSetTime, ctx, 3, 0, 0, 0);
    call(hle_osGetTime, ctx, 0, 0, 0, 0);
    CHECK("time_is_64_bit", (uint32_t)ctx->r2 == 3 && (uint32_t)ctx->r3 < 0x10000000u);
    before = call(hle_osGetCount, ctx, 0, 0, 0, 0);
    stack_arg(ctx, 16, 0);
    stack_arg(ctx, 20, 0);
    stack_arg(ctx, 24, TIMER_Q);
    stack_arg(ctx, 28, 77);
    call(hle_osSetTimer, ctx, SCRATCH + 0x800, 0, 0, 468750);
    CHECK("timer_message", receive(ctx, TIMER_Q) == 77);
    CHECK("timer_elapsed", call(hle_osGetCount, ctx, 0, 0, 0, 0) - before >= 468750);
    CHECK("empty_queue_poll", call(hle_osRecvMesg, ctx, TIMER_Q, 0, 0, 0) == 0xFFFFFFFFu);
    call(hle_osSendMesg, ctx, TIMER_Q, 1, 0, 0);
    call(hle_osJamMesg, ctx, TIMER_Q, 2, 0, 0);
    CHECK("jammed_message_first", receive(ctx, TIMER_Q) == 2 && receive(ctx, TIMER_Q) == 1);
    CHECK("virtual_to_physical", call(hle_osVirtualToPhysical, ctx, 0x80123456u, 0, 0, 0) == 0x00123456u);
}

static void command(uint32_t *at, uint32_t high, uint32_t low) {
    wr32(*at, high);
    wr32(*at + 4, low);
    *at += 8;
}

static void draw(recomp_context *ctx, uint32_t frame) {
    uint32_t at = DISPLAY_LIST;
    command(&at, 0xBC000006u, 0);
    command(&at, 0xFF10013Fu, frame & 0x1FFFFFFFu);
    command(&at, 0xED000000u, 320u << 14 | 240u << 2);
    command(&at, 0xBA001402u, 0x00300000u);
    command(&at, 0xF7000000u, 0x07C107C1u);
    command(&at, 0xF6000000u | 319u << 14 | 239u << 2, 0);
    command(&at, 0xE7000000u, 0);
    command(&at, 0xF7000000u, 0xF801F801u);
    command(&at, 0xF6000000u | 159u << 14 | 119u << 2, 0);
    command(&at, 0xE9000000u, 0);
    command(&at, 0xB8000000u, 0);
    wr32(TASK, 1);
    wr32(TASK + 0x30, DISPLAY_LIST);
    wr32(TASK + 0x34, at - DISPLAY_LIST);
    call(hle_osSendMesg, ctx, SCHED_Q, MSG_TASK, 1, 0);
}

void MAIN(uint8_t *rdram, recomp_context *ctx) {
    unsigned i, pressed = 0, steered = 0;
    queue(ctx, SCHED_Q, 16);
    queue(ctx, AUDIO_Q, 8);
    queue(ctx, DONE_Q, 4);
    queue(ctx, PI_Q, 4);
    queue(ctx, SI_Q, 4);
    queue(ctx, TIMER_Q, 4);
    call(hle_osCreatePiManager, ctx, 0, 0, 0, 0);
    call(hle_osSetEventMesg, ctx, 5, SI_Q, 9, 0);
    CHECK("own_priority", call(hle_osGetThreadPri, ctx, 0, 0, 0, 0) == 10);
    devices(ctx);
    sound_events(ctx, "effects", 0x80066F9Cu, 0x14, 0x48, 5);
    sound_events(ctx, "music", 0x8006983Cu, 0x48, 0x5C, 9);
    clocks(ctx);

    call(hle_osCreateViManager, ctx, 254, 0, 0, 0);
    wr32(SCRATCH + 0x904, 0x311Eu);
    call(hle_osViSetMode, ctx, SCRATCH + 0x900, 0, 0, 0);
    call(hle_osViSetSpecialFeatures, ctx, 0x5A, 0, 0, 0);
    call(hle_osViBlack, ctx, 0, 0, 0, 0);
    call(hle_osSetEventMesg, ctx, 4, SCHED_Q, MSG_RCP, 0);
    call(hle_osSetEventMesg, ctx, 9, SCHED_Q, MSG_RCP, 0);
    call(hle_osViSetEvent, ctx, SCHED_Q, MSG_VI, 1, 0);
    start_thread(ctx, SCHED_THREAD, 41, SCHED_ENTRY, 0x80130000u, 70);
    start_thread(ctx, AUDIO_THREAD, 42, AUDIO_ENTRY, 0x80140000u, 60);

    for (i = 0; i < FRAMES; i++) {
        const uint32_t frame = i & 1 ? FRAME1 : FRAME0;
        draw(ctx, frame);
        if (drawing) main_ran_while_drawing++;
        call(hle_osContStartReadData, ctx, SI_Q, 0, 0, 0);
        receive(ctx, SI_Q);
        call(hle_osContGetReadData, ctx, SCRATCH, 0, 0, 0);
        pressed |= rd16(SCRATCH);
        if (rd8(SCRATCH + 2) == 80) steered = 1;
        receive(ctx, DONE_Q);
        call(hle_osViSwapBuffer, ctx, frame, 0, 0, 0);
        while (call(hle_osViGetCurrentFramebuffer, ctx, 0, 0, 0, 0) != frame) {
            stack_arg(ctx, 16, 0);
            stack_arg(ctx, 20, 0);
            stack_arg(ctx, 24, TIMER_Q);
            stack_arg(ctx, 28, 1);
            call(hle_osSetTimer, ctx, SCRATCH + 0x800, 0, 0, 46875);
            receive(ctx, TIMER_Q);
        }
    }
    CHECK("next_frame_buffer", call(hle_osViGetNextFramebuffer, ctx, 0, 0, 0, 0) == FRAME1);
    CHECK("picture_in_the_frame_buffer", rd16(FRAME1 + (10 * 320 + 10) * 2) == 0xF801 && rd16(FRAME1 + (200 * 320 + 300) * 2) == 0x07C1);
    CHECK("buttons", (pressed & 0xA000) == 0xA000);
    CHECK("steering", steered);
    CHECK("retraces", vi_messages >= FRAMES);
    CHECK("sound_queued", sound_buffers >= FRAMES);
    CHECK("sound_length_within_a_retrace", longest_length <= 22100 / 60 * 4);
    printf("COUNTS vi %u sound %u sound_while_drawing %u main_ran_while_drawing %u"
           " tasks_while_drawing %u\n", vi_messages, sound_buffers, sound_while_drawing, main_ran_while_drawing,
           tasks_while_drawing);
    printf("DONE\n");
    fflush(stdout);
    for (;;) receive(ctx, DONE_Q);
}
