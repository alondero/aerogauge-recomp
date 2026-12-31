#ifndef AERO_DRIVING_ASSISTS_H
#define AERO_DRIVING_ASSISTS_H

#include "aero_assist_rules.h"
#include "recomp.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    AeroCoachView view;
    uint16_t accelerate_button;
    uint16_t brake_button;
    unsigned tick;
} AeroCoachDisplay;

void aero_assists_set_triggers(int player, float throttle, float brake);
void aero_assists_set_easy_turbo(int enabled);
void aero_assists_restore_lessons(unsigned learned);
unsigned aero_assists_learned_lessons(void);
AeroCoachDisplay aero_assists_coach_display(void);

uint8_t aero_assists_controls(uint8_t* rdram, gpr car, int player, uint8_t controls);
int aero_assists_is_coaching(void);
void aero_assists_watch(uint8_t* rdram, gpr car, uint16_t accelerate_button, uint16_t brake_button);

#ifdef __cplusplus
}
#endif

#endif
