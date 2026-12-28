#include <stdint.h>

#include "aero_log.h"
#include "aero_port_seams.h"
#include "recomp.h"

enum { NO_EVENT = -1 };

static uint32_t g_restored;

int32_t aero_audio_restore_frame_event(uint8_t* rdram, gpr event, int16_t frame_event, gpr frame_time, int32_t delta) {
    if (delta != 0 || MEM_H(0, event) != NO_EVENT) return delta;
    MEM_H(0, event) = frame_event;
    ++g_restored;
    if ((g_restored & (g_restored - 1)) == 0) {
        AERO_LOG_WARN("probe", "audio: a sound player lost its frame event; restored (%u so far)\n", g_restored);
    }
    return MEM_W(0, frame_time);
}
