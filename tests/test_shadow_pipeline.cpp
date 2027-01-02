#include "aero_shadow_depth.h"

#include "aero_guest.h"
#include "aero_guest_globals.h"
#include "aero_race_layout.h"
#include "aero_scene_effects.h"
#include "aero_settings.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            std::abort(); \
        } \
    } while (false)

extern "C" {
#ifdef AERO_JAPAN_SUPPORT
int aero_japan = 1;
#endif
recomp_func_t aero_colors_equal, aero_draw_hud_layers, aero_draw_node_tree, aero_emit_geometry_mode,
    aero_emit_material, aero_init_car_shadow, aero_list_race_nodes, aero_select_material;
float aero_cosine(float) { std::abort(); }
float aero_arctangent(float) { std::abort(); }
float aero_direction_angle(float, float) { std::abort(); }
void aero_scale_matrix(uint8_t*, gpr, float, float, float) { std::abort(); }
void aero_translation_matrix(uint8_t*, gpr, float, float, float) { std::abort(); }
void aero_ws_hud_scan_begin(uint8_t*) {}
void aero_ws_hud_frame_end(uint8_t*) {}
void aero_full_track_begin_view(uint8_t*, gpr) {}
uint32_t aero_full_track_visible_list(uint32_t display_list) { return display_list; }
int aero_full_track_hides(uint8_t*, gpr) { return 0; }
void aero_scene_overlays_finish_view(uint8_t*, gpr, gpr, int) {}
int aero_ws_pin_left_begin(uint8_t*, gpr) { return 0; }
void aero_ws_pin_left_end(uint8_t*, gpr, int) {}
void do_break(uint32_t) { std::abort(); }

static void ignore_call(uint8_t*, recomp_context*) {}

static void draw_hud_marker(uint8_t* rdram, recomp_context*) {
    const gpr holder = AERO_GUEST(0x8016C508u, 0x80169508u);
    aero_guest_emit(rdram, holder, 0xE7000000u, 0x00484544u);
    aero_guest_emit(rdram, holder, 0xB6000000u, 0x001F3205u);
    aero_guest_emit(rdram, holder, 0xB7000000u, 0x00002000u);
    aero_guest_emit(rdram, holder, 0xBA001402u, 0);
    aero_guest_emit(rdram, holder, 0xB900031Du, 0x00504240u);
}

recomp_func_t* get_function(int32_t address) {
    static const std::map<uint32_t, recomp_func_t*> functions = {
        {AERO_ADDR(0x80020EA8u, 0x80021888u), aero_colors_equal},
        {AERO_ADDR(0x80021674u, 0x80022064u), aero_select_material},
        {AERO_ADDR(0x800216E0u, 0x800220D8u), aero_emit_geometry_mode},
        {AERO_ADDR(0x800217F4u, 0x800221ECu), aero_emit_material},
        {AERO_ADDR(0x80022C30u, 0x80023700u), aero_draw_node_tree},
        {0x80000100u, draw_hud_marker},
    };
    const auto found = functions.find(static_cast<uint32_t>(address));
    return found == functions.end() ? ignore_call : found->second;
}
}

namespace {

constexpr uint32_t kRdramSize = 0x00800000u;
constexpr uint32_t kList = 0x80700000u;
constexpr uint32_t kStack = 0x807F0000u;
constexpr uint32_t kCamera = 0x80600000u;
constexpr uint32_t kScenery = 0x80610000u;
constexpr uint32_t kCourseMesh = 0x80500000u;
constexpr uint32_t kShadowMesh = 0x80500100u;
constexpr uint32_t kCarMesh = 0x80500200u;
constexpr int kCars = 8;

gpr guest(uint32_t address) { return static_cast<gpr>(static_cast<int32_t>(address)); }

struct Pass {
    uint32_t mesh;
    uint32_t geometry;
    uint32_t render;
};

class Scene {
public:
    explicit Scene(int layers) : memory_(kRdramSize / 4) {
        rdram = reinterpret_cast<uint8_t*>(memory_.data());
        write_mode(0, 1, 0, 0x00552048u);
        write_mode(2, 1, 0, 0x00504240u);
        for (const uint32_t material : {0x18D0u, 0x18E1u, 0x18E2u, 0x18E3u, 0x18E4u}) {
            write_mode(mode_index(material), 2, 0xC8000000u, material == 0x18E4u ? 0x00110038u : 0x00112078u);
        }
        write_mode(mode_index(kCarMaterial), 1, 0, 0x00552078u);

        MEM_B(9, AERO_GUEST(0x8013FC88u, 0x8013CD08u)) = kCars;
        MEM_W(8, guest(kCamera)) = static_cast<int32_t>(kScenery);
        add_node(kScenery + 0x0C, 0x18E4, kCourseMesh);
        add_node(kScenery + 0xC4, 0x18D0, kCourseMesh);
        add_node(kScenery + 0x5704, 0x18E2, kCourseMesh);
        for (const uint32_t offset : {0x8224u, 0x2BE4u, 0xAD44u}) hide(kScenery + offset);
        for (int car = 0; car < kCars; ++car) add_car(car);

        recomp_context context{};
        context.r29 = guest(kStack);
        context.r4 = guest(kCamera);
        aero_list_race_nodes(rdram, &context);

        const gpr state = AERO_GUEST(0x8019DDF0u, 0x8019ADF0u);
        for (int layer = 0; layer < layers; ++layer) {
            MEM_B(0x18 + layer * 0x38, state) = 1;
            MEM_W(0x18 + layer * 0x38 + 0x20, state) = static_cast<int32_t>(kCamera + 0xAC);
            MEM_W(0x18 + layer * 0x38 + 0x34, state) = static_cast<int32_t>(0x80000100u);
        }
    }

    std::vector<Pass> draw() {
        const gpr holder = AERO_GUEST(0x8016C508u, 0x80169508u);
        MEM_W(0, holder) = static_cast<int32_t>(kList);
        recomp_context context{};
        context.r29 = guest(kStack);
        context.r4 = guest(0x80620000u);
        aero_draw_hud_layers(rdram, &context);
        aero_guest_emit(rdram, holder, 0xB8000000u, 0);

        OSTask task{};
        task.t.data_ptr = static_cast<int32_t>(kList);
        result = aero_patch_racer_shadow_depth(rdram, kRdramSize, &task);
        return passes();
    }

    void start_race() {
        GLOBAL_W(SCENE_CURRENT) = SCENE_RACE;
        GLOBAL_W(SCENE_PHASE) = PHASE_RACING;
    }

    std::vector<size_t> commands(uint32_t opcode, uint32_t operand = 0) {
        std::vector<size_t> found;
        for (size_t i = 0;; ++i) {
            const gpr command = guest(kList + static_cast<uint32_t>(i) * 8);
            const uint32_t w0 = static_cast<uint32_t>(MEM_W(0, command));
            if (w0 == opcode && (operand == 0 || static_cast<uint32_t>(MEM_W(4, command)) == operand)) found.push_back(i);
            if (w0 == 0xB8000000u) return found;
        }
    }

    AeroShadowDepthResult result;
    uint32_t final_render = 0;
    uint32_t final_geometry = 0;

private:
    static constexpr uint32_t kCarMaterial = 0x1890;
    std::vector<uint32_t> memory_;
    uint8_t* rdram;


    static int mode_index(uint32_t material) {
        const int blend = (material & 0x30) == 0x10 ? 1 : (material & 0x30) == 0x20 ? 2 : 0;
        const int family = ((material & 0x40) != 0) * 3 + blend;
        return (family * 2 + ((material & 0x80) != 0)) * 6 + static_cast<int>(material & 0xF);
    }

    void write_mode(int index, int cycles, uint32_t first, uint32_t second) {
        const gpr entry = ADD32(AERO_GUEST(0x8008C9ACu, 0x8008C54Cu), index * 12);
        MEM_B(0, entry) = static_cast<int8_t>(cycles);
        MEM_W(4, entry) = static_cast<int32_t>(first);
        MEM_W(8, entry) = static_cast<int32_t>(second);
    }

    void hide(uint32_t node) { MEM_H(4, guest(node)) = 0x100; }

    void add_node(uint32_t node, uint32_t material, uint32_t mesh) {
        MEM_H(4, guest(node)) = 1;
        MEM_H(6, guest(node)) = static_cast<int16_t>(material);
        MEM_B(9, guest(node)) = -1;
        MEM_B(0xA, guest(node)) = -1;
        MEM_W(0xAC, guest(node)) = static_cast<int32_t>(mesh);
    }

    void add_car(int index) {
        const uint32_t car = AERO_ADDR(0x8013FFB0u, 0x8013D030u) + index * AERO_BRANCH(0x20A0u, 0x2094u);
        const uint32_t shift = AERO_BRANCH(0u, 0x0Cu);
        for (const uint32_t node : {0x8E8u, 0xBC8u, 0xD38u, 0xF60u, 0x1018u, 0x1748u, 0x1E78u}) hide(car + node - shift);
        const gpr shadow = guest(car + 0x830 - shift);
        recomp_context context{};
        context.r29 = guest(kStack);
        context.r4 = shadow;
        aero_init_car_shadow(rdram, &context);
        MEM_B(9, shadow) = -1;
        MEM_B(0xA, shadow) = -1;
        MEM_H(4, shadow) = static_cast<int16_t>((MEM_HU(4, shadow) | 1) & ~0x100);
        MEM_W(0xAC, shadow) = static_cast<int32_t>(kShadowMesh);
        add_node(car + 0x498 - shift, kCarMaterial, kCarMesh);
    }

    std::vector<Pass> passes() {
        std::vector<Pass> result;
        uint32_t geometry = 0;
        uint32_t render = 0;
        for (gpr command = guest(kList);; command = ADD32(command, 8)) {
            const uint32_t w0 = static_cast<uint32_t>(MEM_W(0, command));
            const uint32_t w1 = static_cast<uint32_t>(MEM_W(4, command));
            if (w0 == 0xB6000000u) geometry &= ~w1;
            if (w0 == 0xB7000000u) geometry |= w1;
            if (w0 == 0xB900031Du) render = w1;
            if (w0 == 0x06000000u) result.push_back({w1, geometry, render});
            if (w0 == 0xB8000000u) break;
        }
        final_geometry = geometry;
        final_render = render;
        return result;
    }
};

void test_recovered_race_drawing_gives_every_shadow_a_decal_depth_test(int layers) {
    Scene scene(layers);
    int shadows = 0;
    int courses = 0;
    int cars = 0;
    for (const Pass& pass : scene.draw()) {
        if (pass.mesh == kShadowMesh) {
            ++shadows;
            CHECK((pass.geometry & 1u) != 0);
            CHECK(pass.render == 0x00504E50u);
        } else if (pass.mesh == kCourseMesh) {
            ++courses;
            CHECK((pass.render & 0xFFFF0000u) == 0xC8110000u);
        } else if (pass.mesh == kCarMesh) {
            ++cars;
            CHECK(pass.render == 0x00552078u);
        }
    }
    CHECK(courses == 3 * layers);
    CHECK(shadows == kCars * layers);
    CHECK(cars == kCars * layers);
    CHECK(scene.result.patched_passes == static_cast<uint32_t>(layers));
    CHECK(scene.result.unpatched_passes == static_cast<uint32_t>(layers));
    CHECK((scene.final_geometry & 1u) == 0);
    CHECK(scene.final_render == 0x00504240u);
}

void test_scene_effects_come_between_the_course_and_the_hud(int layers) {
    constexpr uint32_t kSceneEffects = 0x64000040u;
    constexpr uint32_t kHudMarker = 0xE7000000u;
    for (const int enabled : {0, 1}) {
#if defined(_WIN32)
        _putenv_s("AERO_POST_PROCESS", enabled ? "Neon" : "Off");
#else
        setenv("AERO_POST_PROCESS", enabled ? "Neon" : "Off", 1);
#endif
        aero_settings_reload();
        aero_scene_effects_set_supported(1);
        Scene scene(layers);
        scene.start_race();
        scene.draw();
        const std::vector<size_t> effects = scene.commands(kSceneEffects);
        const std::vector<size_t> huds = scene.commands(kHudMarker, 0x00484544u);
        const std::vector<size_t> meshes = scene.commands(0x06000000u);
        CHECK(effects.size() == static_cast<size_t>(enabled ? layers : 0));
        CHECK(huds.size() == static_cast<size_t>(layers));
        for (size_t i = 0; i < effects.size(); ++i) {
            CHECK(effects[i] < huds[i]);
            CHECK(effects[i] > meshes[(i + 1) * meshes.size() / layers - 1]);
        }
    }
    aero_scene_effects_set_supported(0);
}

}

int main() {
    test_scene_effects_come_between_the_course_and_the_hud(1);
    test_scene_effects_come_between_the_course_and_the_hud(2);
    test_recovered_race_drawing_gives_every_shadow_a_decal_depth_test(1);
    test_recovered_race_drawing_gives_every_shadow_a_decal_depth_test(2);
    return 0;
}
