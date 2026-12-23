#ifndef AERO_SIM_RATE_H
#define AERO_SIM_RATE_H

#include <stdint.h>

#define AERO_RETAIL_FRAME_RATE 30.0f

typedef struct { int32_t count, index; } AeroSimStep;

extern AeroSimStep aero_sim_step;

void aero_sim_begin_frame(int32_t steps_per_frame);
void aero_sim_next_step(void);
double aero_sim_growth(double per_frame);
float aero_sim_approach_ratio(int32_t retail_steps);

static inline int aero_sim_is_first_step(void) {
    return aero_sim_step.index == 0;
}

static inline int aero_sim_is_last_step(void) {
    return aero_sim_step.index == aero_sim_step.count - 1;
}

static inline float aero_sim_rate(void) {
    return AERO_RETAIL_FRAME_RATE * (float)aero_sim_step.count;
}

static inline float aero_sim_amount(float per_frame) {
    return per_frame / (float)aero_sim_step.count;
}

static inline float aero_sim_impulse(float retail_force) {
    return aero_sim_is_first_step() ? retail_force * (float)aero_sim_step.count : 0.0f;
}

#endif
