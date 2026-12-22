#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp.h"

#undef NDEBUG
#include <assert.h>

extern "C" void aero_audio_sched_schedule(uint8_t* rdram, recomp_context* ctx);
extern "C" void aero_audio_sched_reset_for_test(int enabled);

#define RDRAM_SIZE (8u * 1024u * 1024u)
#define SC 0x801A8868u
#define SC_AUDIO_HEAD 0x264u
#define SC_AUDIO_TAIL 0x26Cu
#define SC_DO_AUDIO 0x280u
#define TASK_BASE 0x800F6A88u
#define TASK_NEXT 0x0u

static uint8_t* rdram;

static uint32_t off(uint32_t a) { return a - 0x80000000u; }
static void w32(uint32_t a, uint32_t v) { *(uint32_t*)(rdram + off(a)) = v; }
static uint32_t r32(uint32_t a) { return *(uint32_t*)(rdram + off(a)); }

static void hook(uint32_t sc) {
    recomp_context ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.r4 = (gpr)(int32_t)sc;
    aero_audio_sched_schedule(rdram, &ctx);
}

static void append_audio(uint32_t task) {
    w32(task + TASK_NEXT, 0);
    const uint32_t tail = r32(SC + SC_AUDIO_TAIL);
    if (tail != 0) w32(tail + TASK_NEXT, task); else w32(SC + SC_AUDIO_HEAD, task);
    w32(SC + SC_AUDIO_TAIL, task);
    w32(SC + SC_DO_AUDIO, 1);
}

static uint32_t schedule_audio(void) {
    hook(SC);
    if (r32(SC + SC_DO_AUDIO) == 0) return 0;
    const uint32_t task = r32(SC + SC_AUDIO_HEAD);
    w32(SC + SC_DO_AUDIO, 0);
    const uint32_t next = r32(task + TASK_NEXT);
    w32(SC + SC_AUDIO_HEAD, next);
    if (next == 0) w32(SC + SC_AUDIO_TAIL, 0);
    return task;
}

static int queued(void) {
    int n = 0;
    for (uint32_t t = r32(SC + SC_AUDIO_HEAD); t != 0; t = r32(t + TASK_NEXT)) n++;
    return n;
}

static void reset(int enabled) {
    memset(rdram, 0, RDRAM_SIZE);
    aero_audio_sched_reset_for_test(enabled);
}

static int retrace(uint32_t posted_task) {
    append_audio(posted_task);
    int started = 0;
    while (schedule_audio() != 0) started++;
    return started;
}

static void backlog_drains_on_first_schedule(void) {
    reset(1);
    append_audio(TASK_BASE + 0x000);
    append_audio(TASK_BASE + 0x7C0);
    w32(SC + SC_DO_AUDIO, 0);
    assert(retrace(TASK_BASE + 0xF80) == 3);
    assert(queued() == 0);
    for (int frame = 0; frame < 120; frame++) {
        assert(retrace(TASK_BASE + 0x7C0u * (uint32_t)(frame % 3)) == 1);
        assert(queued() == 0 && "after recovery each task starts one retrace after posting");
    }
}

static void normal_state_is_unchanged(void) {
    reset(1);
    hook(SC);
    assert(r32(SC + SC_DO_AUDIO) == 0);
    append_audio(TASK_BASE);
    hook(SC);
    assert(r32(SC + SC_DO_AUDIO) == 1);
    assert(queued() == 1);
}

static void set_drain_variable(const char* value) {
#if defined(_WIN32)
    _putenv_s("AERO_AUDIO_BACKLOG_DRAIN", value != nullptr ? value : "");
#else
    if (value != nullptr) setenv("AERO_AUDIO_BACKLOG_DRAIN", value, 1);
    else unsetenv("AERO_AUDIO_BACKLOG_DRAIN");
#endif
}

static uint32_t do_audio_after_hook(const char* drain_variable) {
    set_drain_variable(drain_variable);
    reset(-1);
    append_audio(TASK_BASE);
    w32(SC + SC_DO_AUDIO, 0);
    hook(SC);
    return r32(SC + SC_DO_AUDIO);
}

static void environment_kill_switch_keeps_rom_behaviour(void) {
    assert(do_audio_after_hook("0") == 0);
    assert(do_audio_after_hook(nullptr) == 1);
    assert(do_audio_after_hook("1") == 1);
    assert(do_audio_after_hook("00") == 1);
    set_drain_variable(nullptr);
}

static void rejects_invalid_scheduler_pointers(void) {
    reset(1);
    const uint32_t bad[] = {0u, 0x00001000u, 0x807FFF00u, SC + 2u};
    for (uint32_t sc : bad) hook(sc);
    for (uint32_t i = 0; i < RDRAM_SIZE; i += 4) assert(*(uint32_t*)(rdram + i) == 0);
}

int main(void) {
    rdram = static_cast<uint8_t*>(calloc(1, RDRAM_SIZE));
    assert(rdram != nullptr);
    backlog_drains_on_first_schedule();
    normal_state_is_unchanged();
    environment_kill_switch_keeps_rom_behaviour();
    rejects_invalid_scheduler_pointers();
    free(rdram);
    puts("test_audio_sched: OK");
    return 0;
}
