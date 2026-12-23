#include "aero_guest.h"
#include "aero_port_seams.h"

#define COURSE_TRACK       AERO_GUEST(0x8013FF9Bu, 0x8013D01Bu)
#define COURSE_ROWS        AERO_GUEST(0x8008B290u, 0x8008AE40u)
#define COURSE_OBJECTS     AERO_GUEST(0x8013FF44u, 0x8013CFC4u)
#define COURSE_PATH        AERO_GUEST(0x8013FF68u, 0x8013CFE8u)
#define RACE_STATE         AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define MATERIAL_PALETTES  AERO_GUEST(0x8008B494u, 0x8008B044u)
#define REGISTERED_COUNTS  AERO_GUEST(0x8010CA30u, 0x80109B20u)

enum {
    COURSE_ROW_SIZE = 0x14,
    ROW_SECTION_ZONES = 0x00,
    ROW_VISIBLE_ZONES = 0x04,
    ROW_SECTION_GROUPS = 0x10,
    VISIBLE_ZONE_COUNT = 3,
    WAYPOINT_SIZE = 0x8C,

    CAMERA_VIEW = 0x08,
    VIEW_PATH = 0x00,
    VIEW_WAYPOINT_INDEX = 0x04,
    VIEW_WAYPOINT = 0x08,
    VIEW_OPAQUE_SECTIONS = 0xC4,
    VIEW_BLENDED_SECTIONS = 0x2BE4,

    SECTION_ENTRY_SIZE = 0x08,
    OBJECT_ENTRY_SIZE = 0x28,
    ENTRY_DISPLAY_LIST = 0x00,
    ENTRY_FLAGS = 0x04,
    ENTRY_TYPE_MASK = 0x0F,
    ENTRY_ALTERNATE_MATERIAL = 0x10,
    SECTION_PALETTE = 0x06,
    OBJECT_INITIALIZER = 0x20,
    OBJECT_PALETTE = 0x26,

    NODE_SIZE = 0xB8,
    NODE_HANDLER = 0x00,
    NODE_FLAGS = 0x04,
    NODE_MATERIAL = 0x06,
    NODE_BILLBOARD = 0x08,
    NODE_FOG = 0x09,
    NODE_LIGHT = 0x0A,
    NODE_COLOR = 0x34,
    NODE_TRANSLATION = 0x38,
    NODE_ROTATION = 0x44,
    NODE_SCALE = 0x50,
    NODE_MATRIX = 0x5C,
    NODE_MATRIX_POINTER = 0x9C,
    NODE_CHILD = 0xA0,
    NODE_NEXT = 0xA4,
    NODE_NEXT_ROOT = 0xA8,
    NODE_DISPLAY_LISTS = 0xAC,

    NODE_DRAWN = 0x01,
    NODE_HAS_MATRIX = 0x02,
    NODE_VISIBLE = 0x04,
    NODE_CUSTOM_COLOR = 0x10,
    NODE_GENERATED_TEXTURE = 0x20,
};

typedef struct {
    int32_t nodes, empty_node, counter;
} ObjectList;

static gpr course_row(uint8_t* rdram) {
    return ADD32(COURSE_ROWS, MEM_B(0, COURSE_TRACK) * COURSE_ROW_SIZE);
}

static gpr camera_view(uint8_t* rdram, gpr camera) {
    return MEM_W(CAMERA_VIEW, camera);
}

static int32_t current_zone(uint8_t* rdram, gpr row, gpr view) {
    return MEM_BU(MEM_HU(VIEW_WAYPOINT_INDEX, view), MEM_W(ROW_SECTION_ZONES, row));
}

static int32_t visible_zone(uint8_t* rdram, gpr row, int32_t zone, int32_t index) {
    return MEM_BU(zone * VISIBLE_ZONE_COUNT + index, MEM_W(ROW_VISIBLE_ZONES, row));
}

void aero_reset_node(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x18 };
    const gpr caller_stack = ctx->r29;
    const gpr node = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    MEM_H(NODE_FLAGS, node) = 0;
    MEM_H(NODE_MATERIAL, node) = 0;
    MEM_B(NODE_BILLBOARD, node) = 0;
    MEM_B(NODE_FOG, node) = -1;
    MEM_B(NODE_LIGHT, node) = -1;
    MEM_W(NODE_CHILD, node) = 0;
    MEM_W(NODE_NEXT, node) = 0;
    MEM_W(NODE_MATRIX_POINTER, node) = 0;
    MEM_W(NODE_COLOR, node) = -1;
    for (int32_t axis = 0; axis < 12; axis += 4) {
        MEM_W(NODE_DISPLAY_LISTS + axis, node) = 0;
        aero_guest_store_f32(rdram, node, NODE_TRANSLATION + axis, 0.0f);
        aero_guest_store_f32(rdram, node, NODE_ROTATION + axis, 0.0f);
        aero_guest_store_f32(rdram, node, NODE_SCALE + axis, 1.0f);
    }
    ctx->r4 = ADD32(node, NODE_MATRIX);
    AERO_CALL(0x8006C330u, 0x8006D0F0u);
    ctx->r29 = caller_stack;
}

void aero_init_node(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x18 };
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    MEM_W(NODE_HANDLER, ctx->r4) = (int32_t)ctx->r5;
    MEM_W(NODE_NEXT_ROOT, ctx->r4) = 0;
    AERO_CALL(0x80020504u, 0x80020E54u);
    ctx->r29 = caller_stack;
}

static uint16_t entry_material(uint16_t flags, uint16_t unassigned) {
    uint16_t material = unassigned;
    switch (flags & ENTRY_TYPE_MASK) {
        case 0: material = 0x18D0; break;
        case 1: material = 0x18E2; break;
        case 2: material = 0x18E1; break;
        case 4: material = 0x18E3; break;
        case 8: material = 0x18E4; break;
        default: break;
    }
    return (flags & ENTRY_ALTERNATE_MATERIAL) != 0 ? material | 0x100 : material;
}

static gpr arena_node(uint8_t* rdram, gpr counter, gpr nodes) {
    return ADD32(nodes, (int32_t)((uint32_t)MEM_W(0, counter) * NODE_SIZE));
}

static void set_node_flags(uint8_t* rdram, gpr node, uint16_t set, uint16_t clear) {
    MEM_H(NODE_FLAGS, node) = (int16_t)((MEM_HU(NODE_FLAGS, node) & ~clear) | set);
}

static void append_node(uint8_t* rdram, gpr counter, gpr node, int32_t first) {
    if (MEM_W(0, counter) > first) {
        MEM_W(NODE_NEXT - NODE_SIZE, node) = (int32_t)node;
    }
    MEM_W(NODE_NEXT, node) = 0;
    MEM_W(0, counter) = (int32_t)((uint32_t)MEM_W(0, counter) + 1);
}

void aero_register_section_node(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x08, FRAME_MATERIAL = 0x02 };
    const gpr frame = ADD32(ctx->r29, -FRAME_SIZE);
    const gpr counter = ctx->r4;
    const gpr node = arena_node(rdram, counter, ctx->r5);
    const gpr entry = ctx->r6;
    MEM_H(NODE_MATERIAL, node) = (int16_t)entry_material(
        MEM_HU(ENTRY_FLAGS, entry), MEM_HU(FRAME_MATERIAL, frame));
    set_node_flags(rdram, node, NODE_DRAWN | NODE_VISIBLE, 0);
    MEM_W(NODE_DISPLAY_LISTS, node) = MEM_W(ENTRY_DISPLAY_LIST, entry);
    MEM_B(NODE_LIGHT, node) =
        (int8_t)MEM_W(MEM_HU(SECTION_PALETTE, entry) * 4, MATERIAL_PALETTES);
    append_node(rdram, counter, node, 0);
}

void aero_register_object_node(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x28, FRAME_MATERIAL = 0x26 };
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr counter = ctx->r4;
    const gpr node = arena_node(rdram, counter, ctx->r5);
    const gpr entry = ctx->r6;
    MEM_H(NODE_MATERIAL, node) = (int16_t)entry_material(
        MEM_HU(ENTRY_FLAGS, entry), MEM_HU(FRAME_MATERIAL, ctx->r29));
    set_node_flags(rdram, node, NODE_DRAWN | NODE_VISIBLE,
                   NODE_CUSTOM_COLOR | NODE_GENERATED_TEXTURE);
    MEM_W(NODE_DISPLAY_LISTS, node) = MEM_W(ENTRY_DISPLAY_LIST, entry);
    MEM_B(NODE_LIGHT, node) =
        (int8_t)MEM_W(MEM_HU(OBJECT_PALETTE, entry) * 4, MATERIAL_PALETTES);
    MEM_B(NODE_BILLBOARD, node) = 0;

    const int32_t initializer = MEM_W(OBJECT_INITIALIZER, entry);
    if (initializer != 0) {
        ctx->r4 = node;
        ctx->r5 = entry;
        ctx->r6 = RACE_STATE;
        LOOKUP_FUNC(initializer)(rdram, ctx);
    }
    append_node(rdram, counter, node, 1);
    ctx->r29 = caller_stack;
}

void aero_reset_section_list(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x60, FRAME_SCALE_MATRIX = 0x20, HALF = 0x3F000000 };
    const gpr caller_stack = ctx->r29;
    const gpr node = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr scale = ADD32(ctx->r29, FRAME_SCALE_MATRIX);
    AERO_CALL(0x80020504u, 0x80020E54u);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x8006ABB0u, 0x8006B640u), scale, HALF, HALF, HALF);
    set_node_flags(rdram, node, NODE_HAS_MATRIX, 0);
    ctx->r4 = scale;
    ctx->r5 = ADD32(node, NODE_MATRIX);
    AERO_CALL(0x800241F0u, 0x80024D90u);
    set_node_flags(rdram, node, NODE_VISIBLE, 0);
    MEM_B(NODE_FOG, node) = 0;
    MEM_B(NODE_LIGHT, node) = 0;
    ctx->r29 = caller_stack;
}

static gpr section_group(uint8_t* rdram, gpr row, int32_t zone) {
    return MEM_W(zone * 4, MEM_W(ROW_SECTION_GROUPS, row));
}

static void register_sections(uint8_t* rdram, recomp_context* ctx, gpr camera, gpr row,
                              int32_t zone, gpr opaque, gpr blended) {
    if (MEM_W(ENTRY_DISPLAY_LIST, section_group(rdram, row, zone)) == 0) return;
    gpr entry = section_group(rdram, row, zone);
    for (int32_t next = SECTION_ENTRY_SIZE; ; next += SECTION_ENTRY_SIZE) {
        const uint32_t type = MEM_HU(ENTRY_FLAGS, entry) & ENTRY_TYPE_MASK;
        if (type == 0 || type == 8) {
            ctx->r4 = opaque;
            ctx->r5 = ADD32(camera_view(rdram, camera), VIEW_OPAQUE_SECTIONS);
            ctx->r6 = entry;
            AERO_CALL(0x800077B4u, 0x80007C38u);
        } else if (type == 1) {
            ctx->r4 = blended;
            ctx->r5 = ADD32(camera_view(rdram, camera), VIEW_BLENDED_SECTIONS);
            ctx->r6 = entry;
            AERO_CALL(0x800077B4u, 0x80007C38u);
        }
        entry = ADD32(section_group(rdram, row, zone), next);
        if (MEM_W(ENTRY_DISPLAY_LIST, entry) == 0) return;
    }
}

void aero_register_course_sections(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x80, FRAME_BLENDED = 0x6C, FRAME_OPAQUE = 0x70 };
    if (aero_full_track_sections(rdram, ctx)) return;

    const gpr caller_stack = ctx->r29;
    const gpr camera = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr opaque = ADD32(ctx->r29, FRAME_OPAQUE);
    const gpr blended = ADD32(ctx->r29, FRAME_BLENDED);
    const gpr row = course_row(rdram);
    const int32_t zone = current_zone(rdram, row, camera_view(rdram, camera));
    MEM_W(0, opaque) = 0;
    MEM_W(0, blended) = 0;
    for (int32_t i = 0; i < VISIBLE_ZONE_COUNT; ++i) {
        register_sections(rdram, ctx, camera, row, visible_zone(rdram, row, zone, i),
                          opaque, blended);
    }
    if (MEM_W(0, opaque) == 0) {
        ctx->r4 = ADD32(camera_view(rdram, camera), VIEW_OPAQUE_SECTIONS);
        AERO_CALL(0x800078A8u, 0x80007D38u);
    }
    if (MEM_W(0, blended) == 0) {
        ctx->r4 = ADD32(camera_view(rdram, camera), VIEW_BLENDED_SECTIONS);
        AERO_CALL(0x800078A8u, 0x80007D38u);
    }
    ctx->r2 = ADD32(MEM_W(0, opaque), MEM_W(0, blended));
    ctx->r29 = caller_stack;
}

static const ObjectList k_object_lists[] = {
    {0x5704, 0x57BC, 0x5C},
    {0x8224, 0x82DC, 0x58},
    {0xAD44, 0xADFC, 0x54},
};

static const ObjectList* object_list(uint16_t flags) {
    switch (flags & ENTRY_TYPE_MASK) {
        case 0:
        case 8: return &k_object_lists[0];
        case 2:
        case 4: return &k_object_lists[1];
        case 1: return &k_object_lists[2];
        default: return NULL;
    }
}

static void register_objects(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t zone) {
    gpr entry = MEM_W(zone * 4, MEM_W(0, COURSE_OBJECTS));
    if (entry == 0 || MEM_W(ENTRY_DISPLAY_LIST, entry) == 0) return;
    do {
        const ObjectList* list = object_list(MEM_HU(ENTRY_FLAGS, entry));
        if (list != NULL) {
            ctx->r4 = ADD32(ctx->r29, list->counter);
            ctx->r5 = ADD32(camera_view(rdram, camera), list->nodes);
            ctx->r6 = entry;
            AERO_CALL(0x8000791Cu, 0x80007DA8u);
        }
        entry = ADD32(entry, OBJECT_ENTRY_SIZE);
    } while (MEM_W(ENTRY_DISPLAY_LIST, entry) != 0);
}

void aero_register_course_objects(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x70, LIST_COUNT = 3 };
    if (MEM_W(0, COURSE_OBJECTS) == 0) {
        ctx->r2 = 0;
        return;
    }
    if (aero_full_track_objects(rdram, ctx)) return;

    const gpr caller_stack = ctx->r29;
    const gpr camera = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr row = course_row(rdram);
    const int32_t zone = current_zone(rdram, row, camera_view(rdram, camera));
    for (int32_t i = 0; i < LIST_COUNT; ++i) {
        MEM_W(k_object_lists[i].counter, ctx->r29) = 1;
    }
    for (int32_t i = 0; i < VISIBLE_ZONE_COUNT; ++i) {
        register_objects(rdram, ctx, camera, visible_zone(rdram, row, zone, i));
    }
    for (int32_t i = 0; i < LIST_COUNT; ++i) {
        if (MEM_W(k_object_lists[i].counter, ctx->r29) == 1) {
            ctx->r4 = ADD32(camera_view(rdram, camera), k_object_lists[i].empty_node);
            AERO_CALL(0x80020504u, 0x80020E54u);
        }
    }
    uint32_t total = 0;
    for (int32_t i = 0; i < LIST_COUNT; ++i) {
        total += (uint32_t)MEM_W(k_object_lists[i].counter, ctx->r29);
    }
    ctx->r2 = (gpr)(int32_t)total;
    ctx->r29 = caller_stack;
}

static void call_camera(uint8_t* rdram, recomp_context* ctx, gpr camera, uint32_t function) {
    ctx->r4 = camera;
    LOOKUP_FUNC(function)(rdram, ctx);
}

void aero_attach_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x20, PATH_WAYPOINTS = 0x04 };
    const gpr caller_stack = ctx->r29;
    const gpr camera = ctx->r4;
    const gpr view = ctx->r5;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    MEM_W(CAMERA_VIEW, camera) = (int32_t)view;
    if (view != 0) {
        MEM_W(VIEW_PATH, view) = MEM_W(PATH_WAYPOINTS, MEM_W(0, COURSE_PATH));
        MEM_H(VIEW_WAYPOINT_INDEX, camera_view(rdram, camera)) = 0;
        MEM_W(VIEW_WAYPOINT, camera_view(rdram, camera)) =
            MEM_W(PATH_WAYPOINTS, MEM_W(0, COURSE_PATH));
        call_camera(rdram, ctx, camera, AERO_ADDR(0x800063D0u, 0x800066B0u));
        call_camera(rdram, ctx, camera, AERO_ADDR(0x8000644Cu, 0x80006730u));
        call_camera(rdram, ctx, camera, AERO_ADDR(0x80006564u, 0x80006844u));
        call_camera(rdram, ctx, camera, AERO_ADDR(0x80007150u, 0x8000757Cu));
        call_camera(rdram, ctx, camera, AERO_ADDR(0x80007310u, 0x80007758u));
    }
    ctx->r29 = caller_stack;
}

void aero_update_camera_course(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x20, BIKINI_ISLAND = 1 };
    const gpr caller_stack = ctx->r29;
    const gpr camera = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    if (camera_view(rdram, camera) != 0) {
        if (MEM_B(0, COURSE_TRACK) == BIKINI_ISLAND) {
            call_camera(rdram, ctx, camera, AERO_ADDR(0x80006888u, 0x80006B60u));
        }
        call_camera(rdram, ctx, camera, AERO_ADDR(0x80006704u, 0x800069E0u));
        if (ctx->r2 != 0) {
            const gpr view = camera_view(rdram, camera);
            MEM_W(VIEW_WAYPOINT, view) = (int32_t)ADD32(
                MEM_W(VIEW_PATH, view), MEM_HU(VIEW_WAYPOINT_INDEX, view) * WAYPOINT_SIZE);
            call_camera(rdram, ctx, camera, AERO_ADDR(0x80007150u, 0x8000757Cu));
            MEM_W(0, REGISTERED_COUNTS) = (int32_t)ctx->r2;
        }
        call_camera(rdram, ctx, camera, AERO_ADDR(0x80007310u, 0x80007758u));
        MEM_W(4, REGISTERED_COUNTS) = (int32_t)ctx->r2;
        call_camera(rdram, ctx, camera, AERO_ADDR(0x80006FE0u, 0x800073E0u));
        call_camera(rdram, ctx, camera, AERO_ADDR(0x80007538u, 0x80007980u));
    }
    ctx->r29 = caller_stack;
}
