#ifndef AERO_RESULTS_SCREEN_H
#define AERO_RESULTS_SCREEN_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

#define RESULTS_ASSET(address)   {(address), (address) - 0x7D50u}
#define RESULTS_PICTURE(address) {(address), (address) - 0x8260u}

#define RACE_SETUP           AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define RACE_RESULT          AERO_GUEST(0x8016C2B0u, 0x801692D0u)
#define RACE_ORDER           AERO_GUEST(0x8019EC20u, 0x8019BC20u)
#define STANDINGS            AERO_GUEST(0x8019ED50u, 0x8019BD50u)
#define CRAFT_POINTS         AERO_GUEST(0x8019ED30u, 0x8019BD30u)
#define PREVIOUS_RANKS       AERO_GUEST(0x8019E200u, 0x8019B200u)
#define STARTING_GRID        AERO_GUEST(0x8008B6F0u, 0x8008B2A0u)
#define PLACE_POINTS         AERO_GUEST(0x80097980u, 0x800951F0u)
#define COURSE_QUALIFY       AERO_GUEST(0x80097988u, 0x800951F8u)
#define RESULTS_SPRITES      AERO_GUEST(0x8019E100u, 0x8019B100u)
#define RESULTS_PAGE         AERO_GUEST(0x8019E0F8u, 0x8019B0F8u)
#define SHADE_COLOR          AERO_GUEST(0x8019E1DCu, 0x8019B1DCu)
#define SHADE_RECT           AERO_GUEST(0x8019E1E0u, 0x8019B1E0u)
#define FADE_OUT_SECONDS     AERO_GUEST(0x8019E1E8u, 0x8019B1E8u)
#define SHOWN_TIME           AERO_GUEST(0x8019E1ECu, 0x8019B1ECu)
#define QUIT_CHOSEN          AERO_GUEST(0x8019E1F0u, 0x8019B1F0u)
#define PLAYER_QUALIFIED     AERO_GUEST(0x8019E1F1u, 0x8019B1F1u)
#define LEAVING_RESULTS      AERO_GUEST(0x8019E1F2u, 0x8019B1F2u)
#define NAMES_SHOWN          AERO_GUEST(0x8019E1F3u, 0x8019B1F3u)
#define ROWS_REVEALED_FRAMES AERO_GUEST(0x8008EAD8u, 0x8008CA38u)
#define RIVALS_CHOSEN        AERO_GUEST(0x8008EAD4u, 0x8008CA34u)

enum {
    SETUP_MODE = 0x00,
    SETUP_GROUP = 0x04,
    SETUP_CRAFT = 0x05,
    SETUP_COLOR = 0x07,
    SETUP_PLACE = 0x09,
    SETUP_COURSE = 0x0B,
    SETUP_NEEDED_PLACE = 0x0C,

    RACE_MODE_TIME_ATTACK = 0,
    RACE_MODE_SINGLE_RACE = 1,
    RACE_MODE_SINGLE_START = 2,
    RACE_MODE_CHAMPIONSHIP = 3,
    RACE_MODE_CHAMPIONSHIP_START = 4,
    RACE_MODE_VERSUS = 5,

    RACER_ROWS = 8,
    CRAFT_COUNT = 10,
    ORDER_TIMES = 0xE8,
    TIME_MISSING = 0x0AC9D740,

    RESULT_RACE_LAPS = 0x00,
    RESULT_CURRENT_LAP = 0x01,
    RESULT_PLACE = 0x03,
    RESULT_LAP_TIMES = 0x04,
    RESULT_TOTAL_TIME = 0x3C,
    RESULT_ELAPSED_TIME = 0x40,
    RESULT_PROGRESS = 0x80,

    STANDING_CRAFT = 0x00,
    STANDING_RANK = 0x08,
    STANDING_MOVEMENT = 0x10,
    STANDING_TOTAL = 0x18,
    STANDING_ROUND = 0x20,
    STANDING_RACE_WINS = 0x28,
    STANDING_LEAD_COUNT = 0x29,

    MOVEMENT_LEVEL = 0,
    MOVEMENT_UP = 1,
    MOVEMENT_DOWN = 2,

    PULSE_HALF = 15,
    PULSE_PERIOD = 30,
};

typedef enum {
    SPRITE_TITLE, SPRITE_RECORDS_LABEL, SPRITE_TIME_LABEL, SPRITE_MODE_LABEL, SPRITE_CRAFT_LABEL, SPRITE_CHOICE,
    SPRITE_RESULT_LABEL, SPRITE_RESULT_FRAME, SPRITE_LAP_LABEL, SPRITE_TROPHY, SPRITE_NEXT_LABEL,
    RESULTS_SPRITE_COUNT,
} ResultsSprite;

typedef struct { uint32_t first, second; } AeroCombine;

typedef struct { gpr phase, first, second; int32_t first_step, second_step; } ColorPulse;

static inline void aero_step_color_pulse(uint8_t* rdram, ColorPulse pulse) {
    const uint8_t phase = MEM_BU(0, pulse.phase);
    if (phase >= PULSE_PERIOD) return;
    const int32_t direction = phase < PULSE_HALF ? 1 : -1;
    MEM_B(0, pulse.first) = (int8_t)(MEM_BU(0, pulse.first) + direction * pulse.first_step);
    MEM_B(0, pulse.second) = (int8_t)(MEM_BU(0, pulse.second) + direction * pulse.second_step);
}

static inline void aero_advance_phase(uint8_t* rdram, gpr phase, int32_t period) {
    const uint8_t next = MEM_BU(0, phase) + 1;
    MEM_B(0, phase) = next == period ? 0 : next;
}

static inline void aero_draw_piece(uint8_t* rdram, recomp_context* ctx, recomp_func_t* piece, gpr holder, gpr argument) {
    ctx->r4 = holder;
    ctx->r5 = argument;
    piece(rdram, ctx);
}

static inline int aero_is_player_craft(uint8_t* rdram, uint8_t craft) {
    return MEM_B(SETUP_CRAFT, RACE_SETUP) == craft;
}

static inline int32_t aero_course_qualify_points(uint8_t* rdram) {
    return MEM_BU(0, ADD32(COURSE_QUALIFY, MEM_B(SETUP_COURSE, RACE_SETUP)));
}

static inline int32_t aero_final_course(uint8_t* rdram) {
    return MEM_B(SETUP_GROUP, RACE_SETUP) == 0 ? 3 : 4;
}

void aero_begin_tinted_tile(AeroDisplayList* list, uint32_t render_mode, AeroCombine combine, uint32_t color);
void aero_choose_text_color(uint8_t* rdram, recomp_context* ctx, uint32_t red, uint32_t green, uint32_t blue);
void aero_draw_text_at(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text, gpr font);
float aero_jitter_text_row(float line, int row);

void aero_draw_course_badge(uint8_t* rdram, recomp_context* ctx);
void aero_draw_race_heading(uint8_t* rdram, recomp_context* ctx);
void aero_draw_place_labels(uint8_t* rdram, recomp_context* ctx);
void aero_draw_rank_labels(uint8_t* rdram, recomp_context* ctx);
void aero_draw_craft_frames(uint8_t* rdram, recomp_context* ctx);
void aero_draw_row_rules(uint8_t* rdram, recomp_context* ctx);
void aero_reveal_craft_pictures(uint8_t* rdram, recomp_context* ctx);
void aero_draw_player_marker(uint8_t* rdram, recomp_context* ctx);
void aero_draw_race_times(uint8_t* rdram, recomp_context* ctx);
void aero_draw_player_time(uint8_t* rdram, recomp_context* ctx);
void aero_draw_player_place(uint8_t* rdram, recomp_context* ctx);
void aero_draw_winner_banner(uint8_t* rdram, recomp_context* ctx);
void aero_draw_first_place_panel(uint8_t* rdram, recomp_context* ctx);
void aero_draw_other_place_panel(uint8_t* rdram, recomp_context* ctx);
void aero_draw_result_craft(uint8_t* rdram, recomp_context* ctx);
void aero_draw_course_panel(uint8_t* rdram, recomp_context* ctx);
void aero_draw_results_backdrop(uint8_t* rdram, recomp_context* ctx);
void aero_draw_time_backdrop(uint8_t* rdram, recomp_context* ctx);
void aero_draw_place_backdrop(uint8_t* rdram, recomp_context* ctx);
void aero_blink_player_row(uint8_t* rdram, recomp_context* ctx);
void aero_draw_standings_panel(uint8_t* rdram, recomp_context* ctx);

void aero_layout_race_order(uint8_t* rdram, recomp_context* ctx);
void aero_layout_player_result(uint8_t* rdram, recomp_context* ctx);
void aero_layout_standings(uint8_t* rdram, recomp_context* ctx);
void aero_start_results_exit(uint8_t* rdram, recomp_context* ctx);
void aero_choose_next_scene(uint8_t* rdram, recomp_context* ctx);
void aero_toggle_results_choice(uint8_t* rdram, recomp_context* ctx);
void aero_setup_results(uint8_t* rdram, recomp_context* ctx);

void aero_order_race_results(uint8_t* rdram, recomp_context* ctx);
void aero_estimate_finish_time(uint8_t* rdram, recomp_context* ctx);
void aero_choose_rivals(uint8_t* rdram, recomp_context* ctx);
void aero_score_championship(uint8_t* rdram, recomp_context* ctx);

#endif
