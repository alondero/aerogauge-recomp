
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "recomp.h"

#include "aero_config.h"
#include "aero_display_list_bounds.h"
#include "aero_full_track_culling.h"
#include "aero_full_track_policy.h"
#include "aero_log.h"
#include "aero_port_seams.h"
#include "aero_reserved_memory.h"
#include "aero_guest.h"
#include "aero_display_list.h"

extern "C" uint32_t aero_ws_get_output_aspect_bits(void);

#define register_section LOOKUP_FUNC(AERO_ENTRY(aero_register_section_node))
#define reset_sections LOOKUP_FUNC(AERO_ENTRY(aero_reset_section_list))
#define rom_register_object LOOKUP_FUNC(AERO_ENTRY(aero_register_object_node))
#define reset_node LOOKUP_FUNC(AERO_ENTRY(aero_reset_node))
#define init_node LOOKUP_FUNC(AERO_ENTRY(aero_init_node))

namespace {

constexpr uint32_t REAL_SLOTS = 47;

enum ObjectList { OPAQUE_OBJECTS, DECAL_OBJECTS, TRANSLUCENT_OBJECTS, OBJECT_LIST_COUNT };
enum SectionList { OPAQUE_SECTIONS, TRANSLUCENT_SECTIONS };

constexpr uint32_t OBJECT_LISTS[OBJECT_LIST_COUNT] = {
    COURSE_VIEW_OPAQUE_OBJECTS, COURSE_VIEW_DECAL_OBJECTS, COURSE_VIEW_TRANSLUCENT_OBJECTS,
};

constexpr uint32_t RES_BASE     = RESERVED_FULL_TRACK;
constexpr uint32_t RES_COUNTERS = RES_BASE;
constexpr uint32_t OPAQUE_SECTION_COUNTER      = RES_COUNTERS;
constexpr uint32_t TRANSLUCENT_SECTION_COUNTER = RES_COUNTERS + 4;
constexpr uint32_t OPAQUE_OBJECT_COUNTER       = RES_COUNTERS + 8;
constexpr uint32_t DECAL_OBJECT_COUNTER        = RES_COUNTERS + 12;
constexpr uint32_t TRANSLUCENT_OBJECT_COUNTER  = RES_COUNTERS + 16;
constexpr uint32_t RES_SIDE     = RES_BASE + 0x40;
constexpr uint32_t SIDE_SLOTS   = 128;
constexpr uint32_t MAX_VIEWS    = 4;
constexpr uint32_t SIDE_ARENA_BYTES = SIDE_SLOTS * NODE_SIZE;
constexpr uint32_t RES_FAKES    = RES_SIDE + MAX_VIEWS * OBJECT_LIST_COUNT * SIDE_ARENA_BYTES;
constexpr uint32_t MAX_BUCKETS  = 16;
constexpr uint32_t FAKE_ENTRY_SIZE = 0x28;
constexpr uint32_t RES_DLS      = RES_FAKES + MAX_BUCKETS * FAKE_ENTRY_SIZE;
constexpr uint32_t RES_END      = RESERVED_FULL_TRACK_END;
constexpr uint32_t CULL_FRAMES  = 2;
constexpr uint32_t CULL_ARENA_BYTES = 0x4000;
constexpr uint32_t RES_CULLED   = RES_END - CULL_FRAMES * MAX_VIEWS * CULL_ARENA_BYTES;
constexpr uint32_t BANK_SPAN    = (RES_CULLED - RES_FAKES) / 2;

constexpr int MAX_ZONES = 64;

bool is_env_knob_enabled(const char* name) {
    const char* v = std::getenv(name);
    return v == nullptr || v[0] == '\0' || !(v[0] == '0' && v[1] == '\0');
}
uint64_t zone_mask() {
    static uint64_t mask = [] {
        const char* v = std::getenv("AERO_FT_ZONE_MASK");
        return v && v[0] ? std::strtoull(v, nullptr, 16) : ~0ull;
    }();
    return mask;
}
bool zone_enabled(uint8_t z) { return z >= 64 || (zone_mask() >> z) & 1; }

gpr A(uint32_t v) { return (gpr)(int32_t)v; }

uint32_t rw(uint8_t* rdram, uint32_t a)  { return (uint32_t)POINTEE_W(A(a)); }
void     ww(uint8_t* rdram, uint32_t a, uint32_t v) { POINTEE_W(A(a)) = (int32_t)v; }
uint16_t rhu(uint8_t* rdram, uint32_t a) { return POINTEE_HU(A(a)); }
void     whu(uint8_t* rdram, uint32_t a, uint16_t v) { POINTEE_HU(A(a)) = v; }
int8_t   rb(uint8_t* rdram, uint32_t a)  { return POINTEE_B(A(a)); }
uint8_t  rbu(uint8_t* rdram, uint32_t a) { return POINTEE_BU(A(a)); }

bool vptr(uint32_t v) {
    return (v & 0xFF000003u) == 0x80000000u && (v & 0x00FFFFFFu) < (RES_BASE & 0x00FFFFFFu);
}

void call3(uint8_t* rdram, recomp_context* ctx,
           void (*fn)(uint8_t*, recomp_context*), uint32_t a0, uint32_t a1, uint32_t a2) {
    ctx->r4 = A(a0); ctx->r5 = A(a1); ctx->r6 = A(a2);
    fn(rdram, ctx);
}
void call1(uint8_t* rdram, recomp_context* ctx,
           void (*fn)(uint8_t*, recomp_context*), uint32_t a0) {
    ctx->r4 = A(a0);
    fn(rdram, ctx);
}

struct CourseKey {
    int32_t track = -1;
    uint32_t map = 0, vis = 0, zoneobj = 0, dlgroups = 0;
    bool operator==(const CourseKey& o) const {
        return track == o.track && map == o.map && vis == o.vis &&
               zoneobj == o.zoneobj && dlgroups == o.dlgroups;
    }
};

struct Section {
    uint32_t display_list;
    uint8_t zone;
};

struct CulledView {
    uint32_t scene_camera = 0;
    aero::full_track::ViewHistory history;
    std::unordered_map<uint32_t, uint8_t> object_zones;
    std::unordered_map<uint32_t, uint32_t> lists;
    uint8_t visible_zones[VISIBLE_ZONE_COUNT] = {};
    uint32_t commands = 0, drawn_commands = 0;
};

struct Bucket {
    uint16_t flags = 0, light = 0;
    int list = 0;
    uint32_t fake_entry = 0;
    std::vector<Section> dls;
};

struct BuiltCourse {
    CourseKey key;
    bool valid = false;
    int zones = 0;
    uint8_t zone_ids[MAX_ZONES] = {};
    std::vector<Bucket> buckets;
    uint32_t views[MAX_VIEWS] = {};
    CulledView culled[MAX_VIEWS];
    aero::full_track::ExtentCache extents;
    int n_views = 0;
    bool side_inited[MAX_VIEWS][OBJECT_LIST_COUNT] = {};
    bool warned_side_overflow = false;
};

BuiltCourse g_course;

int zone_count_adjacent(uint8_t* rdram, const CourseKey& k) {
    if (k.zoneobj <= k.dlgroups) return -1;
    uint32_t gap = k.zoneobj - k.dlgroups;
    if (gap % 4 != 0) return -1;
    uint32_t n = gap / 4;
    if (n < 1 || n > MAX_ZONES) return -1;
    for (uint32_t z = 0; z < n; z++) {
        uint32_t g = rw(rdram, k.dlgroups + z * 4);
        uint32_t o = rw(rdram, k.zoneobj + z * 4);
        if (!vptr(g)) return -1;
        if (o != 0 && !vptr(o)) return -1;
    }
    return (int)n;
}

int zone_closure(uint8_t* rdram, const CourseKey& k, uint8_t seed, uint8_t* out) {
    bool seen[256] = {};
    uint8_t stack[256];
    int sp = 0, n = 0;
    stack[sp++] = seed;
    seen[seed] = true;
    while (sp > 0) {
        uint8_t z = stack[--sp];
        if (n < MAX_ZONES) out[n++] = z;
        for (int i = 0; i < VISIBLE_ZONE_COUNT; i++) {
            uint8_t nz = rbu(rdram, k.vis + (uint32_t)z * VISIBLE_ZONE_COUNT + (uint32_t)i);
            if (!seen[nz]) { seen[nz] = true; if (sp < 256) stack[sp++] = nz; }
        }
    }
    return n;
}

int bucket_list_for(uint16_t flags) {
    uint16_t kind = flags & ENTRY_KIND;
    if (kind == ENTRY_OPAQUE || kind == ENTRY_CUTOUT) return OPAQUE_SECTIONS;
    if (kind == ENTRY_TRANSLUCENT) return TRANSLUCENT_SECTIONS;
    return -1;
}

uint32_t put_command(uint8_t* rdram, uint32_t at, uint32_t command, uint32_t argument) {
    ww(rdram, at, command);
    ww(rdram, at + DISPLAY_COMMAND_ARGUMENT, argument);
    return at + DISPLAY_COMMAND_SIZE;
}

bool build_course(uint8_t* rdram, const CourseKey& k) {
    const bool trace = std::getenv("AERO_FT_TRACE") != nullptr;
    if (trace) { AERO_LOG_INFO("ft", "build_course enter track=%d\n", k.track); std::fflush(stderr); }
    g_course = BuiltCourse{};
    g_course.key = k;

    int zones = zone_count_adjacent(rdram, k);
    uint8_t* zone_ids = g_course.zone_ids;
    if (zones > 0) {
        for (int z = 0; z < zones; z++) zone_ids[z] = (uint8_t)z;
    } else {
        zones = zone_closure(rdram, k, rbu(rdram, k.map), zone_ids);
        AERO_LOG_WARN("fulltrack", "table-adjacency derivation failed; visibility"
                             " closure found %d zones\n", zones);
        if (zones <= 0) return false;
    }
    g_course.zones = zones;
    if (trace) { AERO_LOG_INFO("ft", "zones=%d\n", zones); std::fflush(stderr); }

    int total = 0;
    for (int zi = 0; zi < zones; zi++) {
        if (!zone_enabled(zone_ids[zi])) continue;
        uint32_t g = rw(rdram, k.dlgroups + (uint32_t)zone_ids[zi] * 4);
        if (!vptr(g) || rw(rdram, g) == 0) continue;
        for (uint32_t idx = 0; idx < 512; idx++) {
            uint32_t e = g + idx * SECTION_ENTRY_SIZE;
            uint32_t dl = rw(rdram, e);
            if (dl == 0) break;
            uint16_t flags = rhu(rdram, e + ENTRY_FLAGS), light = rhu(rdram, e + SECTION_ENTRY_LIGHT);
            int list = bucket_list_for(flags);
            if (list < 0 || !vptr(dl)) continue;
            if (aero::full_track::pvs_gated_section(
                    static_cast<uint8_t>(k.track), zone_ids[zi], dl, flags)) continue;
            Bucket* b = nullptr;
            for (auto& bb : g_course.buckets)
                if (bb.flags == flags && bb.light == light) { b = &bb; break; }
            if (!b) {
                if (g_course.buckets.size() >= MAX_BUCKETS) {
                    AERO_LOG_WARN("fulltrack", "bucket overflow -- windowed fallback\n");
                    return false;
                }
                g_course.buckets.push_back(Bucket{flags, light, list, 0, {}});
                b = &g_course.buckets.back();
            }
            b->dls.push_back({dl, zone_ids[zi]});
            ++total;
        }
    }

    if (trace) {
        AERO_LOG_INFO("ft", "collected %d DLs, %zu buckets\n", total, g_course.buckets.size());
        std::fflush(stderr);
    }
    static bool s_first = true;
    static int s_bank = 1;
    int bank = s_first ? s_bank : (s_bank ^= 1, s_bank);
    s_first = false;
    uint32_t bank_base = RES_FAKES + (uint32_t)bank * BANK_SPAN;
    uint32_t bank_end  = bank_base + BANK_SPAN;
    uint32_t dlcur = bank_base + MAX_BUCKETS * FAKE_ENTRY_SIZE;
    for (size_t i = 0; i < g_course.buckets.size(); i++) {
        Bucket& b = g_course.buckets[i];
        uint32_t fake = bank_base + (uint32_t)i * FAKE_ENTRY_SIZE;
        for (uint32_t off = 0; off < FAKE_ENTRY_SIZE; off += 4) ww(rdram, fake + off, 0);
        b.fake_entry = fake;
        uint32_t need = ((uint32_t)b.dls.size() + 1) * DISPLAY_COMMAND_SIZE;
        if (dlcur + need > bank_end) {
            AERO_LOG_WARN("fulltrack", "DL arena overflow -- windowed fallback\n");
            return false;
        }
        uint32_t dl = dlcur;
        for (const Section& section : b.dls) dlcur = put_command(rdram, dlcur, GFX_CALL_LIST, section.display_list);
        dlcur = put_command(rdram, dlcur, GFX_END_LIST, 0);
        ww(rdram, fake + ENTRY_DISPLAY_LIST, dl);
        whu(rdram, fake + ENTRY_FLAGS, b.flags);
        whu(rdram, fake + SECTION_ENTRY_LIGHT, b.light);
    }

    g_course.valid = true;
    AERO_LOG_INFO("fulltrack", "course track=%d: %d zones, %d section DLs -> %zu"
                         " synthetic buckets\n",
                 k.track, zones, total, g_course.buckets.size());
    return true;
}

CourseKey read_key(uint8_t* rdram) {
    CourseKey k;
    k.track = rb(rdram, RACE_SETUP + SETUP_COURSE);
    uint32_t row = COURSE_ROWS + (uint32_t)(k.track) * COURSE_ROW_SIZE;
    k.map      = rw(rdram, row + COURSE_ROW_WAYPOINT_ZONES);
    k.vis      = rw(rdram, row + COURSE_ROW_VISIBLE_ZONES);
    k.zoneobj  = rw(rdram, row + COURSE_ROW_ZONE_OBJECTS);
    k.dlgroups = rw(rdram, row + COURSE_ROW_ZONE_SECTIONS);
    return k;
}

bool key_sane(const CourseKey& k) {
    return k.track >= 0 && k.track < 16 &&
           vptr(k.map) && vptr(k.vis) && vptr(k.zoneobj) && vptr(k.dlgroups);
}

bool ensure_course(uint8_t* rdram) {
    CourseKey k = read_key(rdram);
    if (!key_sane(k)) return false;
    if (g_course.valid && g_course.key == k) return true;
    return build_course(rdram, k);
}

int view_slot(uint32_t view) {
    for (int i = 0; i < g_course.n_views; i++)
        if (g_course.views[i] == view) return i;
    if (g_course.n_views >= (int)MAX_VIEWS) {
        g_course.n_views = 0;
        for (CulledView& culled : g_course.culled) culled = CulledView{};
        for (auto& row : g_course.side_inited)
            for (bool& b : row) b = false;
    }
    g_course.views[g_course.n_views] = view;
    return g_course.n_views++;
}

gpr object_node_name(int list) {
    if (list == OPAQUE_OBJECTS) return OPAQUE_OBJECT_NODE_NAME;
    if (list == DECAL_OBJECTS) return DECAL_OBJECT_NODE_NAME;
    return TRANSLUCENT_OBJECT_NODE_NAME;
}

uint32_t side_base(int view_slot, int list) {
    return RES_SIDE + ((uint32_t)view_slot * OBJECT_LIST_COUNT + (uint32_t)list) * SIDE_ARENA_BYTES;
}

void ensure_side_init(uint8_t* rdram, recomp_context* ctx, int vslot, int list) {
    if (g_course.side_inited[vslot][list]) return;
    uint32_t base = side_base(vslot, list);
    for (uint32_t s = 0; s < SIDE_SLOTS; s++) {
        ctx->r4 = A(base + s * NODE_SIZE);
        ctx->r5 = object_node_name(list);
        init_node(rdram, ctx);
    }
    g_course.side_inited[vslot][list] = true;
}

void register_pvs_gated_sections(uint8_t* rdram, recomp_context* ctx,
                                 uint32_t view, const CourseKey& k,
                                 uint8_t zone, uint32_t opaque_counter, uint32_t translucent_counter) {
    for (int i = 0; i < VISIBLE_ZONE_COUNT; i++) {
        uint8_t z = rbu(rdram, k.vis + (uint32_t)zone * VISIBLE_ZONE_COUNT + (uint32_t)i);
        uint32_t g = rw(rdram, k.dlgroups + (uint32_t)z * 4);
        if (!vptr(g) || rw(rdram, g) == 0) continue;
        for (uint32_t idx = 0; ; idx++) {
            uint32_t e = g + idx * SECTION_ENTRY_SIZE;
            if (idx > 0 && rw(rdram, e) == 0) break;
            uint32_t dl = rw(rdram, e);
            uint16_t flags = rhu(rdram, e + ENTRY_FLAGS);
            if (!aero::full_track::pvs_gated_section(
                    static_cast<uint8_t>(k.track), z, dl, flags)) continue;
            const int list = bucket_list_for(flags);
            if (list == OPAQUE_SECTIONS)
                call3(rdram, ctx, register_section, opaque_counter, view + COURSE_VIEW_OPAQUE_SECTIONS, e);
            else if (list == TRANSLUCENT_SECTIONS)
                call3(rdram, ctx, register_section, translucent_counter, view + COURSE_VIEW_TRANSLUCENT_SECTIONS, e);
        }
    }
}

void register_object(uint8_t* rdram, recomp_context* ctx, uint32_t view, int vslot,
                     int li, uint32_t counter_addr, uint32_t entry, uint8_t zone) {
    uint32_t list = view + OBJECT_LISTS[li];
    uint32_t cnt = rw(rdram, counter_addr);
    auto& object_zones = g_course.culled[vslot].object_zones;
    if (cnt <= REAL_SLOTS) {
        object_zones[list + cnt * NODE_SIZE] = zone;
        call3(rdram, ctx, rom_register_object, counter_addr, list, entry);
        return;
    }
    uint32_t s = cnt - (REAL_SLOTS + 1);
    if (s >= SIDE_SLOTS) {
        if (!g_course.warned_side_overflow) {
            g_course.warned_side_overflow = true;
            AERO_LOG_WARN("fulltrack", "side arena exhausted (list +0x%X)\n",
                         OBJECT_LISTS[li]);
        }
        return;
    }
    ensure_side_init(rdram, ctx, vslot, li);
    uint32_t node = side_base(vslot, li) + s * NODE_SIZE;
    object_zones[node] = zone;
    call3(rdram, ctx, rom_register_object, counter_addr, node - cnt * NODE_SIZE, entry);
    if (s == 0) {
        uint32_t last_real = list + REAL_SLOTS * NODE_SIZE;
        ww(rdram, last_real + NODE_NEXT, node);
    }
}

aero::full_track::Matrix load_matrix(uint8_t* rdram, uint32_t address) {
    aero::full_track::Matrix matrix;
    for (uint32_t i = 0; i < 16; ++i) {
        const uint32_t bits = rw(rdram, address + i * 4);
        std::memcpy(&matrix[i / 4][i % 4], &bits, sizeof(bits));
    }
    return matrix;
}

aero::full_track::Matrix load_fixed_matrix(uint8_t* rdram, uint32_t address) {
    constexpr uint32_t FRACTIONS = 0x20;
    aero::full_track::Matrix matrix;
    for (uint32_t i = 0; i < 16; ++i) {
        const uint32_t whole = rhu(rdram, address + i * 2), fraction = rhu(rdram, address + FRACTIONS + i * 2);
        matrix[i / 4][i % 4] = static_cast<float>(static_cast<int32_t>(whole << 16 | fraction)) / 65536.0f;
    }
    return matrix;
}

CulledView* g_drawn_view = nullptr;

bool in_visible_zone(const CulledView& view, uint8_t zone) {
    for (uint8_t visible : view.visible_zones)
        if (visible == zone) return true;
    return false;
}

bool comparison_shows_everything() {
    constexpr uint32_t COMPARISON_FRAMES = 8;
    static const char* const knob = std::getenv("AERO_FT_CULL");
    static const bool comparing = knob != nullptr && std::strcmp(knob, "compare") == 0;
    static uint32_t frames = 0;
    if (!comparing) return false;
    const bool everything = (frames / COMPARISON_FRAMES & 1) != 0;
    if (frames++ % COMPARISON_FRAMES == 0) AERO_LOG_INFO("ft", "comparing: %s\n", everything ? "everything" : "culled");
    return everything;
}

bool culling_enabled() {
    static const bool enabled = is_env_knob_enabled("AERO_FT_CULL");
    return enabled && aero::config::full_track() && g_course.valid && !comparison_shows_everything();
}

float output_aspect() {
    const uint32_t bits = aero_ws_get_output_aspect_bits();
    float aspect;
    std::memcpy(&aspect, &bits, sizeof(aspect));
    return aspect;
}

void cull_bucket(uint8_t* rdram, CulledView& view, const Bucket& bucket, const aero::full_track::Matrix& world,
                 uint32_t& arena) {
    const uint32_t start = arena;
    for (const Section& section : bucket.dls) {
        const auto& extent = g_course.extents.of(rdram, section.display_list);
        view.commands += extent.commands;
        if (!in_visible_zone(view, section.zone) && extent.known &&
            !view.history.sees(transformed(extent.box, world))) continue;
        view.drawn_commands += extent.commands;
        arena = put_command(rdram, arena, GFX_CALL_LIST, section.display_list);
    }
    const bool empty = arena == start;
    if (!empty) arena = put_command(rdram, arena, GFX_END_LIST, 0);
    view.lists[rw(rdram, bucket.fake_entry + ENTRY_DISPLAY_LIST)] = empty ? 0 : start;
}

void cull_sections(uint8_t* rdram, CulledView& view, int slot) {
    size_t commands = 0;
    for (const Bucket& bucket : g_course.buckets) commands += bucket.dls.size() + 1;
    view.lists.clear();
    if (commands * DISPLAY_COMMAND_SIZE > CULL_ARENA_BYTES) return;

    const uint32_t frame = rw(rdram, FRAME_INDEX) % CULL_FRAMES;
    uint32_t arena = RES_CULLED + (frame * MAX_VIEWS + static_cast<uint32_t>(slot)) * CULL_ARENA_BYTES;
    const uint32_t course_view = g_course.views[slot];
    for (const Bucket& bucket : g_course.buckets) {
        const uint32_t root = course_view + (bucket.list == OPAQUE_SECTIONS ? COURSE_VIEW_OPAQUE_SECTIONS
                                                                            : COURSE_VIEW_TRANSLUCENT_SECTIONS);
        const uint32_t matrix = rw(rdram, root + NODE_MATRIX_POINTER);
        if (!vptr(matrix)) continue;
        cull_bucket(rdram, view, bucket, load_fixed_matrix(rdram, matrix), arena);
    }
}

bool inherits_matrix(uint8_t* rdram, uint32_t node) {
    return node != 0 && rw(rdram, node + NODE_MATRIX_POINTER) == 0 && rbu(rdram, node + NODE_BILLBOARD) == 0;
}

bool object_is_hidden(uint8_t* rdram, CulledView& view, uint32_t node, uint8_t zone) {
    const uint32_t matrix = rw(rdram, node + NODE_MATRIX_POINTER);
    const uint32_t list = rw(rdram, node + NODE_DISPLAY_LISTS);
    if (!vptr(list)) return false;
    const auto& extent = g_course.extents.of(rdram, list);
    view.commands += extent.commands;
    const bool simple = rw(rdram, node + NODE_CHILD) == 0 && rw(rdram, node + NODE_DISPLAY_LISTS + 4) == 0 &&
                        rw(rdram, node + NODE_DISPLAY_LISTS + 8) == 0;
    const bool hidden = simple && extent.known && vptr(matrix) && !in_visible_zone(view, zone) &&
                        !inherits_matrix(rdram, rw(rdram, node + NODE_NEXT)) &&
                        !view.history.sees(transformed(extent.box, load_fixed_matrix(rdram, matrix)));
    if (!hidden) view.drawn_commands += extent.commands;
    return hidden;
}

void trace_culling(const CulledView& view, int slot) {
    static const bool trace = std::getenv("AERO_FT_TRACE") != nullptr;
    static uint32_t frames = 0;
    if (!trace || view.commands == 0 || ++frames % 30 != 0) return;
    AERO_LOG_INFO("ft", "view %d: %u of %u course commands drawn\n", slot, view.drawn_commands, view.commands);
}

}

extern "C" void aero_full_track_begin_view(uint8_t* rdram, gpr scene_camera) {
    g_drawn_view = nullptr;
    if (!culling_enabled()) return;
    for (int slot = 0; slot < g_course.n_views; ++slot) {
        CulledView& view = g_course.culled[slot];
        if (view.scene_camera != static_cast<uint32_t>(scene_camera)) continue;
        trace_culling(view, slot);
        view.commands = view.drawn_commands = 0;
        const uint32_t waypoint = rhu(rdram, g_course.views[slot] + COURSE_VIEW_WAYPOINT_INDEX);
        const uint32_t zone = rbu(rdram, g_course.key.map + waypoint);
        for (uint32_t i = 0; i < VISIBLE_ZONE_COUNT; ++i)
            view.visible_zones[i] = rbu(rdram, g_course.key.vis + zone * VISIBLE_ZONE_COUNT + i);
        view.history.advance(aero::full_track::frustum(
            load_matrix(rdram, view.scene_camera + SCENE_CAMERA_VIEW_PROJECTION), output_aspect()));
        cull_sections(rdram, view, slot);
        g_drawn_view = &view;
        return;
    }
}

extern "C" uint32_t aero_full_track_visible_list(uint32_t display_list) {
    if (g_drawn_view == nullptr) return display_list;
    const auto found = g_drawn_view->lists.find(display_list);
    return found == g_drawn_view->lists.end() ? display_list : found->second;
}

extern "C" int aero_full_track_hides(uint8_t* rdram, gpr node) {
    if (g_drawn_view == nullptr) return 0;
    const auto found = g_drawn_view->object_zones.find(static_cast<uint32_t>(node));
    return found != g_drawn_view->object_zones.end() &&
           object_is_hidden(rdram, *g_drawn_view, found->first, found->second);
}

extern "C" int aero_full_track_sections(uint8_t* rdram, recomp_context* ctx) {
    static const bool dbg_sections = is_env_knob_enabled("AERO_FT_SECTIONS");
    if (!aero::config::full_track() || !dbg_sections || !ensure_course(rdram)) return 0;

    uint32_t camera = (uint32_t)ctx->r4;
    uint32_t view = rw(rdram, camera + RACE_CAMERA_COURSE_VIEW);
    uint32_t opaque_counter = OPAQUE_SECTION_COUNTER, translucent_counter = TRANSLUCENT_SECTION_COUNTER;
    ww(rdram, opaque_counter, 0);
    ww(rdram, translucent_counter, 0);

    for (auto& b : g_course.buckets)
        call3(rdram, ctx, register_section,
              b.list == OPAQUE_SECTIONS ? opaque_counter : translucent_counter,
              view + (b.list == OPAQUE_SECTIONS ? COURSE_VIEW_OPAQUE_SECTIONS : COURSE_VIEW_TRANSLUCENT_SECTIONS),
              b.fake_entry);
    CourseKey k = read_key(rdram);
    uint32_t sect = rhu(rdram, view + COURSE_VIEW_WAYPOINT_INDEX);
    uint8_t zone = rbu(rdram, k.map + sect);
    register_pvs_gated_sections(rdram, ctx, view, k, zone, opaque_counter, translucent_counter);

    uint32_t n0 = rw(rdram, opaque_counter), n1 = rw(rdram, translucent_counter);
    if (n0 == 0) call1(rdram, ctx, reset_sections, view + COURSE_VIEW_OPAQUE_SECTIONS);
    if (n1 == 0) call1(rdram, ctx, reset_sections, view + COURSE_VIEW_TRANSLUCENT_SECTIONS);
    ctx->r2 = A(n0 + n1);
    return 1;
}

extern "C" int aero_full_track_objects(uint8_t* rdram, recomp_context* ctx) {
    static const bool dbg_objects = is_env_knob_enabled("AERO_FT_OBJECTS");
    if (!aero::config::full_track() || !dbg_objects || !ensure_course(rdram)) return 0;

    uint32_t camera = (uint32_t)ctx->r4;
    uint32_t view = rw(rdram, camera + RACE_CAMERA_COURSE_VIEW);
    uint32_t table = rw(rdram, COURSE_OBJECT_TABLE);
    uint32_t opaque_counter = OPAQUE_OBJECT_COUNTER, decal_counter = DECAL_OBJECT_COUNTER;
    uint32_t translucent_counter = TRANSLUCENT_OBJECT_COUNTER;
    ww(rdram, opaque_counter, 1);
    ww(rdram, decal_counter, 1);
    ww(rdram, translucent_counter, 1);
    int vslot = view_slot(view);
    g_course.culled[vslot].scene_camera = camera + RACE_CAMERA_SCENE;
    g_course.culled[vslot].object_zones.clear();

    for (int zi = 0; zi < g_course.zones; zi++) {
        uint8_t zone = g_course.zone_ids[zi];
        if (!zone_enabled(zone)) continue;
        uint32_t o = rw(rdram, table + (uint32_t)zone * 4);
        if (o == 0 || rw(rdram, o) == 0) continue;
        for (uint32_t e = o; ; e += OBJECT_ENTRY_SIZE) {
            uint16_t t = rhu(rdram, e + ENTRY_FLAGS) & ENTRY_KIND;
            if (t == ENTRY_OPAQUE || t == ENTRY_CUTOUT)
                register_object(rdram, ctx, view, vslot, OPAQUE_OBJECTS, opaque_counter, e, zone);
            else if (t == ENTRY_DECAL || t == ENTRY_TRANSLUCENT_DECAL)
                register_object(rdram, ctx, view, vslot, DECAL_OBJECTS, decal_counter, e, zone);
            else if (t == ENTRY_TRANSLUCENT)
                register_object(rdram, ctx, view, vslot, TRANSLUCENT_OBJECTS, translucent_counter, e, zone);
            if (rw(rdram, e + OBJECT_ENTRY_SIZE) == 0) break;
        }
    }

    uint32_t nA = rw(rdram, opaque_counter), nB = rw(rdram, decal_counter), nC = rw(rdram, translucent_counter);
    if (nA == 1) call1(rdram, ctx, reset_node, view + OBJECT_LISTS[OPAQUE_OBJECTS] + NODE_SIZE);
    if (nB == 1) call1(rdram, ctx, reset_node, view + OBJECT_LISTS[DECAL_OBJECTS] + NODE_SIZE);
    if (nC == 1) call1(rdram, ctx, reset_node, view + OBJECT_LISTS[TRANSLUCENT_OBJECTS] + NODE_SIZE);
    ctx->r2 = A(nA + nB + nC);
    return 1;
}
