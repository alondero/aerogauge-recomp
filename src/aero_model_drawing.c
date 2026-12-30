#include "aero_display_list.h"
#include "aero_guest_math.h"

enum {
    MODEL_FRAME = 0x188,
    MODEL_SCRATCH_MATRIX = 0x104,
    MODEL_MATRIX = 0x144,
};

enum {
    TEXTURE_IMAGE = 0x00,
    TEXTURE_FORMAT = 0x04,
    TEXTURE_STRIDE = 0x08,
    TEXTURE_PALETTE = 0x0C,
    TEXTURE_PALETTE_MODE = 0x10,
    TEXTURE_WRAP_S = 0x14,
    TEXTURE_WRAP_T = 0x15,
    TEXTURE_LOAD_ORIGIN = 0x18,
    TEXTURE_TILE_ORIGIN = 0x1C,
    TEXTURE_SECOND_TILE_ORIGIN = 0x20,
    TEXTURE_AREA_WIDTH = 0x24,
    TEXTURE_AREA_HEIGHT = 0x26,
    TEXTURE_S = 0,
    TEXTURE_T = 2,
    WRAP_CLAMP = 2,

    SPRITE_TEXTURE = 0x00,
    SPRITE_S = 0x04,
    SPRITE_T = 0x06,
    SPRITE_WIDTH = 0x08,
    SPRITE_HEIGHT = 0x0A,

    FORMAT_COUNT = 10,
    FORMAT_ENTRY_SIZE = 12,
    FORMAT_BYTES_PER_TEXEL = 0,
    FORMAT_CODE = 4,
    FORMAT_SIZE_CODE = 8,
    SIZE_CODE_8_BIT = 1,
    CI4_LAST_COLOR = 15,
    CI8_LAST_COLOR = 255,

    LOAD_TILE = 7,

};

typedef struct {
    int32_t s;
    int32_t t;
    int32_t width;
    int32_t height;
} TileArea;

typedef struct {
    uint32_t image;
    uint32_t format;
    int32_t stride;
    uint32_t wrap;
    uint32_t code;
    uint32_t size_code;
    float bytes_per_texel;
} Texture;

static uint32_t wrap_mask(uint8_t* rdram, recomp_context* ctx, int32_t wrap, int32_t size) {
    if (wrap == WRAP_CLAMP) return 0;
    return (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_single_bit_index), size, 0, 0, 0) & 0xF;
}

static Texture read_texture(uint8_t* rdram, recomp_context* ctx, gpr record, gpr formats, int32_t width,
                            int32_t height) {
    Texture texture = {
        .image = (uint32_t)MEM_W(TEXTURE_IMAGE, record),
        .format = (uint32_t)MEM_W(TEXTURE_FORMAT, record),
        .stride = MEM_HU(TEXTURE_STRIDE, record),
    };
    const uint32_t wrap_s = MEM_BU(TEXTURE_WRAP_S, record);
    const uint32_t wrap_t = MEM_BU(TEXTURE_WRAP_T, record);
    const uint32_t mask_s = wrap_mask(rdram, ctx, wrap_s, width);
    const uint32_t mask_t = wrap_mask(rdram, ctx, wrap_t, height);
    const gpr format = ADD32(formats, texture.format * FORMAT_ENTRY_SIZE);
    texture.wrap = (wrap_t & 3) << 18 | mask_t << 14 | (wrap_s & 3) << 8 | mask_s << 4;
    texture.bytes_per_texel = aero_guest_load_f32(rdram, format, FORMAT_BYTES_PER_TEXEL);
    texture.code = ((uint32_t)MEM_W(FORMAT_CODE, format) & 7) << 21;
    texture.size_code = ((uint32_t)MEM_W(FORMAT_SIZE_CODE, format) & 3) << 19;
    return texture;
}

static int is_4_bit(const Texture* texture) {
    return texture->format == IMAGE_FORMAT_CI4 || texture->format == IMAGE_FORMAT_IA4 ||
           texture->format == IMAGE_FORMAT_I4;
}

static uint32_t line_words(int32_t bytes) {
    return ((uint32_t)((bytes + 7) >> 3) & 0x1FF) << 9;
}

static uint32_t tile_corner(int32_t s, int32_t t, int s_shift) {
    return ((uint32_t)s << s_shift & 0xFFF) << 12 | ((uint32_t)t << 2 & 0xFFF);
}

static void load_tile(AeroDisplayList* list, const Texture* texture, const TileArea* area) {
    const int packed = is_4_bit(texture);
    const int s_shift = packed ? 1 : 2;
    const uint32_t size_code = packed ? SIZE_CODE_8_BIT << 19 : texture->size_code;
    const int32_t stride = packed ? texture->stride >> 1 : texture->stride;
    const int32_t line =
        packed ? area->width >> 1 : aero_float_to_integer((float)area->width * texture->bytes_per_texel);
    const uint32_t tile = TILE_INDEX(LOAD_TILE);
    aero_gfx(list, GFX_SET_TEXTURE_IMAGE | texture->code | size_code | ((uint32_t)(stride - 1) & 0xFFF),
             texture->image);
    aero_gfx(list, GFX_SET_TILE | texture->code | size_code | line_words(line), tile | texture->wrap);
    aero_gfx(list, GFX_LOAD_SYNC, 0);
    aero_gfx(list, GFX_LOAD_TILE | tile_corner(area->s, area->t, s_shift),
             tile | tile_corner(area->s + area->width - 1, area->t + area->height - 1, s_shift));
}

static void set_tile(AeroDisplayList* list, const Texture* texture, uint32_t tile, const TileArea* area) {
    const int32_t line = aero_float_to_integer((float)area->width * texture->bytes_per_texel);
    aero_gfx(list, GFX_SET_TILE | texture->code | texture->size_code | line_words(line), TILE_INDEX(tile) |
             texture->wrap);
    aero_gfx(list, GFX_SET_TILE_SIZE | tile_corner(area->s, area->t, 2),
             TILE_INDEX(tile) | tile_corner(area->s + area->width - 1, area->t + area->height - 1, 2));
}

void aero_load_sprite_texture(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xB8 };
    const gpr holder = ctx->r4;
    const gpr sprite = ctx->r5;
    const TileArea area = {
        .s = MEM_H(SPRITE_S, sprite),
        .t = MEM_H(SPRITE_T, sprite),
        .width = MEM_H(SPRITE_WIDTH, sprite),
        .height = MEM_H(SPRITE_HEIGHT, sprite),
    };
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr record = MEM_W(SPRITE_TEXTURE, sprite);
    const Texture texture = read_texture(rdram, ctx, record, SPRITE_FORMATS, area.width, area.height);
    if (texture.format < FORMAT_COUNT) load_tile(&list, &texture, &area);
    aero_gfx_pipe_sync(&list);
    set_tile(&list, &texture, 0, &area);
    POINTEE_W(holder) = (int32_t)list.cursor;
    ctx->r29 = caller_stack;
}

static TileArea node_tile_area(uint8_t* rdram, gpr record, int32_t origin) {
    return (TileArea){
        .s = MEM_H(origin + TEXTURE_S, record),
        .t = MEM_H(origin + TEXTURE_T, record),
        .width = MEM_H(TEXTURE_AREA_WIDTH, record),
        .height = MEM_H(TEXTURE_AREA_HEIGHT, record),
    };
}

static void load_node_image(uint8_t* rdram, const Texture* texture, AeroDisplayList* list, gpr node, gpr record) {
    const TileArea source = node_tile_area(rdram, record, TEXTURE_LOAD_ORIGIN);
    const TileArea first = node_tile_area(rdram, record, TEXTURE_TILE_ORIGIN);
    if (texture->format < FORMAT_COUNT) load_tile(list, texture, &source);
    aero_gfx_pipe_sync(list);
    set_tile(list, texture, 0, &first);
    if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_SECOND_TILE) != 0) {
        const TileArea second = node_tile_area(rdram, record, TEXTURE_SECOND_TILE_ORIGIN);
        set_tile(list, texture, 1, &second);
    }
}

static void load_palette(AeroDisplayList* list, uint32_t palette, uint32_t last_color) {
    aero_gfx(list, GFX_SET_TEXTURE_IMAGE | IMAGE_RGBA16, palette);
    aero_gfx(list, GFX_TILE_SYNC, 0);
    aero_gfx(list, GFX_SET_TILE | PALETTE_LOAD_ADDRESS, GFX_LOADING_TILE);
    aero_gfx(list, GFX_LOAD_SYNC, 0);
    aero_gfx(list, GFX_LOAD_PALETTE, GFX_LOADING_TILE | PALETTE_LAST_COLOR(last_color));
    aero_gfx_pipe_sync(list);
}

static uint32_t palette_mode(int32_t mode) {
    if (mode == NODE_PALETTE_RGBA16) return PALETTE_MODE_RGBA16;
    return mode == NODE_PALETTE_IA16 ? PALETTE_MODE_IA16 : PALETTE_MODE_OFF;
}

void aero_load_node_texture(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xE0 };
    const gpr node = ctx->r4;
    const gpr record = ADD32(node, NODE_IMAGE);
    const TileArea size = node_tile_area(rdram, record, TEXTURE_LOAD_ORIGIN);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const Texture texture = read_texture(rdram, ctx, record, NODE_FORMATS, size.width, size.height);
    ctx->r29 = caller_stack;

    AeroDisplayList list = {rdram, GLOBAL_W(DISPLAY_LIST_HOLDER)};
    if (texture.image != 0) load_node_image(rdram, &texture, &list, node, record);
    const uint32_t palette = MEM_W(TEXTURE_PALETTE, record);
    uint32_t mode = PALETTE_MODE_OFF;
    if (palette != 0) {
        if (texture.format == IMAGE_FORMAT_CI8) load_palette(&list, palette, CI8_LAST_COLOR);
        else if (texture.format == IMAGE_FORMAT_CI4) load_palette(&list, palette, CI4_LAST_COLOR);
        mode = palette_mode(MEM_W(TEXTURE_PALETTE_MODE, record));
    }
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, mode);
    GLOBAL_W(DISPLAY_LIST_HOLDER) = (int32_t)list.cursor;
}

typedef struct {
    uint32_t first;
    uint32_t second;
    uint32_t cycles;
} RenderMode;

static RenderMode material_render_mode(uint8_t* rdram, uint32_t flags) {
    enum {
        ENTRY_SIZE = 12, MODES = 6, DEPTH_CHOICES = 2, EDGE_CHOICES = 3, CYCLE_COUNT = 0, FIRST = 4, SECOND = 8,
        TWO_CYCLES = 2,
    };
    const int32_t depth = (flags & MATERIAL_DEPTH) != 0;
    const int32_t fog = (flags & MATERIAL_FOG) != 0;
    const uint32_t edge_flags = flags & (MATERIAL_ANTIALIAS | MATERIAL_REDUCED_ANTIALIAS);
    const int32_t edge = edge_flags == MATERIAL_ANTIALIAS ? 1 : edge_flags == MATERIAL_REDUCED_ANTIALIAS ? 2 : 0;
    const int32_t mode = (flags & MATERIAL_MODE) <= MATERIAL_MODE_TRANSLUCENT_DEPTH_WRITE
                             ? (int32_t)(flags & MATERIAL_MODE) : -1;
    switch (mode) {
        case MATERIAL_MODE_NOISE: return (RenderMode){RENDER_NOISE_FIRST, RENDER_NOISE_SECOND, CYCLE_TYPE_ONE};
        case MATERIAL_MODE_CLOUD:
            if (depth) return (RenderMode){RENDER_DEPTH_CLOUD_FIRST, RENDER_DEPTH_CLOUD_SECOND, CYCLE_TYPE_ONE};
            return (RenderMode){RENDER_CLOUD_FIRST, RENDER_CLOUD_SECOND, CYCLE_TYPE_ONE};
        case MATERIAL_MODE_TRANSLUCENT_DEPTH_WRITE:
            return (RenderMode){RENDER_DEPTH_BLENDED_FIRST, RENDER_DEPTH_BLENDED_SECOND, CYCLE_TYPE_ONE};
        default: break;
    }
    const int32_t index = ((fog * EDGE_CHOICES + edge) * DEPTH_CHOICES + depth) * MODES + mode;
    const gpr entry = ADD32(MATERIAL_RENDER_MODES, index * ENTRY_SIZE);
    return (RenderMode){
        .first = (uint32_t)MEM_W(FIRST, entry),
        .second = (uint32_t)MEM_W(SECOND, entry),
        .cycles = MEM_BU(CYCLE_COUNT, entry) == TWO_CYCLES ? CYCLE_TYPE_TWO : CYCLE_TYPE_ONE,
    };
}

void aero_emit_material(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t flags = (uint16_t)ctx->r4;
    const uint32_t mode = flags & MATERIAL_MODE;
    const int cutout = mode == MATERIAL_MODE_CUTOUT || mode == MATERIAL_MODE_CUTOUT_DECAL;
    RenderMode render = material_render_mode(rdram, flags);
    if ((flags & MATERIAL_TWO_CYCLES) != 0) {
        render.cycles = CYCLE_TYPE_TWO;
        if (mode == MATERIAL_MODE_OPAQUE || mode == MATERIAL_MODE_TRANSLUCENT) {
            render.first = (flags & MATERIAL_FOG) != 0 ? RENDER_FIRST_CYCLE_FOG : RENDER_FIRST_CYCLE_PASS;
        }
    }
    AeroDisplayList list = {rdram, GLOBAL_W(DISPLAY_LIST_HOLDER)};
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, render.cycles);
    aero_gfx(&list, GFX_SET_RENDER_MODE, render.first | render.second);
    aero_gfx(&list, GFX_SET_ALPHA_DITHER, cutout ? ALPHA_DITHER_OFF : ALPHA_DITHER_NOISE);
    aero_gfx(&list, GFX_SET_ALPHA_COMPARE,
             cutout ? ALPHA_COMPARE_THRESHOLD : mode == MATERIAL_MODE_NOISE ? ALPHA_COMPARE_NOISE : ALPHA_COMPARE_OFF);
    GLOBAL_W(DISPLAY_LIST_HOLDER) = (int32_t)list.cursor;
}

void aero_set_material_bytes(uint8_t* rdram, recomp_context* ctx) {
    enum { BYTE_COUNT = 15, REGISTER_COUNT = 4, STACK_ARGUMENTS = 0x10, LOW_BYTE = 3 };
    const int8_t registers[REGISTER_COUNT] = {(int8_t)ctx->r4, (int8_t)ctx->r5, (int8_t)ctx->r6, (int8_t)ctx->r7};
    for (int32_t i = 0; i < BYTE_COUNT; ++i) {
        const int32_t argument = STACK_ARGUMENTS + (i - REGISTER_COUNT) * 4 + LOW_BYTE;
        MEM_B(i * WORD_SIZE, MATERIAL_BYTES) = i < REGISTER_COUNT ? registers[i] : MEM_B(argument, ctx->r29);
    }
}

static void emit_model(uint8_t* rdram, uint32_t w0, uint32_t w1) {
    aero_guest_emit(rdram, MODEL_LIST, w0, w1);
}

static void light_model(uint8_t* rdram, recomp_context* ctx) {
    enum { FIRST_ARGUMENT = 0x10, ARGUMENT_COUNT = 12 };
    static const uint8_t lights[ARGUMENT_COUNT] = {
        255, 255, 255, 23, 88, 87,
        255, 255, 255, 23, 88, 169,
    };
    for (int32_t i = 0; i < ARGUMENT_COUNT; ++i) MEM_W(FIRST_ARGUMENT + i * WORD_SIZE, ctx->r29) = lights[i];
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_directional_lights), GLOBAL_W(MODEL_LIGHTS), 0, 0, 0);
    emit_model(rdram, GFX_PIPE_SYNC, 0);
    emit_model(rdram, GFX_SET_LIGHT_COUNT, TWO_DIRECTIONAL_LIGHTS);
    emit_model(rdram, GFX_SET_FIRST_LIGHT, (uint32_t)GLOBAL_W(MODEL_LIGHTS) + BUILT_LIGHT_FIRST);
    emit_model(rdram, GFX_SET_SECOND_LIGHT, (uint32_t)GLOBAL_W(MODEL_LIGHTS) + BUILT_LIGHT_SECOND);
    emit_model(rdram, GFX_SET_AMBIENT_LIGHT, (uint32_t)GLOBAL_W(MODEL_LIGHTS));
    GLOBAL_W(MODEL_LIGHTS) = (int32_t)ADD32(GLOBAL_W(MODEL_LIGHTS), BUILT_LIGHT_SIZE);
}

static void load_model_palette(uint8_t* rdram, int32_t craft, int32_t paint) {
    enum { PALETTES_PER_CRAFT = 6 };
    const gpr entry = ADD32(MODEL_PALETTES, (craft * PALETTES_PER_CRAFT + paint) * WORD_SIZE);
    emit_model(rdram, GFX_SET_TEXTURE_IMAGE | IMAGE_RGBA16, (uint32_t)POINTEE_W(entry));
    emit_model(rdram, GFX_TILE_SYNC, 0);
    emit_model(rdram, GFX_SET_TILE | PALETTE_LOAD_ADDRESS, GFX_LOADING_TILE);
    emit_model(rdram, GFX_LOAD_SYNC, 0);
    emit_model(rdram, GFX_LOAD_PALETTE, GFX_LOADING_TILE | PALETTE_LAST_COLOR(CI8_LAST_COLOR));
    emit_model(rdram, GFX_PIPE_SYNC, 0);
}

static void multiply_matrices(uint8_t* rdram, recomp_context* ctx, int32_t left, int32_t right) {
    const gpr stack = ctx->r29;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_multiply), ADD32(stack, left), ADD32(stack, right),
                    ADD32(stack, MODEL_MATRIX), 0);
}

static void place_model(uint8_t* rdram, recomp_context* ctx, int32_t craft, gpr position, gpr rotation) {
    const gpr matrix = ADD32(ctx->r29, MODEL_MATRIX);
    const gpr scratch = ADD32(ctx->r29, MODEL_SCRATCH_MATRIX);
    const gpr scale = aero_float_to_word(craft == 0 ? 0.012f : 0.01f);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotation_4), matrix, MEM_W(VECTOR_X, rotation),
                    MEM_W(VECTOR_Y, rotation), MEM_W(VECTOR_Z, rotation));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_translate), scratch, MEM_W(VECTOR_X, position),
                    MEM_W(VECTOR_Y, position), MEM_W(VECTOR_Z, position));
    multiply_matrices(rdram, ctx, MODEL_MATRIX, MODEL_SCRATCH_MATRIX);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_scale), scratch, scale, scale, scale);
    multiply_matrices(rdram, ctx, MODEL_SCRATCH_MATRIX, MODEL_MATRIX);
}

static gpr part_coordinate(uint8_t* rdram, gpr part, int32_t index) {
    return aero_float_to_word((float)ELEMENT_H(part, index));
}

static void place_model_part(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    enum { PART_SIZE = 12, X = 0, Y = 1, Z = 2, PITCH = 3, YAW = 4, ROLL = 5 };
    const gpr part = ADD32(MODEL_PARTS, index * PART_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotation_2), ADD32(ctx->r29, MODEL_MATRIX),
                    part_coordinate(rdram, part, PITCH), part_coordinate(rdram, part, YAW),
                    part_coordinate(rdram, part, ROLL));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_translate), ADD32(ctx->r29, MODEL_SCRATCH_MATRIX),
                    part_coordinate(rdram, part, X), part_coordinate(rdram, part, Y),
                    part_coordinate(rdram, part, Z));
    multiply_matrices(rdram, ctx, MODEL_MATRIX, MODEL_SCRATCH_MATRIX);
}

static void draw_model_list(uint8_t* rdram, recomp_context* ctx, uint32_t matrix_flags, gpr list_entry) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_to_fixed), ADD32(ctx->r29, MODEL_MATRIX),
                    GLOBAL_W(MODEL_MATRICES), 0, 0);
    emit_model(rdram, GFX_MATRIX | MATRIX_FLAGS(matrix_flags), (uint32_t)GLOBAL_W(MODEL_MATRICES));
    GLOBAL_W(MODEL_MATRICES) = (int32_t)ADD32(GLOBAL_W(MODEL_MATRICES), MATRIX_SIZE);
    emit_model(rdram, GFX_CALL_LIST, (uint32_t)POINTEE_W(list_entry));
}

static void begin_model_shadow(uint8_t* rdram) {
    enum { SHADOW_ALPHA = 127 };
    emit_model(rdram, GFX_PIPE_SYNC, 0);
    emit_model(rdram, GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    emit_model(rdram, GFX_SET_GEOMETRY_MODE, GEOMETRY_CULL_BACK | GEOMETRY_DEPTH_TEST);
    emit_model(rdram, GFX_SET_RENDER_MODE, RENDER_DEPTH_CLOUD);
    emit_model(rdram, GFX_SET_ENVIRONMENT_COLOR, aero_rgba(255, 255, 255, SHADOW_ALPHA));
}

void aero_draw_car_model(uint8_t* rdram, recomp_context* ctx) {
    enum {
        FLAGS = DRAW_MODEL_FLAGS + 2, SHADOW = DRAW_MODEL_HAS_SHADOW + 3, PAINT = DRAW_MODEL_PAINT + 3,
        ALPHA = DRAW_MODEL_ALPHA + 3,
        PART_RANGE_SIZE = 2, FIRST_PART = 0, PART_COUNT = 1,
    };
    const gpr list = ctx->r4;
    const gpr matrices = ctx->r5;
    const gpr lights = ctx->r6;
    const int32_t craft = (int32_t)ctx->r7;
    const gpr arguments = ctx->r29;
    const gpr range = ADD32(CRAFT_PART_RANGES, craft * PART_RANGE_SIZE);
    const int32_t first = MEM_BU(FIRST_PART, range);
    const int32_t end = first + MEM_BU(PART_COUNT, range);
    const gpr caller_stack = aero_guest_enter(ctx, MODEL_FRAME);
    GLOBAL_W(MODEL_LIST) = POINTEE_W(list);
    GLOBAL_W(MODEL_MATRICES) = POINTEE_W(matrices);
    GLOBAL_W(MODEL_LIGHTS) = POINTEE_W(lights);
    light_model(rdram, ctx);

    emit_model(rdram, GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    emit_model(rdram, GFX_SET_GEOMETRY_MODE,
               GEOMETRY_LIGHTING | GEOMETRY_CULL_BACK | GEOMETRY_SMOOTH | GEOMETRY_SHADE | GEOMETRY_DEPTH_TEST);
    if ((MEM_HU(FLAGS, arguments) & DRAW_MODEL_FLAG_TRANSLUCENT) != 0) {
        emit_model(rdram, GFX_SET_RENDER_MODE, RENDER_DEPTH_BLENDED);
        emit_model(rdram, GFX_SET_ENVIRONMENT_COLOR, aero_rgba(255, 255, 255, MEM_BU(ALPHA, arguments)));
    } else {
        emit_model(rdram, GFX_SET_RENDER_MODE, RENDER_DEPTH_OPAQUE);
    }
    emit_model(rdram, GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF);
    load_model_palette(rdram, craft, MEM_BU(PAINT, arguments));

    const gpr position = MEM_W(DRAW_MODEL_POSITION, arguments);
    const gpr rotation = MEM_W(DRAW_MODEL_ROTATION, arguments);
    for (int32_t part = first; part < end; ++part) {
        const gpr part_list = ADD32(MODEL_PART_LISTS, part * WORD_SIZE);
        if (part == first) {
            place_model(rdram, ctx, craft, position, rotation);
            draw_model_list(rdram, ctx, MATRIX_FLAG_LOAD, part_list);
        } else {
            place_model_part(rdram, ctx, part);
            draw_model_list(rdram, ctx, MATRIX_FLAG_PUSH, part_list);
            emit_model(rdram, GFX_POP_MATRIX, 0);
        }
    }
    if (MEM_BU(SHADOW, arguments) == 1) {
        begin_model_shadow(rdram);
        place_model(rdram, ctx, craft, MEM_W(DRAW_MODEL_SHADOW_POSITION, arguments), rotation);
        draw_model_list(rdram, ctx, MATRIX_FLAG_LOAD, ADD32(CRAFT_SHADOW_LISTS, craft * WORD_SIZE));
    }
    POINTEE_W(list) = GLOBAL_W(MODEL_LIST);
    POINTEE_W(matrices) = GLOBAL_W(MODEL_MATRICES);
    POINTEE_W(lights) = GLOBAL_W(MODEL_LIGHTS);
    ctx->r29 = caller_stack;
}
