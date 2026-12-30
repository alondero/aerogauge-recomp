#include "aero_championship_layout.h"
#include "aero_guest_sdk.h"

enum {
    NO_CRAFT = -1,
};

static void clear_field(uint8_t* rdram, gpr table, int32_t field, int count) {
    for (int i = 0; i < count; ++i) MEM_B(field, ADD32(table, i)) = 0;
}

void aero_reset_championship(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    clear_field(rdram, CRAFT_POINTS, CRAFT_PRESENT, CRAFT_COUNT);
    clear_field(rdram, CRAFT_POINTS, CRAFT_TOTAL, CRAFT_COUNT);
    clear_field(rdram, CRAFT_POINTS, CRAFT_ROUND, CRAFT_COUNT);
    clear_field(rdram, CHAMPIONSHIP_STANDINGS, STANDING_CRAFT, RACER_COUNT);
    clear_field(rdram, CHAMPIONSHIP_STANDINGS, STANDING_MOVEMENT, RACER_COUNT);
    clear_field(rdram, CHAMPIONSHIP_STANDINGS, STANDING_TOTAL, RACER_COUNT);
    clear_field(rdram, CHAMPIONSHIP_STANDINGS, STANDING_ROUND, RACER_COUNT);
    clear_field(rdram, PREVIOUS_RANKS, 0, RACER_COUNT);
    MEM_B(STANDING_POLE_COUNT, CHAMPIONSHIP_STANDINGS) = 0;
    MEM_B(STANDING_WIN_COUNT, CHAMPIONSHIP_STANDINGS) = 0;
    for (int row = 0; row < RACER_COUNT; ++row) {
        const int32_t rival = POINTEE_B(ADD32(RIVAL_ROSTER, row));
        const uint8_t craft = rival == NO_CRAFT ? MEM_BU(SETUP_CRAFT, RACE_SETUP) : (uint8_t)rival;
        MEM_B(CRAFT_PRESENT, ADD32(CRAFT_POINTS, craft)) = 1;
    }
}
