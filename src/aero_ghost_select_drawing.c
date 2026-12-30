#include "aero_ghost_select.h"

enum {
    CRAFT_GLOW_PERIOD = 90,
};

static AeroListFrame open_tinted_tile(uint8_t* rdram, recomp_context* ctx, uint32_t begin, AeroDisplayList* list) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    *list = aero_begin_tile(rdram, ctx, begin, frame.holder, GHOST_SLOT_COLOR);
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
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), &list);
    for (int i = 0; i < count; ++i) {
        if (i > 0) aero_gfx_pipe_sync(&list);
        aero_gfx_draw_picture(&list, &images[i].image, images[i].rect);
    }
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_title(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_title = {TEXTURE_INTENSITY, 4, IMAGE_GHOST_MACHINE_HEADING, 112, 129};
    static const AeroPicture k_panel = {TEXTURE_INTENSITY, 8, IMAGE_FADING_SHADE, 96, 42};
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), &list);
    aero_gfx_draw_image_rows(&list, &k_title, 43, 184, 51, 296);
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    list = aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, ctx->r5);
    aero_gfx_draw_picture(&list, &k_panel, (AeroRect){141, 81, 237, 123});
    aero_gfx_fill_area(&list, (AeroRect){168, 103, 264, 179});
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_options(uint8_t* rdram, recomp_context* ctx) {
    static const PlacedImage k_options[] = {
        {{TEXTURE_INTENSITY, 4, IMAGE_GHOST_SYSTEM_OFF, 160, 13}, {29, 61, 181, 74}},
        {{TEXTURE_INTENSITY, 4, IMAGE_GHOST_SYSTEM_ON, 160, 13}, {29, 76, 181, 89}},
    };
    draw_solid_images(rdram, ctx, k_options, 2);
}

static void pulse_arrow_color(uint8_t* rdram) {
    const uint8_t phase = GLOBAL_BU(ARROW_PHASE);
    if (phase >= BLINK_PERIOD) return;
    const int rising = phase < BLINK_HALF ? 1 : -1;
    aero_add_to_byte(rdram, ARROW_COLOR, MENU_COLOR_RED, 3 * rising);
    aero_add_to_byte(rdram, ARROW_COLOR, MENU_COLOR_GREEN, -11 * rising);
}

void aero_draw_ghost_option_arrow(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_arrow = {TEXTURE_INTENSITY_ALPHA, 8, IMAGE_CHOICE_ARROW, 16, 11};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    pulse_arrow_color(rdram);
    AeroDisplayList list =
        aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, ARROW_COLOR);
    aero_gfx_load_image(&list, &k_arrow, TEXTURE_CLAMPED, (AeroRect){0, 0, k_arrow.width, k_arrow.height});
    const uint8_t choice = GLOBAL_BU(GHOST_CHOICE);
    if (choice == NO_GHOST) aero_gfx_fill_area(&list, (AeroRect){36, 61, 52, 72});
    else if (choice == USE_GHOST || aero_is_ghost_source(choice)) {
        aero_gfx_fill_area(&list, (AeroRect){36, 76, 52, 87});
    }
    aero_step_counter(rdram, ARROW_PHASE, BLINK_PERIOD);
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_sources_frame(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_frame = {TEXTURE_INTENSITY, 4, IMAGE_GHOST_SOURCES_FRAME, 160, 54};
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), &list);
    aero_gfx_draw_columns(&list, &k_frame, 80, 30, 92);
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_footer_note(uint8_t* rdram, recomp_context* ctx) {
    static const PlacedImage k_help[] = {
        {{TEXTURE_INTENSITY, 4, IMAGE_GHOST_SYSTEM_NOTE, 144, 9}, {30, 184, 174, 193}},
        {{TEXTURE_INTENSITY, 4, IMAGE_GHOST_SYSTEM_EMBLEM, 32, 16}, {177, 179, 209, 195}},
    };
    draw_solid_images(rdram, ctx, k_help, 2);
}

void aero_draw_ghost_sources(uint8_t* rdram, recomp_context* ctx) {
    static const PlacedImage k_sources[] = {
        {{TEXTURE_INTENSITY, 4, IMAGE_ROM_DATA, 48, 52}, {31, 93, 77, 145}},
        {{TEXTURE_INTENSITY, 4, IMAGE_RAM_DATA, 48, 52}, {77, 93, 123, 145}},
        {{TEXTURE_INTENSITY, 4, IMAGE_PAK_DATA, 48, 52}, {123, 93, 168, 145}},
    };
    draw_solid_images(rdram, ctx, k_sources, 3);
}

typedef enum { STAFF_COLUMN, SAVED_COLUMN, PAK_COLUMN, SOURCE_COLUMNS } SourceColumn;

static int is_source_found(uint8_t* rdram, SourceColumn column) {
    if (column == STAFF_COLUMN) return GLOBAL_BU(STAFF_GHOST_FOUND) != 0;
    if (column == SAVED_COLUMN) return GLOBAL_BU(SAVED_GHOST_FOUND) != 0;
    return GLOBAL_BU(PAK_GHOST_COUNT) != 0;
}

void aero_draw_missing_ghosts(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_missing = {TEXTURE_INTENSITY_ALPHA, 8, IMAGE_NO_DATA, 48, 50};
    static const struct { int left, right; } k_columns[SOURCE_COLUMNS] = {{32, 75}, {78, 121}, {124, 167}};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    const int is_staff_missing = !is_source_found(rdram, STAFF_COLUMN);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    for (int column = 0; column < SOURCE_COLUMNS; ++column) {
        if (is_source_found(rdram, (SourceColumn)column)) continue;
        if (column == STAFF_COLUMN || !is_staff_missing) {
            aero_store_list(list, frame.holder);
            list = aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder,
                                   GHOST_SLOT_COLOR);
        }
        aero_gfx_draw_image_rows(&list, &k_missing, 25, k_columns[column].left, 94, k_columns[column].right);
    }
    close_tile(rdram, ctx, frame, &list);
}

static void shade_rect(uint8_t* rdram, recomp_context* ctx, gpr holder, AeroRect rect) {
    aero_store_rect(rdram, GHOST_SELECT_DRAWING_SHADE_RECT, rect);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, GHOST_SELECT_DRAWING_SHADE_COLOR,
                   GHOST_SELECT_DRAWING_SHADE_RECT);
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
    const uint8_t choice = GLOBAL_BU(GHOST_CHOICE);
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    if (choice == NO_GHOST || choice == USE_GHOST) {
        shade_rect(rdram, ctx, frame.holder, choice == NO_GHOST ? k_use_ghost_option : k_no_ghost_option);
        shade_found_sources(rdram, ctx, frame.holder, SOURCE_COLUMNS);
    } else if (aero_is_ghost_source(choice)) {
        const SourceColumn selected = choice == STAFF_GHOST ? STAFF_COLUMN
                                    : choice == SAVED_GHOST ? SAVED_COLUMN
                                                            : PAK_COLUMN;
        shade_rect(rdram, ctx, frame.holder, k_no_ghost_option);
        if (GLOBAL_BU(GHOST_CONFIRMING) == 0) shade_found_sources(rdram, ctx, frame.holder, selected);
    }
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_pak_ghost_list(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_list = {TEXTURE_INTENSITY, 4, IMAGE_PAK_DATA_CHOICES, 96, 26};
    static const PlacedImage k_highlights[PAK_SLOTS] = {
        {{TEXTURE_INTENSITY, 4, IMAGE_DATA_1_LIT, 48, 19}, {51, 153, 99, 172}},
        {{TEXTURE_INTENSITY, 4, IMAGE_DATA_2_LIT, 48, 19}, {99, 153, 147, 172}},
    };
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), &list);
    aero_gfx_draw_picture(&list, &k_list, (AeroRect){51, 147, 147, 173});
    const uint8_t choice = GLOBAL_BU(PAK_CHOICE);
    if (choice == FIRST_PAK_GHOST || choice == SECOND_PAK_GHOST) {
        const PlacedImage* highlight = &k_highlights[choice - FIRST_PAK_GHOST];
        aero_gfx_draw_picture(&list, &highlight->image, highlight->rect);
    }
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_ghost_confirmation(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_panel = {TEXTURE_INTENSITY_ALPHA, 8, IMAGE_GHOST_COURSE_AND_MACHINE, 80, 32};
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), &list);
    aero_gfx_draw_image_rows(&list, &k_panel, 16, 46, 145, 296);
    close_tile(rdram, ctx, frame, &list);
}

void aero_draw_tinted_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr record = ctx->r5;
    AeroDisplayList list;
    const AeroListFrame frame = open_tinted_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), &list);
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
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_palette_picture), frame.holder, COURSE_SPRITE, ctx->r6);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_palette_picture), frame.holder, CRAFT_SPRITE, ctx->r6);
    aero_set_menu_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    const uint8_t choice = GLOBAL_BU(GHOST_CHOICE);
    const int32_t time = choice == PAK_GHOST
                             ? MEM_W(HEADER_TIME, ADD32(PAK_GHOST_HEADER, GLOBAL_BU(PAK_SLOT) * HEADER_TIME_SIZE))
                             : MEM_W(ENTRY_TIME, aero_ghost_entry(choice));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_split_race_time), ADD32(locals, MINUTES), ADD32(locals, SECONDS),
                    ADD32(locals, MILLISECONDS), time);
    MEM_W(STACK_ARGUMENT(4), locals) = MEM_W(MILLISECONDS, locals);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), ADD32(locals, TEXT), GHOST_TIME_FORMAT,
                    MEM_W(MINUTES, locals), MEM_W(SECONDS, locals));
    aero_draw_text_at(rdram, ctx, frame.holder, 44, 133, ADD32(locals, TEXT), FONT_MESSAGE);
    aero_close_list(rdram, ctx, frame);
}

static void pulse_craft_glow(uint8_t* rdram) {
    const double turn = 6.283185307179586;
    const float angle = (float)((double)GLOBAL_BU(CRAFT_GLOW_PHASE) * turn / 90.0);
    GLOBAL_B(CRAFT_GLOW) = (int8_t)aero_float_to_u32(aero_sine(angle) * 100.0f + 128.0f);
    aero_step_counter(rdram, CRAFT_GLOW_PHASE, CRAFT_GLOW_PERIOD);
}

void aero_draw_ghost_craft(uint8_t* rdram, recomp_context* ctx) {
    static const AeroModelView k_view = {
        SLOT_VIEWPORT_PAIR, GFX_SET_SCISSOR | SCISSOR_CORNER(116, 50), SCISSOR_CORNER(317, 211), 4.0f / 3.0f,
        {50.0f, 45.0f, -65.0f}};
    pulse_craft_glow(rdram);
    const AeroSceneFrame frame = aero_open_scene(rdram, ctx, 0x38);
    aero_begin_model_view(rdram, ctx, &frame, &k_view);
    AeroCraftModel model = {
        .flags = DRAW_MODEL_FLAG_TRANSLUCENT, .position = CRAFT_POSITION, .rotation = GHOST_SELECT_CRAFT_ROTATION};
    const uint8_t choice = GLOBAL_BU(GHOST_CHOICE);
    if (choice == PAK_GHOST) {
        const gpr slot = ADD32(PAK_GHOST_HEADER, GLOBAL_BU(PAK_SLOT));
        model.craft = MEM_B(HEADER_CRAFT, slot);
        model.paint = MEM_B(HEADER_PAINT, slot);
    } else {
        const gpr entry = aero_ghost_entry(choice);
        model.craft = MEM_BU(ENTRY_CRAFT, entry);
        model.paint = MEM_BU(ENTRY_PAINT, entry);
    }
    model.alpha = GLOBAL_BU(CRAFT_GLOW);
    aero_draw_craft_model(rdram, ctx, &frame, &model);
    aero_guest_emit(rdram, frame.holders[SCENE_DISPLAY], FULL_SCISSOR_FIRST, FULL_SCISSOR_SECOND);
    aero_close_scene(rdram, ctx, &frame);
}
