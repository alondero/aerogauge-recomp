#ifndef AERO_SCHEDULER_H
#define AERO_SCHEDULER_H

#include "aero_guest_sdk.h"

void aero_link_client(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr client, gpr queue);
void aero_unlink_client(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr client);

static inline void aero_resume_frames(uint8_t* rdram, recomp_context* ctx) {
    aero_link_client(rdram, ctx, SCHEDULER, SCHEDULER_CLIENT, FRAME_QUEUE);
}

static inline void aero_suspend_frames(uint8_t* rdram, recomp_context* ctx) {
    aero_unlink_client(rdram, ctx, SCHEDULER, SCHEDULER_CLIENT);
}

#endif
