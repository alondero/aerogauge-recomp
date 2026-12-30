#include "aero_display_list.h"
#include "aero_guest_math.h"

#include <stdlib.h>
#include <string.h>

extern void osVirtualToPhysical_recomp(uint8_t*, recomp_context*);

static int32_t s16(int32_t value) {
    return (int16_t)(uint16_t)value;
}

static int32_t clamp_s32(int32_t value, int32_t maximum) {
    if (value < 0) return 0;
    if (value > maximum) return maximum;
    return value;
}

static gpr emit_command(uint8_t* rdram, gpr holder, gpr cursor, uint32_t w0, uint32_t w1) {
    POINTEE_W(cursor) = (int32_t)w0;
    MEM_W(DISPLAY_COMMAND_ARGUMENT, cursor) = (int32_t)w1;
    cursor = ADD32(cursor, DISPLAY_COMMAND_SIZE);
    POINTEE_W(holder) = (int32_t)cursor;
    return cursor;
}

static int overscan_removal_enabled(void) {
    const char* value = getenv("AERO_SCENE_OVERSCAN");
    return value == NULL || strcmp(value, "0") != 0;
}

static int full_screen_overscan(uint8_t* rdram, gpr layer) {
    return MEM_H(LAYER_VIEWPORT_SCALE + VIEWPORT_X, layer) == 640 &&
           MEM_H(LAYER_VIEWPORT_SCALE + VIEWPORT_Y, layer) == 480 &&
           MEM_H(LAYER_VIEWPORT_CENTER + VIEWPORT_X, layer) == 640 &&
           MEM_H(LAYER_VIEWPORT_CENTER + VIEWPORT_Y, layer) == 480 &&
           MEM_HU(LAYER_INSETS + INSET_LEFT, layer) == 16 &&
           MEM_HU(LAYER_INSETS + INSET_TOP, layer) == 8 &&
           MEM_HU(LAYER_INSETS + INSET_RIGHT, layer) == 16 &&
           MEM_HU(LAYER_INSETS + INSET_BOTTOM, layer) == 8;
}

void aero_build_scene_viewport(uint8_t* rdram, recomp_context* ctx) {
    const gpr layer = ctx->r4;
    const gpr frame = ctx->r5;

    const int32_t half_x = ((int32_t)MEM_H(LAYER_VIEWPORT_SCALE + VIEWPORT_X, layer)) >> 2;
    const int32_t half_y = ((int32_t)MEM_H(LAYER_VIEWPORT_SCALE + VIEWPORT_Y, layer)) >> 2;
    const int32_t center_x = ((int32_t)MEM_H(LAYER_VIEWPORT_CENTER + VIEWPORT_X, layer)) >> 2;
    const int32_t center_y = ((int32_t)MEM_H(LAYER_VIEWPORT_CENTER + VIEWPORT_Y, layer)) >> 2;
    const int32_t left = clamp_s32(s16(center_x - half_x), 320);
    const int32_t top = clamp_s32(s16(center_y - half_y), 240);
    const int32_t right = clamp_s32(s16(center_x + half_x), 320);
    const int32_t bottom = clamp_s32(s16(center_y + half_y), 240);

    const uint32_t inset_left = MEM_HU(LAYER_INSETS + INSET_LEFT, layer);
    const uint32_t inset_top = MEM_HU(LAYER_INSETS + INSET_TOP, layer);
    const uint32_t inset_right = MEM_HU(LAYER_INSETS + INSET_RIGHT, layer);
    const uint32_t inset_bottom = MEM_HU(LAYER_INSETS + INSET_BOTTOM, layer);
    const int enhance = overscan_removal_enabled() && full_screen_overscan(rdram, layer);

    const gpr holder = DISPLAY_LIST_HOLDER;
    gpr cursor = POINTEE_W(holder);

    uint32_t scissor_w0;
    uint32_t scissor_w1;
    if (enhance) {
        scissor_w0 = GFX_SET_SCISSOR;
        scissor_w1 = aero_rectangle_corner(320, 240);
    } else {
        const uint32_t upper_x = (uint32_t)((left + (int32_t)inset_left) * 4) & 0xfffu;
        const uint32_t upper_y = (uint32_t)((top + (int32_t)inset_top) * 4) & 0xfffu;
        const uint32_t lower_x = (uint32_t)((right - (int32_t)inset_right - 1) * 4) & 0xfffu;
        const uint32_t lower_y = (uint32_t)((bottom - (int32_t)inset_bottom - 1) * 4) & 0xfffu;
        scissor_w0 = GFX_SET_SCISSOR | (upper_x << 12) | upper_y;
        scissor_w1 = (lower_x << 12) | lower_y;
    }
    cursor = emit_command(rdram, holder, cursor, scissor_w0, scissor_w1);

    const uint32_t color = (uint32_t)MEM_W(LAYER_BACKGROUND_COLOR, layer);
    if ((uint32_t)MEM_W(RENDER_BACKGROUND_COLOR, RENDER_STATE) == color) {
        return;
    }

    cursor = emit_command(rdram, holder, cursor, GFX_PIPE_SYNC, 0);
    cursor = emit_command(rdram, holder, cursor, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_FILL);
    cursor = emit_command(rdram, holder, cursor, GFX_SET_RENDER_MODE, 0);
    cursor = emit_command(rdram, holder, cursor, GFX_PIPE_SYNC, 0);

    const gpr color_image_command = cursor;
    cursor = ADD32(cursor, DISPLAY_COMMAND_SIZE);
    POINTEE_W(holder) = (int32_t)cursor;
    POINTEE_W(color_image_command) = (int32_t)(GFX_SET_COLOR_IMAGE | IMAGE_RGBA16 | IMAGE_WIDTH(320));

    ctx->r4 = MEM_W(FRAME_FRAMEBUFFER, frame);
    osVirtualToPhysical_recomp(rdram, ctx);
    MEM_W(DISPLAY_COMMAND_ARGUMENT, color_image_command) = (int32_t)ctx->r2;

    cursor = emit_command(rdram, holder, cursor, GFX_SET_FILL_COLOR, color);

    uint32_t fill_w0;
    uint32_t fill_w1;
    if (enhance) {
        fill_w0 = GFX_FILL_RECTANGLE | aero_rectangle_corner(319, 239);
        fill_w1 = 0;
    } else {
        const uint32_t lower_x = (uint32_t)(right - (int32_t)inset_right - 2) & 0x3ffu;
        const uint32_t lower_y = (uint32_t)(bottom - (int32_t)inset_bottom - 2) & 0x3ffu;
        const uint32_t upper_x = (uint32_t)(left + (int32_t)inset_left) & 0x3ffu;
        const uint32_t upper_y = (uint32_t)(top + (int32_t)inset_top) & 0x3ffu;
        fill_w0 = GFX_FILL_RECTANGLE | (lower_x << 14) | (lower_y << 2);
        fill_w1 = (upper_x << 14) | (upper_y << 2);
    }
    cursor = emit_command(rdram, holder, cursor, fill_w0, fill_w1);
}
