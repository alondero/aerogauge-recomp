#undef NDEBUG
#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <vector>

#include "recomp.h"
#include "aero_port_seams.h"
#include "aero_region.h"
#include "aero_render_layout.h"

int aero_japan = 0;
static bool full_track_enabled = true;
namespace aero::config {
bool full_track() { return full_track_enabled; }
}

static float output_aspect = 4.0f / 3.0f;
extern "C" uint32_t aero_ws_get_output_aspect_bits(void) {
    uint32_t bits;
    std::memcpy(&bits, &output_aspect, sizeof(bits));
    return bits;
}

extern "C" void aero_register_course_sections(uint8_t*, recomp_context*);
extern "C" void aero_register_course_objects(uint8_t*, recomp_context*);

namespace {
alignas(8) std::array<uint8_t, 0x800000> ram;
constexpr uint32_t self = 0x80500000;
constexpr uint32_t craft = 0x80501000;
constexpr uint32_t map = 0x80400000;
constexpr uint32_t vis = 0x80401000;
constexpr uint32_t groups = 0x80402000;
std::vector<uint32_t> section_dls;
std::array<std::vector<uint32_t>, 3> object_entries;

gpr address(uint32_t a) { return static_cast<int32_t>(a); }
uint32_t word(uint8_t* rdram, uint32_t a) { return MEM_W(0, address(a)); }
void put_word(uint32_t a, uint32_t v) {
    uint8_t* rdram = ram.data();
    MEM_W(0, address(a)) = v;
}
void put_half(uint32_t a, uint16_t v) {
    uint8_t* rdram = ram.data();
    MEM_HU(0, address(a)) = v;
}
void put_byte(uint32_t a, uint8_t v) {
    uint8_t* rdram = ram.data();
    MEM_BU(0, address(a)) = v;
}
uint32_t object_group(uint8_t zone) { return 0x80410000 + zone * 0x2000; }
uint32_t section_dl(uint8_t zone) { return 0x80600000 + zone * 8; }

void setup(uint8_t track, const std::vector<uint8_t>& zones, bool adjacent) {
    ram.fill(0);
    section_dls.clear();
    for (auto& entries : object_entries) entries.clear();
    put_word(self + 8, craft);
    put_byte(AERO_ADDR(0x8013FF9Bu, 0x8013D01Bu), track);
    uint32_t objects = adjacent ? groups + zones.size() * 4 : 0x80404000;
    uint32_t row = AERO_ADDR(0x8008B290u, 0x8008AE40u) + track * 0x14;
    put_word(row, map);
    put_word(row + 4, vis);
    put_word(row + 8, objects);
    put_word(row + 0x10, groups);
    put_word(AERO_ADDR(0x8013FF44u, 0x8013CFC4u), objects);
    put_byte(map, zones.front());
    for (size_t i = 0; i < zones.size(); ++i) {
        uint8_t zone = zones[i];
        put_byte(vis + zone * 3, zone);
        put_byte(vis + zone * 3 + 1, zones[(i + 1) % zones.size()]);
        put_byte(vis + zone * 3 + 2, zones[(i + zones.size() - 1) % zones.size()]);
        uint32_t group = 0x80405000 + zone * 0x20;
        put_word(groups + zone * 4, group);
        put_word(group, section_dl(zone));
        put_word(objects + zone * 4, object_group(zone));
        put_word(object_group(zone), section_dl(zone));
    }
}

uint32_t call(recomp_func_t* fn) {
    recomp_context ctx{};
    ctx.r4 = address(self);
    ctx.r29 = address(0x806FF000);
    fn(ram.data(), &ctx);
    return static_cast<uint32_t>(ctx.r2);
}

void record_section(uint8_t* rdram, recomp_context* ctx) {
    uint32_t dl = word(rdram, ctx->r6);
    if (dl >= 0x80700000) {
        while (word(rdram, dl) != 0xB8000000u) {
            assert(word(rdram, dl) == 0x06000000u);
            section_dls.push_back(word(rdram, dl + 4));
            dl += 8;
        }
    } else {
        section_dls.push_back(dl);
    }
    MEM_W(0, ctx->r4) += 1;
}

void record_object(uint8_t* rdram, recomp_context* ctx) {
    uint16_t type = MEM_HU(4, ctx->r6) & 0xF;
    int list = type == 1 ? 2 : (type == 2 || type == 4 ? 1 : 0);
    object_entries[list].push_back(static_cast<uint32_t>(ctx->r6));
    MEM_W(0, ctx->r4) += 1;
}
void ignore_node(uint8_t*, recomp_context*) {}

void test_sparse_zones() {
    const std::vector<uint8_t> zones{0, 10, 29, 31};
    setup(2, zones, false);
    full_track_enabled = true;
    call(aero_register_course_sections);
    assert(call(aero_register_course_objects) == zones.size() + 3);
    for (uint8_t zone : zones) {
        assert(std::count(section_dls.begin(), section_dls.end(), section_dl(zone)) == 1);
        assert(std::count(object_entries[0].begin(), object_entries[0].end(),
                          object_group(zone)) == 1);
    }

    object_entries[0].clear();
    full_track_enabled = false;
    assert(call(aero_register_course_objects) == 6);
    assert((object_entries[0] == std::vector<uint32_t>{
        object_group(0), object_group(10), object_group(31)}));
}

void test_dense_landmarks() {
    setup(4, {0}, true);
    for (uint32_t i = 0; i < 150; ++i) {
        put_word(object_group(0) + i * 0x28, section_dl(0));
        put_half(object_group(0) + i * 0x28 + 4, (i & 1) ? 8 : 0);
    }
    full_track_enabled = true;
    assert(call(aero_register_course_objects) == 153);
    assert(object_entries[0].size() == 150);
    for (uint32_t i = 0; i < 150; ++i)
        assert(object_entries[0][i] == object_group(0) + i * 0x28);

    object_entries[0].clear();
    assert(call(aero_register_course_objects) == 153);
    assert(object_entries[0].back() == object_group(0) + 149 * 0x28);
}

struct Overlap {
    uint8_t zone;
    uint32_t dl;
};

ptrdiff_t registered(uint32_t dl) {
    return std::count(section_dls.begin(), section_dls.end(), dl);
}

void register_from(uint8_t zone) {
    section_dls.clear();
    put_byte(map, zone);
    call(aero_register_course_sections);
}

void test_overlapping_sections(uint8_t track, const std::vector<Overlap>& overlaps) {
    std::vector<uint8_t> zones{0};
    for (const Overlap& overlap : overlaps) zones.push_back(overlap.zone);
    zones.insert(zones.end(), {25, 26, 27});
    setup(track, zones, false);
    for (const Overlap& overlap : overlaps) {
        const uint32_t group = 0x80405000 + overlap.zone * 0x20;
        put_word(group, overlap.dl);
        put_word(group + 8, section_dl(overlap.zone));
    }

    for (const Overlap& overlap : overlaps) {
        full_track_enabled = true;
        register_from(26);
        assert(registered(overlap.dl) == 0);
        assert(registered(section_dl(overlap.zone)) == 1);
        register_from(overlap.zone);
        assert(registered(overlap.dl) == 1);
        register_from(26);
        assert(registered(overlap.dl) == 0);

        full_track_enabled = false;
        register_from(26);
        assert(registered(overlap.dl) == 0);
        register_from(overlap.zone);
        assert(registered(overlap.dl) == 1);
    }
}
}

void put_float(uint32_t a, float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    put_word(a, bits);
}

constexpr uint32_t culled_view = craft;
constexpr uint32_t scene_camera = self + RACE_CAMERA_SCENE;
constexpr uint32_t root_matrix = 0x80502000;
constexpr uint32_t object_matrix = 0x80502040;

void put_scale(uint32_t matrix, float scale) {
    const uint32_t fixed = static_cast<uint32_t>(scale * 65536.0f);
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t value = i == 3 ? 0x10000u : fixed;
        put_half(matrix + i * 10, static_cast<uint16_t>(value >> 16));
        put_half(matrix + 0x20 + i * 10, static_cast<uint16_t>(value));
    }
}

void look_along_z(float eye_x) {
    const uint32_t matrix = scene_camera + SCENE_CAMERA_VIEW_PROJECTION;
    for (uint32_t i = 0; i < 16; ++i) put_word(matrix + i * 4, 0);
    put_float(matrix, 1.0f);
    put_float(matrix + 5 * 4, 4.0f / 3.0f);
    put_float(matrix + 11 * 4, 1.0f);
    put_float(matrix + 12 * 4, -eye_x);
}

void put_box(uint32_t list, uint32_t vertices, int16_t x, int16_t z, int16_t size) {
    for (uint32_t i = 0; i < 2; ++i) {
        const int16_t offset = i == 0 ? static_cast<int16_t>(-size) : size;
        put_half(vertices + i * 16, static_cast<uint16_t>(x + offset));
        put_half(vertices + i * 16 + 2, static_cast<uint16_t>(offset));
        put_half(vertices + i * 16 + 4, static_cast<uint16_t>(z + offset));
    }
    put_word(list, 0x04000000u | 2u << 10 | (2u * 16u - 1u));
    put_word(list + 4, vertices);
    put_word(list + 8, 0xB8000000u);
}

std::vector<uint32_t> visible_sections(uint32_t bucket) {
    std::vector<uint32_t> lists;
    uint8_t* rdram = ram.data();
    uint32_t dl = aero_full_track_visible_list(bucket);
    for (; dl != 0 && word(rdram, dl) == 0x06000000u; dl += 8) lists.push_back(word(rdram, dl + 4));
    return lists;
}

void test_culled_sections() {
    enum { NEAR, AHEAD, BEHIND, ASIDE, UNKNOWN, ZONES };
    setup(0, {0, 1, 2, 3, 4, 5, 6, 7}, true);
    const auto list = [](uint32_t zone) { return 0x80600000u + zone * 0x40; };
    const auto vertices = [](uint32_t zone) { return 0x80601000u + zone * 0x40; };
    const uint32_t zone_of[ZONES] = {1, 4, 5, 3, 2};
    for (uint32_t zone = 0; zone < 8; ++zone) {
        put_word(0x80405000 + zone * 0x20, list(zone));
        put_box(list(zone), vertices(zone), 0, -8000, 100);
    }
    put_box(list(zone_of[AHEAD]), vertices(zone_of[AHEAD]), 0, 8000, 100);
    put_box(list(zone_of[ASIDE]), vertices(zone_of[ASIDE]), 12000, 8000, 100);
    put_word(list(zone_of[UNKNOWN]), 0x01000000u);

    const uint32_t root = culled_view + COURSE_VIEW_OPAQUE_SECTIONS;
    put_word(root + NODE_MATRIX_POINTER, root_matrix);
    put_scale(root_matrix, 0.5f);
    look_along_z(0.0f);
    output_aspect = 4.0f / 3.0f;
    full_track_enabled = true;

    section_dls.clear();
    call(aero_register_course_sections);
    call(aero_register_course_objects);
    uint8_t* rdram = ram.data();
    uint32_t bucket = 0x80700000;
    while (word(rdram, bucket) != 0x06000000u) bucket += 4;
    assert(visible_sections(bucket).size() == 8);

    aero_full_track_begin_view(rdram, address(scene_camera));
    assert((visible_sections(bucket) == std::vector<uint32_t>{
        list(0), list(1), list(zone_of[UNKNOWN]), list(zone_of[AHEAD]), list(7)}));

    output_aspect = 32.0f / 9.0f;
    aero_full_track_begin_view(rdram, address(scene_camera));
    assert((visible_sections(bucket) == std::vector<uint32_t>{
        list(0), list(1), list(zone_of[UNKNOWN]), list(zone_of[ASIDE]), list(zone_of[AHEAD]), list(7)}));

    aero_full_track_begin_view(rdram, address(scene_camera + 0x1000));
    assert(visible_sections(bucket).size() == 8);
    full_track_enabled = false;
    aero_full_track_begin_view(rdram, address(scene_camera));
    assert(visible_sections(bucket).size() == 8);
}

void test_culled_objects() {
    setup(3, {0, 1, 2, 3, 4, 5, 6, 7}, true);
    const uint32_t list = 0x80600800, far_list = 0x80600840;
    put_box(list, 0x80602000, 0, 0, 100);
    put_box(far_list, 0x80602040, 0, -8000, 100);
    look_along_z(0.0f);
    output_aspect = 4.0f / 3.0f;
    full_track_enabled = true;
    call(aero_register_course_sections);
    call(aero_register_course_objects);
    uint8_t* rdram = ram.data();
    const auto node = [](uint32_t zone) {
        return culled_view + COURSE_VIEW_OPAQUE_OBJECTS + (zone + 1) * NODE_SIZE;
    };
    put_scale(object_matrix, 1.0f);
    for (uint32_t zone = 0; zone < 8; ++zone) {
        put_word(node(zone) + NODE_DISPLAY_LISTS, far_list);
        put_word(node(zone) + NODE_MATRIX_POINTER, object_matrix);
        put_word(node(zone) + NODE_NEXT, zone < 7 ? node(zone + 1) : 0);
    }
    put_word(node(3) + NODE_DISPLAY_LISTS, list);
    put_word(node(6) + NODE_MATRIX_POINTER, 0);

    const auto hidden = [&](uint32_t zone) { return aero_full_track_hides(rdram, address(node(zone))) != 0; };
    assert(!hidden(4));
    aero_full_track_begin_view(rdram, address(scene_camera));
    assert(!hidden(0) && !hidden(1) && !hidden(7));
    assert(!hidden(3) && hidden(2) && hidden(4));
    assert(!hidden(5));
    assert(!hidden(6));
    aero_full_track_begin_view(rdram, 0);
    assert(!hidden(4));
}

recomp_func_t* get_function(int32_t vram) {
    const uint32_t a = static_cast<uint32_t>(vram);
    if (a == AERO_ADDR(0x800077B4u, 0x80007C38u)) return record_section;
    if (a == AERO_ADDR(0x8000791Cu, 0x80007DA8u)) return record_object;
    if (a == AERO_ADDR(0x800078A8u, 0x80007D38u) ||
        a == AERO_ADDR(0x80020504u, 0x80020E54u) ||
        a == AERO_ADDR(0x800204E0u, 0x80020E30u)) return ignore_node;
    assert(false && "Unexpected ROM helper");
    return nullptr;
}

int main(int argc, char** argv) {
    aero_japan = argc > 1 && std::strcmp(argv[1], "jp") == 0;
    test_sparse_zones();
    test_dense_landmarks();
    test_culled_sections();
    test_culled_objects();
    test_overlapping_sections(1, {{13, 0x803903B8u}, {23, 0x80396070u}});
    test_overlapping_sections(2, {{4, AERO_ADDR(0x803C8220u, 0x803C82B0u)}});
    test_overlapping_sections(4, {{9, AERO_ADDR(0x803CD540u, 0x803CD5D0u)}});
}
