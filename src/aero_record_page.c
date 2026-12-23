#include "aero_record_page.h"
#include "aero_results_screen.h"

#define UNLOCKED_CRAFT       AERO_GUEST(0x8008B4A8u, 0x8008B058u)
#define COURSE_BEST_LAPS     AERO_GUEST(0x8008B4B0u, 0x8008B060u)
#define TIME_FONT            AERO_GUEST(0x8008C6A0u, 0x8008C240u)
#define BACKDROP_COLOR       AERO_GUEST(0x8008EDC8u, 0x8008CD28u)
#define PLACEHOLDER_NAME     AERO_GUEST(0x8008EDDCu, 0x8008CD3Cu)
#define CORNER_POSITIONS     AERO_GUEST(0x8008EDF4u, 0x8008CD54u)
#define UNUSED_LAP_COLOR     AERO_GUEST(0x8008EE2Cu, 0x8008CD8Cu)
#define NEW_UNLOCKS          AERO_GUEST(0x8019E0F6u, 0x8019B0F6u)
#define NAME_ENTRY_NEEDED    AERO_GUEST(0x8019E350u, 0x8019B350u)
#define NAME_ENTRY_OPEN      AERO_GUEST(0x8019E351u, 0x8019B351u)
#define NAME_ENTRY_CURSOR    AERO_GUEST(0x8019E352u, 0x8019B352u)
#define NAME_ENTRY_DONE      AERO_GUEST(0x8019E353u, 0x8019B353u)
#define NAME_ENTRY_LEFT      AERO_GUEST(0x8019E354u, 0x8019B354u)
#define NAME_ENTRY_RIGHT     AERO_GUEST(0x8019E356u, 0x8019B356u)
#define RECORD_SPRITES       AERO_GUEST(0x8019E358u, 0x8019B358u)
#define NEW_LAP_RECORDS      AERO_GUEST(0x8019E3F8u, 0x8019B3F8u)
#define NEW_RACE_RECORD_ROW  AERO_GUEST(0x8019E3F9u, 0x8019B3F9u)
#define COURSE_PAGE          AERO_GUEST(0x8019E7E0u, 0x8019B7E0u)

#define SET_TEXT_POSITION    AERO_ADDR(0x8001F6B4u, 0x8001FF64u)
#define SET_TEXT_COLOR       AERO_ADDR(0x8001F75Cu, 0x80020014u)
#define DRAW_TEXT            AERO_ADDR(0x8001F790u, 0x80020048u)
#define FORMAT_TEXT          AERO_ADDR(0x8006BA04u, 0x8006D324u)
#define SPLIT_RACE_TIME      AERO_ADDR(0x80016238u, 0x80016BCCu)
#define COPY_STRING          AERO_ADDR(0x80025920u, 0x80026600u)
#define COMPARE_STRINGS      AERO_ADDR(0x800259C0u, 0x800266A0u)
#define CLEAR_MEMORY         AERO_ADDR(0x8006C4A0u, 0x8006D260u)

enum {
    RECORD_ROWS = 5,
    COURSE_RECORD_SIZE = 0x60,
    NAME_SIZE = 4,
    NO_RECORD_ROW = 6,

    SLIDE_FRAMES = 30,
    CORNER_COUNT = 8,

    SECRET_CRAFT_FLAG = 1 << 22,
    CRAFT_COUNT_SHIFT = 18,
    CRAFT_COUNT_MASK = 0xF,
    SECRET_TIME_ENDING = 64,

    UPDATE_FRAME = 0x70,
    DISPLACED_NAME = 0x60,
    CARRIED_NAME = 0x64,
    DISPLACED_CRAFT = 0x69,
    CARRIED_CRAFT = 0x6A,
};

typedef struct { int32_t times, crafts, names; } RecordTable;

static const RecordTable k_lap_records = {0x00, 0x14, 0x19};
static const RecordTable k_race_records = {0x30, 0x44, 0x49};

static int hides_race_time(uint8_t* rdram) {
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    return mode == RACE_MODE_SINGLE_START || mode == RACE_MODE_CHAMPIONSHIP_START ||
           (mode == RACE_MODE_TIME_ATTACK && MEM_BU(0, COURSE_PAGE) == 1);
}

static void slide_name_entry(uint8_t* rdram) {
    enum { LEFT_STEP = 2, RIGHT_STEP = -4 };
    if (MEM_BU(0, NAME_ENTRY_OPEN) == 0) return;
    const uint8_t frame = MEM_BU(0, NAME_ENTRY_CURSOR);
    if (frame < SLIDE_FRAMES) {
        MEM_H(0, NAME_ENTRY_LEFT) = (int16_t)(MEM_H(0, NAME_ENTRY_LEFT) + LEFT_STEP);
        MEM_H(0, NAME_ENTRY_RIGHT) = (int16_t)(MEM_H(0, NAME_ENTRY_RIGHT) + RIGHT_STEP);
    } else if (frame == SLIDE_FRAMES) {
        MEM_B(0, NAME_ENTRY_OPEN) = 0;
    }
    MEM_B(0, NAME_ENTRY_CURSOR) = frame + 1;
}

static void draw_sliding_label(AeroDisplayList* list, uint32_t color, AeroRegional pixels, int32_t image_width,
                               int32_t left, int32_t width) {
    enum { TOP = 54, HEIGHT = 17 };
    aero_gfx_prim_color(list, color);
    aero_gfx_load_picture(list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(pixels), image_width, HEIGHT);
    aero_gfx_texture_rectangle(list, left, TOP, left + width, TOP + HEIGHT, 0, STEP_ONE_TEXEL);
}

void aero_draw_name_entry_title(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_left_half = ASSET_7D50(0x8035B708u);
    static const AeroRegional k_right_half = ASSET_7D50(0x8035BDF8u);
    const gpr holder = ctx->r4;
    slide_name_entry(rdram);
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_begin_tinted(&list, RENDER_BLENDED, 0x11FE23u, 0xFFFFF3F9u);
    aero_gfx_sample_untinted(&list);
    aero_gfx_scissor(&list, (AeroRect){55, 54, 277, 71});
    draw_sliding_label(&list, 0x000000FFu, k_left_half, 64, MEM_H(0, NAME_ENTRY_LEFT), 61);
    draw_sliding_label(&list, 0xFF6308FFu, k_right_half, 112, MEM_H(0, NAME_ENTRY_RIGHT), 109);
    aero_gfx_full_scissor(&list);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, holder) = (int32_t)list.cursor;
}

void aero_draw_corner_marks(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {16, 7, 16, 7, 0, 0, ASSET_7D50(0x80364138u), ASSET_7D50(0x80364178u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int corner = 0; corner < CORNER_COUNT; ++corner) {
        const gpr position = ADD32(CORNER_POSITIONS, corner * 4);
        sprite.x = MEM_H(0, position);
        sprite.y = MEM_H(2, position);
        aero_draw_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, list.holder, &sprite);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_format_record_time(uint8_t* rdram, recomp_context* ctx, gpr locals, AeroRegional format, int32_t time) {
    aero_guest_call(rdram, ctx, SPLIT_RACE_TIME, ADD32(locals, TIME_MINUTES), ADD32(locals, TIME_SECONDS),
                    ADD32(locals, TIME_MILLISECONDS), time);
    MEM_W(0x10, ctx->r29) = MEM_W(TIME_MILLISECONDS, locals);
    aero_guest_call(rdram, ctx, FORMAT_TEXT, ADD32(locals, TIME_TEXT), aero_regional(format),
                    MEM_W(TIME_MINUTES, locals), MEM_W(TIME_SECONDS, locals));
}

void aero_format_missing_time(uint8_t* rdram, recomp_context* ctx, gpr locals, AeroRegional format) {
    const gpr unset_minutes = aero_japan ? ctx->r6 : ADD32(locals, TIME_MILLISECONDS);
    aero_menu_call(rdram, ctx, FORMAT_TEXT, ADD32(locals, TIME_TEXT), aero_regional(format), unset_minutes);
}

void aero_draw_record_text(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text) {
    aero_menu_call(rdram, ctx, SET_TEXT_POSITION, x, y, ctx->r6);
    aero_menu_call(rdram, ctx, DRAW_TEXT, holder, text, TIME_FONT);
}

void aero_draw_unused_lap(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr color, int32_t top) {
    enum { LEFT = 182, RIGHT = 291, HEIGHT = 6 };
    static const AeroRegional k_pixels = ASSET_7D50(0x8035BB50u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    aero_menu_call(rdram, ctx, BEGIN_BLENDED_TINTED_TILE, frame.holder, color, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(k_pixels), 112, HEIGHT);
    aero_gfx_texture_rectangle(&list, LEFT, top, RIGHT, top + HEIGHT, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_unused_record_lap(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_unused_lap(rdram, ctx, ctx->r4, UNUSED_LAP_COLOR, (uint16_t)ctx->r5);
}

static void draw_lap_times(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    enum { LEFT = 0xB2, UNUSED_TOP = 0x81, UNUSED_SPACING = 14 };
    static const TimeFormats k_formats = {{0x80097568u, 0x80094DD8u}, {0x80097578u, 0x80094DE8u}};
    float line = 6.8f;
    for (int lap = 1; lap <= LAP_ROWS; ++lap) {
        if (MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) < lap) {
            aero_draw_unused_lap(rdram, ctx, holder, UNUSED_LAP_COLOR, UNUSED_TOP + (lap - 1) * UNUSED_SPACING);
        } else {
            if (lap < MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT)) {
                aero_format_record_time(rdram, ctx, locals, k_formats.time,
                                        MEM_W(RESULT_LAP_TIMES, ADD32(RACE_RESULT, lap * 4)));
            } else {
                aero_format_missing_time(rdram, ctx, locals, k_formats.missing);
            }
            const double nudged = lap == 3 || lap == 4 ? (double)line - 0.01 : (double)line + 0.04;
            aero_draw_record_text(rdram, ctx, holder, LEFT, (int32_t)((nudged + 1.0) * 16.0),
                                  ADD32(locals, TIME_TEXT));
        }
        line = (float)((double)line + 0.89);
    }
}

static void unlock_secret_craft(uint8_t* rdram) {
    const uint32_t race_time = (uint32_t)MEM_W(RESULT_TOTAL_TIME, RACE_RESULT);
    if (race_time / 1000 % 100 != SECRET_TIME_ENDING) return;
    uint32_t unlocked = (uint32_t)MEM_W(0, UNLOCKED_CRAFT);
    if ((unlocked & SECRET_CRAFT_FLAG) != 0) return;
    const uint32_t count = ((unlocked >> CRAFT_COUNT_SHIFT) + 1) & CRAFT_COUNT_MASK;
    unlocked |= SECRET_CRAFT_FLAG;
    unlocked = (unlocked & ~((uint32_t)CRAFT_COUNT_MASK << CRAFT_COUNT_SHIFT)) | count << CRAFT_COUNT_SHIFT;
    MEM_W(0, UNLOCKED_CRAFT) = (int32_t)unlocked;
    MEM_B(0, NEW_UNLOCKS) = MEM_BU(0, NEW_UNLOCKS) + 1;
}

static void draw_race_time(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    enum { TOP = 0xC6, SHORT_LEFT = 0xB2, LONG_LEFT = 0xA3, MISSING_LEFT = 0xA2 };
    static const TimeFormats k_formats = {{0x80097584u, 0x80094DF4u}, {0x80097594u, 0x80094E04u}};
    if (MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) >= MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT)) {
        aero_draw_record_text(rdram, ctx, holder, MISSING_LEFT, TOP, aero_regional(k_formats.missing));
        return;
    }
    aero_format_record_time(rdram, ctx, locals, k_formats.time, MEM_W(RESULT_TOTAL_TIME, RACE_RESULT));
    const int fits = (uint32_t)MEM_W(RESULT_TOTAL_TIME, RACE_RESULT) < TEN_MINUTES;
    aero_draw_record_text(rdram, ctx, holder, fits ? SHORT_LEFT : LONG_LEFT, TOP, ADD32(locals, TIME_TEXT));
    unlock_secret_craft(rdram);
}

void aero_draw_record_times(uint8_t* rdram, recomp_context* ctx) {
    enum { HIDDEN_RACE_TOP = 0xCB, STACK_LOCALS = 0x88 };
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, STACK_LOCALS);
    const gpr locals = ADD32(list.holder, -TIME_LOCALS);
    aero_guest_call(rdram, ctx, SET_TEXT_COLOR, 0xFF, 0xFF, 0xFF, 0xFF);
    draw_lap_times(rdram, ctx, list.holder, locals);
    if (hides_race_time(rdram)) {
        aero_draw_unused_lap(rdram, ctx, list.holder, UNUSED_LAP_COLOR, HIDDEN_RACE_TOP);
    } else {
        draw_race_time(rdram, ctx, list.holder, locals);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_record_heading(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = {0x80356118u, 0x8034E3C8u};
    static const AeroRect k_entering = {147, 93, 254, 112};
    static const AeroRect k_viewing = {146, 71, 253, 90};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_SOLID_TINTED_TILE, frame.holder, BACKDROP_COLOR, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_pixels), 112, 19);
    aero_gfx_unit_rectangle(&list, MEM_BU(0, NAME_ENTRY_NEEDED) != 0 ? k_entering : k_viewing);
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

static gpr course_records(uint8_t* rdram) {
    return ADD32(COURSE_BEST_LAPS, MEM_B(SETUP_COURSE, RACE_SETUP) * COURSE_RECORD_SIZE);
}

static gpr record_name(gpr records, RecordTable table, int row) {
    return ADD32(records, table.names + row * NAME_SIZE);
}

static void copy_string(uint8_t* rdram, recomp_context* ctx, gpr destination, gpr source) {
    aero_menu_call(rdram, ctx, COPY_STRING, destination, source, ctx->r6);
}

static void save_row(uint8_t* rdram, recomp_context* ctx, RecordTable table, int row, int32_t craft, int32_t name) {
    const gpr records = course_records(rdram);
    MEM_B(craft, ctx->r29) = MEM_BU(table.crafts + row, records);
    copy_string(rdram, ctx, ADD32(ctx->r29, name), record_name(records, table, row));
}

static int32_t push_record_down(uint8_t* rdram, recomp_context* ctx, RecordTable table, int row, int32_t carried) {
    const int has_next = row < RECORD_ROWS - 1;
    int32_t displaced = carried;
    if (has_next) {
        displaced = MEM_W(table.times + row * 4, course_records(rdram));
        save_row(rdram, ctx, table, row, DISPLACED_CRAFT, DISPLACED_NAME);
    }
    const gpr records = course_records(rdram);
    MEM_W(table.times + row * 4, records) = carried;
    MEM_B(table.crafts + row, records) = MEM_BU(CARRIED_CRAFT, ctx->r29);
    copy_string(rdram, ctx, record_name(records, table, row), ADD32(ctx->r29, CARRIED_NAME));
    if (has_next) {
        MEM_B(CARRIED_CRAFT, ctx->r29) = MEM_BU(DISPLACED_CRAFT, ctx->r29);
        copy_string(rdram, ctx, ADD32(ctx->r29, CARRIED_NAME), ADD32(ctx->r29, DISPLACED_NAME));
    }
    return displaced;
}

static gpr claim_row(uint8_t* rdram, recomp_context* ctx, RecordTable table, int row, gpr time) {
    save_row(rdram, ctx, table, row, CARRIED_CRAFT, CARRIED_NAME);
    const gpr records = course_records(rdram);
    MEM_W(table.times + row * 4, records) = MEM_W(0, time);
    MEM_B(table.crafts + row, records) = MEM_BU(SETUP_CRAFT, RACE_SETUP);
    return record_name(records, table, row);
}

static void insert_lap_record(uint8_t* rdram, recomp_context* ctx, gpr lap_time) {
    int claimed = 0;
    int32_t carried = 0;
    for (int row = 0; row < RECORD_ROWS; ++row) {
        if (claimed) {
            carried = push_record_down(rdram, ctx, k_lap_records, row, carried);
            continue;
        }
        const int32_t time = MEM_W(row * 4, course_records(rdram));
        if ((uint32_t)time < (uint32_t)MEM_W(0, lap_time)) continue;
        MEM_B(0, NAME_ENTRY_NEEDED) = 1;
        claimed = 1;
        carried = time;
        const gpr name = claim_row(rdram, ctx, k_lap_records, row, lap_time);
        copy_string(rdram, ctx, name, MEM_W(0, PLACEHOLDER_NAME));
    }
}

static void mark_lap_record(uint8_t* rdram, recomp_context* ctx, int lap, gpr lap_time) {
    for (int row = 0; row < RECORD_ROWS; ++row) {
        const gpr records = course_records(rdram);
        if (MEM_W(0, lap_time) != MEM_W(row * 4, records)) continue;
        const gpr name = record_name(records, k_lap_records, row);
        if (aero_menu_query(rdram, ctx, COMPARE_STRINGS, name, MEM_W(0, PLACEHOLDER_NAME), ctx->r6) != 0) continue;
        MEM_B(0, NEW_LAP_RECORDS) = MEM_BU(0, NEW_LAP_RECORDS) | (lap <= 8 ? 1 << (lap - 1) : 0);
    }
}

static void insert_race_record(uint8_t* rdram, recomp_context* ctx) {
    enum { NAME_FOR_RACE = 2, NAME_FOR_BOTH = 3 };
    const gpr race_time = ADD32(RACE_RESULT, RESULT_TOTAL_TIME);
    int32_t carried = 0;
    for (int row = 0; row < RECORD_ROWS; ++row) {
        const uint8_t record_row = MEM_BU(0, NEW_RACE_RECORD_ROW);
        if (record_row < NO_RECORD_ROW) {
            carried = push_record_down(rdram, ctx, k_race_records, row, carried);
        } else if (record_row == NO_RECORD_ROW) {
            const int32_t time = MEM_W(k_race_records.times + row * 4, course_records(rdram));
            if ((uint32_t)time < (uint32_t)MEM_W(0, race_time)) continue;
            MEM_B(0, NEW_RACE_RECORD_ROW) = (int8_t)row;
            carried = time;
            MEM_B(0, NAME_ENTRY_NEEDED) = MEM_BU(0, NAME_ENTRY_NEEDED) == 0 ? NAME_FOR_RACE : NAME_FOR_BOTH;
            const gpr name = claim_row(rdram, ctx, k_race_records, row, race_time);
            aero_menu_call(rdram, ctx, CLEAR_MEMORY, name, NAME_SIZE, ctx->r6);
        }
    }
}

static gpr lap_time_of(int lap) {
    return ADD32(RACE_RESULT, RESULT_LAP_TIMES + lap * 4);
}

void aero_update_course_records(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, UPDATE_FRAME);
    MEM_B(0, NEW_RACE_RECORD_ROW) = NO_RECORD_ROW;
    MEM_B(0, NAME_ENTRY_NEEDED) = 0;
    MEM_B(0, NAME_ENTRY_DONE) = 0;
    if (MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT) > 1) {
        for (int lap = 1; lap < MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT); ++lap) {
            insert_lap_record(rdram, ctx, lap_time_of(lap));
        }
        MEM_B(0, NEW_LAP_RECORDS) = 0;
        for (int lap = 1; lap < MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT); ++lap) {
            mark_lap_record(rdram, ctx, lap, lap_time_of(lap));
        }
    }
    if (!hides_race_time(rdram) &&
        MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) < MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT)) {
        insert_race_record(rdram, ctx);
    }
    ctx->r29 = caller_stack;
}

typedef enum {
    RECORD_SPRITE_FRAME, RECORD_SPRITE_MODE, RECORD_SPRITE_NAMES, RECORD_SPRITE_BUTTON, RECORD_SPRITE_ROUND,
    RECORD_SPRITE_RACE_HIDDEN, RECORD_SPRITE_LAPS = 7,
} RecordSprite;

static void place_sprite(uint8_t* rdram, RecordSprite slot, AeroSprite sprite) {
    aero_store_sprite(rdram, aero_sprite_slot(RECORD_SPRITES, slot), &sprite);
}

static void place_mode_sprites(uint8_t* rdram) {
    static const AeroSprite k_time_attack = {
        160, 7, 160, 7, 140, 32, ASSET_7D50(0x803649C8u), ASSET_7D50(0x80364C00u)};
    static const AeroSprite k_single_race = {
        160, 7, 160, 7, 140, 32, ASSET_7D50(0x80362268u), ASSET_7D50(0x803624A0u)};
    static const AeroSprite k_championship = {
        160, 7, 160, 7, 140, 32, ASSET_7D50(0x80360FF8u), ASSET_7D50(0x80361230u)};
    static const AeroSprite k_round = {48, 8, 48, 8, 81, 87, ASSET_7D50(0x80364048u), ASSET_7D50(0x80364110u)};
    static const AeroSprite k_race_hidden = {
        144, 6, 144, 6, 142, 104, ASSET_7D50(0x80363E68u), ASSET_7D50(0x80364020u)};
    switch (MEM_B(SETUP_MODE, RACE_SETUP)) {
        case RACE_MODE_TIME_ATTACK:
            place_sprite(rdram, RECORD_SPRITE_MODE, k_time_attack);
            break;
        case RACE_MODE_SINGLE_RACE:
        case RACE_MODE_SINGLE_START:
            place_sprite(rdram, RECORD_SPRITE_MODE, k_single_race);
            place_sprite(rdram, RECORD_SPRITE_RACE_HIDDEN, k_race_hidden);
            break;
        case RACE_MODE_CHAMPIONSHIP:
        case RACE_MODE_CHAMPIONSHIP_START:
            place_sprite(rdram, RECORD_SPRITE_MODE, k_championship);
            place_sprite(rdram, RECORD_SPRITE_ROUND, k_round);
            place_sprite(rdram, RECORD_SPRITE_RACE_HIDDEN, k_race_hidden);
            break;
        default:
            break;
    }
}

void aero_layout_record_page(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_frame = {96, 4, 96, 4, 46, 22, ASSET_7D50(0x80360268u), ASSET_7D50(0x80360330u)};
    static const AeroSprite k_names = {96, 19, 96, 19, 50, 71, ASSET_7D50(0x80363A08u), ASSET_7D50(0x80363DA0u)};
    static const AeroSprite k_button = {32, 21, 32, 21, 49, 91, ASSET_8280(0x803960D0u), ASSET_8280(0x80396228u)};
    static const struct { uint8_t laps; int16_t y; } k_lap_rows[] = {{2, 143}, {3, 157}, {5, 185}};
    enum { ENTRY_OFFSET = 2 };
    (void)ctx;
    place_sprite(rdram, RECORD_SPRITE_FRAME, k_frame);
    place_mode_sprites(rdram);

    const int16_t offset = MEM_BU(0, NAME_ENTRY_NEEDED) != 0 ? ENTRY_OFFSET : 0;
    AeroSprite names = k_names;
    AeroSprite button = k_button;
    names.y += offset;
    button.y += offset;
    place_sprite(rdram, RECORD_SPRITE_NAMES, names);
    place_sprite(rdram, RECORD_SPRITE_BUTTON, button);

    for (int i = 0; i < MENU_LENGTH(k_lap_rows); ++i) {
        if (MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) != k_lap_rows[i].laps) continue;
        place_sprite(rdram, RECORD_SPRITE_LAPS, (AeroSprite){64, 6, 64, 6, 87, k_lap_rows[i].y,
                                                              ASSET_7D50(0x803609C8u), ASSET_7D50(0x80360A90u)});
    }
}
