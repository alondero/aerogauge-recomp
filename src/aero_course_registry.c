#include "aero_car_layout.h"
#include "aero_course_record_layout.h"
#include "aero_guest_math.h"
#include "aero_port_seams.h"

typedef struct {
    int32_t nodes, empty_node, counter;
} ObjectList;

static gpr course_row(uint8_t* rdram) {
    return ADD32(COURSE_ROWS, MEM_B(SETUP_COURSE, RACE_SETUP) * COURSE_ROW_SIZE);
}

static gpr camera_view(uint8_t* rdram, gpr camera) {
    return MEM_W(RACE_CAMERA_COURSE_VIEW, camera);
}

static int32_t current_zone(uint8_t* rdram, gpr row, gpr view) {
    return MEM_BU(MEM_HU(COURSE_VIEW_WAYPOINT_INDEX, view), MEM_W(COURSE_ROW_WAYPOINT_ZONES, row));
}

static int32_t visible_zone(uint8_t* rdram, gpr row, int32_t zone, int32_t index) {
    return MEM_BU(zone * VISIBLE_ZONE_COUNT + index, MEM_W(COURSE_ROW_VISIBLE_ZONES, row));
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
    for (int32_t axis = VECTOR_X; axis < VECTOR_SIZE; axis += WORD_SIZE) {
        MEM_W(NODE_DISPLAY_LISTS + axis, node) = 0;
        aero_guest_store_f32(rdram, node, NODE_POSITION + axis, 0.0f);
        aero_guest_store_f32(rdram, node, NODE_ROTATION + axis, 0.0f);
        aero_guest_store_f32(rdram, node, NODE_SCALE + axis, 1.0f);
    }
    ctx->r4 = ADD32(node, NODE_MATRIX);
    AERO_CALL(aero_matrix_identity);
    ctx->r29 = caller_stack;
}

void aero_init_node(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x18 };
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    MEM_W(NODE_NAME, ctx->r4) = (int32_t)ctx->r5;
    MEM_W(NODE_NEXT_ROOT, ctx->r4) = 0;
    AERO_CALL(aero_reset_node);
    ctx->r29 = caller_stack;
}

static uint16_t entry_material(uint16_t flags, uint16_t unassigned) {
    enum { COURSE_MATERIAL = MATERIAL_LIT_SMOOTH | MATERIAL_DEPTH | MATERIAL_FOG };
    uint16_t material = unassigned;
    switch (flags & ENTRY_KIND) {
        case ENTRY_OPAQUE: material = COURSE_MATERIAL | MATERIAL_ANTIALIAS | MATERIAL_MODE_OPAQUE; break;
        case ENTRY_TRANSLUCENT:
            material = COURSE_MATERIAL | MATERIAL_REDUCED_ANTIALIAS | MATERIAL_MODE_TRANSLUCENT;
            break;
        case ENTRY_DECAL: material = COURSE_MATERIAL | MATERIAL_REDUCED_ANTIALIAS | MATERIAL_MODE_DECAL; break;
        case ENTRY_TRANSLUCENT_DECAL:
            material = COURSE_MATERIAL | MATERIAL_REDUCED_ANTIALIAS | MATERIAL_MODE_TRANSLUCENT_DECAL;
            break;
        case ENTRY_CUTOUT: material = COURSE_MATERIAL | MATERIAL_REDUCED_ANTIALIAS | MATERIAL_MODE_CUTOUT; break;
        default: break;
    }
    return (flags & ENTRY_DOUBLE_SIDED) != 0 ? material | MATERIAL_CULL_NONE : material;
}

static gpr next_list_node(uint8_t* rdram, gpr counter, gpr nodes) {
    return ADD32(nodes, (int32_t)((uint32_t)POINTEE_W(counter) * NODE_SIZE));
}

static void set_node_flags(uint8_t* rdram, gpr node, uint16_t set, uint16_t clear) {
    MEM_H(NODE_FLAGS, node) = (int16_t)((MEM_HU(NODE_FLAGS, node) & ~clear) | set);
}

static void append_node(uint8_t* rdram, gpr counter, gpr node, int32_t first) {
    if (POINTEE_W(counter) > first) {
        MEM_W(NODE_NEXT - NODE_SIZE, node) = (int32_t)node;
    }
    MEM_W(NODE_NEXT, node) = 0;
    POINTEE_W(counter) = (int32_t)((uint32_t)POINTEE_W(counter) + 1);
}

void aero_register_section_node(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x08, FRAME_MATERIAL = 0x02 };
    const gpr frame = ADD32(ctx->r29, -FRAME_SIZE);
    const gpr counter = ctx->r4;
    const gpr node = next_list_node(rdram, counter, ctx->r5);
    const gpr entry = ctx->r6;
    MEM_H(NODE_MATERIAL, node) = (int16_t)entry_material(
        MEM_HU(ENTRY_FLAGS, entry), MEM_HU(FRAME_MATERIAL, frame));
    set_node_flags(rdram, node, NODE_FLAG_DRAWN | NODE_FLAG_LIT, 0);
    MEM_W(NODE_DISPLAY_LISTS, node) = MEM_W(ENTRY_DISPLAY_LIST, entry);
    MEM_B(NODE_LIGHT, node) =
        (int8_t)ELEMENT_W(COURSE_LIGHT_SLOTS, MEM_HU(SECTION_ENTRY_LIGHT, entry));
    append_node(rdram, counter, node, 0);
}

void aero_register_object_node(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x28, FRAME_MATERIAL = 0x26 };
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr counter = ctx->r4;
    const gpr node = next_list_node(rdram, counter, ctx->r5);
    const gpr entry = ctx->r6;
    MEM_H(NODE_MATERIAL, node) = (int16_t)entry_material(
        MEM_HU(ENTRY_FLAGS, entry), MEM_HU(FRAME_MATERIAL, ctx->r29));
    set_node_flags(rdram, node, NODE_FLAG_DRAWN | NODE_FLAG_LIT,
                   NODE_FLAG_CUSTOM_COLOR | NODE_FLAG_TEXTURED);
    MEM_W(NODE_DISPLAY_LISTS, node) = MEM_W(ENTRY_DISPLAY_LIST, entry);
    MEM_B(NODE_LIGHT, node) =
        (int8_t)ELEMENT_W(COURSE_LIGHT_SLOTS, MEM_HU(OBJECT_ENTRY_LIGHT, entry));
    MEM_B(NODE_BILLBOARD, node) = 0;

    const int32_t initializer = MEM_W(OBJECT_ENTRY_INITIALIZER, entry);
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
    AERO_CALL(aero_reset_node);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_scale), scale, HALF, HALF, HALF);
    set_node_flags(rdram, node, NODE_FLAG_HAS_MATRIX, 0);
    ctx->r4 = scale;
    ctx->r5 = ADD32(node, NODE_MATRIX);
    AERO_CALL(aero_copy_matrix);
    set_node_flags(rdram, node, NODE_FLAG_LIT, 0);
    MEM_B(NODE_FOG, node) = 0;
    MEM_B(NODE_LIGHT, node) = 0;
    ctx->r29 = caller_stack;
}

static gpr section_group(uint8_t* rdram, gpr row, int32_t zone) {
    return ELEMENT_W(MEM_W(COURSE_ROW_ZONE_SECTIONS, row), zone);
}

static void register_sections(uint8_t* rdram, recomp_context* ctx, gpr camera, gpr row,
                              int32_t zone, gpr opaque, gpr translucent) {
    if (MEM_W(ENTRY_DISPLAY_LIST, section_group(rdram, row, zone)) == 0) return;
    gpr entry = section_group(rdram, row, zone);
    for (int32_t next = SECTION_ENTRY_SIZE; ; next += SECTION_ENTRY_SIZE) {
        const uint32_t type = MEM_HU(ENTRY_FLAGS, entry) & ENTRY_KIND;
        if (type == ENTRY_OPAQUE || type == ENTRY_CUTOUT) {
            ctx->r4 = opaque;
            ctx->r5 = ADD32(camera_view(rdram, camera), COURSE_VIEW_OPAQUE_SECTIONS);
            ctx->r6 = entry;
            AERO_CALL(aero_register_section_node);
        } else if (type == ENTRY_TRANSLUCENT) {
            ctx->r4 = translucent;
            ctx->r5 = ADD32(camera_view(rdram, camera), COURSE_VIEW_TRANSLUCENT_SECTIONS);
            ctx->r6 = entry;
            AERO_CALL(aero_register_section_node);
        }
        entry = ADD32(section_group(rdram, row, zone), next);
        if (MEM_W(ENTRY_DISPLAY_LIST, entry) == 0) return;
    }
}

void aero_register_course_sections(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x80, FRAME_TRANSLUCENT = 0x6C, FRAME_OPAQUE = 0x70 };
    if (aero_full_track_sections(rdram, ctx)) return;

    const gpr caller_stack = ctx->r29;
    const gpr camera = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr opaque = ADD32(ctx->r29, FRAME_OPAQUE);
    const gpr translucent = ADD32(ctx->r29, FRAME_TRANSLUCENT);
    const gpr row = course_row(rdram);
    const int32_t zone = current_zone(rdram, row, camera_view(rdram, camera));
    POINTEE_W(opaque) = 0;
    POINTEE_W(translucent) = 0;
    for (int32_t i = 0; i < VISIBLE_ZONE_COUNT; ++i) {
        register_sections(rdram, ctx, camera, row, visible_zone(rdram, row, zone, i),
                          opaque, translucent);
    }
    if (POINTEE_W(opaque) == 0) {
        ctx->r4 = ADD32(camera_view(rdram, camera), COURSE_VIEW_OPAQUE_SECTIONS);
        AERO_CALL(aero_reset_section_list);
    }
    if (POINTEE_W(translucent) == 0) {
        ctx->r4 = ADD32(camera_view(rdram, camera), COURSE_VIEW_TRANSLUCENT_SECTIONS);
        AERO_CALL(aero_reset_section_list);
    }
    ctx->r2 = ADD32(POINTEE_W(opaque), POINTEE_W(translucent));
    ctx->r29 = caller_stack;
}

enum { FRAME_TRANSLUCENT_COUNT = 0x54, FRAME_DECAL_COUNT = 0x58, FRAME_OPAQUE_COUNT = 0x5C };

static const ObjectList k_object_lists[] = {
    {COURSE_VIEW_OPAQUE_OBJECTS, COURSE_VIEW_OPAQUE_OBJECTS + NODE_SIZE, FRAME_OPAQUE_COUNT},
    {COURSE_VIEW_DECAL_OBJECTS, COURSE_VIEW_DECAL_OBJECTS + NODE_SIZE, FRAME_DECAL_COUNT},
    {COURSE_VIEW_TRANSLUCENT_OBJECTS, COURSE_VIEW_TRANSLUCENT_OBJECTS + NODE_SIZE, FRAME_TRANSLUCENT_COUNT},
};

static const ObjectList* object_list(uint16_t flags) {
    switch (flags & ENTRY_KIND) {
        case ENTRY_OPAQUE:
        case ENTRY_CUTOUT: return &k_object_lists[0];
        case ENTRY_DECAL:
        case ENTRY_TRANSLUCENT_DECAL: return &k_object_lists[1];
        case ENTRY_TRANSLUCENT: return &k_object_lists[2];
        default: return NULL;
    }
}

static void register_objects(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t zone) {
    gpr entry = ELEMENT_W(GLOBAL_W(COURSE_OBJECT_TABLE), zone);
    if (entry == 0 || MEM_W(ENTRY_DISPLAY_LIST, entry) == 0) return;
    do {
        const ObjectList* list = object_list(MEM_HU(ENTRY_FLAGS, entry));
        if (list != NULL) {
            ctx->r4 = ADD32(ctx->r29, list->counter);
            ctx->r5 = ADD32(camera_view(rdram, camera), list->nodes);
            ctx->r6 = entry;
            AERO_CALL(aero_register_object_node);
        }
        entry = ADD32(entry, OBJECT_ENTRY_SIZE);
    } while (MEM_W(ENTRY_DISPLAY_LIST, entry) != 0);
}

void aero_register_course_objects(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x70, LIST_COUNT = 3 };
    if (GLOBAL_W(COURSE_OBJECT_TABLE) == 0) {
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
            AERO_CALL(aero_reset_node);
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
    enum { FRAME_SIZE = 0x20 };
    const gpr caller_stack = ctx->r29;
    const gpr camera = ctx->r4;
    const gpr view = ctx->r5;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    MEM_W(RACE_CAMERA_COURSE_VIEW, camera) = (int32_t)view;
    if (view != 0) {
        MEM_W(COURSE_VIEW_WAYPOINTS, view) = MEM_W(COURSE_TABLE_WAYPOINTS, GLOBAL_W(COURSE_TABLES));
        MEM_H(COURSE_VIEW_WAYPOINT_INDEX, camera_view(rdram, camera)) = 0;
        MEM_W(COURSE_VIEW_WAYPOINT, camera_view(rdram, camera)) =
            MEM_W(COURSE_TABLE_WAYPOINTS, GLOBAL_W(COURSE_TABLES));
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_init_course_sky));
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_init_course_sections));
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_init_course_objects));
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_register_course_sections));
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_register_course_objects));
    }
    ctx->r29 = caller_stack;
}

void aero_update_camera_course(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x20, SECTIONS = 0, OBJECTS = 1 };
    const gpr caller_stack = ctx->r29;
    const gpr camera = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    if (camera_view(rdram, camera) != 0) {
        if (MEM_B(SETUP_COURSE, RACE_SETUP) == COURSE_BIKINI_ISLAND) {
            call_camera(rdram, ctx, camera, AERO_ENTRY(aero_animate_bikini_lights));
        }
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_advance_camera_waypoint));
        if (ctx->r2 != 0) {
            const gpr view = camera_view(rdram, camera);
            MEM_W(COURSE_VIEW_WAYPOINT, view) = (int32_t)ADD32(
                MEM_W(COURSE_VIEW_WAYPOINTS, view), MEM_HU(COURSE_VIEW_WAYPOINT_INDEX, view) * WAYPOINT_SIZE);
            call_camera(rdram, ctx, camera, AERO_ENTRY(aero_register_course_sections));
            ELEMENT_W(REGISTERED_COUNTS, SECTIONS) = (int32_t)ctx->r2;
        }
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_register_course_objects));
        ELEMENT_W(REGISTERED_COUNTS, OBJECTS) = (int32_t)ctx->r2;
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_update_course_sky));
        call_camera(rdram, ctx, camera, AERO_ENTRY(aero_update_car_visibility));
    }
    ctx->r29 = caller_stack;
}
