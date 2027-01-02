#include "aero_craft_light.h"

#include <array>
#include <cstdlib>
#include <unordered_map>

#include "aero_craft_light_math.h"
#include "aero_gfx_commands.h"
#include "aero_log.h"
#include "aero_overlay_list.h"
#include "aero_port_seams.h"
#include "aero_race.h"
#include "aero_reserved_memory.h"
#include "aero_settings.h"

namespace aero::craft_light {
namespace {

constexpr int kCars = 8;
constexpr int kViews = 2;
constexpr int kFrames = 2;

std::array<CraftLight, kCars> g_lights;

int car_index(gpr car) {
    const int32_t offset = static_cast<int32_t>(car - CARS);
    return offset >= 0 && offset % CAR_STRIDE == 0 && offset / CAR_STRIDE < kCars ? offset / CAR_STRIDE : -1;
}

bool is_wall_impact(uint32_t flags) {
    const uint32_t level = flags >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
    return level != CONTACT_NONE && level != CONTACT_UNDERSIDE;
}

template <class Byte>
std::array<Byte, 3> load_bytes(uint8_t* rdram, gpr base, int32_t offset) {
    std::array<Byte, 3> bytes;
    for (int32_t i = 0; i < 3; ++i) bytes[i] = static_cast<Byte>(MEM_B(offset + i, base));
    return bytes;
}

template <class Byte>
void store_bytes(uint8_t* rdram, gpr base, int32_t offset, const std::array<Byte, 3>& bytes) {
    for (int32_t i = 0; i < 3; ++i) MEM_B(offset + i, base) = static_cast<int8_t>(bytes[i]);
}

CraftState read_state(uint8_t* rdram, gpr car) {
    const uint32_t flags = static_cast<uint32_t>(MEM_W(CAR_FLAGS, car));
    const bool wall = is_wall_impact(flags);
    CraftState state;
    state.course = MEM_BU(SETUP_COURSE, RACE_SETUP);
    state.clock = static_cast<uint32_t>(MEM_W(RACE_CLOCK, RACE_STATE));
    state.boosting = MEM_BU(CAR_BOOST_TIMER, car) != 0;
    state.grounded = (flags & CAR_FLAG_GROUNDED) != 0;
    state.repairing = (flags & CAR_FLAG_REPAIRING) != 0;
    state.wrecked = (flags & CAR_FLAG_WRECKED) != 0;
    state.touching = wall || (flags & CAR_FLAG_OTHER_CAR) != 0;
    state.forward = overlay::load_vector(rdram, car, CAR_BODY_FORWARD_AXIS);
    state.up = overlay::load_vector(rdram, car, CAR_BODY_UP_AXIS);
    state.contact_normal = overlay::load_vector(rdram, car, wall ? CAR_WALL_NORMAL : CAR_OTHER_CAR_NORMAL);
    state.course_color = load_bytes<uint8_t>(rdram, GLOBAL_W(COURSE_LIGHT), LIGHT_COLOR);
    return state;
}

Settings read_light(uint8_t* rdram, gpr light) {
    return {load_bytes<uint8_t>(rdram, light, LIGHT_AMBIENT), load_bytes<uint8_t>(rdram, light, LIGHT_COLOR),
            load_bytes<int8_t>(rdram, light, LIGHT_DIRECTION), load_bytes<uint8_t>(rdram, light, LIGHT_SECOND_COLOR),
            load_bytes<int8_t>(rdram, light, LIGHT_SECOND_DIRECTION)};
}

void write_light(uint8_t* rdram, gpr light, const Settings& settings) {
    store_bytes(rdram, light, LIGHT_AMBIENT, settings.ambient);
    store_bytes(rdram, light, LIGHT_COLOR, settings.color);
    store_bytes(rdram, light, LIGHT_DIRECTION, settings.direction);
    store_bytes(rdram, light, LIGHT_SECOND_COLOR, settings.second_color);
    store_bytes(rdram, light, LIGHT_SECOND_DIRECTION, settings.second_direction);
}

constexpr uint32_t kImage = RESERVED_REFLECTIONS;
constexpr uint32_t kImageBytes = kReflectionWidth * kReflectionHeight * 2;
constexpr uint32_t kListBytes = 0x1800;
constexpr uint32_t kLists = kImage + kImageBytes;
constexpr uint32_t kMeshes = kLists + kFrames * kViews * kListBytes;

struct Meshes {
    std::unordered_map<uint32_t, uint32_t> copies;
    uint32_t cursor = kMeshes;
    uint32_t clock = 0, course = 0;

    void clear() {
        copies.clear();
        cursor = kMeshes;
    }

    void begin_frame(uint32_t now, uint32_t current_course) {
        if (now < clock || current_course != course) clear();
        clock = now;
        course = current_course;
    }
};

Meshes g_meshes;

enum Command : uint8_t {
    COMMAND_LOAD_VERTICES = 0x04,
    COMMAND_CALL_LIST = 0x06,
    COMMAND_TWO_TRIANGLES = 0xB1,
    COMMAND_END_LIST = 0xB8,
    COMMAND_CULL_LIST = 0xBE,
    COMMAND_TRIANGLE = 0xBF,
};

uint32_t resolve_segment(uint8_t* rdram, uint32_t address) {
    constexpr uint32_t kSegments = 16, kOffset = 0x00FFFFFF;
    const uint32_t segment = address >> 24;
    if (segment == 0 || segment >= kSegments) return address;
    const uint32_t base = static_cast<uint32_t>(ELEMENT_W(SEGMENT_TABLE, segment));
    return (base + (address & kOffset)) | static_cast<uint32_t>(RDRAM_SEGMENT);
}

struct ShapeCopy {
    overlay::Writer out;
    uint32_t commands = 0;
};

bool copy_shape(uint8_t* rdram, uint32_t source, ShapeCopy& copy, int depth) {
    constexpr int kDeepest = 6;
    constexpr uint32_t kMostCommands = 0x4000, kBranch = 1;
    constexpr uint32_t kMemory = RESERVED_MEMORY - static_cast<uint32_t>(RDRAM_SEGMENT);
    source = resolve_segment(rdram, source);
    if (depth > kDeepest || source % DISPLAY_COMMAND_SIZE != 0) return false;
    for (; !copy.out.full() && ++copy.commands <= kMostCommands; source += DISPLAY_COMMAND_SIZE) {
        if (source - static_cast<uint32_t>(RDRAM_SEGMENT) >= kMemory) return false;
        const uint32_t word = static_cast<uint32_t>(POINTEE_W(overlay::pointer(source)));
        const uint32_t argument = static_cast<uint32_t>(MEM_W(DISPLAY_COMMAND_ARGUMENT, overlay::pointer(source)));
        switch (word >> 24) {
            case COMMAND_LOAD_VERTICES:
            case COMMAND_TRIANGLE:
            case COMMAND_TWO_TRIANGLES:
            case COMMAND_CULL_LIST:
                copy.out.command(word, argument);
                break;
            case COMMAND_CALL_LIST:
                if (!copy_shape(rdram, argument, copy, depth + 1)) return false;
                if ((word >> 16 & 0xFF) == kBranch) return true;
                break;
            case COMMAND_END_LIST:
                return true;
            default:
                break;
        }
    }
    return false;
}

uint32_t shape_of(uint8_t* rdram, uint32_t display_list) {
    const auto found = g_meshes.copies.find(display_list);
    if (found != g_meshes.copies.end()) return found->second;
    ShapeCopy copy{{rdram, g_meshes.cursor, RESERVED_REFLECTIONS_END}};
    const uint32_t start = g_meshes.cursor;
    const bool copied = copy_shape(rdram, display_list, copy, 0);
    copy.out.command(GFX_END_LIST, 0);
    const bool usable = copied && !copy.out.full();
    if (usable) g_meshes.cursor = copy.out.cursor();
    else AERO_LOG_WARN("light", "craft list %08X has no reflection\n", display_list);
    return g_meshes.copies[display_list] = usable ? start : 0;
}

void draw_image(uint8_t* rdram) {
    overlay::Writer out(rdram, kImage, kImage + kImageBytes);
    const auto packed = [](ReflectionTexel texel) { return static_cast<uint32_t>(texel.shade) << 8 | texel.alpha; };
    for (int y = 0; y < kReflectionHeight; ++y) {
        for (int x = 0; x < kReflectionWidth; x += 2) {
            out.word(packed(reflection_texel(x, y)) << 16 | packed(reflection_texel(x + 1, y)));
        }
    }
}

void put_direction(overlay::Writer& out, Vector direction) {
    const auto byte = [](float value) { return static_cast<uint32_t>(static_cast<uint8_t>(signed_byte(value))); };
    out.command(0, 0);
    out.command(byte(direction.x) << 24 | byte(direction.y) << 16 | byte(direction.z) << 8, 0);
}

void begin_pass(overlay::Writer& out, uint32_t look) {
    constexpr uint32_t kLookSize = 0x10;
    constexpr uint32_t kAcross = (kReflectionWidth - 1) << 6, kDown = (kReflectionHeight - 1) << 6;
    out.command(GFX_PIPE_SYNC, 0);
    out.command(GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    out.command(GFX_SET_RENDER_MODE, RENDER_DEPTH_TRANSLUCENT_DECAL);
    out.command(GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF);
    out.command(GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    out.command(GFX_SET_TEXTURE_LOD, TEXTURE_LOD_OFF);
    out.command(GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    out.command(COMBINE_TEXTURE_BY_PRIMITIVE_COLORS, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS);
    out.command(GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    out.command(GFX_SET_GEOMETRY_MODE, GEOMETRY_DEPTH_TEST | GEOMETRY_SHADE | GEOMETRY_SMOOTH | GEOMETRY_CULL_BACK |
                                           GEOMETRY_LIGHTING | GEOMETRY_TEXTURE_COORDINATES_FROM_NORMALS);
    overlay::load_image(out, {kImage, kReflectionWidth, kReflectionHeight, 0, 0});
    out.command(GFX_TEXTURE_TILE_ON(0), kAcross << 16 | kDown);
    out.command(GFX_SET_LOOK_AT_X, look);
    out.command(GFX_SET_LOOK_AT_Y, look + kLookSize);
}

bool is_opaque(uint8_t* rdram, gpr node) {
    const uint32_t mode = MEM_HU(NODE_MATERIAL, node) & MATERIAL_MODE;
    return mode == MATERIAL_MODE_OPAQUE || mode == MATERIAL_MODE_CUTOUT;
}

int put_craft(uint8_t* rdram, overlay::Writer& out, gpr car, const Color& tint, float strength) {
    constexpr int kRangeSize = 2, kPartCount = 1;
    const uint32_t craft = MEM_BU(CAR_CRAFT, car);
    if (craft >= CRAFT_COUNT || (MEM_BU(CAR_STATUS, car) & CAR_STATUS_GHOST) != 0) return 0;
    const int parts = MEM_BU(static_cast<int32_t>(craft) * kRangeSize + kPartCount, CRAFT_PART_RANGES);
    const auto level = [](float value) { return static_cast<uint32_t>(value); };
    out.command(GFX_PIPE_SYNC, 0);
    out.command(GFX_SET_PRIMITIVE_COLOR, aero_rgba(level(tint.red), level(tint.green), level(tint.blue), level(strength * 255)));
    bool is_solid = is_opaque(rdram, ADD32(car, CAR_NODES));
    int drawn = 0;
    for (int part = 0; part < parts; ++part) {
        const gpr node = ADD32(car, CAR_NODES + part * NODE_SIZE);
        const uint32_t matrix = static_cast<uint32_t>(MEM_W(NODE_MATRIX_POINTER, node));
        const uint32_t list = static_cast<uint32_t>(MEM_W(NODE_DISPLAY_LISTS, node));
        if (matrix == 0 || list == 0 || (MEM_HU(NODE_FLAGS, node) & NODE_FLAG_HIDDEN) != 0) continue;
        if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_DRAWN) != 0) is_solid = is_opaque(rdram, node);
        if (!is_solid) continue;
        const uint32_t shape = shape_of(rdram, list);
        if (shape == 0) continue;
        out.command(GFX_LOAD_MATRIX, matrix);
        out.command(GFX_CALL_LIST, shape);
        ++drawn;
    }
    return drawn;
}

}

uint32_t reflections(uint8_t* rdram, gpr scene_camera, int view) {
    constexpr uint32_t kLookBytes = 0x20;
    constexpr float kStrength = 0.8f;
    if (aero_setting_int(AERO_SETTING_ENHANCED_CRAFT_LIGHTING) != CRAFT_LIGHTING_REFLECTIVE) return 0;
    const uint32_t frame = static_cast<uint32_t>(GLOBAL_W(FRAME_INDEX)) % kFrames;
    const uint32_t look = kLists + (frame * kViews + static_cast<uint32_t>(view)) * kListBytes;
    const uint32_t start = look + kLookBytes;
    const CourseLook& course = course_look(MEM_BU(SETUP_COURSE, RACE_SETUP));
    g_meshes.begin_frame(static_cast<uint32_t>(MEM_W(RACE_CLOCK, RACE_STATE)), MEM_BU(SETUP_COURSE, RACE_SETUP));
    draw_image(rdram);

    const Vector eye = overlay::load_vector(rdram, scene_camera, SCENE_CAMERA_EYE);
    const LookAt basis = look_at(eye, overlay::load_vector(rdram, scene_camera, SCENE_CAMERA_TARGET),
                                 overlay::load_vector(rdram, scene_camera, SCENE_CAMERA_UP));
    overlay::Writer directions(rdram, look, start);
    put_direction(directions, basis.right);
    put_direction(directions, basis.up);

    overlay::Writer out(rdram, start, look + kListBytes);
    begin_pass(out, look);
    int drawn = 0;
    for (int32_t i = 0; i < SCENE_CAMERA_NODE_COUNT; ++i) {
        const gpr node = MEM_W(FIELD_ELEMENT_W(SCENE_CAMERA_NODES, i), scene_camera);
        const gpr car = ADD32(node, -CAR_NODES);
        if (node == 0 || car_index(car) < 0) continue;
        const float strength = reflection_alpha(length(overlay::load_vector(rdram, node, NODE_POSITION) - eye));
        if (strength > 0) drawn += put_craft(rdram, out, car, course.sky, strength * kStrength);
    }
    out.command(GFX_PIPE_SYNC, 0);
    out.command(GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    out.command(GFX_END_LIST, 0);
    return drawn != 0 && !out.full() ? start : 0;
}

}

extern "C" void aero_craft_light_published(uint8_t* rdram, gpr car, gpr light) {
    using namespace aero::craft_light;
    const int index = car_index(car);
    if (index < 0 || aero_setting_int(AERO_SETTING_ENHANCED_CRAFT_LIGHTING) == CRAFT_LIGHTING_OFF) return;
    const CraftState state = read_state(rdram, car);
    g_lights[index].step(state);
    write_light(rdram, light, g_lights[index].apply(read_light(rdram, light), state));
}
