#ifndef AERO_MENU_CAROUSEL_H
#define AERO_MENU_CAROUSEL_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

#define RACE_SETUP                 AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define MENU_MODE                  AERO_GUEST(0x8008F290u, 0x8008D1F0u)
#define MENU_PHASE                 AERO_GUEST(0x8008F294u, 0x8008D1F4u)
#define MENU_LEAVING               AERO_GUEST(0x8008EEA0u, 0x8008CE00u)
#define MENU_UNLOCK_ALL            AERO_GUEST(0x8008F29Cu, 0x8008D1FCu)
#define MENU_LAST_DIRECTION_2      AERO_GUEST(0x8019EE01u, 0x8019BE01u)
#define MENU_DIRECTION_2           AERO_GUEST(0x8008F644u, 0x8008D5A4u)
#define MENU_FRAME_RECTS           AERO_GUEST(0x8019E6B0u, 0x8019B6B0u)
#define SAVE_REPAIRS               AERO_GUEST(0x8019E0F6u, 0x8019B0F6u)

#define DRAW_CAROUSEL_ITEM         AERO_ADDR(0x8004A584u, 0x8004B638u)
#define BEGIN_BLENDED_PALETTE_TILE AERO_ADDR(0x80055674u, 0x800561A0u)

enum {
    SETUP_CRAFT = 0x05,
    SETUP_CRAFT_2 = 0x06,
    SETUP_PAINT = 0x07,
    SETUP_PAINT_2 = 0x08,
    SETUP_COURSE = 0x0B,
    SETUP_VARIANT = 0x18,
    SETUP_GHOST = 0x19,

    MODE_TRIAL = 2,
    MODE_VERSUS = 3,

    PHASE_MODES = 0,
    PHASE_COURSE = 1,
    PHASE_TRIAL_CHOICE = 2,
    PHASE_PAK_RECORDS = 3,
    PHASE_CRAFT = 4,
    PHASE_PAK_CHECK = 5,

    STEP_PREVIOUS = 1,
    STEP_NEXT = -1,
    MENU_BUTTON_R = 0x0010,
    MENU_ACCEPT_BUTTONS = MENU_BUTTON_A | MENU_BUTTON_Z,
    SOUND_CANCEL = 0x26,

    BLINK_FRAMES = 14,
    BLINK_SHOWN_FRAMES = 7,

    CAROUSEL_SCROLL_FRAMES = 4,
    CAROUSEL_SCROLL_STEP = 11,
    ARROW_WIDTH = 32,
    ARROW_HEIGHT = 23,
};

#define UNIT_TEXTURE_STEP       0x04000400u
#define MIRRORED_X_TEXTURE_STEP 0xFC000400u
#define MIRRORED_Y_TEXTURE_STEP 0x0400FC00u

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
    int item = aero_find_unlocked(rdram, unlocked, (int8_t)(MEM_B(0, selected) + step), count, step);
    if (!aero_is_inside(item, count, step)) {
        item = aero_find_unlocked(rdram, unlocked, step > 0 ? 0 : count - 1, count, step);
    }
    if (aero_is_inside(item, count, step)) MEM_B(0, selected) = (int8_t)item;
}

static inline int aero_is_step(int direction) {
    return direction == STEP_PREVIOUS || direction == STEP_NEXT;
}

static inline int aero_next_paint(int paint) {
    enum { LAST_PAINT = 5 };
    return paint == LAST_PAINT ? 0 : (int8_t)(paint + 1);
}

static inline void aero_play_player_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound, int player) {
    aero_menu_call(rdram, ctx, PLAY_SOUND, sound, MENU_VOICE + player, 0);
}

static inline uint32_t aero_fade_screen(uint8_t* rdram, recomp_context* ctx, float seconds, int fade_in) {
    return (uint32_t)aero_menu_query(rdram, ctx, FADE_COLOR, MENU_FADE_COLOR, aero_float_to_word(seconds), fade_in);
}

static inline int aero_blink_shown(uint8_t* rdram, gpr tick) {
    return MEM_BU(0, tick) < BLINK_SHOWN_FRAMES;
}

static inline void aero_advance_tick(uint8_t* rdram, gpr tick, int frames) {
    const uint8_t next = (uint8_t)(MEM_BU(0, tick) + 1);
    MEM_B(0, tick) = next == frames ? 0 : (int8_t)next;
}

static inline void aero_repair_save_byte(uint8_t* rdram, gpr record, uint8_t keep, uint8_t value) {
    MEM_B(0, record) = (int8_t)((MEM_BU(0, record) & keep) | value);
}

static inline void aero_repair_save_half(uint8_t* rdram, gpr record, uint16_t keep, uint16_t value) {
    MEM_H(0, record) = (int16_t)((MEM_HU(0, record) & keep) | value);
}

static inline void aero_load_unlocked(uint8_t* rdram, gpr record, int shift, gpr unlocked, int count) {
    const int unlock_all = MEM_BU(0, MENU_UNLOCK_ALL) != 0;
    for (int i = 0; i < count; ++i) {
        MEM_B(i, unlocked) = unlock_all ? 1 : (int8_t)((uint32_t)MEM_W(0, record) >> (shift + i) & 1);
    }
}

static inline void aero_gfx_scissor(AeroDisplayList* list, AeroRect area) {
    aero_gfx(list, 0xED000000u | aero_rectangle_corner(area.left, area.top),
             aero_rectangle_corner(area.right, area.bottom));
}

static inline void aero_gfx_full_scissor(AeroDisplayList* list) {
    aero_gfx_scissor(list, (AeroRect){0, 8, 319, 231});
}

static inline void aero_draw_intensity_image(uint8_t* rdram, recomp_context* ctx, gpr target, AeroRegional pixels,
                                             int width, int height, uint32_t modes, AeroRect shown) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, (uint32_t)aero_regional(pixels), modes, width, 0, 0,
                                           width - 1, height - 1});
    aero_gfx_texture_rectangle(&list, shown.left, shown.top, shown.right, shown.bottom, 0, UNIT_TEXTURE_STEP);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_draw_machine_emblem(uint8_t* rdram, gpr target, const uint8_t color[4], int left, int top,
                                            int height) {
    enum { STRIP = 64, STRIPS = 2, IMAGE_HEIGHT = 115 };
    AeroDisplayList list = {rdram, MEM_W(0, target)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xB900031Du, 0x00504240u);
    aero_gfx(&list, AERO_ADDR(0xFC11FE23u, 0xFC119623u), AERO_ADDR(0xFFFFF3F9u, 0xFF2FFFFFu));
    aero_gfx(&list, 0xFA000000u, aero_rgba(color[0], color[1], color[2], color[3]));
    aero_gfx(&list, 0xBA001301u, 0);
    aero_gfx(&list, 0xBA001001u, 0);
    aero_gfx(&list, 0xBA000C02u, 0x2000u);
    aero_gfx(&list, 0xBA000903u, 0x0C00u);
    aero_gfx(&list, 0xBA000E02u, 0);
    for (int strip = 0; strip < STRIPS; ++strip) {
        const int s = strip * STRIP;
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, AERO_ADDR(0x803891D8u, 0x80380F58u),
                                               TEXTURE_CLAMPED, STRIP * STRIPS, s, 0, s + STRIP - 1,
                                               IMAGE_HEIGHT - 1});
        aero_gfx_texture_rectangle(&list, left + s, top, left + s + STRIP, top + height, (uint32_t)s << 21,
                                   UNIT_TEXTURE_STEP);
    }
    MEM_W(0, target) = (int32_t)list.cursor;
}

static inline void aero_cover_menu_frame(uint8_t* rdram, recomp_context* ctx, gpr target, AeroRect body,
                                         AeroRect footer) {
    enum { RECT_SIZE = 8, RECTS = 5 };
    const AeroRect rects[RECTS] = {{70, 30, 198, 58}, {198, 33, 250, 58}, {250, 46, 319, 58}, body, footer};
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    for (int i = 0; i < RECTS; ++i) aero_store_rect(rdram, ADD32(MENU_FRAME_RECTS, i * RECT_SIZE), rects[i]);
    for (int i = 0; i < RECTS; ++i) {
        aero_menu_call(rdram, ctx, FILL_RECT, frame.holder, MENU_FADE_COLOR, ADD32(MENU_FRAME_RECTS, i * RECT_SIZE));
    }
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_draw_carousel_item(uint8_t* rdram, recomp_context* ctx, const AeroCarousel* carousel,
                                           gpr holder, int item, int x) {
    const uint32_t pixels = (uint32_t)MEM_W(item * 4, aero_regional(carousel->pixels));
    const uint32_t palette = (uint32_t)MEM_W(item * 4, aero_regional(carousel->palettes));
    aero_draw_sprite(rdram, ctx, DRAW_CAROUSEL_ITEM, holder,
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
                                    MEM_H(slot * 2, aero_regional(carousel->columns)));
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
        const int slot = aero_fill_carousel(rdram, ctx, carousel, frame.holder, (int8_t)(MEM_B(0, selected) - 1), -1,
                                            carousel->center - 1, size);
        aero_fill_carousel(rdram, ctx, carousel, frame.holder, carousel->count - 1, -1, slot, size);
    }
    const int slot = aero_fill_carousel(rdram, ctx, carousel, frame.holder, MEM_B(0, selected), 1, carousel->center,
                                        size);
    aero_fill_carousel(rdram, ctx, carousel, frame.holder, 0, 1, slot, size);
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_draw_scrolling_carousel(uint8_t* rdram, recomp_context* ctx, const AeroCarousel* carousel,
                                                gpr target, int direction) {
    enum { FRAME = 0x30, OFFSET = 0x28 };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, FRAME);
    if (aero_is_step(direction)) {
        const int distance = (MEM_BU(0, aero_regional(carousel->scroll_tick)) + 1) * CAROUSEL_SCROLL_STEP;
        MEM_H(OFFSET, ctx->r29) = (int16_t)(direction == STEP_PREVIOUS ? distance : -distance);
    }
    const int offset = MEM_H(OFFSET, ctx->r29);

    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_scissor(&list, carousel->scroll_area);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    for (int slot = 0; slot < carousel->size; ++slot) {
        aero_draw_carousel_item(rdram, ctx, carousel, frame.holder, MEM_BU(slot, aero_regional(carousel->slots)),
                                MEM_H(slot * 2, aero_regional(carousel->columns)) + offset);
    }
    list.cursor = MEM_W(0, frame.holder);
    aero_gfx_full_scissor(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static inline void aero_nudge_arrow(uint8_t* rdram, gpr edges, int distance) {
    for (int edge = 0; edge < 2; ++edge) MEM_H(edge * 4, edges) = (int16_t)(MEM_HU(edge * 4, edges) + distance);
}

static inline void aero_rest_arrow(uint8_t* rdram, gpr edges, int x) {
    MEM_H(0, edges) = (int16_t)x;
    MEM_H(4, edges) = (int16_t)(x + ARROW_WIDTH);
}

static inline int aero_bounce_arrows(uint8_t* rdram, const AeroArrowPair* pair, int direction) {
    const int is_left = direction == STEP_PREVIOUS;
    const gpr left = aero_regional(pair->left);
    const gpr right = aero_regional(pair->right);
    const gpr scroll_tick = aero_regional(pair->scroll_tick);
    const int tick = MEM_BU(0, scroll_tick);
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
    aero_gfx_texture_rectangle(list, MEM_HU(0, edges), top, MEM_HU(4, edges), top + ARROW_HEIGHT,
                               mirrored ? (uint32_t)(ARROW_WIDTH - 1) << 21 : 0,
                               mirrored ? MIRRORED_X_TEXTURE_STEP : UNIT_TEXTURE_STEP);
}

static inline void aero_draw_arrow_pair(AeroDisplayList* list, const AeroArrowPair* pair) {
    aero_draw_arrow(list, aero_regional(pair->left), pair->top, 0);
    aero_draw_arrow(list, aero_regional(pair->right), pair->top, 1);
}

static inline AeroDisplayList aero_begin_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, BEGIN_BLENDED_PALETTE_TILE, holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_palette(&list, AERO_ADDR(0x8039F908u, 0x803976A8u));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, AERO_ADDR(0x8039F790u, 0x80397530u), TEXTURE_CLAMPED,
                                           ARROW_WIDTH, 0, 0, ARROW_WIDTH - 1, ARROW_HEIGHT - 1});
    return list;
}

#endif
