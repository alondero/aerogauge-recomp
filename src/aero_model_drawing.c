#include "aero_display_list.h"
#include "aero_guest_math.h"

#define DISPLAY_LIST_HOLDER   AERO_GUEST(0x8016C508u, 0x80169508u)
#define SPRITE_FORMATS        AERO_GUEST(0x8008B764u, 0x8008B314u)
#define NODE_FORMATS          AERO_GUEST(0x8008CD50u, 0x8008C8F0u)
#define MATERIAL_RENDER_MODES AERO_GUEST(0x8008C9ACu, 0x8008C54Cu)
#define MATERIAL_BYTES        AERO_GUEST(0x8008CD10u, 0x8008C8B0u)

#define SINGLE_BIT_INDEX AERO_ADDR(0x80025840u, 0x80026470u)

#define MODEL_LIST          AERO_GUEST(0x8019DCE0u, 0x8019ACE0u)
#define MODEL_MATRICES      AERO_GUEST(0x8019DCE4u, 0x8019ACE4u)
#define MODEL_LIGHTS        AERO_GUEST(0x8019DCE8u, 0x8019ACE8u)
#define MODEL_PART_RANGES   AERO_GUEST(0x80098618u, 0x80095E88u)
#define MODEL_PARTS         AERO_GUEST(0x80098330u, 0x80095BA0u)
#define MODEL_PART_LISTS    AERO_GUEST(0x8008F728u, 0x8008D688u)
#define MODEL_SHADOW_LISTS  AERO_GUEST(0x8008F700u, 0x8008D660u)
#define MODEL_PALETTES      AERO_GUEST(0x8008F820u, 0x8008D780u)

#define SET_LIGHTS       AERO_ADDR(0x80020190u, 0x80020AB0u)
#define MATRIX_ROTATE_2  AERO_ADDR(0x80024CE0u, 0x800258E0u)
#define MATRIX_ROTATE_4  AERO_ADDR(0x80024E60u, 0x80025A70u)
#define MATRIX_TRANSLATE AERO_ADDR(0x8006B750u, 0x8006C590u)
#define MATRIX_SCALE     AERO_ADDR(0x8006ABB0u, 0x8006B640u)
#define MATRIX_MULTIPLY  AERO_ADDR(0x8006C0C0u, 0x8006CE80u)
#define MATRIX_TO_FIXED  AERO_ADDR(0x8006C230u, 0x8006CFF0u)

enum {
    MATRIX_SIZE = 0x40,
    MATRIX_LOAD = 2,
    MATRIX_PUSH = 4,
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
    TEXTURE_SIZE = 0x24,
    WRAP_CLAMP = 2,

    SPRITE_TEXTURE = 0x00,
    SPRITE_S = 0x04,
    SPRITE_T = 0x06,
    SPRITE_WIDTH = 0x08,
    SPRITE_HEIGHT = 0x0A,

    NODE_FLAGS = 0x04,
    NODE_FLAG_SECOND_TILE = 0x40,
    NODE_TEXTURE = 0x0C,

    FORMAT_COUNT = 10,
    FORMAT_ENTRY_SIZE = 12,
    FORMAT_BYTES_PER_TEXEL = 0,
    FORMAT_CODE = 4,
    FORMAT_SIZE_CODE = 8,
    FORMAT_CI8 = 3,
    FORMAT_CI4 = 4,
    FORMAT_IA4 = 7,
    FORMAT_I4 = 9,
    SIZE_CODE_8_BIT = 1,

    LOAD_TILE = 7,

    MATERIAL_MODE = 0x000F,
    MATERIAL_DECAL = 0x0010,
    MATERIAL_TRANSLUCENT = 0x0020,
    MATERIAL_NO_DEPTH = 0x0040,
    MATERIAL_VARIANT = 0x0080,
    MATERIAL_FOG = 0x8000,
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
    return (uint32_t)aero_guest_result(rdram, ctx, SINGLE_BIT_INDEX, size, 0, 0, 0) & 0xF;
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
    return texture->format == FORMAT_CI4 || texture->format == FORMAT_IA4 || texture->format == FORMAT_I4;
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
    const int32_t line = packed ? area->width >> 1 : aero_float_to_integer((float)area->width * texture->bytes_per_texel);
    const uint32_t tile = LOAD_TILE << 24;
    aero_gfx(list, 0xFD000000u | texture->code | size_code | ((uint32_t)(stride - 1) & 0xFFF), texture->image);
    aero_gfx(list, 0xF5000000u | texture->code | size_code | line_words(line), tile | texture->wrap);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF4000000u | tile_corner(area->s, area->t, s_shift),
             tile | tile_corner(area->s + area->width - 1, area->t + area->height - 1, s_shift));
}

static void set_tile(AeroDisplayList* list, const Texture* texture, uint32_t tile, const TileArea* area) {
    const int32_t line = aero_float_to_integer((float)area->width * texture->bytes_per_texel);
    aero_gfx(list, 0xF5000000u | texture->code | texture->size_code | line_words(line), tile << 24 | texture->wrap);
    aero_gfx(list, 0xF2000000u | tile_corner(area->s, area->t, 2),
             tile << 24 | tile_corner(area->s + area->width - 1, area->t + area->height - 1, 2));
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
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr record = MEM_W(SPRITE_TEXTURE, sprite);
    const Texture texture = read_texture(rdram, ctx, record, SPRITE_FORMATS, area.width, area.height);
    if (texture.format < FORMAT_COUNT) load_tile(&list, &texture, &area);
    aero_gfx_pipe_sync(&list);
    set_tile(&list, &texture, 0, &area);
    MEM_W(0, holder) = (int32_t)list.cursor;
    ctx->r29 = caller_stack;
}

static TileArea node_tile_area(uint8_t* rdram, gpr record, int32_t origin) {
    return (TileArea){
        .s = MEM_H(origin, record),
        .t = MEM_H(origin + 2, record),
        .width = MEM_H(TEXTURE_SIZE, record),
        .height = MEM_H(TEXTURE_SIZE + 2, record),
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
    aero_gfx(list, 0xFD100000u, palette);
    aero_gfx(list, 0xE8000000u, 0);
    aero_gfx(list, 0xF5000100u, 0x07000000u);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF0000000u, 0x07000000u | last_color << 14);
    aero_gfx_pipe_sync(list);
}

static uint32_t palette_mode(int32_t mode) {
    enum { PALETTE_RGBA16 = 0x8000, PALETTE_IA16 = 0xC000 };
    if (mode == 1) return PALETTE_RGBA16;
    return mode == 2 ? PALETTE_IA16 : 0;
}

void aero_load_node_texture(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xE0 };
    const gpr node = ctx->r4;
    const gpr record = ADD32(node, NODE_TEXTURE);
    const TileArea size = node_tile_area(rdram, record, TEXTURE_LOAD_ORIGIN);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const Texture texture = read_texture(rdram, ctx, record, NODE_FORMATS, size.width, size.height);
    ctx->r29 = caller_stack;

    AeroDisplayList list = {rdram, MEM_W(0, DISPLAY_LIST_HOLDER)};
    if (texture.image != 0) load_node_image(rdram, &texture, &list, node, record);
    const uint32_t palette = MEM_W(TEXTURE_PALETTE, record);
    uint32_t mode = 0;
    if (palette != 0) {
        if (texture.format == FORMAT_CI8) load_palette(&list, palette, 255);
        else if (texture.format == FORMAT_CI4) load_palette(&list, palette, 15);
        mode = palette_mode(MEM_W(TEXTURE_PALETTE_MODE, record));
    }
    aero_gfx(&list, 0xBA000E02u, mode);
    MEM_W(0, DISPLAY_LIST_HOLDER) = (int32_t)list.cursor;
}

typedef struct {
    uint32_t first;
    uint32_t second;
    uint32_t cycles;
} RenderMode;

static RenderMode material_render_mode(uint8_t* rdram, uint32_t flags) {
    enum { ENTRY_SIZE = 12, MODES = 6, VARIANTS = 2, BLENDS = 3, FIRST = 4, SECOND = 8, TWO_CYCLES = 2 };
    const int32_t variant = (flags & MATERIAL_VARIANT) != 0;
    const int32_t no_depth = (flags & MATERIAL_NO_DEPTH) != 0;
    const uint32_t blend_flags = flags & (MATERIAL_DECAL | MATERIAL_TRANSLUCENT);
    const int32_t blend = blend_flags == MATERIAL_DECAL ? 1 : blend_flags == MATERIAL_TRANSLUCENT ? 2 : 0;
    const int32_t mode = (flags & MATERIAL_MODE) <= 8 ? (int32_t)(flags & MATERIAL_MODE) : -1;
    switch (mode) {
        case 6: return (RenderMode){0x0C084203u, 0x03024203u, 0};
        case 7:
            if (variant) return (RenderMode){0x00404B50u, 0x00104B50u, 0};
            return (RenderMode){0x00404340u, 0x00104340u, 0};
        case 8: return (RenderMode){0x00404A70u, 0x00104A70u, 0};
        default: break;
    }
    const int32_t index = ((no_depth * BLENDS + blend) * VARIANTS + variant) * MODES + mode;
    const gpr entry = ADD32(MATERIAL_RENDER_MODES, index * ENTRY_SIZE);
    return (RenderMode){
        .first = (uint32_t)MEM_W(FIRST, entry),
        .second = (uint32_t)MEM_W(SECOND, entry),
        .cycles = MEM_BU(0, entry) == TWO_CYCLES ? 0x00100000u : 0,
    };
}

void aero_emit_material(uint8_t* rdram, recomp_context* ctx) {
    enum { ALPHA_NOISE = 3, ALPHA_THRESHOLD = 1, COMBINE_DEFAULT = 0x20, COMBINE_FILTERED = 0x30 };
    const uint32_t flags = (uint16_t)ctx->r4;
    const uint32_t mode = flags & MATERIAL_MODE;
    const int cutout = mode == 4 || mode == 5;
    RenderMode render = material_render_mode(rdram, flags);
    if ((flags & MATERIAL_FOG) != 0) {
        render.cycles = 0x00100000u;
        if (mode == 0 || mode == 2) render.first = (flags & MATERIAL_NO_DEPTH) != 0 ? 0xC8000000u : 0x0C080000u;
    }
    AeroDisplayList list = {rdram, MEM_W(0, DISPLAY_LIST_HOLDER)};
    aero_gfx(&list, 0xBA001402u, render.cycles);
    aero_gfx(&list, 0xB900031Du, render.first | render.second);
    aero_gfx(&list, 0xBA000402u, cutout ? COMBINE_FILTERED : COMBINE_DEFAULT);
    aero_gfx(&list, 0xB9000002u, cutout ? ALPHA_THRESHOLD : mode == 6 ? ALPHA_NOISE : 0);
    MEM_W(0, DISPLAY_LIST_HOLDER) = (int32_t)list.cursor;
}

void aero_set_material_bytes(uint8_t* rdram, recomp_context* ctx) {
    enum { BYTE_COUNT = 15, REGISTER_COUNT = 4, STACK_ARGUMENTS = 0x10, LOW_BYTE = 3 };
    const int8_t registers[REGISTER_COUNT] = {(int8_t)ctx->r4, (int8_t)ctx->r5, (int8_t)ctx->r6, (int8_t)ctx->r7};
    for (int32_t i = 0; i < BYTE_COUNT; ++i) {
        const int32_t argument = STACK_ARGUMENTS + (i - REGISTER_COUNT) * 4 + LOW_BYTE;
        MEM_B(i * 4, MATERIAL_BYTES) = i < REGISTER_COUNT ? registers[i] : MEM_B(argument, ctx->r29);
    }
}

static void emit_model(uint8_t* rdram, uint32_t w0, uint32_t w1) {
    aero_guest_emit(rdram, MODEL_LIST, w0, w1);
}

static void light_model(uint8_t* rdram, recomp_context* ctx) {
    enum { FIRST_ARGUMENT = 0x10, ARGUMENT_COUNT = 12, LIGHTS_SIZE = 0x28, LIGHT_1 = 0x08, LIGHT_2 = 0x18 };
    static const uint8_t lights[ARGUMENT_COUNT] = {
        255, 255, 255, 23, 88, 87,
        255, 255, 255, 23, 88, 169,
    };
    for (int32_t i = 0; i < ARGUMENT_COUNT; ++i) MEM_W(FIRST_ARGUMENT + i * 4, ctx->r29) = lights[i];
    aero_guest_call(rdram, ctx, SET_LIGHTS, MEM_W(0, MODEL_LIGHTS), 0, 0, 0);
    emit_model(rdram, 0xE7000000u, 0);
    emit_model(rdram, 0xBC000002u, 0x80000060u);
    emit_model(rdram, 0x03860010u, (uint32_t)MEM_W(0, MODEL_LIGHTS) + LIGHT_1);
    emit_model(rdram, 0x03880010u, (uint32_t)MEM_W(0, MODEL_LIGHTS) + LIGHT_2);
    emit_model(rdram, 0x038A0010u, (uint32_t)MEM_W(0, MODEL_LIGHTS));
    MEM_W(0, MODEL_LIGHTS) = (int32_t)ADD32(MEM_W(0, MODEL_LIGHTS), LIGHTS_SIZE);
}

static void load_model_palette(uint8_t* rdram, int32_t craft, int32_t paint) {
    enum { PALETTES_PER_CRAFT = 6 };
    const gpr entry = ADD32(MODEL_PALETTES, (craft * PALETTES_PER_CRAFT + paint) * 4);
    emit_model(rdram, 0xFD100000u, (uint32_t)MEM_W(0, entry));
    emit_model(rdram, 0xE8000000u, 0);
    emit_model(rdram, 0xF5000100u, 0x07000000u);
    emit_model(rdram, 0xE6000000u, 0);
    emit_model(rdram, 0xF0000000u, 0x073FC000u);
    emit_model(rdram, 0xE7000000u, 0);
}

static void multiply_matrices(uint8_t* rdram, recomp_context* ctx, int32_t left, int32_t right) {
    const gpr stack = ctx->r29;
    aero_guest_call(rdram, ctx, MATRIX_MULTIPLY, ADD32(stack, left), ADD32(stack, right),
                    ADD32(stack, MODEL_MATRIX), 0);
}

static void place_model(uint8_t* rdram, recomp_context* ctx, int32_t craft, gpr position, gpr rotation) {
    const gpr matrix = ADD32(ctx->r29, MODEL_MATRIX);
    const gpr scratch = ADD32(ctx->r29, MODEL_SCRATCH_MATRIX);
    const gpr scale = aero_float_to_word(craft == 0 ? 0.012f : 0.01f);
    aero_guest_call(rdram, ctx, MATRIX_ROTATE_4, matrix, MEM_W(0, rotation), MEM_W(4, rotation), MEM_W(8, rotation));
    aero_guest_call(rdram, ctx, MATRIX_TRANSLATE, scratch, MEM_W(0, position), MEM_W(4, position),
                    MEM_W(8, position));
    multiply_matrices(rdram, ctx, MODEL_MATRIX, MODEL_SCRATCH_MATRIX);
    aero_guest_call(rdram, ctx, MATRIX_SCALE, scratch, scale, scale, scale);
    multiply_matrices(rdram, ctx, MODEL_SCRATCH_MATRIX, MODEL_MATRIX);
}

static gpr part_coordinate(uint8_t* rdram, gpr part, int32_t index) {
    return aero_float_to_word((float)MEM_H(index * 2, part));
}

static void place_model_part(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    enum { PART_SIZE = 12 };
    const gpr part = ADD32(MODEL_PARTS, index * PART_SIZE);
    aero_guest_call(rdram, ctx, MATRIX_ROTATE_2, ADD32(ctx->r29, MODEL_MATRIX), part_coordinate(rdram, part, 3),
                    part_coordinate(rdram, part, 4), part_coordinate(rdram, part, 5));
    aero_guest_call(rdram, ctx, MATRIX_TRANSLATE, ADD32(ctx->r29, MODEL_SCRATCH_MATRIX),
                    part_coordinate(rdram, part, 0), part_coordinate(rdram, part, 1),
                    part_coordinate(rdram, part, 2));
    multiply_matrices(rdram, ctx, MODEL_MATRIX, MODEL_SCRATCH_MATRIX);
}

static void draw_model_list(uint8_t* rdram, recomp_context* ctx, uint32_t matrix_mode, gpr list_entry) {
    aero_guest_call(rdram, ctx, MATRIX_TO_FIXED, ADD32(ctx->r29, MODEL_MATRIX), MEM_W(0, MODEL_MATRICES), 0, 0);
    emit_model(rdram, 0x01000040u | matrix_mode << 16, (uint32_t)MEM_W(0, MODEL_MATRICES));
    MEM_W(0, MODEL_MATRICES) = (int32_t)ADD32(MEM_W(0, MODEL_MATRICES), MATRIX_SIZE);
    emit_model(rdram, 0x06000000u, (uint32_t)MEM_W(0, list_entry));
}

static void begin_model_shadow(uint8_t* rdram) {
    emit_model(rdram, 0xE7000000u, 0);
    emit_model(rdram, 0xB6000000u, 0x001F3205u);
    emit_model(rdram, 0xB7000000u, 0x00002001u);
    emit_model(rdram, 0xB900031Du, 0x00504B50u);
    emit_model(rdram, 0xFB000000u, 0xFFFFFF7Fu);
}

void aero_draw_car_model(uint8_t* rdram, recomp_context* ctx) {
    enum {
        POSITION = 0x10, ROTATION = 0x14, SHADOW_POSITION = 0x18, FLAGS = 0x1E, SHADOW = 0x23, PAINT = 0x27,
        ALPHA = 0x2B, FLAG_TRANSLUCENT = 2,
    };
    const gpr list = ctx->r4;
    const gpr matrices = ctx->r5;
    const gpr lights = ctx->r6;
    const int32_t craft = (int32_t)ctx->r7;
    const gpr arguments = ctx->r29;
    const gpr range = ADD32(MODEL_PART_RANGES, craft * 2);
    const int32_t first = MEM_BU(0, range);
    const int32_t end = first + MEM_BU(1, range);
    const gpr caller_stack = aero_guest_enter(ctx, MODEL_FRAME);
    MEM_W(0, MODEL_LIST) = MEM_W(0, list);
    MEM_W(0, MODEL_MATRICES) = MEM_W(0, matrices);
    MEM_W(0, MODEL_LIGHTS) = MEM_W(0, lights);
    light_model(rdram, ctx);

    emit_model(rdram, 0xB6000000u, 0x001F3205u);
    emit_model(rdram, 0xB7000000u, 0x00022205u);
    if ((MEM_HU(FLAGS, arguments) & FLAG_TRANSLUCENT) != 0) {
        emit_model(rdram, 0xB900031Du, 0x00504A70u);
        emit_model(rdram, 0xFB000000u, 0xFFFFFF00u | MEM_BU(ALPHA, arguments));
    } else {
        emit_model(rdram, 0xB900031Du, 0x00552078u);
    }
    emit_model(rdram, 0xB9000002u, 0);
    load_model_palette(rdram, craft, MEM_BU(PAINT, arguments));

    const gpr position = MEM_W(POSITION, arguments);
    const gpr rotation = MEM_W(ROTATION, arguments);
    for (int32_t part = first; part < end; ++part) {
        const gpr part_list = ADD32(MODEL_PART_LISTS, part * 4);
        if (part == first) {
            place_model(rdram, ctx, craft, position, rotation);
            draw_model_list(rdram, ctx, MATRIX_LOAD, part_list);
        } else {
            place_model_part(rdram, ctx, part);
            draw_model_list(rdram, ctx, MATRIX_PUSH, part_list);
            emit_model(rdram, 0xBD000000u, 0);
        }
    }
    if (MEM_BU(SHADOW, arguments) == 1) {
        begin_model_shadow(rdram);
        place_model(rdram, ctx, craft, MEM_W(SHADOW_POSITION, arguments), rotation);
        draw_model_list(rdram, ctx, MATRIX_LOAD, ADD32(MODEL_SHADOW_LISTS, craft * 4));
    }
    MEM_W(0, list) = MEM_W(0, MODEL_LIST);
    MEM_W(0, matrices) = MEM_W(0, MODEL_MATRICES);
    MEM_W(0, lights) = MEM_W(0, MODEL_LIGHTS);
    ctx->r29 = caller_stack;
}
