#include "aero_guest_sdk.h"

#define RACE_SETUP     AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define STARTING_GRID  AERO_GUEST(0x8008B6F0u, 0x8008B2A0u)
#define PREVIOUS_RANKS AERO_GUEST(0x8019E200u, 0x8019B200u)
#define CRAFT_POINTS   AERO_GUEST(0x8019ED30u, 0x8019BD30u)
#define STANDINGS      AERO_GUEST(0x8019ED50u, 0x8019BD50u)

enum {
    SETUP_CRAFT = 0x05,

    RACER_ROWS = 8,
    CRAFT_COUNT = 10,
    NO_CRAFT = -1,

    CRAFT_PRESENT = 0x00,
    CRAFT_TOTAL = 0x0A,
    CRAFT_ROUND = 0x14,

    STANDING_CRAFT = 0x00,
    STANDING_MOVEMENT = 0x10,
    STANDING_TOTAL = 0x18,
    STANDING_ROUND = 0x20,
    STANDING_RACE_WINS = 0x28,
    STANDING_LEAD_COUNT = 0x29,
};

static void clear_field(uint8_t* rdram, gpr table, int32_t field, int count) {
    for (int i = 0; i < count; ++i) MEM_B(field, ADD32(table, i)) = 0;
}

void aero_reset_championship(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    clear_field(rdram, CRAFT_POINTS, CRAFT_PRESENT, CRAFT_COUNT);
    clear_field(rdram, CRAFT_POINTS, CRAFT_TOTAL, CRAFT_COUNT);
    clear_field(rdram, CRAFT_POINTS, CRAFT_ROUND, CRAFT_COUNT);
    clear_field(rdram, STANDINGS, STANDING_CRAFT, RACER_ROWS);
    clear_field(rdram, STANDINGS, STANDING_MOVEMENT, RACER_ROWS);
    clear_field(rdram, STANDINGS, STANDING_TOTAL, RACER_ROWS);
    clear_field(rdram, STANDINGS, STANDING_ROUND, RACER_ROWS);
    clear_field(rdram, PREVIOUS_RANKS, 0, RACER_ROWS);
    MEM_B(STANDING_RACE_WINS, STANDINGS) = 0;
    MEM_B(STANDING_LEAD_COUNT, STANDINGS) = 0;
    for (int row = 0; row < RACER_ROWS; ++row) {
        const int32_t rival = MEM_B(0, ADD32(STARTING_GRID, row));
        const uint8_t craft = rival == NO_CRAFT ? MEM_BU(SETUP_CRAFT, RACE_SETUP) : (uint8_t)rival;
        MEM_B(CRAFT_PRESENT, ADD32(CRAFT_POINTS, craft)) = 1;
    }
}
