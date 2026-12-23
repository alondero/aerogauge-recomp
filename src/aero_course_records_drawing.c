#include "aero_course_records.h"

#define PLATE_POSITIONS       AERO_GUEST(0x8008F144u, 0x8008D0A4u)
#define PLACE_COLUMN_COLOR    AERO_GUEST(0x8008F164u, 0x8008D0C4u)
#define HEADING_BAR_COLOR     AERO_GUEST(0x8008F168u, 0x8008D0C8u)
#define CONNECTOR_COLOR       AERO_GUEST(0x8008F16Cu, 0x8008D0CCu)
#define KIND_COLOR            AERO_GUEST(0x8008F174u, 0x8008D0D4u)
#define TIMES_BAR_COLOR       AERO_GUEST(0x8008F178u, 0x8008D0D8u)
#define PLATE_COLOR           AERO_GUEST(0x8008F17Cu, 0x8008D0DCu)
#define PLACE_TEXT_COLUMNS    AERO_GUEST(0x8008F180u, 0x8008D0E0u)
#define PLACE_TEXT_ROWS       AERO_GUEST(0x8008F194u, 0x8008D0F4u)
#define TIME_TEXT_ROWS        AERO_GUEST(0x8008F1A8u, 0x8008D108u)
#define CRAFT_PIXELS          AERO_GUEST(0x8008EEB0u, 0x8008CE10u)
#define CRAFT_PALETTES        AERO_GUEST(0x8008EED8u, 0x8008CE38u)
#define PLACE_FONT            AERO_GUEST(0x8008C6A0u, 0x8008C240u)
#define PLACE_FORMAT          AERO_GUEST(0x80097820u, 0x80095090u)
#define ENTERING_TIME_FORMAT  AERO_GUEST(0x80097824u, 0x80095094u)
#define LEAVING_TIME_FORMAT   AERO_GUEST(0x80097834u, 0x800950A4u)
#define RESTING_TIME_FORMAT   AERO_GUEST(0x80097844u, 0x800950B4u)

enum {
    COURSE_NAME_WIDTH = 192,
    COURSE_NAME_HEIGHT = 9,
    COURSE_NAME_TOP = 66,
    COURSE_NAME_REST_X = 64,
    COURSE_NAME_STEP = 12,

    KIND_TOP = 86,
    KIND_BOTTOM = 111,
    KIND_STEP = 3,
    KIND_REST_LEFT = 127,
    KIND_SLIDING_WIDTH = 63,
    KIND_SUFFIX_OFFSET = 59,

    TIME_REST_X = 133,
    NAME_REST_X = 236,
};

void aero_draw_record_place_column(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_bar = {TEXTURE_INTENSITY, 8, RECORD_ASSET(0x80352FC0u), 80, 16};
    aero_draw_tinted_picture_part(rdram, ctx, BEGIN_SOLID_TILE, PLACE_COLUMN_COLOR, &k_bar,
                                  (AeroRect){40, 114, 106, 219});
}

void aero_draw_record_heading_bar(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_bar = {TEXTURE_INTENSITY, 8, RECORD_ASSET(0x80352FC0u), 80, 16};
    aero_draw_tinted_picture_part(rdram, ctx, BEGIN_SOLID_TILE, HEADING_BAR_COLOR, &k_bar,
                                  (AeroRect){40, 98, 106, 114});
}

void aero_draw_record_connectors(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_connectors = {TEXTURE_INTENSITY_ALPHA, 4, RECORD_ASSET(0x803534C8u), 64, 101};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x80);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, CONNECTOR_COLOR);
    aero_gfx_draw_columns(&list, &k_connectors, 32, 64, 104);
    aero_close_tile(ctx, frame, &list);
}

static void set_blink_color(AeroDisplayList* list) {
    uint8_t* rdram = list->rdram;
    aero_gfx(list, 0xFA000000u, aero_rgba(MEM_BU(0, RECORDS_BLINK_COLOR), MEM_BU(1, RECORDS_BLINK_COLOR),
                                          MEM_BU(2, RECORDS_BLINK_COLOR), MEM_BU(3, RECORDS_BLINK_COLOR)));
}

static void draw_selector(AeroDisplayList* list, const AeroPicture* bracket, int blended, int is_focused, int top,
                          int bottom) {
    enum { LEFT = 26, MIDDLE = 278, RIGHT = 294, LAST_TEXEL = 15 << 5 };
    aero_gfx_begin_tinted(list, blended);
    if (is_focused) set_blink_color(list);
    else aero_gfx(list, 0xFA000000u, 0xFFFFFFFFu);
    aero_gfx_sample_texels(list);
    aero_gfx_draw_picture(list, bracket, (AeroRect){LEFT, top, MIDDLE, bottom});
    aero_gfx_texture_rectangle(list, MIDDLE, top, RIGHT, bottom, LAST_TEXEL << 16, MIRRORED_TEXEL_STEP);
}

void aero_draw_record_selectors(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_course_bracket = {TEXTURE_INTENSITY, 4, RECORD_ASSET(0x803526F8u), 16, 19};
    static const AeroPicture k_kind_bracket = {TEXTURE_INTENSITY_ALPHA, 8, RECORD_ASSET(0x803555B8u), 16, 35};
    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    draw_selector(&list, &k_course_bracket, 0, MEM_W(0, RECORDS_FOCUS) == FOCUS_COURSE, 61, 80);
    draw_selector(&list, &k_kind_bracket, 1, MEM_W(0, RECORDS_FOCUS) == FOCUS_KIND, 83, 118);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
}

static void add_to_half(uint8_t* rdram, gpr address, int32_t change) {
    MEM_H(0, address) = (int16_t)(MEM_H(0, address) + change);
}

static void draw_kind_part(AeroDisplayList* list, int left, int width) {
    aero_gfx_fill_area(list, (AeroRect){(int16_t)left, KIND_TOP, (int16_t)(left + width), KIND_BOTTOM});
}

void aero_draw_record_kind(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_best = {TEXTURE_INTENSITY_ALPHA, 8, RECORD_ASSET(0x80354170u), 64, 25};
    static const AeroPicture k_kinds[] = {
        {TEXTURE_INTENSITY_ALPHA, 8, RECORD_ASSET(0x803547B8u), 48, 25},
        {TEXTURE_INTENSITY_ALPHA, 8, RECORD_ASSET(0x80354C70u), 56, 25},
    };
    const int slide = MEM_B(0, RECORDS_SLIDE);
    if (aero_is_kind_slide(slide) && aero_is_slide_moving(rdram)) {
        add_to_half(rdram, ENTERING_KIND_X, slide * KIND_STEP);
        add_to_half(rdram, LEAVING_KIND_X, slide * KIND_STEP);
    }
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x168);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_scissor(&list, (AeroRect){125, 86, 245, 111});
    aero_store_list(list, frame.holder);
    list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, KIND_COLOR);

    const int is_sliding = aero_is_kind_slide(MEM_B(0, RECORDS_SLIDE));
    const gpr columns[] = {ENTERING_KIND_X, LEAVING_KIND_X};
    aero_gfx_load_picture(&list, &k_best);
    if (is_sliding) {
        for (int i = 0; i < 2; ++i) {
            draw_kind_part(&list, MEM_H(0, columns[i]), KIND_SLIDING_WIDTH);
        }
    } else {
        draw_kind_part(&list, KIND_REST_LEFT, k_best.width);
    }
    aero_gfx_pipe_sync(&list);

    const int kind = MEM_BU(0, RECORDS_KIND) != 0 ? KIND_TIME : KIND_LAP;
    for (int i = 0; i < (is_sliding ? 2 : 1); ++i) {
        const AeroPicture* suffix = &k_kinds[i == 0 ? kind : !kind];
        const int left = is_sliding ? MEM_H(0, columns[i]) : KIND_REST_LEFT;
        aero_gfx_load_picture(&list, suffix);
        draw_kind_part(&list, left + KIND_SUFFIX_OFFSET, suffix->width);
    }
    aero_gfx_pipe_sync(&list);
    aero_gfx_full_scissor(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

static void place_course_name(uint8_t* rdram, gpr record, int course, int16_t left) {
    static const struct { uint32_t pixels, palette; } k_names[COURSE_COUNT] = {
        {0x01004E68u, 0x010051D0u}, {0x01005588u, 0x010058F0u}, {0x01005918u, 0x01005C80u},
        {0x010051F8u, 0x01005560u}, {0x01005CA8u, 0x01006010u}, {0x01006038u, 0x010063A0u},
    };
    const AeroSprite sprite = {
        COURSE_NAME_WIDTH, COURSE_NAME_HEIGHT, COURSE_NAME_WIDTH, COURSE_NAME_HEIGHT, left, COURSE_NAME_TOP,
        {k_names[course].pixels, k_names[course].pixels}, {k_names[course].palette, k_names[course].palette}};
    aero_store_sprite(rdram, record, &sprite);
}

static void draw_sliding_name(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr record) {
    ctx->r5 = record;
    aero_draw_menu_part(rdram, ctx, aero_draw_sliding_name, holder);
}

void aero_draw_record_course_name(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, LEAVING_NAME = 0x2C, ENTERING_NAME = 0x40 };
    int slide = MEM_B(0, RECORDS_SLIDE);
    if (aero_is_course_slide(slide) && aero_is_slide_moving(rdram)) {
        add_to_half(rdram, ENTERING_NAME_X, slide * COURSE_NAME_STEP);
        add_to_half(rdram, LEAVING_NAME_X, slide * COURSE_NAME_STEP);
    }
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    const gpr entering = ADD32(ctx->r29, ENTERING_NAME);
    const gpr leaving = ADD32(ctx->r29, LEAVING_NAME);
    aero_guest_emit(rdram, frame.holder, 0xED09C108u, 0x0045C12Cu);

    const int course = MEM_BU(0, RECORDS_COURSE);
    slide = MEM_B(0, RECORDS_SLIDE);
    if (course < COURSE_COUNT) {
        const int is_moved = course == COURSE_CHINATOWN ? slide != SLIDE_NONE : aero_is_course_slide(slide);
        place_course_name(rdram, entering, course, is_moved ? MEM_H(0, ENTERING_NAME_X) : COURSE_NAME_REST_X);
        if (aero_is_course_slide(slide)) {
            place_course_name(rdram, leaving, aero_neighbor_course(rdram, course, slide), MEM_H(0, LEAVING_NAME_X));
        }
    }
    draw_sliding_name(rdram, ctx, frame.holder, entering);
    if (aero_is_course_slide(MEM_B(0, RECORDS_SLIDE))) draw_sliding_name(rdram, ctx, frame.holder, leaving);

    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_full_scissor(&list);
    aero_close_tile(ctx, frame, &list);
}

static int32_t screen_corner(int32_t position) {
    return aero_japan ? position * 4 : (int16_t)(position * 4);
}

static uint32_t clipped_corner(int32_t position) {
    const int32_t corner = screen_corner(position);
    return corner > 0 ? (uint32_t)corner & 0xFFF : 0;
}

static uint32_t clipped_texels(int32_t position) {
    const int32_t corner = screen_corner(position);
    const int32_t offset = (int32_t)((uint32_t)corner << 10) >> 7;
    return corner < 0 && offset < 0 ? (uint32_t)-offset : 0;
}

void aero_draw_sliding_name(uint8_t* rdram, recomp_context* ctx) {
    const gpr record = ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x80);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_CUTOUT_TILE, frame.holder, record);
    aero_gfx_palette(&list, (uint32_t)MEM_W(SPRITE_PALETTE, record));
    const int32_t width = MEM_HU(SPRITE_TILE_WIDTH, record);
    const int32_t height = MEM_HU(SPRITE_TILE_HEIGHT, record);
    const AeroTexture texture = {TEXTURE_PALETTE, 4, (uint32_t)MEM_W(SPRITE_PIXELS, record), TEXTURE_CLAMPED,
                                 MEM_HU(SPRITE_WIDTH, record), 0, 0, width - 1, height - 1};
    aero_gfx_texture(&list, &texture);

    const int32_t x = MEM_H(SPRITE_X, record);
    const int32_t y = MEM_H(SPRITE_Y, record);
    const uint32_t texel_x = clipped_texels(x);
    const uint32_t texel_y = y < 0 ? clipped_texels(y) : 0;
    aero_gfx(&list, 0xE4000000u | clipped_corner(x + width) << 12 |
                        clipped_corner(y + height),
             clipped_corner(x) << 12 | clipped_corner(y));
    aero_gfx(&list, 0xB4000000u, texel_x << 16 | (texel_y & 0xFFFF));
    aero_gfx(&list, 0xB3000000u, ONE_TEXEL_STEP);
    aero_close_tile(ctx, frame, &list);
}

void aero_draw_record_times_bar(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_bar = {TEXTURE_INTENSITY, 8, RECORD_ASSET(0x80352798u), 160, 13};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x88);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_SOLID_TILE, frame.holder, TIMES_BAR_COLOR);
    aero_gfx_draw_columns(&list, &k_bar, 80, 121, 98);
    aero_close_tile(ctx, frame, &list);
}

void aero_draw_record_ring(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_ring = {TEXTURE_INTENSITY_ALPHA, 8, RECORD_ASSET(0x803557F0u), 32, 31};
    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    aero_gfx_begin_tinted(&list, 1);
    if (MEM_W(0, RECORDS_FOCUS) != FOCUS_EXIT) set_blink_color(&list);
    aero_gfx_sample_texels(&list);
    aero_gfx_draw_picture(&list, &k_ring, (AeroRect){54, 91, 85, 122});
    aero_gfx_pipe_sync(&list);
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
}

static gpr plate_position(int place) {
    return ADD32(PLATE_POSITIONS, place * 4);
}

void aero_draw_record_craft_plates(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_plate = {TEXTURE_INTENSITY_ALPHA, 8, RECORD_ASSET(0x803551F0u), 40, 24};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x60);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, PLATE_COLOR);
    aero_gfx_load_picture(&list, &k_plate);
    for (int place = 0; place < RECORD_PLACES; ++place) {
        const int left = MEM_H(0, plate_position(place));
        const int top = MEM_H(2, plate_position(place));
        aero_gfx_texture_rectangle(&list, left + 3, top + 4, left + 42, top + 28, 0, ONE_TEXEL_STEP);
    }
    aero_close_tile(ctx, frame, &list);
}

static int count_revealed_crafts(uint8_t tick) {
    static const uint8_t k_reveal_ticks[RECORD_PLACES] = {9, 12, 15, 18, 21};
    int count = 0;
    while (count < RECORD_PLACES && tick >= k_reveal_ticks[count]) ++count;
    return count;
}

static int32_t double_to_integer(double value) {
    return aero_japan ? (int32_t)(int64_t)value : (int32_t)value;
}

static int32_t text_row(uint8_t* rdram, gpr rows, int place) {
    return aero_float_to_integer((aero_guest_load_f32(rdram, rows, place * 4) + 1.0f) * 16.0f);
}

static void draw_record_place(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr text, int place) {
    const gpr color = RECORDS_BLINK_COLOR;
    if (place == 0 && MEM_W(0, RECORDS_FOCUS) != FOCUS_EXIT) {
        aero_guest_call(rdram, ctx, SET_TEXT_COLOR, MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color),
                        MEM_BU(3, color));
    } else {
        aero_set_text_color(rdram, ctx, 0xFFFFFFFFu);
    }
    aero_menu_call(rdram, ctx, FORMAT_TEXT, text, PLACE_FORMAT, place + 1);
    const float column = aero_guest_load_f32(rdram, PLACE_TEXT_COLUMNS, place * 4);
    aero_draw_text_at(rdram, ctx, holder, aero_float_to_integer(column * 8.0f + 12.0f),
                      text_row(rdram, PLACE_TEXT_ROWS, place), text, PLACE_FONT);
}

void aero_draw_record_crafts(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x90, SPRITE = 0x70, TEXT = 0x84, REVEALED = 0x89 };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    const gpr locals = ctx->r29;
    const gpr sprite = ADD32(locals, SPRITE);
    if (MEM_B(0, RECORDS_SLIDE) != SLIDE_NONE) {
        MEM_B(REVEALED, locals) = (int8_t)count_revealed_crafts(MEM_BU(0, RECORDS_SLIDE_TICK));
    }
    for (int place = 0; place < RECORD_PLACES; ++place) {
        draw_record_place(rdram, ctx, frame.holder, ADD32(locals, TEXT), place);
        const gpr crafts = aero_course_record(MEM_BU(0, RECORDS_COURSE), MEM_BU(0, RECORDS_KIND), 0);
        const int craft = MEM_BU(RECORD_CRAFT + place, crafts);
        if (MEM_B(0, RECORDS_SLIDE) != SLIDE_NONE && place >= MEM_BU(REVEALED, locals)) continue;
        MEM_H(SPRITE_WIDTH, sprite) = STORED_CRAFT_WIDTH;
        MEM_H(SPRITE_HEIGHT, sprite) = SHOWN_CRAFT_HEIGHT;
        MEM_H(SPRITE_TILE_WIDTH, sprite) = SHOWN_CRAFT_WIDTH;
        MEM_H(SPRITE_TILE_HEIGHT, sprite) = SHOWN_CRAFT_HEIGHT;
        MEM_H(SPRITE_X, sprite) = MEM_H(0, plate_position(place));
        MEM_H(SPRITE_Y, sprite) = MEM_H(2, plate_position(place));
        MEM_W(SPRITE_PIXELS, sprite) = MEM_W(craft * 4, CRAFT_PIXELS);
        MEM_W(SPRITE_PALETTE, sprite) = MEM_W(craft * 4, CRAFT_PALETTES);
        ctx->r5 = sprite;
        aero_draw_menu_part(rdram, ctx, aero_draw_palette_picture, frame.holder);
    }
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_close_tile(ctx, frame, &list);
}

enum {
    TIMES_FRAME = 0xC8,
    TIMES_MILLISECONDS = 0x88,
    TIMES_SECONDS = 0x8C,
    TIMES_MINUTES = 0x90,
    TIMES_LEAVING_TIME = 0x94,
    TIMES_ENTERING_TIME = 0x98,
    TIMES_TEXT = 0x9C,
    TIMES_LEAVING_NAME = 0xB8,
    TIMES_ENTERING_NAME = 0xBC,
};

typedef struct { int32_t time_offset, name_offset; gpr column, format; } RecordColumn;

static void load_record(uint8_t* rdram, recomp_context* ctx, gpr locals, const RecordColumn* column, int course,
                        int kind, int place) {
    const gpr record = aero_course_record(course, kind, place);
    MEM_W(column->time_offset, locals) = MEM_W(0, record);
    aero_menu_call(rdram, ctx, COPY_STRING, ADD32(locals, column->name_offset), ADD32(record, RECORD_NAME), ctx->r6);
}

static void format_record_time(uint8_t* rdram, recomp_context* ctx, gpr locals, const RecordColumn* column) {
    aero_guest_call(rdram, ctx, SPLIT_RACE_TIME, ADD32(locals, TIMES_MINUTES), ADD32(locals, TIMES_SECONDS),
                    ADD32(locals, TIMES_MILLISECONDS), MEM_W(column->time_offset, locals));
    MEM_W(0x10, locals) = MEM_W(TIMES_MILLISECONDS, locals);
    aero_guest_call(rdram, ctx, FORMAT_TEXT, ADD32(locals, TIMES_TEXT), column->format, MEM_W(TIMES_MINUTES, locals),
                    MEM_W(TIMES_SECONDS, locals));
}

static void draw_sliding_record(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals,
                                const RecordColumn* column, int place) {
    format_record_time(rdram, ctx, locals, column);
    const float time_column = aero_guest_load_f32(rdram, column->column, 0);
    aero_draw_text_at(rdram, ctx, holder, aero_float_to_integer(time_column * 8.0f + 12.0f),
                      text_row(rdram, TIME_TEXT_ROWS, place), ADD32(locals, TIMES_TEXT), TIME_FONT);
    const double name_column = (double)aero_guest_load_f32(rdram, column->column, 0) + 12.875;
    aero_draw_text_at(rdram, ctx, holder, double_to_integer(name_column * 8.0 + 12.0),
                      text_row(rdram, TIME_TEXT_ROWS, place), ADD32(locals, column->name_offset), TIME_FONT);
}

static void slide_times(uint8_t* rdram, gpr column, int slide) {
    const double step = slide > 0 ? 1.0 : -1.0;
    aero_guest_store_f32(rdram, column, 0, (float)((double)aero_guest_load_f32(rdram, column, 0) + step));
}

void aero_draw_course_record_times(uint8_t* rdram, recomp_context* ctx) {
    const RecordColumn entering = {TIMES_ENTERING_TIME, TIMES_ENTERING_NAME, ENTERING_TIMES_COLUMN,
                                   ENTERING_TIME_FORMAT};
    const RecordColumn leaving = {TIMES_LEAVING_TIME, TIMES_LEAVING_NAME, LEAVING_TIMES_COLUMN, LEAVING_TIME_FORMAT};
    const RecordColumn resting = {TIMES_ENTERING_TIME, TIMES_ENTERING_NAME, 0, RESTING_TIME_FORMAT};
    const int initial_slide = MEM_B(0, RECORDS_SLIDE);
    if (initial_slide != SLIDE_NONE && aero_is_slide_moving(rdram)) {
        slide_times(rdram, ENTERING_TIMES_COLUMN, initial_slide);
        slide_times(rdram, LEAVING_TIMES_COLUMN, initial_slide);
    }
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, TIMES_FRAME);
    const gpr locals = ctx->r29;
    aero_guest_emit(rdram, frame.holder, 0xED1F01E4u, 0x004702C0u);
    for (int place = 0; place < RECORD_PLACES; ++place) {
        const int slide = MEM_B(0, RECORDS_SLIDE);
        const int32_t focus = MEM_W(0, RECORDS_FOCUS);
        const int course = MEM_BU(0, RECORDS_COURSE);
        const int kind = MEM_BU(0, RECORDS_KIND) != 0 ? KIND_TIME : KIND_LAP;
        if (slide == SLIDE_NONE) {
            load_record(rdram, ctx, locals, &resting, course, kind, place);
            format_record_time(rdram, ctx, locals, &resting);
            aero_draw_text_at(rdram, ctx, frame.holder, TIME_REST_X, text_row(rdram, TIME_TEXT_ROWS, place),
                              ADD32(locals, TIMES_TEXT), TIME_FONT);
            aero_draw_text_at(rdram, ctx, frame.holder, NAME_REST_X, text_row(rdram, TIME_TEXT_ROWS, place),
                              ADD32(locals, TIMES_ENTERING_NAME), TIME_FONT);
            continue;
        }
        if (focus == FOCUS_COURSE && course < COURSE_COUNT) {
            const int neighbor = aero_neighbor_course(rdram, course, slide > 0 ? 1 : -1);
            load_record(rdram, ctx, locals, &entering, course, kind, place);
            load_record(rdram, ctx, locals, &leaving, neighbor, kind, place);
        } else if (focus == FOCUS_KIND) {
            load_record(rdram, ctx, locals, &entering, course, kind, place);
            load_record(rdram, ctx, locals, &leaving, MEM_BU(0, RECORDS_COURSE), !kind, place);
        }
        draw_sliding_record(rdram, ctx, frame.holder, locals, &entering, place);
        draw_sliding_record(rdram, ctx, frame.holder, locals, &leaving, place);
    }
    aero_guest_emit(rdram, frame.holder, 0xED000020u, 0x004FC39Cu);
    aero_close_list(rdram, ctx, frame);
}
