#include "aero_results_screen.h"

#define SCENE_REQUESTED        AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define SAVE_AVAILABLE         AERO_GUEST(0x8008B4A4u, 0x8008B054u)
#define UNLOCKED_CRAFT         AERO_GUEST(0x8008B4A8u, 0x8008B058u)
#define UNLOCKED_COURSES       AERO_GUEST(0x8008B4ACu, 0x8008B05Cu)
#define NEXT_SCENE             AERO_GUEST(0x8019E0F0u, 0x8019B0F0u)
#define NEW_RECORDS            AERO_GUEST(0x8019E0F4u, 0x8019B0F4u)
#define NEW_BEST_LAPS          AERO_GUEST(0x8019E0F5u, 0x8019B0F5u)
#define NEW_UNLOCKS            AERO_GUEST(0x8019E0F6u, 0x8019B0F6u)
#define NEXT_MODE              AERO_GUEST(0x8019E1F4u, 0x8019B1F4u)
#define NAME_ENTRY_NEEDED      AERO_GUEST(0x8019E350u, 0x8019B350u)
#define NAME_ENTRY_OPEN        AERO_GUEST(0x8019E351u, 0x8019B351u)
#define NAME_ENTRY_CURSOR      AERO_GUEST(0x8019E352u, 0x8019B352u)
#define NAME_ENTRY_DONE        AERO_GUEST(0x8019E353u, 0x8019B353u)
#define NAME_ENTRY_LEFT        AERO_GUEST(0x8019E354u, 0x8019B354u)
#define NAME_ENTRY_RIGHT       AERO_GUEST(0x8019E356u, 0x8019B356u)
#define RESULTS_ORDERED        AERO_GUEST(0x8008EAD0u, 0x8008CA30u)
#define RESULTS_SETUP_PENDING  AERO_GUEST(0x8008EB30u, 0x8008CA90u)
#define STANDINGS_UPDATED      AERO_GUEST(0x8008EB34u, 0x8008CA94u)
#define RESULTS_FADED_IN       AERO_GUEST(0x8008EB38u, 0x8008CA98u)
#define RESULTS_ACTIVE         AERO_GUEST(0x8008EB3Cu, 0x8008CA9Cu)
#define RESULTS_MUSIC_FADED    AERO_GUEST(0x8008EB40u, 0x8008CAA0u)
#define RESULTS_FRAMES         AERO_GUEST(0x8008EB44u, 0x8008CAA4u)

#define SHOW_RACE_REPLAY_PAGE  AERO_ADDR(0x80036F40u, 0x80037B20u)
#define SHOW_VERSUS_RESULTS    AERO_ADDR(0x8003A190u, 0x8003AEA0u)
#define SETUP_RECORD_PAGE      AERO_ADDR(0x80039868u, 0x8003A570u)
#define RESET_CHAMPIONSHIP     AERO_ADDR(0x8002E510u, 0x8002EF64u)

enum {
    PAGE_RECORDS = 0,
    PAGE_RESULT = 1,
    PAGE_STANDINGS = 2,

    TIME_ATTACK_WAIT = 2,
    TIME_ATTACK_RECORD_WAIT = 11,
    PAGE_WAIT = 31,
    VERSUS_WAIT = 16,

    SEQUENCE_ENDING = 4,
    SEQUENCE_PERFECT_ENDING = 5,

    CRAFT_UNLOCK_SHIFT = 22,
    CRAFT_COUNT_SHIFT = 18,
    CRAFT_COUNT_MASK = 0xF,
    COURSE_UNLOCK_SHIFT = 26,
    COURSE_COUNT_SHIFT = 23,
    COURSE_COUNT_MASK = 0x7,

    SECONDS_FIFTH = 0x3E4CCCCD,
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
#define PIECE_WITH(function, us, jp) {.draw = (function), .argument = {(us), (jp)}}
#define PIECE_SPRITE(look, slot)     {.style = (look), .sprite = (slot)}
#define PIECE_COUNT(pieces)          (sizeof(pieces) / sizeof((pieces)[0]))

static const SpritePlacement k_records_label = {
    SPRITE_RECORDS_LABEL, {96, 41, 96, 41, 0x1A, 0xAF, RESULTS_ASSET(0x80365ED0u), RESULTS_ASSET(0x80366688u)}};
static const SpritePlacement k_time_label = {
    SPRITE_TIME_LABEL, {16, 14, 16, 14, 0x7A, 0xCA, RESULTS_ASSET(0x803666B0u), RESULTS_ASSET(0x80366728u)}};
static const SpritePlacement k_single_race_label = {
    SPRITE_MODE_LABEL, {160, 7, 160, 7, 0x8E, 0xBC, RESULTS_ASSET(0x80362268u), RESULTS_ASSET(0x803624A0u)}};
static const SpritePlacement k_championship_label = {
    SPRITE_MODE_LABEL, {160, 7, 160, 7, 0x8E, 0xBC, RESULTS_ASSET(0x80360FF8u), RESULTS_ASSET(0x80361230u)}};
static const SpritePlacement k_next_label = {
    SPRITE_NEXT_LABEL, {48, 9, 48, 9, 0xF3, 0xC6, RESULTS_ASSET(0x80360E20u), RESULTS_ASSET(0x80360F00u)}};

static void place_sprite(uint8_t* rdram, const SpritePlacement* placement) {
    aero_store_sprite(rdram, ADD32(RESULTS_SPRITES, placement->slot * SPRITE_SIZE), &placement->sprite);
}

static void place_sprites(uint8_t* rdram, const SpritePlacement* placements, size_t count) {
    for (size_t i = 0; i < count; ++i) place_sprite(rdram, &placements[i]);
}

static void place_choice_rects(uint8_t* rdram) {
    static const AeroRect k_upper = {0xF3, 0xC6, 0x124, 0xCF};
    static const AeroRect k_lower = {0xF3, 0xD0, 0x124, 0xD7};
    const int quits = MEM_BU(0, QUIT_CHOSEN) != 0;
    aero_store_rect(rdram, MENU_BLINK_RECT, quits ? k_lower : k_upper);
    aero_store_rect(rdram, SHADE_RECT, quits ? k_upper : k_lower);
}

void aero_place_choice_rects(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    place_choice_rects(rdram);
}

void aero_layout_race_order(uint8_t* rdram, recomp_context* ctx) {
    static const SpritePlacement k_sprites[] = {
        {SPRITE_TITLE, {160, 11, 160, 11, 0x1C, 0x16, RESULTS_ASSET(0x80364628u), RESULTS_ASSET(0x803649A0u)}},
        {SPRITE_CHOICE, {160, 20, 160, 20, 0x8C, 0xC4, RESULTS_ASSET(0x803624C8u), RESULTS_ASSET(0x80362B10u)}},
    };
    (void)ctx;
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    place_sprites(rdram, k_sprites, PIECE_COUNT(k_sprites));
    place_sprite(rdram, &k_records_label);
    place_sprite(rdram, &k_time_label);
    if (mode == RACE_MODE_SINGLE_START) place_sprite(rdram, &k_single_race_label);
    else if (mode == RACE_MODE_CHAMPIONSHIP_START) place_sprite(rdram, &k_championship_label);
    place_choice_rects(rdram);
}

void aero_layout_player_result(uint8_t* rdram, recomp_context* ctx) {
    static const SpritePlacement k_sprites[] = {
        {SPRITE_TITLE, {112, 19, 112, 19, 0x1C, 0x1B, RESULTS_ASSET(0x80364DC8u), RESULTS_ASSET(0x803651F8u)}},
        {SPRITE_CRAFT_LABEL, {80, 6, 71, 6, 0x3E, 0xCE, RESULTS_ASSET(0x80367040u), RESULTS_ASSET(0x80367138u)}},
        {SPRITE_CHOICE, {160, 20, 160, 20, 0x8C, 0xC4, RESULTS_ASSET(0x80360358u), RESULTS_ASSET(0x803609A0u)}},
        {SPRITE_RESULT_LABEL, {160, 18, 160, 18, 0x8D, 0x1C, RESULTS_ASSET(0x80365610u), RESULTS_ASSET(0x80365BB8u)}},
        {SPRITE_RESULT_FRAME, {96, 20, 84, 20, 0x8D, 0x2F, RESULTS_ASSET(0x80365220u), RESULTS_ASSET(0x803655E8u)}},
        {SPRITE_LAP_LABEL, {64, 5, 53, 5, 0xEE, 0x70, RESULTS_ASSET(0x80360F28u), RESULTS_ASSET(0x80360FD0u)}},
        {SPRITE_TROPHY, {120, 46, 40, 46, 0xB3, 0x87, RESULTS_ASSET(0x8035E5C8u), RESULTS_ASSET(0x8035FB60u)}},
    };
    (void)ctx;
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    place_sprites(rdram, k_sprites, PIECE_COUNT(k_sprites));
    place_sprite(rdram, &k_records_label);
    place_sprite(rdram, &k_time_label);
    if (mode == RACE_MODE_SINGLE_RACE) {
        place_sprite(rdram, &k_single_race_label);
        place_sprite(rdram, &k_next_label);
    } else if (mode == RACE_MODE_CHAMPIONSHIP) {
        place_sprite(rdram, &k_championship_label);
    }
    place_choice_rects(rdram);
}

void aero_layout_standings(uint8_t* rdram, recomp_context* ctx) {
    static const SpritePlacement k_sprites[] = {
        {SPRITE_TITLE, {112, 21, 112, 21, 0x1C, 0x16, RESULTS_ASSET(0x803631A8u), RESULTS_ASSET(0x80363648u)}},
        {SPRITE_CRAFT_LABEL, {80, 6, 71, 6, 0x3D, 0xCE, RESULTS_ASSET(0x80367160u), RESULTS_ASSET(0x80367258u)}},
        {SPRITE_CHOICE, {160, 20, 160, 20, 0x8C, 0xC4, RESULTS_ASSET(0x80362B38u), RESULTS_ASSET(0x80363180u)}},
    };
    (void)ctx;
    place_sprites(rdram, k_sprites, PIECE_COUNT(k_sprites));
    place_sprite(rdram, &k_records_label);
    place_sprite(rdram, &k_time_label);
    place_sprite(rdram, &k_championship_label);
    place_sprite(rdram, &k_next_label);
    place_choice_rects(rdram);
}

static void draw_placed_sprite(uint8_t* rdram, recomp_context* ctx, gpr holder, SpriteStyle style, ResultsSprite slot) {
    const uint32_t draw = style == STYLE_OPAQUE    ? DRAW_SPRITE
                          : style == STYLE_BLENDED ? DRAW_BLENDED_SPRITE
                                                   : DRAW_TILE;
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
    aero_menu_call(rdram, ctx, BLINK_RECT, holder, MENU_BLINK_COLOR, MENU_BLINK_RECT);
    aero_menu_call(rdram, ctx, FILL_RECT, holder, SHADE_COLOR, SHADE_RECT);
}

void aero_draw_race_order_page(uint8_t* rdram, recomp_context* ctx) {
    static const ResultsPiece k_behind_course[] = {
        PIECE(aero_draw_course_badge), PIECE(aero_draw_results_backdrop),
    };
    static const ResultsPiece k_pieces[] = {
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_TITLE),
        PIECE(aero_draw_race_heading),
        PIECE(aero_draw_craft_frames),
        PIECE(aero_draw_place_labels),
        PIECE_WITH(aero_draw_row_rules, 0, 0),
        PIECE_WITH(aero_reveal_craft_pictures, 0x8019EC20u, 0x8019BC20u),
        PIECE(aero_draw_player_marker),
        PIECE(aero_draw_race_times),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_RECORDS_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_TIME_LABEL),
        PIECE_WITH(aero_draw_player_place, 0, 0),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_MODE_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_CHOICE),
    };
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_layout_race_order(rdram, ctx);
    draw_pieces(rdram, ctx, list.holder, k_behind_course, PIECE_COUNT(k_behind_course));
    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_CHAMPIONSHIP_START) {
        aero_draw_piece(rdram, ctx, aero_draw_course_panel, list.holder, 0);
    }
    draw_pieces(rdram, ctx, list.holder, k_pieces, PIECE_COUNT(k_pieces));
    draw_choice(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

static void draw_player_craft_panel(uint8_t* rdram, recomp_context* ctx, const gpr* lists) {
    ctx->r4 = lists[0];
    ctx->r5 = lists[1];
    ctx->r6 = lists[2];
    if (MEM_B(SETUP_PLACE, RACE_SETUP) == 1) aero_draw_first_place_panel(rdram, ctx);
    else aero_draw_other_place_panel(rdram, ctx);
}

void aero_draw_player_result_page(uint8_t* rdram, recomp_context* ctx) {
    static const ResultsPiece k_pieces[] = {
        PIECE(aero_draw_course_badge),
        PIECE(aero_draw_results_backdrop),
        PIECE(aero_draw_craft_frames),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_TITLE),
        PIECE(aero_draw_place_labels),
        PIECE_WITH(aero_reveal_craft_pictures, 0x8019EC20u, 0x8019BC20u),
        PIECE(aero_draw_player_time),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_RECORDS_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_TIME_LABEL),
        PIECE_SPRITE(STYLE_TILE, SPRITE_CRAFT_LABEL),
        PIECE_WITH(aero_draw_player_place, 0, 0),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_MODE_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_CHOICE),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_RESULT_LABEL),
        PIECE(aero_draw_place_backdrop),
        PIECE(aero_draw_winner_banner),
        PIECE_SPRITE(STYLE_TILE, SPRITE_RESULT_FRAME),
        PIECE_SPRITE(STYLE_TILE, SPRITE_LAP_LABEL),
    };
    const gpr model_targets[] = {ctx->r5, ctx->r6};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 8);
    const gpr lists[] = {list.holder, ADD32(list.holder, -4), ADD32(list.holder, -8)};
    for (int i = 0; i < 2; ++i) MEM_W(0, lists[i + 1]) = MEM_W(0, model_targets[i]);
    aero_layout_player_result(rdram, ctx);
    draw_pieces(rdram, ctx, list.holder, k_pieces, PIECE_COUNT(k_pieces));
    draw_player_craft_panel(rdram, ctx, lists);
    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_SINGLE_RACE) {
        draw_placed_sprite(rdram, ctx, list.holder, STYLE_OPAQUE, SPRITE_NEXT_LABEL);
    }
    draw_choice(rdram, ctx, list.holder);
    MEM_W(0, list.target) = MEM_W(0, list.holder);
    for (int i = 0; i < 2; ++i) MEM_W(0, model_targets[i]) = MEM_W(0, lists[i + 1]);
    ctx->r29 = list.caller_stack;
}

void aero_draw_standings_page(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    static const ResultsPiece k_pieces[] = {
        PIECE(aero_draw_course_badge),
        PIECE(aero_draw_results_backdrop),
        PIECE(aero_draw_craft_frames),
        PIECE(aero_draw_course_panel),
        PIECE_WITH(aero_draw_row_rules, 1, 1),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_TITLE),
        PIECE(aero_draw_rank_labels),
        PIECE_WITH(aero_reveal_craft_pictures, 0x8019ED50u, 0x8019BD50u),
        PIECE_SPRITE(STYLE_BLENDED, SPRITE_RECORDS_LABEL),
        PIECE_SPRITE(STYLE_OPAQUE, SPRITE_TIME_LABEL),
        PIECE_SPRITE(STYLE_TILE, SPRITE_CRAFT_LABEL),
        PIECE_WITH(aero_draw_player_place, 1, 1),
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
    if (MEM_BU(0, PLAYER_QUALIFIED) == 0) {
        draw_placed_sprite(rdram, ctx, list.holder, STYLE_OPAQUE, SPRITE_NEXT_LABEL);
        aero_draw_piece(rdram, ctx, aero_blink_player_row, list.holder, 0);
    }
    draw_choice(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

void aero_toggle_results_choice(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) != direction && (direction == DIRECTION_UP || direction == DIRECTION_DOWN)) {
        MEM_B(0, QUIT_CHOSEN) = MEM_BU(0, QUIT_CHOSEN) ^ 1;
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
        aero_guest_store_f32(rdram, FADE_OUT_SECONDS, 0, MEM_BU(0, QUIT_CHOSEN) != 0 ? 1.0f : 0.2f);
    }
    ctx->r29 = caller_stack;
}

static void start_exit(uint8_t* rdram, int leaves_scene) {
    if (leaves_scene) MEM_B(0, LEAVING_RESULTS) = 1;
    aero_guest_store_f32(rdram, FADE_OUT_SECONDS, 0, leaves_scene ? 1.0f : 0.2f);
}

static void start_results_exit(uint8_t* rdram) {
    const int32_t page = MEM_W(0, RESULTS_PAGE);
    switch (MEM_B(SETUP_MODE, RACE_SETUP)) {
        case RACE_MODE_TIME_ATTACK:
            start_exit(rdram, MEM_W(0, SAVE_AVAILABLE) == -1);
            break;
        case RACE_MODE_SINGLE_RACE:
        case RACE_MODE_SINGLE_START:
        case RACE_MODE_CHAMPIONSHIP_START:
            if (page == PAGE_RECORDS || page == PAGE_RESULT) start_exit(rdram, page == PAGE_RESULT);
            break;
        case RACE_MODE_CHAMPIONSHIP:
            if (page == PAGE_RECORDS) start_exit(rdram, 0);
            else if (page == PAGE_RESULT) start_exit(rdram, MEM_BU(0, QUIT_CHOSEN) != 0);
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
    MEM_B(0, NEXT_MODE) = (int8_t)mode;
    MEM_W(0, NEXT_SCENE) = scene;
}

static void end_championship(uint8_t* rdram) {
    MEM_B(SETUP_COURSE, RACE_SETUP) = 0;
    MEM_B(0, RIVALS_CHOSEN) = 0;
}

static int32_t player_points(uint8_t* rdram) {
    enum { CRAFT_TOTAL = 0x0A };
    return MEM_BU(CRAFT_TOTAL, ADD32(CRAFT_POINTS, MEM_B(SETUP_CRAFT, RACE_SETUP)));
}

static void add_unlock(uint8_t* rdram, gpr flags, uint32_t bit, int count_shift, uint32_t count_mask) {
    const uint32_t value = (uint32_t)MEM_W(0, flags);
    if ((value & bit) != 0) return;
    const uint32_t count = ((value >> count_shift) + 1) & count_mask;
    MEM_W(0, flags) = (int32_t)((value & ~(count_mask << count_shift)) | bit | count << count_shift);
    MEM_B(0, NEW_UNLOCKS) = MEM_BU(0, NEW_UNLOCKS) + 1;
}

static void unlock_champion_craft(uint8_t* rdram) {
    static const struct { int8_t craft; uint16_t flag; } k_rewards[] = {{2, 0x80}, {3, 0x40}, {4, 0x100}, {5, 0x200}};
    const int32_t craft = MEM_B(SETUP_CRAFT, RACE_SETUP);
    if (craft != MEM_BU(STANDING_CRAFT, STANDINGS)) return;
    for (size_t i = 0; i < sizeof(k_rewards) / sizeof(k_rewards[0]); ++i) {
        if (k_rewards[i].craft != craft) continue;
        add_unlock(rdram, UNLOCKED_CRAFT, (uint32_t)k_rewards[i].flag << CRAFT_UNLOCK_SHIFT, CRAFT_COUNT_SHIFT,
                   CRAFT_COUNT_MASK);
    }
}

static void unlock_group_course(uint8_t* rdram) {
    const int32_t group = MEM_B(SETUP_GROUP, RACE_SETUP);
    if (group != 1 && group != 2) return;
    add_unlock(rdram, UNLOCKED_COURSES, (group == 1 ? 0x20u : 0x10u) << COURSE_UNLOCK_SHIFT, COURSE_COUNT_SHIFT,
               COURSE_COUNT_MASK);
}

static void finish_championship(uint8_t* rdram, recomp_context* ctx) {
    const int advanced = MEM_B(SETUP_GROUP, RACE_SETUP) != 0;
    const int races = advanced ? 5 : 4;
    if (advanced) unlock_champion_craft(rdram);
    const int perfect = MEM_BU(STANDING_LEAD_COUNT, STANDINGS) == races &&
                        MEM_BU(STANDING_RACE_WINS, STANDINGS) == races;
    aero_menu_call(rdram, ctx, SELECT_SEQUENCE, perfect ? SEQUENCE_PERFECT_ENDING : SEQUENCE_ENDING, 0, 0);
    if (perfect && advanced) unlock_group_course(rdram);
    MEM_W(0, NEXT_SCENE) = SCENE_SEQUENCE;
    end_championship(rdram);
}

static void leave_standings(uint8_t* rdram, recomp_context* ctx) {
    const int32_t course = MEM_B(SETUP_COURSE, RACE_SETUP);
    if (course == aero_final_course(rdram)) {
        finish_championship(rdram, ctx);
        return;
    }
    set_next(rdram, RACE_MODE_CHAMPIONSHIP_START, SCENE_RACE);
    if (MEM_BU(0, PLAYER_QUALIFIED) != 0) MEM_B(SETUP_COURSE, RACE_SETUP) = (int8_t)(course + 1);
    else end_championship(rdram);
}

static void continue_from_result(uint8_t* rdram, int32_t mode) {
    switch (mode) {
        case RACE_MODE_SINGLE_RACE:
            set_next(rdram, RACE_MODE_SINGLE_START, SCENE_MAIN_MENU);
            break;
        case RACE_MODE_SINGLE_START:
            set_next(rdram, RACE_MODE_SINGLE_RACE, SCENE_RACE);
            break;
        case RACE_MODE_CHAMPIONSHIP_START:
            set_next(rdram, RACE_MODE_CHAMPIONSHIP, SCENE_RACE);
            break;
        default:
            MEM_W(0, RESULTS_PAGE) = PAGE_STANDINGS;
            if (MEM_B(SETUP_COURSE, RACE_SETUP) == aero_final_course(rdram)) break;
            if (player_points(rdram) < aero_course_qualify_points(rdram)) MEM_B(0, PLAYER_QUALIFIED) = 0;
            break;
    }
}

static void choose_next_scene(uint8_t* rdram, recomp_context* ctx) {
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    if (mode == RACE_MODE_TIME_ATTACK) {
        set_next(rdram, mode, MEM_W(0, SAVE_AVAILABLE) == -1 ? SCENE_MAIN_MENU : SCENE_SETUP_WORD);
        return;
    }
    if (mode == RACE_MODE_VERSUS) {
        set_next(rdram, mode, SCENE_MAIN_MENU);
        return;
    }
    if (mode < RACE_MODE_TIME_ATTACK || mode > RACE_MODE_VERSUS) return;
    const int32_t page = MEM_W(0, RESULTS_PAGE);
    const int championship = mode == RACE_MODE_CHAMPIONSHIP;
    if (page == PAGE_RECORDS) {
        MEM_W(0, RESULTS_PAGE) = PAGE_RESULT;
    } else if (page != PAGE_RESULT && !(championship && page == PAGE_STANDINGS)) {
        return;
    } else if (MEM_BU(0, QUIT_CHOSEN) != 0) {
        MEM_W(0, NEXT_SCENE) = SCENE_TITLE;
        if (championship || mode == RACE_MODE_CHAMPIONSHIP_START) MEM_B(0, RIVALS_CHOSEN) = 0;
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
        aero_menu_call(rdram, ctx, SETUP_RECORD_PAGE, ctx->r4, ctx->r5, ctx->r6);
    }
    aero_store_color(rdram, MENU_BLINK_COLOR, 0xFF610864u);
    aero_store_color(rdram, SHADE_COLOR, 0x00000064u);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    MEM_H(0, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, START_MUSIC, MUSIC_STANDINGS, 0, 0);
    for (int i = 0; i < MUSIC_VOICE_COUNT; ++i) {
        const gpr voice = ADD32(SOUND_VOICES, (FIRST_MUSIC_VOICE + i) * VOICE_SIZE);
        MEM_H(VOICE_VOLUME, voice) = MUSIC_FULL_VOLUME;
        aero_guest_store_f32(rdram, voice, VOICE_PITCH, 1.0f);
    }
    MEM_W(0, RESULTS_PAGE) = PAGE_RECORDS;
    MEM_W(0, SHOWN_TIME) = 0;
    MEM_B(0, NAME_ENTRY_CURSOR) = 0;
    MEM_B(0, NAME_ENTRY_OPEN) = 0;
    MEM_B(0, NAMES_SHOWN) = 0;
    MEM_B(0, LEAVING_RESULTS) = 0;
    MEM_B(0, QUIT_CHOSEN) = 0;
    MEM_H(0, NAME_ENTRY_LEFT) = -5;
    MEM_H(0, NAME_ENTRY_RIGHT) = 0x120;
    MEM_B(0, NEW_BEST_LAPS) = 0;
    MEM_B(0, NEW_RECORDS) = 0;
    ctx->r29 = caller_stack;
}

static void leave_page(uint8_t* rdram) {
    start_results_exit(rdram);
    MEM_B(0, RESULTS_ACTIVE) = 0;
}

static int is_any_button(uint8_t* rdram, recomp_context* ctx, gpr pressed) {
    return aero_menu_query(rdram, ctx, IS_ANY_BUTTON, MEM_HU(0, pressed), ctx->r5, ctx->r6) != 0;
}

static int accepts_input(uint8_t* rdram) {
    return MEM_BU(0, RESULTS_FADED_IN) != 0 && MEM_BU(0, RESULTS_ACTIVE) != 0;
}

static void run_records_page(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t wait, int32_t entry_wait) {
    aero_menu_call(rdram, ctx, SHOW_RACE_REPLAY_PAGE, holder, ctx->r5, ctx->r6);
    if (!accepts_input(rdram)) return;
    if (MEM_BU(0, NAME_ENTRY_NEEDED) != 0) {
        if (MEM_BU(0, NAME_ENTRY_DONE) == 0 || MEM_BU(0, NAME_ENTRY_OPEN) != 0) return;
        wait = entry_wait;
    }
    if (MEM_W(0, RESULTS_FRAMES) >= wait && is_any_button(rdram, ctx, MENU_PRESSED)) leave_page(rdram);
}

static void leave_on_accept(uint8_t* rdram) {
    if (MEM_BU(0, RESULTS_ACTIVE) == 0 || MEM_W(0, RESULTS_FRAMES) < PAGE_WAIT) return;
    if ((MEM_HU(0, MENU_PRESSED) & (MENU_BUTTON_A | MENU_BUTTON_Z)) != 0) leave_page(rdram);
}

static void order_results_once(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, RESULTS_ORDERED) != 0) return;
    aero_order_race_results(rdram, ctx);
    MEM_B(0, PLAYER_QUALIFIED) = 1;
    MEM_B(0, RESULTS_ORDERED) = 1;
}

static void update_standings_once(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, STANDINGS_UPDATED) != 0) return;
    aero_score_championship(rdram, ctx);
    MEM_B(0, STANDINGS_UPDATED) = 1;
}

static void start_championship_once(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_B(SETUP_COURSE, RACE_SETUP) != 0 || MEM_B(SETUP_MODE, RACE_SETUP) != RACE_MODE_CHAMPIONSHIP_START) return;
    if (MEM_BU(0, RIVALS_CHOSEN) != 0) return;
    aero_menu_call(rdram, ctx, RESET_CHAMPIONSHIP, ctx->r4, ctx->r5, ctx->r6);
    MEM_B(0, RIVALS_CHOSEN) = 1;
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
    const int32_t page = MEM_W(0, RESULTS_PAGE);
    if (page == PAGE_RECORDS) {
        run_records_page(rdram, ctx, lists[0], PAGE_WAIT, PAGE_WAIT);
    } else if (page == PAGE_RESULT) {
        run_choice_page(rdram, ctx, aero_draw_race_order_page, lists);
        if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_CHAMPIONSHIP_START) update_standings_once(rdram, ctx);
        leave_on_accept(rdram);
    }
}

static void run_race_result(uint8_t* rdram, recomp_context* ctx, const gpr* lists, int championship) {
    order_results_once(rdram, ctx);
    const int32_t page = MEM_W(0, RESULTS_PAGE);
    if (page == PAGE_RECORDS) {
        run_records_page(rdram, ctx, lists[0], PAGE_WAIT, PAGE_WAIT);
    } else if (page == PAGE_RESULT) {
        if (championship) update_standings_once(rdram, ctx);
        run_choice_page(rdram, ctx, aero_draw_player_result_page, lists);
        leave_on_accept(rdram);
    } else if (championship && page == PAGE_STANDINGS) {
        const gpr arguments[] = {lists[0], MEM_BU(0, RESULTS_FADED_IN), MEM_BU(0, RESULTS_ACTIVE)};
        run_choice_page(rdram, ctx, aero_draw_standings_page, arguments);
        leave_on_accept(rdram);
    }
}

static void run_versus_result(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, SHOW_VERSUS_RESULTS, holder, ctx->r5, ctx->r6);
    if (MEM_BU(0, RESULTS_ACTIVE) == 0 || MEM_W(0, RESULTS_FRAMES) < VERSUS_WAIT) return;
    if (is_any_button(rdram, ctx, MENU_PRESSED) || is_any_button(rdram, ctx, MENU_PRESSED_2)) leave_page(rdram);
}

static void run_results_mode(uint8_t* rdram, recomp_context* ctx, const gpr* lists) {
    switch (MEM_B(SETUP_MODE, RACE_SETUP)) {
        case RACE_MODE_TIME_ATTACK:
            run_records_page(rdram, ctx, lists[0], TIME_ATTACK_WAIT, TIME_ATTACK_RECORD_WAIT);
            break;
        case RACE_MODE_SINGLE_START:
        case RACE_MODE_CHAMPIONSHIP_START:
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
    const int saves = MEM_BU(0, NEW_RECORDS) != 0 || MEM_BU(0, NEW_BEST_LAPS) != 0 || MEM_BU(0, NEW_UNLOCKS) != 0;
    MEM_B(SETUP_MODE, RACE_SETUP) = MEM_B(0, NEXT_MODE);
    MEM_W(0, SCENE_REQUESTED) = saves ? SCENE_SAVE : MEM_W(0, NEXT_SCENE);
    MEM_B(0, RESULTS_SETUP_PENDING) = 1;
    MEM_B(0, RESULTS_MUSIC_FADED) = 0;
    MEM_B(0, RESULTS_ORDERED) = 0;
    MEM_B(0, LEAVING_RESULTS) = 0;
    MEM_B(0, STANDINGS_UPDATED) = 0;
}

static void fade_page_in(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int faded = aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 1);
    MEM_B(0, RESULTS_FADED_IN) = (int8_t)faded;
    if (faded && MEM_W(0, RESULTS_PAGE) == PAGE_RECORDS) MEM_B(0, NAME_ENTRY_OPEN) = 1;
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void fade_page_out(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, LEAVING_RESULTS) != 0 && MEM_BU(0, RESULTS_MUSIC_FADED) == 0) {
        const float seconds = (float)((double)aero_guest_load_f32(rdram, FADE_OUT_SECONDS, 0) - 0.1);
        MEM_B(0, RESULTS_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, seconds);
    }
    const int faded = aero_menu_fade(rdram, ctx, MEM_W(0, FADE_OUT_SECONDS), 0);
    MEM_B(0, RESULTS_ACTIVE) = (int8_t)faded;
    if (faded) {
        aero_choose_next_scene(rdram, ctx);
        if (MEM_BU(0, LEAVING_RESULTS) != 0 || MEM_W(0, SAVE_AVAILABLE) != -1) request_next_scene(rdram);
        MEM_B(0, RESULTS_FADED_IN) = 0;
        MEM_W(0, RESULTS_FRAMES) = 0;
        MEM_B(0, ROWS_REVEALED_FRAMES) = 0;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_results_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr targets[] = {ctx->r4, ctx->r5, ctx->r6};
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr lists[] = {ADD32(caller_stack, -4), ADD32(caller_stack, -8), ADD32(caller_stack, -0xC)};
    for (int i = 0; i < 3; ++i) MEM_W(0, lists[i]) = MEM_W(0, targets[i]);
    aero_menu_call(rdram, ctx, READ_MENU_PADS, ctx->r4, ctx->r5, ctx->r6);
    if (MEM_BU(0, RESULTS_SETUP_PENDING) != 0) {
        aero_setup_results(rdram, ctx);
        MEM_B(0, RESULTS_SETUP_PENDING) = 0;
    }
    if (accepts_input(rdram)) MEM_W(0, RESULTS_FRAMES) = (int32_t)((uint32_t)MEM_W(0, RESULTS_FRAMES) + 1);
    run_results_mode(rdram, ctx, lists);
    if (MEM_BU(0, RESULTS_FADED_IN) == 0) fade_page_in(rdram, ctx, lists[0]);
    if (MEM_BU(0, RESULTS_ACTIVE) == 0) fade_page_out(rdram, ctx, lists[0]);
    aero_menu_call(rdram, ctx, KEEP_MENU_DIRECTION, ctx->r4, ctx->r5, ctx->r6);
    for (int i = 0; i < 3; ++i) MEM_W(0, targets[i]) = MEM_W(0, lists[i]);
    ctx->r29 = caller_stack;
}
