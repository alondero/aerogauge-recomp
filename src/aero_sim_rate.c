#include <math.h>

#include "aero_sim_rate.h"

enum { MAX_STEPS_PER_FRAME = 4 };

AeroSimStep aero_sim_step = {1, 0};

void aero_sim_begin_frame(int32_t steps_per_frame) {
    const int is_supported = steps_per_frame == 2 || steps_per_frame == MAX_STEPS_PER_FRAME;
    aero_sim_step = (AeroSimStep){is_supported ? steps_per_frame : 1, 0};
}

void aero_sim_next_step(void) {
    if (!aero_sim_is_last_step()) ++aero_sim_step.index;
}

double aero_sim_growth(double per_frame) {
    if (aero_sim_step.count == 1) return per_frame;
    return pow(1.0 + per_frame, 1.0 / (double)aero_sim_step.count) - 1.0;
}

float aero_sim_approach_ratio(int32_t retail_steps) {
    if (aero_sim_step.count == 1) return (float)retail_steps;
    return (float)(-1.0 / aero_sim_growth(-1.0 / (double)retail_steps));
}
