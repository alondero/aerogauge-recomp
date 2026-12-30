#include "aero_results_screen.h"
#include "aero_save_layout.h"
#include "aero_sequence_layout.h"

enum {
    PAGE_RECORDS = 0,
    PAGE_RESULT = 1,
    PAGE_STANDINGS = 2,

    TIME_ATTACK_WAIT = 2,
    TIME_ATTACK_RECORD_WAIT = 11,
    PAGE_WAIT = 31,
    VERSUS_WAIT = 16,

    FIRST_ROUND = 0,
    FIRST_PLACE = 1,
    NO_GHOST = -1,
};

typedef enum { STYLE_OPAQUE, STYLE_BLENDED, STYLE_TILE } SpriteStyle;

typedef struct {
    recomp_func_t* draw;
    AeroRegional argument;
    SpriteStyle style;
    ResultsSprite sprite;
} ResultsPiece;

typedef struct { ResultsSprite slot; AeroSprite sprite; } SpritePlacement;

#define PIECE(function)              {.draw = (function)}
#define PIECE_OF(function, crafts)   {.draw = (function), .argument = crafts}
#define PIECE_OF_RACE(function)      {.draw = (function), .argument = {0, 0}}
#define PIECE_OF_SEASON(function)    {.draw = (function), .argument = {1, 1}}
#define PIECE_SPRITE(look, slot)     {.style = (look), .sprite = (slot)}
#define PIECE_COUNT(pieces)          (sizeof(pieces) / sizeof((pieces)[0]))

static const SpritePlacement k_grid_frame = {
    SPRITE_GRID_FRAME, {96, 41, 96, 41, 0x1A, 0xAF, IMAGE_YOUR_GRID_FRAME, PALETTE_YOUR_GRID_FRAME}};
static const SpritePlacement k_grid_frame_end = {
    SPRITE_GRID_FRAME_END, {16, 14, 16, 14, 0x7A, 0xCA, IMAGE_YOUR_GRID_FRAME_END, PALETTE_YOUR_GRID_FRAME_END}};
static const SpritePlacement k_single_race_label = {
    SPRITE_MODE_LABEL, {160, 7, 160, 7, 0x8E, 0xBC, IMAGE_SINGLE_MATCH_LABEL, PALETTE_SINGLE_MATCH_LABEL}};
static const SpritePlacement k_championship_label = {
    SPRITE_MODE_LABEL, {160, 7, 160, 7, 0x8E, 0xBC, IMAGE_GRAND_PRIX_LABEL, PALETTE_GRAND_PRIX_LABEL}};
static const SpritePlacement k_retry_label = {
    SPRITE_RETRY_LABEL, {48, 9, 48, 9, 0xF3, 0xC6, IMAGE_RETRY_LABEL, PALETTE_RETRY_LABEL}};

static void place_sprite(uint8_t* rdram, const SpritePlacement* placement) {
    aero_store_sprite(rdram, ADD32(RESULTS_SPRITES, placement->slot * SPRITE_SIZE), &placement->sprite);
}

static void place_sprites(uint8_t* rdram, const SpritePlacement* placements, size_t count) {
    for (size_t i = 0; i < count; ++i) place_sprite(rdram, &placements[i]);
}

static void place_choice_rects(uint8_t* rdram) {
    static const AeroRect k_upper = {0xF3, 0xC6, 0x124, 0xCF};
    static const AeroRect k_lower = {0xF3, 0xD0, 0x124, 0xD7};
    const int quits = GLOBAL_BU(QUIT_CHOSEN) != 0;
    aero_store_rect(rdram, MENU_BLINK_RECT, quits ? k_lower : k_upper);
    aero_store_rect(rdram, RESULTS_SCREEN_SHADE_RECT, quits ? k_upper : k_lower);
}

void aero_place_choice_rects(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    place_choice_rects(rdram);
}

void aero_layout_race_order(uint8_t* rdram, recomp_context* ctx) {
    static const SpritePlacement k_sprites[] = {
        {SPRITE_TITLE, {160, 11, 160, 11, 0x1C, 0x16, IMAGE_STARTING_GRID_TITLE, PALETTE_STARTING_GRID_TITLE}},
        {SPRITE_CHOICE, {160, 20, 160, 20, 0x8C, 0xC4, IMAGE_QUALIFY_CHOICE, PALETTE_QUALIFY_CHOICE}},
    };
    (void)ctx;
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    place_sprites(rdram, k_sprites, PIECE_COUNT(k_sprites));
    place_sprite(rdram, &k_grid_frame);
    place_sprite(rdram, &k_grid_frame_end);
    if (mode == RACE_MODE_SINGLE_QUALIFYING) place_sprite(rdram, &k_single_race_label);
    else if (mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) place_sprite(rdram, &k_championship_label);
    place_choice_rects(rdram);
}

void aero_layout_player_result(uint8_t* rdram, recomp_context* ctx) {
    static const SpritePlacement k_sprites[] = {
        {SPRITE_TITLE, {112, 19, 112, 19, 0x1C, 0x1B, IMAGE_WINNERS_MACHINE_TITLE, PALETTE_WINNERS_MACHINE_TITLE}},
        {SPRITE_PLACE_LABEL, {80, 6, 71, 6, 0x3E, 0xCE, IMAGE_YOUR_POSITION_LABEL, PALETTE_YOUR_POSITION_LABEL}},
        {SPRITE_CHOICE, {160, 20, 160, 20, 0x8C, 0xC4, IMAGE_FINAL_RESULT_CHOICE, PALETTE_FINAL_RESULT_CHOICE}},
        {SPRITE_WINNER_HEADING, {160, 18, 160, 18, 0x8D, 0x1C, IMAGE_WINNERS_MACHINE_HEADING,
                                 PALETTE_WINNERS_MACHINE_HEADING}},
        {SPRITE_WINNER_GLYPHS, {96, 20, 84, 20, 0x8D, 0x2F, IMAGE_WINNER_GLYPHS, PALETTE_WINNER_GLYPHS}},
        {SPRITE_TOTAL_TIME_LABEL, {64, 5, 53, 5, 0xEE, 0x70, IMAGE_TOTAL_TIME_SMALL_LABEL,
                                   PALETTE_TOTAL_TIME_SMALL_LABEL}},
        {SPRITE_KANJI, {120, 46, 40, 46, 0xB3, 0x87, IMAGE_GLOWING_KANJI, PALETTE_GLOWING_KANJI}},
    };
    (void)ctx;
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    place_sprites(rdram, k_sprites, PIECE_COUNT(k_sprites));
    place_sprite(rdram, &k_grid_frame);
    place_sprite(rdram, &k_grid_frame_end);
    if (mode == RACE_MODE_SINGLE_RACE) {
        place_sprite(rdram, &k_single_race_label);
        place_sprite(rdram, &k_retry_label);
    } else if (mode == RACE_MODE_CHAMPIONSHIP) {
        place_sprite(rdram, &k_championship_label);
    }
    place_choice_rects(rdram);
}

void aero_layout_standings(uint8_t* rdram, recomp_context* ctx) {
    static const SpritePlacement k_sprites[] = {
        {SPRITE_TITLE, {112, 21, 112, 21, 0x1C, 0x16, IMAGE_POINT_RANKING_TITLE, PALETTE_POINT_RANKING_TITLE}},
        {SPRITE_PLACE_LABEL, {80, 6, 71, 6, 0x3D, 0xCE, IMAGE_YOUR_RANKING_LABEL, PALETTE_YOUR_RANKING_LABEL}},
        {SPRITE_CHOICE, {160, 20, 160, 20, 0x8C, 0xC4, IMAGE_POINT_RANKING_CHOICE, PALETTE_POINT_RANKING_CHOICE}},
    };
    (void)ctx;
    place_sprites(rdram, k_sprites, PIECE_COUNT(k_sprites));
    place_sprite(rdram, &k_grid_frame);
    place_sprite(rdram, &k_grid_frame_end);
    place_sprite(rdram, &k_championship_label);
    place_sprite(rdram, &k_retry_label);
    place_choice_rects(rdram);
}

static void draw_placed_sprite(uint8_t* rdram, recomp_context* ctx, gpr holder, SpriteStyle style, ResultsSprite slot) {
    const uint32_t draw = style == STYLE_OPAQUE    ? AERO_ENTRY(aero_draw_menu_sprite)
                          : style == STYLE_BLENDED ? AERO_ENTRY(aero_draw_blended_sprite)
                                                   : AERO_ENTRY(aero_draw_palette_tile);
    aero_menu_call(rdram, ctx, draw, holder, ADD32(RESULTS_SPRITES, slot * SPRITE_SIZE), 0);
}

static void draw_pieces(uint8_t* rdram, recomp_context* ctx, gpr holder, const ResultsPiece* pieces, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        const ResultsPiece* piece = &pieces[i];
        if (piece->draw != NULL) aero_draw_piece(rdram, ctx, piece->draw, holder, aero_regional(piece->argument));
        else draw_placed_sprite(rdram, ctx, holder, piece->style, piece->sprite);
    }
}

static void draw_choice(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_blink_rect), holder, MENU_BLINK_COLOR, MENU_BLINK_RECT);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, RESULTS_SCREEN_SHADE_COLOR,
                   RESULTS_SCREEN_SHADE_RECT);
}

void aero_draw_race_order_page(uint8_t* rdram, recomp_context* ctx) {
    static const ResultsPiece k_behind_course[] = {
        PIECE(aero_draw_results_table_panel), PIECE(aero_draw_results_backdrop),
    };
    static const ResultsPiece k_pieces[] = {
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_TITLE),
        PIECE(aero_draw_best_lap_heading),
        PIECE(aero_draw_craft_frames),
        PIECE(aero_draw_place_labels),
        PIECE_OF_RACE(aero_draw_row_rules),
        PIECE_OF(aero_reveal_craft_pictures, RACE_ORDER_PAIR),
        PIECE(aero_draw_player_marker),
        PIECE(aero_draw_race_times),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_GRID_FRAME),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_GRID_FRAME_END),
        PIECE_OF_RACE(aero_draw_player_place),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_MODE_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_CHOICE),
    };
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_layout_race_order(rdram, ctx);
    draw_pieces(rdram, ctx, list.holder, k_behind_course, PIECE_COUNT(k_behind_course));
    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_CHAMPIONSHIP_QUALIFYING) {
        aero_draw_piece(rdram, ctx, aero_draw_round_number, list.holder, 0);
    }
    draw_pieces(rdram, ctx, list.holder, k_pieces, PIECE_COUNT(k_pieces));
    draw_choice(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

static void draw_player_craft_panel(uint8_t* rdram, recomp_context* ctx, const gpr* lists) {
    ctx->r4 = lists[0];
    ctx->r5 = lists[1];
    ctx->r6 = lists[2];
    if (MEM_B(SETUP_START_POSITION, RACE_SETUP) == FIRST_PLACE) aero_draw_first_place_panel(rdram, ctx);
    else aero_draw_other_place_panel(rdram, ctx);
}

void aero_draw_player_result_page(uint8_t* rdram, recomp_context* ctx) {
    static const ResultsPiece k_pieces[] = {
        PIECE(aero_draw_results_table_panel),
        PIECE(aero_draw_results_backdrop),
        PIECE(aero_draw_craft_frames),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_TITLE),
        PIECE(aero_draw_place_labels),
        PIECE_OF(aero_reveal_craft_pictures, RACE_ORDER_PAIR),
        PIECE(aero_draw_winner_time),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_GRID_FRAME),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_GRID_FRAME_END),
        PIECE_SPRITE(STYLE_TILE, SPRITE_PLACE_LABEL),
        PIECE_OF_RACE(aero_draw_player_place),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_MODE_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_CHOICE),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_WINNER_HEADING),
        PIECE(aero_draw_place_backdrop),
        PIECE(aero_draw_winner_glow),
        PIECE_SPRITE(STYLE_TILE, SPRITE_WINNER_GLYPHS),
        PIECE_SPRITE(STYLE_TILE, SPRITE_TOTAL_TIME_LABEL),
    };
    const gpr model_targets[] = {ctx->r5, ctx->r6};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 8);
    const gpr lists[] = {list.holder, ELEMENT_ADDRESS_W(list.holder, -1), ELEMENT_ADDRESS_W(list.holder, -2)};
    for (int i = 0; i < 2; ++i) POINTEE_W(lists[i + 1]) = POINTEE_W(model_targets[i]);
    aero_layout_player_result(rdram, ctx);
    draw_pieces(rdram, ctx, list.holder, k_pieces, PIECE_COUNT(k_pieces));
    draw_player_craft_panel(rdram, ctx, lists);
    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_SINGLE_RACE) {
        draw_placed_sprite(rdram, ctx, list.holder, STYLE_OPAQUE, SPRITE_RETRY_LABEL);
    }
    draw_choice(rdram, ctx, list.holder);
    POINTEE_W(list.target) = POINTEE_W(list.holder);
    for (int i = 0; i < 2; ++i) POINTEE_W(model_targets[i]) = POINTEE_W(lists[i + 1]);
    ctx->r29 = list.caller_stack;
}

void aero_draw_standings_page(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    static const ResultsPiece k_pieces[] = {
        PIECE(aero_draw_results_table_panel),
        PIECE(aero_draw_results_backdrop),
        PIECE(aero_draw_craft_frames),
        PIECE(aero_draw_round_number),
        PIECE_OF_SEASON(aero_draw_row_rules),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_TITLE),
        PIECE(aero_draw_rank_labels),
        PIECE_OF(aero_reveal_craft_pictures, CHAMPIONSHIP_STANDINGS_PAIR),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_GRID_FRAME),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_GRID_FRAME_END),
        PIECE_SPRITE(STYLE_TILE, SPRITE_PLACE_LABEL),
        PIECE_OF_SEASON(aero_draw_player_place),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_MODE_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_CHOICE),
    };
    const uint8_t faded_in = (uint8_t)ctx->r5;
    const uint8_t active = (uint8_t)ctx->r6;
    const AeroListFrame list = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    aero_layout_standings(rdram, ctx);
    draw_pieces(rdram, ctx, list.holder, k_pieces, PIECE_COUNT(k_pieces));
    ctx->r6 = active;
    aero_draw_piece(rdram, ctx, aero_draw_standings_panel, list.holder, faded_in);
    if (GLOBAL_BU(PLAYER_QUALIFIED) == 0) {
        draw_placed_sprite(rdram, ctx, list.holder, STYLE_OPAQUE, SPRITE_RETRY_LABEL);
        aero_draw_piece(rdram, ctx, aero_blink_lose_banner, list.holder, 0);
    }
    draw_choice(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

void aero_toggle_results_choice(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) != direction && (direction == DIRECTION_UP || direction == DIRECTION_DOWN)) {
        GLOBAL_B(QUIT_CHOSEN) = GLOBAL_BU(QUIT_CHOSEN) ^ 1;
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
        STORE_GLOBAL_F32(FADE_OUT_SECONDS, GLOBAL_BU(QUIT_CHOSEN) != 0 ? 1.0f : 0.2f);
    }
    ctx->r29 = caller_stack;
}

static void start_exit(uint8_t* rdram, int leaves_scene) {
    if (leaves_scene) GLOBAL_B(LEAVING_RESULTS) = 1;
    STORE_GLOBAL_F32(FADE_OUT_SECONDS, leaves_scene ? 1.0f : 0.2f);
}

static void start_results_exit(uint8_t* rdram) {
    const int32_t page = GLOBAL_W(RESULTS_PAGE);
    switch (MEM_B(SETUP_MODE, RACE_SETUP)) {
        case RACE_MODE_TIME_ATTACK:
            start_exit(rdram, GLOBAL_W(SAVED_GHOST_SLOT) == NO_GHOST);
            break;
        case RACE_MODE_SINGLE_RACE:
        case RACE_MODE_SINGLE_QUALIFYING:
        case RACE_MODE_CHAMPIONSHIP_QUALIFYING:
            if (page == PAGE_RECORDS || page == PAGE_RESULT) start_exit(rdram, page == PAGE_RESULT);
            break;
        case RACE_MODE_CHAMPIONSHIP:
            if (page == PAGE_RECORDS) start_exit(rdram, 0);
            else if (page == PAGE_RESULT) start_exit(rdram, GLOBAL_BU(QUIT_CHOSEN) != 0);
            else if (page == PAGE_STANDINGS) start_exit(rdram, 1);
            break;
        case RACE_MODE_VERSUS:
            start_exit(rdram, 1);
            break;
        default:
            break;
    }
}

void aero_start_results_exit(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    start_results_exit(rdram);
}

static void set_next(uint8_t* rdram, int32_t mode, int32_t scene) {
    GLOBAL_B(NEXT_MODE) = (int8_t)mode;
    GLOBAL_W(NEXT_SCENE) = scene;
}

static void end_championship(uint8_t* rdram) {
    MEM_B(SETUP_COURSE, RACE_SETUP) = FIRST_ROUND;
    GLOBAL_B(RIVALS_CHOSEN) = 0;
}

static int32_t player_points(uint8_t* rdram) {
    return MEM_BU(CRAFT_TOTAL, ADD32(CRAFT_POINTS, MEM_B(SETUP_CRAFT, RACE_SETUP)));
}

static void add_unlock(uint8_t* rdram, gpr flags, uint32_t bit, int count_shift, uint32_t count_mask) {
    const uint32_t value = (uint32_t)POINTEE_W(flags);
    if ((value & bit) != 0) return;
    const uint32_t count = ((value >> count_shift) + 1) & count_mask;
    POINTEE_W(flags) = (int32_t)((value & ~(count_mask << count_shift)) | bit | count << count_shift);
    GLOBAL_B(NEW_UNLOCKS) = GLOBAL_BU(NEW_UNLOCKS) + 1;
}

static void unlock_champion_craft(uint8_t* rdram) {
    static const struct { int8_t craft; uint16_t reward; } k_rewards[] = {
        {CRAFT_HORNET, 1 << CRAFT_PROWLER},
        {CRAFT_AVENGER, 1 << CRAFT_VENGEANCE},
        {CRAFT_SHREDDER, 1 << CRAFT_REAPER},
        {CRAFT_BLACK_LIGHTNING, 1 << CRAFT_DOMINATOR},
    };
    const int32_t craft = MEM_B(SETUP_CRAFT, RACE_SETUP);
    if (craft != MEM_BU(STANDING_CRAFT, CHAMPIONSHIP_STANDINGS)) return;
    for (size_t i = 0; i < sizeof(k_rewards) / sizeof(k_rewards[0]); ++i) {
        if (k_rewards[i].craft != craft) continue;
        add_unlock(rdram, UNLOCKED_CRAFTS, (uint32_t)k_rewards[i].reward << CRAFT_UNLOCK_SHIFT,
                   CRAFT_UNLOCK_COUNT_SHIFT, CRAFT_UNLOCK_COUNT_MASK);
    }
}

static void unlock_group_course(uint8_t* rdram) {
    const int32_t group = MEM_B(SETUP_DIFFICULTY, RACE_SETUP);
    if (group != 1 && group != 2) return;
    add_unlock(rdram, UNLOCKED_COURSES,
               (group == 1 ? 1u << COURSE_NEO_SPEED_WAY : 1u << COURSE_CHINATOWN_JAM) << COURSE_UNLOCK_SHIFT,
               COURSE_UNLOCK_COUNT_SHIFT, COURSE_UNLOCK_COUNT_MASK);
}

static void finish_championship(uint8_t* rdram, recomp_context* ctx) {
    const int advanced = MEM_B(SETUP_DIFFICULTY, RACE_SETUP) != 0;
    const int races = advanced ? 5 : 4;
    if (advanced) unlock_champion_craft(rdram);
    const int perfect = MEM_BU(STANDING_WIN_COUNT, CHAMPIONSHIP_STANDINGS) == races &&
                        MEM_BU(STANDING_POLE_COUNT, CHAMPIONSHIP_STANDINGS) == races;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_request_sequence_step),
                   perfect ? SEQUENCE_PERFECT_ENDING : SEQUENCE_ENDING, 0, 0);
    if (perfect && advanced) unlock_group_course(rdram);
    GLOBAL_W(NEXT_SCENE) = SCENE_SEQUENCE;
    end_championship(rdram);
}

static void leave_standings(uint8_t* rdram, recomp_context* ctx) {
    const int32_t course = MEM_B(SETUP_COURSE, RACE_SETUP);
    if (course == aero_final_course(rdram)) {
        finish_championship(rdram, ctx);
        return;
    }
    set_next(rdram, RACE_MODE_CHAMPIONSHIP_QUALIFYING, SCENE_RACE);
    if (GLOBAL_BU(PLAYER_QUALIFIED) != 0) MEM_B(SETUP_COURSE, RACE_SETUP) = (int8_t)(course + 1);
    else end_championship(rdram);
}

static void continue_from_result(uint8_t* rdram, int32_t mode) {
    switch (mode) {
        case RACE_MODE_SINGLE_RACE:
            set_next(rdram, RACE_MODE_SINGLE_QUALIFYING, SCENE_MAIN_MENU);
            break;
        case RACE_MODE_SINGLE_QUALIFYING:
            set_next(rdram, RACE_MODE_SINGLE_RACE, SCENE_RACE);
            break;
        case RACE_MODE_CHAMPIONSHIP_QUALIFYING:
            set_next(rdram, RACE_MODE_CHAMPIONSHIP, SCENE_RACE);
            break;
        default:
            GLOBAL_W(RESULTS_PAGE) = PAGE_STANDINGS;
            if (MEM_B(SETUP_COURSE, RACE_SETUP) == aero_final_course(rdram)) break;
            if (player_points(rdram) < aero_course_qualify_points(rdram)) GLOBAL_B(PLAYER_QUALIFIED) = 0;
            break;
    }
}

static void choose_next_scene(uint8_t* rdram, recomp_context* ctx) {
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    if (mode == RACE_MODE_TIME_ATTACK) {
        set_next(rdram, mode, GLOBAL_W(SAVED_GHOST_SLOT) == NO_GHOST ? SCENE_MAIN_MENU : SCENE_TRIAL_MENU);
        return;
    }
    if (mode == RACE_MODE_VERSUS) {
        set_next(rdram, mode, SCENE_MAIN_MENU);
        return;
    }
    if (mode < RACE_MODE_TIME_ATTACK || mode > RACE_MODE_VERSUS) return;
    const int32_t page = GLOBAL_W(RESULTS_PAGE);
    const int championship = mode == RACE_MODE_CHAMPIONSHIP;
    if (page == PAGE_RECORDS) {
        GLOBAL_W(RESULTS_PAGE) = PAGE_RESULT;
    } else if (page != PAGE_RESULT && !(championship && page == PAGE_STANDINGS)) {
        return;
    } else if (GLOBAL_BU(QUIT_CHOSEN) != 0) {
        GLOBAL_W(NEXT_SCENE) = SCENE_TITLE;
        if (championship || mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) GLOBAL_B(RIVALS_CHOSEN) = 0;
    } else if (page == PAGE_RESULT) {
        continue_from_result(rdram, mode);
    } else {
        leave_standings(rdram, ctx);
    }
}

void aero_choose_next_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    choose_next_scene(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_setup_results(uint8_t* rdram, recomp_context* ctx) {
    enum { FIRST_MUSIC_VOICE = 4, MUSIC_VOICE_COUNT = 2 };
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (MEM_B(SETUP_MODE, RACE_SETUP) != RACE_MODE_VERSUS) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_update_course_records), ctx->r4, ctx->r5, ctx->r6);
    }
    aero_store_color(rdram, MENU_BLINK_COLOR, 0xFF610864u);
    aero_store_color(rdram, RESULTS_SCREEN_SHADE_COLOR, 0x00000064u);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MUSIC_STANDINGS, 0, 0);
    for (int i = 0; i < MUSIC_VOICE_COUNT; ++i) {
        const gpr voice = ADD32(EFFECT_SLOTS, (FIRST_MUSIC_VOICE + i) * VOICE_SIZE);
        MEM_H(VOICE_VOLUME, voice) = MUSIC_FULL_VOLUME;
        aero_guest_store_f32(rdram, voice, VOICE_PITCH, 1.0f);
    }
    GLOBAL_W(RESULTS_PAGE) = PAGE_RECORDS;
    GLOBAL_W(SHOWN_TIME) = 0;
    GLOBAL_B(NAME_ENTRY_FRAMES) = 0;
    GLOBAL_B(NAME_ENTRY_OPEN) = 0;
    GLOBAL_B(NAMES_SHOWN) = 0;
    GLOBAL_B(LEAVING_RESULTS) = 0;
    GLOBAL_B(QUIT_CHOSEN) = 0;
    GLOBAL_H(NAME_ENTRY_LEFT) = -5;
    GLOBAL_H(NAME_ENTRY_RIGHT) = 0x120;
    GLOBAL_B(NEW_RACE_RECORDS) = 0;
    GLOBAL_B(NEW_RECORDS) = 0;
    ctx->r29 = caller_stack;
}

static void leave_page(uint8_t* rdram) {
    start_results_exit(rdram);
    GLOBAL_B(RESULTS_ACTIVE) = 0;
}

static int is_any_button(uint8_t* rdram, recomp_context* ctx, gpr pressed) {
    return aero_menu_query(rdram, ctx, AERO_ENTRY(aero_is_any_button), POINTEE_HU(pressed), ctx->r5, ctx->r6) != 0;
}

static int accepts_input(uint8_t* rdram) {
    return GLOBAL_BU(RESULTS_FADED_IN) != 0 && GLOBAL_BU(RESULTS_ACTIVE) != 0;
}

static void run_records_page(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t wait, int32_t entry_wait) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_run_record_page), holder, ctx->r5, ctx->r6);
    if (!accepts_input(rdram)) return;
    if (GLOBAL_BU(NAME_ENTRY_NEEDED) != 0) {
        if (GLOBAL_BU(NAME_ENTRY_DONE) == 0 || GLOBAL_BU(NAME_ENTRY_OPEN) != 0) return;
        wait = entry_wait;
    }
    if (GLOBAL_W(RESULTS_FRAMES) >= wait && is_any_button(rdram, ctx, MENU_PRESSED)) leave_page(rdram);
}

static void leave_on_accept(uint8_t* rdram) {
    if (GLOBAL_BU(RESULTS_ACTIVE) == 0 || GLOBAL_W(RESULTS_FRAMES) < PAGE_WAIT) return;
    if ((GLOBAL_HU(MENU_PRESSED) & (MENU_BUTTON_A | MENU_BUTTON_Z)) != 0) leave_page(rdram);
}

static void order_results_once(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(RESULTS_ORDERED) != 0) return;
    aero_order_race_results(rdram, ctx);
    GLOBAL_B(PLAYER_QUALIFIED) = 1;
    GLOBAL_B(RESULTS_ORDERED) = 1;
}

static void update_standings_once(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(STANDINGS_UPDATED) != 0) return;
    aero_score_championship(rdram, ctx);
    GLOBAL_B(STANDINGS_UPDATED) = 1;
}

static void start_championship_once(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_B(SETUP_COURSE, RACE_SETUP) != FIRST_ROUND ||
        MEM_B(SETUP_MODE, RACE_SETUP) != RACE_MODE_CHAMPIONSHIP_QUALIFYING) {
        return;
    }
    if (GLOBAL_BU(RIVALS_CHOSEN) != 0) return;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_reset_championship), ctx->r4, ctx->r5, ctx->r6);
    GLOBAL_B(RIVALS_CHOSEN) = 1;
}

static void run_choice_page(uint8_t* rdram, recomp_context* ctx, recomp_func_t* draw_page, const gpr* lists) {
    ctx->r4 = lists[0];
    ctx->r5 = lists[1];
    ctx->r6 = lists[2];
    draw_page(rdram, ctx);
    if (accepts_input(rdram)) aero_toggle_results_choice(rdram, ctx);
}

static void run_starting_order(uint8_t* rdram, recomp_context* ctx, const gpr* lists) {
    order_results_once(rdram, ctx);
    start_championship_once(rdram, ctx);
    const int32_t page = GLOBAL_W(RESULTS_PAGE);
    if (page == PAGE_RECORDS) {
        run_records_page(rdram, ctx, lists[0], PAGE_WAIT, PAGE_WAIT);
    } else if (page == PAGE_RESULT) {
        run_choice_page(rdram, ctx, aero_draw_race_order_page, lists);
        if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_CHAMPIONSHIP_QUALIFYING) update_standings_once(rdram, ctx);
        leave_on_accept(rdram);
    }
}

static void run_race_result(uint8_t* rdram, recomp_context* ctx, const gpr* lists, int championship) {
    order_results_once(rdram, ctx);
    const int32_t page = GLOBAL_W(RESULTS_PAGE);
    if (page == PAGE_RECORDS) {
        run_records_page(rdram, ctx, lists[0], PAGE_WAIT, PAGE_WAIT);
    } else if (page == PAGE_RESULT) {
        if (championship) update_standings_once(rdram, ctx);
        run_choice_page(rdram, ctx, aero_draw_player_result_page, lists);
        leave_on_accept(rdram);
    } else if (championship && page == PAGE_STANDINGS) {
        const gpr arguments[] = {lists[0], GLOBAL_BU(RESULTS_FADED_IN), GLOBAL_BU(RESULTS_ACTIVE)};
        run_choice_page(rdram, ctx, aero_draw_standings_page, arguments);
        leave_on_accept(rdram);
    }
}

static void run_versus_result(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_versus_results), holder, ctx->r5, ctx->r6);
    if (GLOBAL_BU(RESULTS_ACTIVE) == 0 || GLOBAL_W(RESULTS_FRAMES) < VERSUS_WAIT) return;
    if (is_any_button(rdram, ctx, MENU_PRESSED) || is_any_button(rdram, ctx, MENU_PRESSED_2)) leave_page(rdram);
}

static void run_results_mode(uint8_t* rdram, recomp_context* ctx, const gpr* lists) {
    switch (MEM_B(SETUP_MODE, RACE_SETUP)) {
        case RACE_MODE_TIME_ATTACK:
            run_records_page(rdram, ctx, lists[0], TIME_ATTACK_WAIT, TIME_ATTACK_RECORD_WAIT);
            break;
        case RACE_MODE_SINGLE_QUALIFYING:
        case RACE_MODE_CHAMPIONSHIP_QUALIFYING:
            run_starting_order(rdram, ctx, lists);
            break;
        case RACE_MODE_SINGLE_RACE:
            run_race_result(rdram, ctx, lists, 0);
            break;
        case RACE_MODE_CHAMPIONSHIP:
            run_race_result(rdram, ctx, lists, 1);
            break;
        case RACE_MODE_VERSUS:
            run_versus_result(rdram, ctx, lists[0]);
            break;
        default:
            break;
    }
}

static void request_next_scene(uint8_t* rdram) {
    const int saves = GLOBAL_BU(NEW_RECORDS) != 0 || GLOBAL_BU(NEW_RACE_RECORDS) != 0 || GLOBAL_BU(NEW_UNLOCKS) != 0;
    MEM_B(SETUP_MODE, RACE_SETUP) = GLOBAL_B(NEXT_MODE);
    GLOBAL_W(SCENE_REQUESTED) = saves ? SCENE_SAVE : GLOBAL_W(NEXT_SCENE);
    GLOBAL_B(RESULTS_SETUP_PENDING) = 1;
    GLOBAL_B(RESULTS_MUSIC_FADED) = 0;
    GLOBAL_B(RESULTS_ORDERED) = 0;
    GLOBAL_B(LEAVING_RESULTS) = 0;
    GLOBAL_B(STANDINGS_UPDATED) = 0;
}

static void fade_page_in(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int faded = aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 1);
    GLOBAL_B(RESULTS_FADED_IN) = (int8_t)faded;
    if (faded && GLOBAL_W(RESULTS_PAGE) == PAGE_RECORDS) GLOBAL_B(NAME_ENTRY_OPEN) = 1;
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void fade_page_out(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(LEAVING_RESULTS) != 0 && GLOBAL_BU(RESULTS_MUSIC_FADED) == 0) {
        const float seconds = (float)((double)GLOBAL_F32(FADE_OUT_SECONDS) - 0.1);
        GLOBAL_B(RESULTS_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, seconds);
    }
    const int faded = aero_menu_fade(rdram, ctx, GLOBAL_W(FADE_OUT_SECONDS), 0);
    GLOBAL_B(RESULTS_ACTIVE) = (int8_t)faded;
    if (faded) {
        aero_choose_next_scene(rdram, ctx);
        if (GLOBAL_BU(LEAVING_RESULTS) != 0 || GLOBAL_W(SAVED_GHOST_SLOT) != NO_GHOST) request_next_scene(rdram);
        GLOBAL_B(RESULTS_FADED_IN) = 0;
        GLOBAL_W(RESULTS_FRAMES) = 0;
        GLOBAL_B(ROWS_REVEALED_FRAMES) = 0;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_results_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr targets[] = {ctx->r4, ctx->r5, ctx->r6};
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr lists[] = {ELEMENT_ADDRESS_W(caller_stack, -1), ELEMENT_ADDRESS_W(caller_stack, -2),
                         ELEMENT_ADDRESS_W(caller_stack, -3)};
    for (int i = 0; i < 3; ++i) POINTEE_W(lists[i]) = POINTEE_W(targets[i]);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_read_menu_pads), ctx->r4, ctx->r5, ctx->r6);
    if (GLOBAL_BU(RESULTS_SETUP_PENDING) != 0) {
        aero_setup_results(rdram, ctx);
        GLOBAL_B(RESULTS_SETUP_PENDING) = 0;
    }
    if (accepts_input(rdram)) GLOBAL_W(RESULTS_FRAMES) = (int32_t)((uint32_t)GLOBAL_W(RESULTS_FRAMES) + 1);
    run_results_mode(rdram, ctx, lists);
    if (GLOBAL_BU(RESULTS_FADED_IN) == 0) fade_page_in(rdram, ctx, lists[0]);
    if (GLOBAL_BU(RESULTS_ACTIVE) == 0) fade_page_out(rdram, ctx, lists[0]);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_keep_menu_direction), ctx->r4, ctx->r5, ctx->r6);
    for (int i = 0; i < 3; ++i) POINTEE_W(targets[i]) = POINTEE_W(lists[i]);
    ctx->r29 = caller_stack;
}
