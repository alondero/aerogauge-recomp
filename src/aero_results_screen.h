#ifndef AERO_RESULTS_SCREEN_H
#define AERO_RESULTS_SCREEN_H

#include "aero_championship_layout.h"
#include "aero_course_record_layout.h"
#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

enum {
    TIME_MISSING = 0x0AC9D740,

    PULSE_HALF = 15,
    PULSE_PERIOD = 30,
};

typedef enum {
    SPRITE_TITLE, SPRITE_GRID_FRAME, SPRITE_GRID_FRAME_END, SPRITE_MODE_LABEL, SPRITE_PLACE_LABEL, SPRITE_CHOICE,
    SPRITE_WINNER_HEADING, SPRITE_WINNER_GLYPHS, SPRITE_TOTAL_TIME_LABEL, SPRITE_KANJI, SPRITE_RETRY_LABEL,
    RESULTS_SPRITE_COUNT,
} ResultsSprite;

typedef struct { uint32_t first, second; } AeroCombine;

typedef struct { gpr phase, first, second; int32_t first_step, second_step; } ColorPulse;

static inline void aero_step_color_pulse(uint8_t* rdram, ColorPulse pulse) {
    const uint8_t phase = POINTEE_BU(pulse.phase);
    if (phase >= PULSE_PERIOD) return;
    const int32_t direction = phase < PULSE_HALF ? 1 : -1;
    POINTEE_B(pulse.first) = (int8_t)(POINTEE_BU(pulse.first) + direction * pulse.first_step);
    POINTEE_B(pulse.second) = (int8_t)(POINTEE_BU(pulse.second) + direction * pulse.second_step);
}

static inline void aero_advance_phase(uint8_t* rdram, gpr phase, int32_t period) {
    const uint8_t next = POINTEE_BU(phase) + 1;
    POINTEE_B(phase) = next == period ? 0 : next;
}

static inline void aero_draw_piece(uint8_t* rdram, recomp_context* ctx, recomp_func_t* piece, gpr holder,
                                   gpr argument) {
    ctx->r4 = holder;
    ctx->r5 = argument;
    piece(rdram, ctx);
}

static inline int aero_is_player_craft(uint8_t* rdram, uint8_t craft) {
    return MEM_B(SETUP_CRAFT, RACE_SETUP) == craft;
}

static inline int32_t aero_course_qualify_points(uint8_t* rdram) {
    return POINTEE_BU(ADD32(COURSE_QUALIFY, MEM_B(SETUP_COURSE, RACE_SETUP)));
}

static inline int32_t aero_final_course(uint8_t* rdram) {
    return MEM_B(SETUP_DIFFICULTY, RACE_SETUP) == 0 ? COURSE_NEO_ARENA : COURSE_CHINATOWN_JAM;
}

void aero_begin_tinted_tile(AeroDisplayList* list, uint32_t render_mode, AeroCombine combine, uint32_t color);
void aero_choose_text_color(uint8_t* rdram, recomp_context* ctx, uint32_t red, uint32_t green, uint32_t blue);
void aero_draw_text_at(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text, gpr font);
float aero_jitter_text_row(float line, int row);

void aero_draw_results_table_panel(uint8_t* rdram, recomp_context* ctx);
void aero_draw_best_lap_heading(uint8_t* rdram, recomp_context* ctx);
void aero_draw_place_labels(uint8_t* rdram, recomp_context* ctx);
void aero_draw_rank_labels(uint8_t* rdram, recomp_context* ctx);
void aero_draw_craft_frames(uint8_t* rdram, recomp_context* ctx);
void aero_draw_row_rules(uint8_t* rdram, recomp_context* ctx);
void aero_reveal_craft_pictures(uint8_t* rdram, recomp_context* ctx);
void aero_draw_player_marker(uint8_t* rdram, recomp_context* ctx);
void aero_draw_race_times(uint8_t* rdram, recomp_context* ctx);
void aero_draw_winner_time(uint8_t* rdram, recomp_context* ctx);
void aero_draw_player_place(uint8_t* rdram, recomp_context* ctx);
void aero_draw_winner_glow(uint8_t* rdram, recomp_context* ctx);
void aero_draw_first_place_panel(uint8_t* rdram, recomp_context* ctx);
void aero_draw_other_place_panel(uint8_t* rdram, recomp_context* ctx);
void aero_draw_result_craft(uint8_t* rdram, recomp_context* ctx);
void aero_draw_round_number(uint8_t* rdram, recomp_context* ctx);
void aero_draw_results_backdrop(uint8_t* rdram, recomp_context* ctx);
void aero_draw_time_backdrop(uint8_t* rdram, recomp_context* ctx);
void aero_draw_place_backdrop(uint8_t* rdram, recomp_context* ctx);
void aero_blink_lose_banner(uint8_t* rdram, recomp_context* ctx);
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
