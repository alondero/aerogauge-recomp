#include "aero_record_page.h"
#include "aero_race_options.h"
#include "aero_results_screen.h"
#include "aero_save_layout.h"

enum {
    NO_RECORD_ROW = 6,

    SLIDE_FRAMES = 30,
    CORNER_COUNT = 8,

    SECRET_CRAFT_FLAG = 1 << (CRAFT_UNLOCK_SHIFT + CRAFT_CONTROL_PAD),
    SECRET_TIME_ENDING = 64,

    UPDATE_FRAME = 0x70,
    DISPLACED_NAME = 0x60,
    CARRIED_NAME = 0x64,
    DISPLACED_CRAFT = 0x69,
    CARRIED_CRAFT = 0x6A,
};

typedef struct { int32_t times, crafts, names; } RecordTable;

static const RecordTable k_lap_records = {
    LAP_RECORDS + RECORD_TIMES,
    LAP_RECORDS + RECORD_CRAFTS,
    LAP_RECORDS + RECORD_NAMES,
};
static const RecordTable k_race_records = {
    RACE_RECORDS + RECORD_TIMES,
    RACE_RECORDS + RECORD_CRAFTS,
    RACE_RECORDS + RECORD_NAMES,
};

static int hides_race_time(uint8_t* rdram) {
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    return mode == RACE_MODE_SINGLE_QUALIFYING || mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING ||
           (mode == RACE_MODE_TIME_ATTACK && GLOBAL_BU(FREE_LAPS_CHOSEN) == 1);
}

static void slide_name_entry(uint8_t* rdram) {
    enum { LEFT_STEP = 2, RIGHT_STEP = -4 };
    if (GLOBAL_BU(NAME_ENTRY_OPEN) == 0) return;
    const uint8_t frame = GLOBAL_BU(NAME_ENTRY_FRAMES);
    if (frame < SLIDE_FRAMES) {
        GLOBAL_H(NAME_ENTRY_LEFT) = (int16_t)(GLOBAL_H(NAME_ENTRY_LEFT) + LEFT_STEP);
        GLOBAL_H(NAME_ENTRY_RIGHT) = (int16_t)(GLOBAL_H(NAME_ENTRY_RIGHT) + RIGHT_STEP);
    } else if (frame == SLIDE_FRAMES) {
        GLOBAL_B(NAME_ENTRY_OPEN) = 0;
    }
    GLOBAL_B(NAME_ENTRY_FRAMES) = frame + 1;
}

static void draw_sliding_label(AeroDisplayList* list, uint32_t color, AeroRegional pixels, int32_t image_width,
                               int32_t left, int32_t width) {
    enum { TOP = 54, HEIGHT = 17 };
    aero_gfx_prim_color(list, color);
    aero_gfx_load_picture(list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(pixels), image_width, HEIGHT);
    aero_gfx_texture_rectangle(list, left, TOP, left + width, TOP + HEIGHT, 0, STEP_ONE_TEXEL);
}

void aero_draw_name_entry_title(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_left_half = IMAGE_NEW_RECORD_LEFT;
    static const AeroRegional k_right_half = IMAGE_NEW_RECORD_RIGHT;
    const gpr holder = ctx->r4;
    slide_name_entry(rdram);
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_begin_tinted(&list, RENDER_BLENDED, 0x11FE23u, 0xFFFFF3F9u);
    aero_gfx_sample_untinted(&list);
    aero_gfx_scissor(&list, (AeroRect){55, 54, 277, 71});
    draw_sliding_label(&list, 0x000000FFu, k_left_half, 64, GLOBAL_H(NAME_ENTRY_LEFT), 61);
    draw_sliding_label(&list, 0xFF6308FFu, k_right_half, 112, GLOBAL_H(NAME_ENTRY_RIGHT), 109);
    aero_gfx_full_scissor(&list);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(holder) = (int32_t)list.cursor;
}

void aero_draw_corner_marks(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {16, 7, 16, 7, 0, 0, IMAGE_CORNER_MARK, PALETTE_CORNER_MARK};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int corner = 0; corner < CORNER_COUNT; ++corner) {
        const gpr position = ADD32(CORNER_POSITIONS, corner * POINT_SIZE);
        sprite.x = MEM_H(POINT_X, position);
        sprite.y = MEM_H(POINT_Y, position);
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), list.holder, &sprite);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_format_record_time(uint8_t* rdram, recomp_context* ctx, gpr locals, AeroRegional format, int32_t time) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_split_race_time), ADD32(locals, TIME_MINUTES),
                    ADD32(locals, TIME_SECONDS), ADD32(locals, TIME_MILLISECONDS), time);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = MEM_W(TIME_MILLISECONDS, locals);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), ADD32(locals, TIME_TEXT), aero_regional(format),
                    MEM_W(TIME_MINUTES, locals), MEM_W(TIME_SECONDS, locals));
}

void aero_format_missing_time(uint8_t* rdram, recomp_context* ctx, gpr locals, AeroRegional format) {
    const gpr unset_minutes = aero_japan ? ctx->r6 : ADD32(locals, TIME_MILLISECONDS);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_format_text), ADD32(locals, TIME_TEXT), aero_regional(format),
                   unset_minutes);
}

void aero_draw_record_text(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_set_text_position), x, y, ctx->r6);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_text), holder, text, FONT_NUMBER);
}

void aero_draw_unused_lap(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr color, int32_t top) {
    enum { LEFT = 182, RIGHT = 291, HEIGHT = 6 };
    static const AeroRegional k_pixels = IMAGE_LAP_NOT_AVAILABLE;
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, color, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(k_pixels), 112, HEIGHT);
    aero_gfx_texture_rectangle(&list, LEFT, top, RIGHT, top + HEIGHT, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_unused_record_lap(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_unused_lap(rdram, ctx, ctx->r4, RECORD_PAGE_UNUSED_LAP_COLOR, (uint16_t)ctx->r5);
}

static void draw_lap_times(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    enum { LEFT = 0xB2, UNUSED_TOP = 0x81, UNUSED_SPACING = 14 };
    static const TimeFormats k_formats = {TEXT_RECORD_LAP_FORMAT, TEXT_RECORD_LAP_MISSING};
    float line = 6.8f;
    for (int lap = 1; lap <= LAP_ROWS; ++lap) {
        if (MEM_BU(RESULT_LAPS, RACE_RESULT) < lap) {
            aero_draw_unused_lap(rdram, ctx, holder, RECORD_PAGE_UNUSED_LAP_COLOR,
                                 UNUSED_TOP + (lap - 1) * UNUSED_SPACING);
        } else {
            if (lap < MEM_BU(RESULT_LAP, RACE_RESULT)) {
                aero_format_record_time(rdram, ctx, locals, k_formats.time,
                                        MEM_W(RESULT_LAP_TIMES, ELEMENT_ADDRESS_W(RACE_RESULT, lap)));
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
    uint32_t unlocked = (uint32_t)GLOBAL_W(UNLOCKED_CRAFTS);
    if ((unlocked & SECRET_CRAFT_FLAG) != 0) return;
    const uint32_t count = ((unlocked >> CRAFT_UNLOCK_COUNT_SHIFT) + 1) & CRAFT_UNLOCK_COUNT_MASK;
    unlocked |= SECRET_CRAFT_FLAG;
    unlocked = (unlocked & ~((uint32_t)CRAFT_UNLOCK_COUNT_MASK << CRAFT_UNLOCK_COUNT_SHIFT)) |
               count << CRAFT_UNLOCK_COUNT_SHIFT;
    GLOBAL_W(UNLOCKED_CRAFTS) = (int32_t)unlocked;
    GLOBAL_B(NEW_UNLOCKS) = GLOBAL_BU(NEW_UNLOCKS) + 1;
}

static void draw_race_time(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    enum { TOP = 0xC6, SHORT_LEFT = 0xB2, LONG_LEFT = 0xA3, MISSING_LEFT = 0xA2 };
    static const TimeFormats k_formats = {TEXT_RECORD_TIME_FORMAT, TEXT_RECORD_TIME_MISSING};
    if (MEM_BU(RESULT_LAPS, RACE_RESULT) >= MEM_BU(RESULT_LAP, RACE_RESULT)) {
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
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), 0xFF, 0xFF, 0xFF, 0xFF);
    draw_lap_times(rdram, ctx, list.holder, locals);
    if (hides_race_time(rdram)) {
        aero_draw_unused_lap(rdram, ctx, list.holder, RECORD_PAGE_UNUSED_LAP_COLOR, HIDDEN_RACE_TOP);
    } else {
        draw_race_time(rdram, ctx, list.holder, locals);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_record_heading(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = IMAGE_PUSH_ANY_BUTTON_LARGE;
    static const AeroRect k_entering = {147, 93, 254, 112};
    static const AeroRect k_viewing = {146, 71, 253, 90};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), frame.holder, WARM_PULSE_COLOR, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_pixels), 112, 19);
    aero_gfx_unit_rectangle(&list, GLOBAL_BU(NAME_ENTRY_NEEDED) != 0 ? k_entering : k_viewing);
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

static gpr course_records(uint8_t* rdram) {
    return ADD32(COURSE_RECORDS, MEM_B(SETUP_COURSE, RACE_SETUP) * COURSE_RECORD_SIZE);
}

static gpr record_name(gpr records, RecordTable table, int row) {
    return ADD32(records, table.names + row * RECORD_NAME_SIZE);
}

static void copy_string(uint8_t* rdram, recomp_context* ctx, gpr destination, gpr source) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_copy_string), destination, source, ctx->r6);
}

static void save_row(uint8_t* rdram, recomp_context* ctx, RecordTable table, int row, int32_t craft, int32_t name) {
    const gpr records = course_records(rdram);
    MEM_B(craft, ctx->r29) = MEM_BU(table.crafts + row, records);
    copy_string(rdram, ctx, ADD32(ctx->r29, name), record_name(records, table, row));
}

static int32_t push_record_down(uint8_t* rdram, recomp_context* ctx, RecordTable table, int row, int32_t carried) {
    const int has_next = row < RECORD_PLACES - 1;
    int32_t displaced = carried;
    if (has_next) {
        displaced = MEM_W(table.times + row * RECORD_TIME_SIZE, course_records(rdram));
        save_row(rdram, ctx, table, row, DISPLACED_CRAFT, DISPLACED_NAME);
    }
    const gpr records = course_records(rdram);
    MEM_W(table.times + row * RECORD_TIME_SIZE, records) = carried;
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
    MEM_W(table.times + row * RECORD_TIME_SIZE, records) = POINTEE_W(time);
    MEM_B(table.crafts + row, records) = MEM_BU(SETUP_CRAFT, RACE_SETUP);
    return record_name(records, table, row);
}

static void insert_lap_record(uint8_t* rdram, recomp_context* ctx, gpr lap_time) {
    int claimed = 0;
    int32_t carried = 0;
    for (int row = 0; row < RECORD_PLACES; ++row) {
        if (claimed) {
            carried = push_record_down(rdram, ctx, k_lap_records, row, carried);
            continue;
        }
        const int32_t time = ELEMENT_W(course_records(rdram), row);
        if ((uint32_t)time < (uint32_t)POINTEE_W(lap_time)) continue;
        GLOBAL_B(NAME_ENTRY_NEEDED) = NAME_FOR_LAPS;
        claimed = 1;
        carried = time;
        const gpr name = claim_row(rdram, ctx, k_lap_records, row, lap_time);
        copy_string(rdram, ctx, name, GLOBAL_W(PLACEHOLDER_NAME));
    }
}

static void mark_lap_record(uint8_t* rdram, recomp_context* ctx, int lap, gpr lap_time) {
    for (int row = 0; row < RECORD_PLACES; ++row) {
        const gpr records = course_records(rdram);
        if (POINTEE_W(lap_time) != ELEMENT_W(records, row)) continue;
        const gpr name = record_name(records, k_lap_records, row);
        if (aero_menu_query(rdram, ctx, AERO_ENTRY(aero_compare_strings), name, GLOBAL_W(PLACEHOLDER_NAME), ctx->r6) !=
            0)
            continue;
        GLOBAL_B(NEW_LAP_RECORDS) = GLOBAL_BU(NEW_LAP_RECORDS) | (lap <= 8 ? 1 << (lap - 1) : 0);
    }
}

static void insert_race_record(uint8_t* rdram, recomp_context* ctx) {
    const gpr race_time = ADD32(RACE_RESULT, RESULT_TOTAL_TIME);
    int32_t carried = 0;
    for (int row = 0; row < RECORD_PLACES; ++row) {
        const uint8_t record_row = GLOBAL_BU(NEW_RACE_RECORD_ROW);
        if (record_row < NO_RECORD_ROW) {
            carried = push_record_down(rdram, ctx, k_race_records, row, carried);
        } else if (record_row == NO_RECORD_ROW) {
            const int32_t time = MEM_W(k_race_records.times + row * RECORD_TIME_SIZE, course_records(rdram));
            if ((uint32_t)time < (uint32_t)POINTEE_W(race_time)) continue;
            GLOBAL_B(NEW_RACE_RECORD_ROW) = (int8_t)row;
            carried = time;
            GLOBAL_B(NAME_ENTRY_NEEDED) = GLOBAL_BU(NAME_ENTRY_NEEDED) == 0 ? NAME_FOR_RACE : NAME_FOR_BOTH;
            const gpr name = claim_row(rdram, ctx, k_race_records, row, race_time);
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_clear_memory), name, RECORD_NAME_SIZE, ctx->r6);
        }
    }
}

static gpr lap_time_of(int lap) {
    return ADD32(RACE_RESULT, RESULT_LAP_TIMES + lap * LAP_TIME_SIZE);
}

void aero_update_course_records(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, UPDATE_FRAME);
    GLOBAL_B(NEW_RACE_RECORD_ROW) = NO_RECORD_ROW;
    GLOBAL_B(NAME_ENTRY_NEEDED) = 0;
    GLOBAL_B(NAME_ENTRY_DONE) = 0;
    if (MEM_BU(RESULT_LAP, RACE_RESULT) > 1) {
        const uint32_t earlier_lap = aero_race_best_dropped_lap();
        if (earlier_lap != 0) {
            POINTEE_W(lap_time_of(0)) = (int32_t)earlier_lap;
            insert_lap_record(rdram, ctx, lap_time_of(0));
        }
        for (int lap = 1; lap < MEM_BU(RESULT_LAP, RACE_RESULT); ++lap) {
            insert_lap_record(rdram, ctx, lap_time_of(lap));
        }
        GLOBAL_B(NEW_LAP_RECORDS) = 0;
        for (int lap = 1; lap < MEM_BU(RESULT_LAP, RACE_RESULT); ++lap) {
            mark_lap_record(rdram, ctx, lap, lap_time_of(lap));
        }
    }
    if (!hides_race_time(rdram) && !aero_race_is_custom_length() &&
        MEM_BU(RESULT_LAPS, RACE_RESULT) < MEM_BU(RESULT_LAP, RACE_RESULT)) {
        insert_race_record(rdram, ctx);
    }
    ctx->r29 = caller_stack;
}

static void place_sprite(uint8_t* rdram, int slot, AeroSprite sprite) {
    aero_store_sprite(rdram, aero_sprite_slot(RECORD_SPRITES, slot), &sprite);
}

static void place_mode_sprites(uint8_t* rdram) {
    static const AeroSprite k_time_attack = {
        160, 7, 160, 7, 140, 32, IMAGE_TIME_ATTACK_LABEL, PALETTE_TIME_ATTACK_LABEL};
    static const AeroSprite k_single_race = {
        160, 7, 160, 7, 140, 32, IMAGE_SINGLE_MATCH_LABEL, PALETTE_SINGLE_MATCH_LABEL};
    static const AeroSprite k_championship = {
        160, 7, 160, 7, 140, 32, IMAGE_GRAND_PRIX_LABEL, PALETTE_GRAND_PRIX_LABEL};
    static const AeroSprite k_round = {48, 8, 48, 8, 81, 87, IMAGE_ROUND_LABEL, PALETTE_ROUND_LABEL};
    static const AeroSprite k_position_plate = {
        144, 6, 144, 6, 142, 104, IMAGE_YOUR_POSITION_PLATE, PALETTE_YOUR_POSITION_PLATE};
    switch (MEM_B(SETUP_MODE, RACE_SETUP)) {
        case RACE_MODE_TIME_ATTACK:
            place_sprite(rdram, RECORD_SPRITE_MODE, k_time_attack);
            break;
        case RACE_MODE_SINGLE_RACE:
        case RACE_MODE_SINGLE_QUALIFYING:
            place_sprite(rdram, RECORD_SPRITE_MODE, k_single_race);
            place_sprite(rdram, RECORD_SPRITE_POSITION_PLATE, k_position_plate);
            break;
        case RACE_MODE_CHAMPIONSHIP:
        case RACE_MODE_CHAMPIONSHIP_QUALIFYING:
            place_sprite(rdram, RECORD_SPRITE_MODE, k_championship);
            place_sprite(rdram, RECORD_SPRITE_ROUND, k_round);
            place_sprite(rdram, RECORD_SPRITE_POSITION_PLATE, k_position_plate);
            break;
        default:
            break;
    }
}

void aero_layout_record_page(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_glps_strip = {96, 4, 96, 4, 46, 22, IMAGE_GLPS_STRIP, PALETTE_GLPS_STRIP};
    static const AeroSprite k_result_box = {96, 19, 96, 19, 50, 71, IMAGE_RESULT_BOX, PALETTE_RESULT_BOX};
    static const AeroSprite k_badge = {32, 21, 32, 21, 49, 91, IMAGE_GLPS_BADGE, PALETTE_GLPS_BADGE};
    static const struct { uint8_t laps; int16_t y; } k_lap_rows[] = {{2, 143}, {3, 157}, {5, 185}};
    enum { ENTRY_OFFSET = 2 };
    (void)ctx;
    place_sprite(rdram, RECORD_SPRITE_GLPS_STRIP, k_glps_strip);
    place_mode_sprites(rdram);

    const int16_t offset = GLOBAL_BU(NAME_ENTRY_NEEDED) != 0 ? ENTRY_OFFSET : 0;
    AeroSprite result_box = k_result_box;
    AeroSprite badge = k_badge;
    result_box.y += offset;
    badge.y += offset;
    place_sprite(rdram, RECORD_SPRITE_RESULT_BOX, result_box);
    place_sprite(rdram, RECORD_SPRITE_BADGE, badge);

    for (int i = 0; i < MENU_LENGTH(k_lap_rows); ++i) {
        if (MEM_BU(RESULT_LAPS, RACE_RESULT) != k_lap_rows[i].laps) continue;
        place_sprite(rdram, RECORD_SPRITE_FINAL_LAP, (AeroSprite){64, 6, 64, 6, 87, k_lap_rows[i].y,
                                                              IMAGE_FINAL_LAP_LABEL, PALETTE_FINAL_LAP_LABEL});
    }
}
