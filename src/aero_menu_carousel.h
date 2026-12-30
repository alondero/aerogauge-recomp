#ifndef AERO_MENU_CAROUSEL_H
#define AERO_MENU_CAROUSEL_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"
#include "aero_race_options.h"

enum {
    STEP_PREVIOUS = 1,
    STEP_NEXT = -1,
    MENU_BUTTON_R = 0x0010,
    MENU_ACCEPT_BUTTONS = MENU_BUTTON_A | MENU_BUTTON_Z,

    BLINK_FRAMES = 14,
    BLINK_SHOWN_FRAMES = 7,

    CAROUSEL_SCROLL_FRAMES = 4,
    CAROUSEL_SCROLL_STEP = 11,
    ARROW_WIDTH = 32,
    ARROW_HEIGHT = 23,
    ARROW_EDGES = 2,
    ARROW_EDGE_SIZE = 4,
    ARROW_LEFT_EDGE = 0,
    ARROW_RIGHT_EDGE = ARROW_EDGE_SIZE,
};

typedef struct {
    AeroRegional selected, unlocked, columns, pixels, palettes, slots, scroll_tick;
    int count, center, size, top;
    AeroRect scroll_area;
} AeroCarousel;

typedef struct {
    AeroRegional left, right, scroll_tick;
    int left_x, right_x, top;
} AeroArrowPair;

void aero_cover_craft_select(uint8_t* rdram, recomp_context* ctx);

static inline int aero_is_inside(int item, int count, int step) {
    return step > 0 ? item < count : item >= 0;
}

static inline int aero_find_unlocked(uint8_t* rdram, gpr unlocked, int start, int count, int step) {
    int item = start;
    while (aero_is_inside(item, count, step) && MEM_BU(item, unlocked) != 1) item += step;
    return item;
}

static inline void aero_step_selection(uint8_t* rdram, gpr selected, gpr unlocked, int count, int direction) {
    const int step = -direction;
    int item = aero_find_unlocked(rdram, unlocked, (int8_t)(POINTEE_B(selected) + step), count, step);
    if (!aero_is_inside(item, count, step)) {
        item = aero_find_unlocked(rdram, unlocked, step > 0 ? 0 : count - 1, count, step);
    }
    if (aero_is_inside(item, count, step)) POINTEE_B(selected) = (int8_t)item;
}

static inline int aero_is_step(int direction) {
    return direction == STEP_PREVIOUS || direction == STEP_NEXT;
}

static inline int aero_next_paint(int paint) {
    enum { LAST_PAINT = 5 };
    return paint == LAST_PAINT ? 0 : (int8_t)(paint + 1);
}

static inline void aero_play_player_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound, int player) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_effect), sound, MENU_VOICE + player, 0);
}

static inline uint32_t aero_fade_screen(uint8_t* rdram, recomp_context* ctx, float seconds, int fade_in) {
    return (uint32_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_fade_color), MENU_FADE_COLOR,
                                     aero_float_to_word(seconds), fade_in);
}

static inline int aero_blink_shown(uint8_t* rdram, gpr tick) {
    return POINTEE_BU(tick) < BLINK_SHOWN_FRAMES;
}

static inline void aero_advance_tick(uint8_t* rdram, gpr tick, int frames) {
    const uint8_t next = (uint8_t)(POINTEE_BU(tick) + 1);
    POINTEE_B(tick) = next == frames ? 0 : (int8_t)next;
}

static inline void aero_repair_save_byte(uint8_t* rdram, gpr record, uint8_t keep, uint8_t value) {
    POINTEE_B(record) = (int8_t)((POINTEE_BU(record) & keep) | value);
}

static inline void aero_repair_save_half(uint8_t* rdram, gpr record, uint16_t keep, uint16_t value) {
    POINTEE_H(record) = (int16_t)((POINTEE_HU(record) & keep) | value);
}

static inline void aero_load_unlocked(uint8_t* rdram, gpr record, int shift, gpr unlocked, int count) {
    const int unlock_all = GLOBAL_BU(MENU_UNLOCK_ALL) != 0 || aero_unlocks_everything();
    for (int i = 0; i < count; ++i) {
        MEM_B(i, unlocked) = unlock_all ? 1 : (int8_t)((uint32_t)POINTEE_W(record) >> (shift + i) & 1);
    }
}

static inline void aero_draw_intensity_image(uint8_t* rdram, recomp_context* ctx, gpr target, AeroRegional pixels,
                                             int width, int height, uint32_t modes, AeroRect shown) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, (uint32_t)aero_regional(pixels), modes, width, 0, 0,
                                           width - 1, height - 1});
    aero_gfx_texture_rectangle(&list, shown.left, shown.top, shown.right, shown.bottom, 0, ONE_TEXEL_STEP);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_draw_turbine_ring(uint8_t* rdram, gpr target, const uint8_t color[MENU_COLOR_SIZE], int left,
                                        int top, int height) {
    enum { STRIP = 64, STRIPS = 2, IMAGE_HEIGHT = 115 };
    AeroDisplayList list = {rdram, POINTEE_W(target)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_RENDER_MODE, RENDER_BLENDED);
    aero_gfx(&list, AERO_BRANCH(GFX_TINT_COLOR, COMBINE_TEXTURE_BY_PRIMITIVE_COLORS),
             AERO_BRANCH(GFX_KEEP_TEXTURE_ALPHA, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS));
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR,
             aero_rgba(color[MENU_COLOR_RED], color[MENU_COLOR_GREEN], color[MENU_COLOR_BLUE],
                       color[MENU_COLOR_ALPHA]));
    aero_gfx(&list, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_OFF);
    aero_gfx(&list, GFX_SET_TEXTURE_LOD, TEXTURE_LOD_OFF);
    aero_gfx(&list, GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    aero_gfx(&list, GFX_SET_TEXTURE_CONVERSION, TEXTURE_CONVERSION_FILTER);
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    for (int strip = 0; strip < STRIPS; ++strip) {
        const int s = strip * STRIP;
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, AERO_ASSET_ADDRESS(IMAGE_TURBINE_RING),
                                               TEXTURE_CLAMPED, STRIP * STRIPS, s, 0, s + STRIP - 1,
                                               IMAGE_HEIGHT - 1});
        aero_gfx_texture_rectangle(&list, left + s, top, left + s + STRIP, top + height, TEXTURE_ACROSS(s),
                                   ONE_TEXEL_STEP);
    }
    POINTEE_W(target) = (int32_t)list.cursor;
}

static inline void aero_cover_menu_frame(uint8_t* rdram, recomp_context* ctx, gpr target, AeroRect body,
                                         AeroRect footer) {
    enum { RECTS = 5 };
    const AeroRect rects[RECTS] = {{70, 30, 198, 58}, {198, 33, 250, 58}, {250, 46, 319, 58}, body, footer};
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    for (int i = 0; i < RECTS; ++i) aero_store_rect(rdram, ADD32(MENU_FRAME_RECTS, i * RECT_SIZE), rects[i]);
    for (int i = 0; i < RECTS; ++i) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), frame.holder, MENU_FADE_COLOR,
                       ADD32(MENU_FRAME_RECTS, i * RECT_SIZE));
    }
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_draw_carousel_item(uint8_t* rdram, recomp_context* ctx, const AeroCarousel* carousel,
                                           gpr holder, int item, int x) {
    const uint32_t pixels = (uint32_t)ELEMENT_W(aero_regional(carousel->pixels), item);
    const uint32_t palette = (uint32_t)ELEMENT_W(aero_regional(carousel->palettes), item);
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_picture), holder,
                     &(AeroSprite){40, 25, 38, 25, (int16_t)x, (int16_t)carousel->top, {pixels, pixels},
                                   {palette, palette}});
}

static inline int aero_fill_carousel(uint8_t* rdram, recomp_context* ctx, const AeroCarousel* carousel, gpr holder,
                                     int start, int step, int slot, int size) {
    const gpr unlocked = aero_regional(carousel->unlocked);
    const int edge = step > 0 ? size - 1 : 0;
    for (int item = start; aero_is_inside(item, carousel->count, step) && aero_is_inside(slot, size, step);
         item += step) {
        if (MEM_BU(item, unlocked) != 1) continue;
        if (slot != edge) {
            aero_draw_carousel_item(rdram, ctx, carousel, holder, item,
                                    ELEMENT_H(aero_regional(carousel->columns), slot));
        }
        MEM_B(slot, aero_regional(carousel->slots)) = (int8_t)item;
        slot += step;
    }
    return slot;
}

static inline void aero_draw_carousel(uint8_t* rdram, recomp_context* ctx, const AeroCarousel* carousel, gpr target,
                                      int accepted) {
    enum { FRAME = 0x38 };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, FRAME);
    const gpr selected = aero_regional(carousel->selected);
    const int size = accepted ? carousel->size - 1 : carousel->size;
    if (!accepted) {
        const int slot = aero_fill_carousel(rdram, ctx, carousel, frame.holder, (int8_t)(POINTEE_B(selected) - 1), -1,
                                            carousel->center - 1, size);
        aero_fill_carousel(rdram, ctx, carousel, frame.holder, carousel->count - 1, -1, slot, size);
    }
    const int slot = aero_fill_carousel(rdram, ctx, carousel, frame.holder, POINTEE_B(selected), 1, carousel->center,
                                        size);
    aero_fill_carousel(rdram, ctx, carousel, frame.holder, 0, 1, slot, size);
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_draw_scrolling_carousel(uint8_t* rdram, recomp_context* ctx, const AeroCarousel* carousel,
                                                gpr target, int direction) {
    enum { FRAME = 0x30, OFFSET = 0x28 };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, FRAME);
    if (aero_is_step(direction)) {
        const int distance = (POINTEE_BU(aero_regional(carousel->scroll_tick)) + 1) * CAROUSEL_SCROLL_STEP;
        MEM_H(OFFSET, ctx->r29) = (int16_t)(direction == STEP_PREVIOUS ? distance : -distance);
    }
    const int offset = MEM_H(OFFSET, ctx->r29);

    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx_scissor(&list, carousel->scroll_area);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    for (int slot = 0; slot < carousel->size; ++slot) {
        aero_draw_carousel_item(rdram, ctx, carousel, frame.holder, MEM_BU(slot, aero_regional(carousel->slots)),
                                ELEMENT_H(aero_regional(carousel->columns), slot) + offset);
    }
    list.cursor = POINTEE_W(frame.holder);
    aero_gfx_full_scissor(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_nudge_arrow(uint8_t* rdram, gpr edges, int distance) {
    for (int edge = 0; edge < ARROW_EDGES; ++edge) {
        const int offset = edge * ARROW_EDGE_SIZE;
        MEM_H(offset, edges) = (int16_t)(MEM_HU(offset, edges) + distance);
    }
}

static inline void aero_rest_arrow(uint8_t* rdram, gpr edges, int x) {
    MEM_H(ARROW_LEFT_EDGE, edges) = (int16_t)x;
    MEM_H(ARROW_RIGHT_EDGE, edges) = (int16_t)(x + ARROW_WIDTH);
}

static inline int aero_bounce_arrows(uint8_t* rdram, const AeroArrowPair* pair, int direction) {
    const int is_left = direction == STEP_PREVIOUS;
    const gpr left = aero_regional(pair->left);
    const gpr right = aero_regional(pair->right);
    const gpr scroll_tick = aero_regional(pair->scroll_tick);
    const int tick = POINTEE_BU(scroll_tick);
    const int outward = is_left ? -1 : 1;
    if (tick < CAROUSEL_SCROLL_FRAMES) {
        aero_nudge_arrow(rdram, is_left ? left : right, tick < CAROUSEL_SCROLL_FRAMES / 2 ? outward : -outward);
    }
    aero_advance_tick(rdram, scroll_tick, CAROUSEL_SCROLL_FRAMES);
    const int finished = tick + 1 == CAROUSEL_SCROLL_FRAMES;
    if (finished || !is_left) aero_rest_arrow(rdram, left, pair->left_x);
    if (finished || is_left) aero_rest_arrow(rdram, right, pair->right_x);
    return finished;
}

static inline void aero_draw_arrow(AeroDisplayList* list, gpr edges, int top, int mirrored) {
    uint8_t* rdram = list->rdram;
    aero_gfx_texture_rectangle(list, MEM_HU(ARROW_LEFT_EDGE, edges), top, MEM_HU(ARROW_RIGHT_EDGE, edges),
                               top + ARROW_HEIGHT, mirrored ? TEXTURE_ACROSS(ARROW_WIDTH - 1) : 0,
                               mirrored ? MIRRORED_TEXEL_STEP : ONE_TEXEL_STEP);
}

static inline void aero_draw_arrow_pair(AeroDisplayList* list, const AeroArrowPair* pair) {
    aero_draw_arrow(list, aero_regional(pair->left), pair->top, 0);
    aero_draw_arrow(list, aero_regional(pair->right), pair->top, 1);
}

static inline AeroDisplayList aero_begin_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_blended_palette_tile), holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_palette(&list, AERO_ASSET_ADDRESS(PALETTE_CAROUSEL_ARROW));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, AERO_ASSET_ADDRESS(IMAGE_CAROUSEL_ARROW),
                                           TEXTURE_CLAMPED, ARROW_WIDTH, 0, 0, ARROW_WIDTH - 1, ARROW_HEIGHT - 1});
    return list;
}

#endif
