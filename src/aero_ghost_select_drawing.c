#include "aero_ghost_select.h"

#define ARROW_PHASE          AERO_GUEST(0x8008ED7Cu, 0x8008CCDCu)
#define ARROW_COLOR          AERO_GUEST(0x8008ED80u, 0x8008CCE0u)
#define SHADE_COLOR          AERO_GUEST(0x8008ED84u, 0x8008CCE4u)
#define CRAFT_GLOW_PHASE     AERO_GUEST(0x8008ED88u, 0x8008CCE8u)
#define CRAFT_POSITION       AERO_GUEST(0x8008ED8Cu, 0x8008CCECu)
#define CRAFT_ROTATION       AERO_GUEST(0x8008ED98u, 0x8008CCF8u)
#define SHADE_RECT           AERO_GUEST(0x8019E338u, 0x8019B338u)
#define CRAFT_GLOW           AERO_GUEST(0x8019E340u, 0x8019B340u)
#define GHOST_TIME_FORMAT    AERO_GUEST(0x80097504u, 0x80094D74u)
#define GHOST_TIME_FONT      AERO_GUEST(0x8008C31Cu, 0x8008BEBCu)

#define SPLIT_RACE_TIME      AERO_ADDR(0x80016238u, 0x80016BCCu)

enum {
    COLOR_RED = 0,
    COLOR_GREEN = 1,
    CRAFT_GLOW_PERIOD = 90,
    GHOST_CRAFT_EFFECT = 2,
};

static AeroListFrame open_tinted_tile(uint8_t* rdram, recomp_context* ctx, uint32_t begin, AeroDisplayList* list) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    *list = aero_begin_tile(rdram, ctx, begin, frame.holder, GHOST_WHITE_COLOR);
    return frame;
}

static void close_tile(uint8_t* rdram, recomp_context* ctx, AeroListFrame frame, AeroDisplayList* list) {
    aero_gfx_pipe_sync(list);
    aero_store_list(*list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

typedef struct { AeroPicture image; AeroRect rect; } PlacedImage;

static void draw_solid_images(uint8_t* rdram, recomp_context* ctx, const PlacedImage* images, int count) {
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, BEGIN_SOLID_TILE, &list);
    for (int i = 0; i < count; ++i) {
        if (i > 0) aero_gfx_pipe_sync(&list);
        aero_gfx_draw_picture(&list, &images[i].image, images[i].rect);
    }
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_title(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_title = {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x803320C8u), 112, 129};
    static const AeroPicture k_panel = {TEXTURE_INTENSITY, 8, {0x803B8920u, 0x803B06C0u}, 96, 42};
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, BEGIN_SOLID_TILE, &list);
    aero_gfx_draw_image_rows(&list, &k_title, 43, 184, 51, 296);
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    list = aero_begin_tile(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, ctx->r5);
    aero_gfx_draw_picture(&list, &k_panel, (AeroRect){141, 81, 237, 123});
    aero_gfx_fill_area(&list, (AeroRect){168, 103, 264, 179});
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_options(uint8_t* rdram, recomp_context* ctx) {
    static const PlacedImage k_options[] = {
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80336840u), 160, 13}, {29, 61, 181, 74}},
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80336C58u), 160, 13}, {29, 76, 181, 89}},
    };
    draw_solid_images(rdram, ctx, k_options, 2);
}

static void pulse_arrow_color(uint8_t* rdram) {
    const uint8_t phase = MEM_BU(0, ARROW_PHASE);
    if (phase >= BLINK_PERIOD) return;
    const int rising = phase < BLINK_HALF ? 1 : -1;
    aero_add_to_byte(rdram, ARROW_COLOR, COLOR_RED, 3 * rising);
    aero_add_to_byte(rdram, ARROW_COLOR, COLOR_GREEN, -11 * rising);
}

void aero_draw_ghost_option_arrow(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_arrow = {TEXTURE_INTENSITY_ALPHA, 8, SHARED_ASSET(0x80334590u), 16, 11};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    pulse_arrow_color(rdram);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, ARROW_COLOR);
    aero_gfx_load_image(&list, &k_arrow, TEXTURE_CLAMPED, (AeroRect){0, 0, k_arrow.width, k_arrow.height});
    const uint8_t choice = MEM_BU(0, GHOST_CHOICE);
    if (choice == NO_GHOST) aero_gfx_fill_area(&list, (AeroRect){36, 61, 52, 72});
    else if (choice == USE_GHOST || aero_is_ghost_source(choice)) {
        aero_gfx_fill_area(&list, (AeroRect){36, 76, 52, 87});
    }
    aero_step_counter(rdram, ARROW_PHASE, BLINK_PERIOD);
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_sources_frame(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_frame = {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80337070u), 160, 54};
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, BEGIN_SOLID_TILE, &list);
    aero_gfx_draw_columns(&list, &k_frame, 80, 30, 92);
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_button_help(uint8_t* rdram, recomp_context* ctx) {
    static const PlacedImage k_help[] = {
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80338158u), 144, 9}, {30, 184, 174, 193}},
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x803383E8u), 32, 16}, {177, 179, 209, 195}},
    };
    draw_solid_images(rdram, ctx, k_help, 2);
}

void aero_draw_ghost_sources(uint8_t* rdram, recomp_context* ctx) {
    static const PlacedImage k_sources[] = {
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80331BE0u), 48, 52}, {31, 93, 77, 145}},
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x803316F8u), 48, 52}, {77, 93, 123, 145}},
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80331210u), 48, 52}, {123, 93, 168, 145}},
    };
    draw_solid_images(rdram, ctx, k_sources, 3);
}

typedef enum { STAFF_COLUMN, SAVED_COLUMN, PAK_COLUMN, SOURCE_COLUMNS } SourceColumn;

static int is_source_found(uint8_t* rdram, SourceColumn column) {
    if (column == STAFF_COLUMN) return MEM_BU(0, STAFF_GHOST_FOUND) != 0;
    if (column == SAVED_COLUMN) return MEM_BU(0, SAVED_GHOST_FOUND) != 0;
    return MEM_BU(0, PAK_GHOST_COUNT) != 0;
}

void aero_draw_missing_ghosts(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_missing = {TEXTURE_INTENSITY_ALPHA, 8, SHARED_ASSET(0x80335ED8u), 48, 50};
    static const struct { int left, right; } k_columns[SOURCE_COLUMNS] = {{32, 75}, {78, 121}, {124, 167}};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    const int is_staff_missing = !is_source_found(rdram, STAFF_COLUMN);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    for (int column = 0; column < SOURCE_COLUMNS; ++column) {
        if (is_source_found(rdram, (SourceColumn)column)) continue;
        if (column == STAFF_COLUMN || !is_staff_missing) {
            aero_store_list(list, frame.holder);
            list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, GHOST_WHITE_COLOR);
        }
        aero_gfx_draw_image_rows(&list, &k_missing, 25, k_columns[column].left, 94, k_columns[column].right);
    }
    close_tile(rdram, ctx, frame, &list);
}

static void shade_rect(uint8_t* rdram, recomp_context* ctx, gpr holder, AeroRect rect) {
    aero_store_rect(rdram, SHADE_RECT, rect);
    aero_menu_call(rdram, ctx, FILL_RECT, holder, SHADE_COLOR, SHADE_RECT);
}

static void shade_found_sources(uint8_t* rdram, recomp_context* ctx, gpr holder, SourceColumn selected) {
    static const AeroRect k_columns[SOURCE_COLUMNS] = {{31, 93, 77, 145}, {77, 93, 123, 145}, {123, 93, 168, 145}};
    for (int column = 0; column < SOURCE_COLUMNS; ++column) {
        if (column != (int)selected && is_source_found(rdram, (SourceColumn)column)) {
            shade_rect(rdram, ctx, holder, k_columns[column]);
        }
    }
}

void aero_shade_unselected_ghosts(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    static const AeroRect k_no_ghost_option = {29, 61, 181, 74};
    static const AeroRect k_use_ghost_option = {29, 76, 181, 89};
    const uint8_t choice = MEM_BU(0, GHOST_CHOICE);
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    if (choice == NO_GHOST || choice == USE_GHOST) {
        shade_rect(rdram, ctx, frame.holder, choice == NO_GHOST ? k_use_ghost_option : k_no_ghost_option);
        shade_found_sources(rdram, ctx, frame.holder, SOURCE_COLUMNS);
    } else if (aero_is_ghost_source(choice)) {
        const SourceColumn selected = choice == STAFF_GHOST ? STAFF_COLUMN
                                    : choice == SAVED_GHOST ? SAVED_COLUMN
                                                            : PAK_COLUMN;
        shade_rect(rdram, ctx, frame.holder, k_no_ghost_option);
        if (MEM_BU(0, GHOST_CONFIRMING) == 0) shade_found_sources(rdram, ctx, frame.holder, selected);
    }
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_pak_ghost_list(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_list = {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x803340A8u), 96, 26};
    static const PlacedImage k_highlights[PAK_SLOTS] = {
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80333D08u), 48, 19}, {51, 153, 99, 172}},
        {{TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80333ED8u), 48, 19}, {99, 153, 147, 172}},
    };
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, BEGIN_SOLID_TILE, &list);
    aero_gfx_draw_picture(&list, &k_list, (AeroRect){51, 147, 147, 173});
    const uint8_t choice = MEM_BU(0, PAK_CHOICE);
    if (choice == FIRST_PAK_GHOST || choice == SECOND_PAK_GHOST) {
        const PlacedImage* highlight = &k_highlights[choice - FIRST_PAK_GHOST];
        aero_gfx_draw_picture(&list, &highlight->image, highlight->rect);
    }
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_confirmation(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_panel = {TEXTURE_INTENSITY_ALPHA, 8, SHARED_ASSET(0x80330808u), 80, 32};
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, BEGIN_BLENDED_TILE, &list);
    aero_gfx_draw_image_rows(&list, &k_panel, 16, 46, 145, 296);
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_tinted_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr record = ctx->r5;
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, BEGIN_BLENDED_TILE, &list);
    const uint16_t width = MEM_HU(SPRITE_WIDTH, record);
    const uint16_t height = MEM_HU(SPRITE_HEIGHT, record);
    const AeroTexture texture = {TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)MEM_W(SPRITE_PIXELS, record), TEXTURE_CLAMPED,
                                 width, 0, 0, width - 1, height - 1};
    aero_gfx_texture(&list, &texture);
    const int16_t left = MEM_H(SPRITE_X, record);
    const int16_t top = MEM_H(SPRITE_Y, record);
    aero_gfx_texture_rectangle(&list, left, top, left + MEM_HU(SPRITE_TILE_WIDTH, record),
                               top + MEM_HU(SPRITE_TILE_HEIGHT, record), 0, ONE_TEXEL_STEP);
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_details(uint8_t* rdram, recomp_context* ctx) {
    enum { LOCALS = 0x30, MILLISECONDS = 0x24, SECONDS = 0x28, MINUTES = 0x2C, TEXT = 0x30 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, LOCALS);
    const gpr locals = ctx->r29;
    aero_menu_call(rdram, ctx, DRAW_CRAFT_PICTURE, frame.holder, COURSE_SPRITE, ctx->r6);
    aero_menu_call(rdram, ctx, DRAW_CRAFT_PICTURE, frame.holder, CRAFT_SPRITE, ctx->r6);
    aero_set_menu_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    const uint8_t choice = MEM_BU(0, GHOST_CHOICE);
    const int32_t time = choice == PAK_GHOST
                             ? MEM_W(PAK_SLOT_TIME, ADD32(PAK_GHOST_HEADER, MEM_BU(0, PAK_SLOT) * 4))
                             : MEM_W(ENTRY_TIME, aero_ghost_entry(choice));
    aero_guest_call(rdram, ctx, SPLIT_RACE_TIME, ADD32(locals, MINUTES), ADD32(locals, SECONDS),
                    ADD32(locals, MILLISECONDS), time);
    MEM_W(0x10, locals) = MEM_W(MILLISECONDS, locals);
    aero_guest_call(rdram, ctx, FORMAT_TEXT, ADD32(locals, TEXT), GHOST_TIME_FORMAT, MEM_W(MINUTES, locals),
                    MEM_W(SECONDS, locals));
    aero_draw_text_at(rdram, ctx, frame.holder, 44, 133, ADD32(locals, TEXT), GHOST_TIME_FONT);
    aero_close_list(rdram, ctx, frame);
}

static void pulse_craft_glow(uint8_t* rdram) {
    const double turn = 6.283185307179586;
    const float angle = (float)((double)MEM_BU(0, CRAFT_GLOW_PHASE) * turn / 90.0);
    MEM_B(0, CRAFT_GLOW) = (int8_t)aero_float_to_u32(aero_sine(angle) * 100.0f + 128.0f);
    aero_step_counter(rdram, CRAFT_GLOW_PHASE, CRAFT_GLOW_PERIOD);
}

void aero_draw_ghost_craft(uint8_t* rdram, recomp_context* ctx) {
    static const AeroModelView k_view = {
        {0x8008ED50u, 0x8008CCB0u}, 0xED1D00C8u, 0x004F434Cu, 4.0f / 3.0f, {50.0f, 45.0f, -65.0f}};
    pulse_craft_glow(rdram);
    const AeroSceneFrame frame = aero_open_scene(rdram, ctx, 0x38);
    aero_begin_model_view(rdram, ctx, &frame, &k_view);
    AeroCraftModel model = {.effect = GHOST_CRAFT_EFFECT, .position = CRAFT_POSITION, .rotation = CRAFT_ROTATION};
    const uint8_t choice = MEM_BU(0, GHOST_CHOICE);
    if (choice == PAK_GHOST) {
        const gpr slot = ADD32(PAK_GHOST_HEADER, MEM_BU(0, PAK_SLOT));
        model.craft = MEM_B(PAK_SLOT_CRAFT, slot);
        model.paint = MEM_B(PAK_SLOT_PAINT, slot);
    } else {
        const gpr entry = aero_ghost_entry(choice);
        model.craft = MEM_BU(ENTRY_CRAFT, entry);
        model.paint = MEM_BU(ENTRY_PAINT, entry);
    }
    model.brightness = MEM_BU(0, CRAFT_GLOW);
    aero_draw_craft_model(rdram, ctx, &frame, &model);
    aero_guest_emit(rdram, frame.holders[SCENE_DISPLAY], FULL_SCISSOR_FIRST, FULL_SCISSOR_SECOND);
    aero_close_scene(rdram, ctx, &frame);
}
