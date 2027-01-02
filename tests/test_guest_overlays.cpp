#undef NDEBUG
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

#include "aero_craft_light.h"
#include "aero_display_list_bounds.h"
#include "aero_gfx_commands.h"
#include "aero_guest.h"
#include "aero_hud_telemetry.h"
#include "aero_race.h"
#include "aero_reserved_memory.h"
#include "aero_settings.h"

extern "C" {
#include "aero_hud_capture.h"
int aero_japan = 0;
int aero_mirror_active(uint8_t*) { return 0; }
int32_t aero_race_lap_slot(int32_t lap) { return lap; }
}

namespace {

constexpr uint32_t kCamera = 0x80500000, kLists = 0x80600000, kRoute = 0x80610000;
constexpr uint32_t kVertices = 0x04000C00, kTriangle = 0xBF000000, kCall = 0x06000000;
constexpr uint32_t kEnd = 0xB8000000, kOther = 0xB7000000;
constexpr int kCraft = 2;

alignas(8) std::array<uint8_t, 0x800000> memory;
uint8_t* const rdram = memory.data();

gpr address(uint32_t value) { return static_cast<int32_t>(value); }

struct List {
    uint32_t at;

    List& put(uint32_t word, uint32_t argument = 0) {
        MEM_W(0, address(at)) = static_cast<int32_t>(word);
        MEM_W(4, address(at)) = static_cast<int32_t>(argument);
        at += 8;
        return *this;
    }
};

gpr part(int index) { return ADD32(CARS, CAR_NODES + index * NODE_SIZE); }

void set_part(int index, uint32_t list, uint16_t flags, uint16_t material) {
    MEM_W(NODE_MATRIX_POINTER, part(index)) = static_cast<int32_t>(0x80300000 + index * 0x40);
    MEM_W(NODE_DISPLAY_LISTS, part(index)) = static_cast<int32_t>(list);
    MEM_H(NODE_FLAGS, part(index)) = static_cast<int16_t>(flags);
    MEM_H(NODE_MATERIAL, part(index)) = static_cast<int16_t>(material);
}

void start_scene(int parts) {
    memory.fill(0);
    aero::craft_light::reflections(rdram, address(kCamera), 0);
    MEM_B(CAR_CRAFT, CARS) = kCraft;
    MEM_B(kCraft * 2 + 1, CRAFT_PART_RANGES) = static_cast<int8_t>(parts);
    MEM_W(SCENE_CAMERA_NODES, address(kCamera)) = static_cast<int32_t>(part(0));
    MEM_W(RACE_CLOCK, RACE_STATE) = 100;
}

std::vector<uint32_t> reflected_shapes() {
    std::vector<uint32_t> shapes;
    uint32_t at = aero::craft_light::reflections(rdram, address(kCamera), 0);
    if (at == 0) return shapes;
    for (;; at += 8) {
        const uint32_t word = static_cast<uint32_t>(MEM_W(0, address(at)));
        if (word == kEnd) return shapes;
        if (word == kCall) shapes.push_back(static_cast<uint32_t>(MEM_W(4, address(at))));
    }
}

void restart_race() {
    MEM_W(RACE_CLOCK, RACE_STATE) = 0;
    reflected_shapes();
    MEM_W(RACE_CLOCK, RACE_STATE) = 100;
}

void test_part_materials() {
    start_scene(3);
    for (int i = 0; i < 3; ++i) List{kLists + i * 0x100u}.put(kVertices, 0x80200000).put(kTriangle).put(kEnd);
    set_part(0, kLists, NODE_FLAG_DRAWN, MATERIAL_MODE_OPAQUE);
    set_part(1, kLists + 0x100, 0, MATERIAL_MODE_TRANSLUCENT);
    set_part(2, kLists + 0x200, NODE_FLAG_DRAWN, MATERIAL_MODE_TRANSLUCENT);
    assert(reflected_shapes().size() == 2);
    set_part(0, kLists, NODE_FLAG_DRAWN, MATERIAL_MODE_TRANSLUCENT);
    set_part(1, kLists + 0x100, 0, MATERIAL_MODE_OPAQUE);
    assert(reflected_shapes().empty());
    set_part(2, kLists + 0x200, NODE_FLAG_DRAWN, MATERIAL_MODE_OPAQUE);
    assert(reflected_shapes().size() == 1);
}

void test_copied_lists() {
    start_scene(1);
    ELEMENT_W(SEGMENT_TABLE, 1) = static_cast<int32_t>(kLists);
    List{kLists}.put(kOther, 1).put(kVertices, 0x01000400).put(kCall, 0x01000100).put(kEnd);
    List{kLists + 0x100}.put(kTriangle, 7).put(kEnd);
    set_part(0, 0x01000000, NODE_FLAG_DRAWN, 0);
    const std::vector<uint32_t> shapes = reflected_shapes();
    assert(shapes.size() == 1 && shapes == reflected_shapes());
    const auto word = [&](int index) { return static_cast<uint32_t>(MEM_W(index * 4, address(shapes[0]))); };
    assert(word(0) == kVertices && word(1) == 0x01000400);
    assert(word(2) == kTriangle && word(3) == 7 && word(4) == kEnd);

    set_part(0, 0x01000004, NODE_FLAG_DRAWN, 0);
    assert(reflected_shapes().empty());
    set_part(0, 0x01FFFFF8, NODE_FLAG_DRAWN, 0);
    assert(reflected_shapes().empty());
    List{RESERVED_MEMORY - 8}.put(kOther);
    set_part(0, RESERVED_MEMORY - 8, NODE_FLAG_DRAWN, 0);
    assert(reflected_shapes().empty());
}

void test_branching_lists_end() {
    start_scene(1);
    for (uint32_t depth = 0; depth < 6; ++depth) {
        List list{kLists + depth * 0x1000};
        for (int i = 0; i < 400; ++i) list.put(kCall, kLists + (depth + 1) * 0x1000);
        list.put(kEnd);
    }
    List{kLists + 6 * 0x1000}.put(kOther).put(kEnd);
    set_part(0, kLists, NODE_FLAG_DRAWN, 0);
    assert(reflected_shapes().empty());
}

void test_full_memory() {
    start_scene(2);
    List large{kLists};
    for (int i = 0; i < 12000; ++i) large.put(kTriangle);
    large.put(kEnd);
    List{kLists + 0x20000}.put(kTriangle).put(kEnd);
    set_part(0, kLists, NODE_FLAG_DRAWN, 0);
    set_part(1, kLists + 8, 0, 0);
    assert(reflected_shapes().size() == 1);
    assert(reflected_shapes().size() == 1);
    set_part(1, kLists + 0x20000, 0, 0);
    assert(reflected_shapes().size() == 2);
    set_part(0, kLists + 8, NODE_FLAG_DRAWN, 0);
    assert(reflected_shapes().size() == 1);
    restart_race();
    assert(reflected_shapes().size() == 2);
}

void test_list_bounds() {
    memory.fill(0);
    List{kLists}.put(kVertices, 0x80200000).put(kEnd);
    List{kLists + 0x100}.put(kVertices, 0x80200001).put(kEnd);
    List{kLists + 0x204}.put(kVertices, 0x80200000).put(kEnd);
    MEM_H(0, address(0x80200000)) = -40;
    aero::full_track::ExtentCache extents;
    assert(extents.of(rdram, kLists).known && extents.of(rdram, kLists).box.low.x == -40);
    assert(!extents.of(rdram, kLists + 0x100).known);
    assert(!extents.of(rdram, kLists + 0x204).known);
}

int captured_map_points(uint8_t last_waypoint) {
    static uint32_t clock = 1000;
    memory.fill(0);
    ELEMENT_W(COURSE_ROUTES, 0) = static_cast<int32_t>(kRoute);
    for (int i = 0; i < AERO_HUD_MAP_POINTS; ++i) MEM_H(i * ROUTE_POINT_SIZE, address(kRoute)) = static_cast<int16_t>(i + 1);
    MEM_H((AERO_HUD_MAP_POINTS - 1) * ROUTE_POINT_SIZE, address(kRoute)) = 0;
    MEM_B(RACE_LAST_WAYPOINT, RACE_STATE) = static_cast<int8_t>(last_waypoint);
    MEM_W(CAR_SETTINGS, CARS) = static_cast<int32_t>(kLists);
    MEM_W(RACE_CLOCK, RACE_STATE) = static_cast<int32_t>(--clock);
    aero_hud_capture(rdram);
    static AeroHudMap map;
    aero_hud_latest_map(&map);
    return map.count;
}

void test_route_limits() {
    assert(captured_map_points(254) == AERO_HUD_MAP_POINTS);
    assert(captured_map_points(255) == 0);
    assert(captured_map_points(0) == AERO_HUD_MAP_POINTS);
}

}

int main() {
    aero::options::store(AERO_SETTING_ENHANCED_CRAFT_LIGHTING, CRAFT_LIGHTING_REFLECTIVE);
    aero::options::store(AERO_SETTING_HUD_STYLE, HUD_STYLE_MODERN);
    test_part_materials();
    test_copied_lists();
    test_branching_lists_end();
    test_full_memory();
    test_list_bounds();
    test_route_limits();
    std::puts("PASS guest overlays: part materials, list copies, limits, bounds and routes");
}
