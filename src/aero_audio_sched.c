#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "recomp.h"
#include "aero_guest_functions.h"
#include "aero_guest_globals.h"
#include "aero_log.h"
#include "aero_port_seams.h"

#define SCHEDULER_AUDIO_LIST_HEAD 0x264u
#define SCHEDULER_DO_AUDIO        0x280u
#define SCHEDULER_SIZE            0x284u
#define RDRAM_END                 0x80800000u
#define WORD_ALIGNMENT_MASK       3u

static int g_enabled = -1;
static int g_drain_logged = 0;

void aero_audio_sched_reset_for_test(int enabled) {
    g_enabled = enabled;
    g_drain_logged = 0;
}

static int drain_enabled(void) {
    if (g_enabled < 0) {
        const char* value = getenv("AERO_AUDIO_BACKLOG_DRAIN");
        g_enabled = !(value != NULL && value[0] == '0' && value[1] == '\0');
    }
    return g_enabled;
}

void aero_audio_sched_schedule(uint8_t* rdram, gpr scheduler) {
    if (rdram == NULL || !drain_enabled()) return;
    const gpr sched = (gpr)(int32_t)scheduler;
    const uint32_t address = (uint32_t)sched;
    if (address < (uint32_t)AERO_GUEST_ENTRY(aero_start_program) || address > RDRAM_END - SCHEDULER_SIZE) return;
    if ((address & WORD_ALIGNMENT_MASK) != 0) return;
    if (MEM_W(SCHEDULER_AUDIO_LIST_HEAD, sched) == 0 || MEM_W(SCHEDULER_DO_AUDIO, sched) != 0) return;
    MEM_W(SCHEDULER_DO_AUDIO, sched) = 1;
    if (!g_drain_logged) {
        g_drain_logged = 1;
        AERO_LOG_WARN("probe", "audio: scheduler audio backlog detected; starting queued task\n");
    }
}
