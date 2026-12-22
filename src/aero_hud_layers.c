#include "aero_guest.h"
#include "aero_port_seams.h"

#define HUD_CURSOR_HOLDER AERO_GUEST(0x8016C508u, 0x80169508u)
#define HUD_STATE         AERO_GUEST(0x8019DDF0u, 0x8019ADF0u)

enum {
    HUD_FRAME_SIZE = 0x80,
    HUD_LAYER_COUNT = 4,
    HUD_LAYER_SIZE = 0x38,
    HUD_LAYER_OBJECTS = 4,
    HUD_VIEWPORT_SIZE = 0x10,

    STATE_BACKGROUND_COLOR = 0x0C,
    STATE_OBJECT_COUNTER = 0x10,
    STATE_LAYERS = 0x18,
    STATE_FINAL_CALLBACK = 0x248,

    LAYER_FLAGS = 0x00,
    LAYER_OBJECT_LIST = 0x20,
    LAYER_CALLBACK = 0x34,

    OBJECT_PERSPECTIVE = 0x3C,
    OBJECT_PROJECTION = 0x100,
    OBJECT_BEFORE_CALLBACK = 0x104,
    OBJECT_AFTER_CALLBACK = 0x108,
    OBJECT_CHILDREN = 0x10C,
    OBJECT_CHILD_COUNT = 100,

    FRAME_VIEWPORTS = 0x58,
};

static void call_optional(uint8_t* rdram, recomp_context* ctx, int32_t callback, gpr owner) {
    if (callback != 0) {
        ctx->r4 = HUD_CURSOR_HOLDER;
        ctx->r5 = owner;
        LOOKUP_FUNC(callback)(rdram, ctx);
    }
}

static void draw_object(uint8_t* rdram, recomp_context* ctx, gpr object) {
    const gpr holder = HUD_CURSOR_HOLDER;
    const int32_t before = MEM_W(OBJECT_BEFORE_CALLBACK, object);
    if (before != 0) {
        ctx->r4 = holder;
        LOOKUP_FUNC(before)(rdram, ctx);
    }
    MEM_H(STATE_OBJECT_COUNTER, HUD_STATE) = 0;
    ctx->r4 = 0;
    AERO_CALL(0x80021674u, 0x80022064u);

    aero_guest_emit(rdram, holder, 0xBC00000Eu, MEM_HU(OBJECT_PERSPECTIVE, object));
    aero_guest_emit(rdram, holder, 0x01030040u, (uint32_t)MEM_W(OBJECT_PROJECTION, object));
    ctx->r4 = object;
    AERO_CALL(0x80022B40u, 0x800235FCu);

    for (int32_t i = 0; i < OBJECT_CHILD_COUNT; ++i) {
        const gpr child = MEM_W(OBJECT_CHILDREN + i * 4, object);
        if (child != 0) {
            ctx->r4 = child;
            AERO_CALL(0x80022C30u, 0x80023700u);
        }
    }
    call_optional(rdram, ctx, MEM_W(OBJECT_AFTER_CALLBACK, object), object);
}

static void draw_layer(uint8_t* rdram, recomp_context* ctx, gpr frame, int32_t index) {
    const gpr layer = ADD32(HUD_STATE, STATE_LAYERS + index * HUD_LAYER_SIZE);
    if ((MEM_BU(LAYER_FLAGS, layer) & 1) == 0) return;

    const gpr viewport = ADD32(frame, FRAME_VIEWPORTS + index * HUD_VIEWPORT_SIZE);
    ctx->r4 = frame;
    ctx->r5 = index;
    AERO_CALL(0x80022788u, 0x800231DCu);
    aero_guest_emit(rdram, HUD_CURSOR_HOLDER, 0x03800010u, (uint32_t)viewport);
    ctx->r4 = layer;
    ctx->r5 = frame;
    AERO_CALL(0x800227E4u, 0x80023238u);

    for (int32_t i = 0; i < HUD_LAYER_OBJECTS; ++i) {
        const gpr object = MEM_W(LAYER_OBJECT_LIST + i * 4, layer);
        if (object != 0) {
            draw_object(rdram, ctx, object);
        }
    }
    call_optional(rdram, ctx, MEM_W(LAYER_CALLBACK, layer), layer);
}

void aero_draw_hud_layers(uint8_t* rdram, recomp_context* ctx) {
    aero_ws_hud_scan_begin(rdram);

    const gpr frame = ctx->r4;
    const gpr holder = HUD_CURSOR_HOLDER;
    const gpr state = HUD_STATE;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -HUD_FRAME_SIZE);

    ctx->r5 = holder;
    ctx->r6 = MEM_W(STATE_BACKGROUND_COLOR, state);
    AERO_CALL(0x8001EC78u, 0x8001F524u);
    ctx->r4 = frame;
    AERO_CALL(0x800222C0u, 0x80022CE0u);

    MEM_B(0x12, state) = 0;
    MEM_B(0x13, state) = 0;
    MEM_B(0x14, state) = 0;
    MEM_B(0x15, state) = 0;
    MEM_B(0x16, state) = -1;

    aero_guest_emit(rdram, holder, 0xE7000000u, 0);
    aero_guest_emit(rdram, holder, 0xBA001402u, 0);
    ctx->r4 = holder;
    ctx->r5 = 1;
    AERO_CALL(0x8001F2E8u, 0x8001FB88u);
    aero_guest_emit(rdram, holder, 0xED000020u, 0x005003A0u);
    aero_guest_emit(rdram, holder, 0xF9000000u, 0xFFFFFFFEu);

    for (int32_t i = 0; i < HUD_LAYER_COUNT; ++i) {
        draw_layer(rdram, ctx, frame, i);
    }
    call_optional(rdram, ctx, MEM_W(STATE_FINAL_CALLBACK, state), state);
    ctx->r29 = caller_stack;

    aero_ws_hud_frame_end(rdram);
}
