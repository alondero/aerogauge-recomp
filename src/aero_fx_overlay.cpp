#include <cstdlib>

#include "aero_fx_modern.h"
#include "aero_gfx_commands.h"
#include "aero_log.h"
#include "aero_overlay_list.h"
#include "aero_race.h"
#include "aero_reserved_memory.h"
#include "aero_scene_overlays.h"
#include "aero_settings.h"
#include "rt64_extended_gbi.h"

namespace aero::fx {
namespace {

static_assert(kMatrixGroup == (PARAM(RT64_EXTENDED_OPCODE, 8, 24) | PARAM(G_EX_MATRIXGROUP_V1, 24, 0)));
static_assert(kPopMatrixGroup == (PARAM(RT64_EXTENDED_OPCODE, 8, 24) | PARAM(G_EX_POPMATRIXGROUP_V1, 24, 0)));
static_assert(kMovingVertices == (PARAM(G_EX_PUSH, 1, 0) | PARAM(G_EX_COMPONENT_INTERPOLATE, 2, 3) |
                                  PARAM(G_EX_COMPONENT_INTERPOLATE, 2, 13)));

constexpr float kRenderScale = 5;
constexpr int32_t CRAFT_WITHOUT_EXHAUST = 0;
constexpr uint32_t kFrames = 2, kViews = 2;
constexpr uint32_t kImages = RESERVED_MODERN_FX;
constexpr uint32_t kImageBytes = kImageSize * kImageSize * 2;
constexpr uint32_t kImageWords = kImageBytes / 8;
constexpr uint32_t kArenas = kImages + 2 * kImageBytes;
constexpr uint32_t kArenaBytes = (RESERVED_MODERN_FX_END - kArenas) / (kFrames * kViews) & ~0xFu;

World g_world;

CarInput read_car(uint8_t* rdram, int index) {
    const gpr car = aero_car(index);
    const gpr node = ADD32(car, CAR_NODES);
    const uint32_t flags = static_cast<uint32_t>(MEM_W(CAR_FLAGS, car));
    const uint32_t wall = flags >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
    const bool scrapes = wall != CONTACT_NONE && wall != CONTACT_UNDERSIDE;
    const int32_t craft = MEM_B(CAR_CRAFT, car);
    CarInput input;
    input.visible = craft >= 0 && craft < CRAFT_COUNT && (flags & CAR_FLAG_WRECKED) == 0 &&
                    (MEM_BU(CAR_STATUS, car) & CAR_STATUS_GHOST) == 0;
    if (!input.visible) return input;
    input.grounded = (flags & CAR_FLAG_GROUNDED) != 0;
    input.boosting = MEM_BU(CAR_BOOST_TIMER, car) != 0;
    input.touching = scrapes || (flags & CAR_FLAG_OTHER_CAR) != 0;
    input.thrust = craft == CRAFT_WITHOUT_EXHAUST ? 0 : aero_guest_load_f32(rdram, car, CAR_THRUST) /
                   aero_guest_load_f32(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_THRUST);
    input.speed = aero_guest_load_f32(rdram, car, CAR_SPEED) * 3.6f;
    input.bank = aero_guest_load_f32(rdram, car, CAR_LEAN);
    input.position = overlay::load_vector(rdram, node, NODE_POSITION);
    input.side = overlay::load_vector(rdram, car, CAR_BODY_SIDE_AXIS);
    input.up = overlay::load_vector(rdram, car, CAR_BODY_UP_AXIS);
    input.forward = overlay::load_vector(rdram, car, CAR_BODY_FORWARD_AXIS);
    input.contact_normal = overlay::load_vector(rdram, car, scrapes ? CAR_WALL_NORMAL : CAR_OTHER_CAR_NORMAL);
    input.ground = overlay::load_vector(rdram, car, CAR_GROUND_POINT) * kRenderScale;
    input.ground_normal = overlay::load_vector(rdram, car, CAR_GROUND_NORMAL);
    input.spray_width = ELEMENT_F32(SPRAY_WIDTHS, craft);
    input.water = input.ground + Vector{0, aero_guest_load_f32(rdram, car, CAR_WATER_HEIGHT) * kRenderScale, 0};
    input.over_water = (flags & CAR_FLAG_OVER_WATER) != 0 && aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT) < 8;
    for (int i = 0; i < kPairs; ++i) {
        const Vector nozzle = overlay::load_vector(rdram, NOZZLES, FIELD_ELEMENT_W(0, (craft * kPairs + i) * 3));
        const float side = i == 0 ? -1.0f : 1.0f;
        input.nozzles[i] = input.position + input.side * (nozzle.x * 0.5f) + input.up * (nozzle.y * 0.5f) -
                           input.forward * (nozzle.z * 0.5f);
        input.wingtips[i] = input.position + input.side * (side * input.spray_width) - input.forward * 3;
    }
    return input;
}

void step(uint8_t* rdram) {
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    if (phase == PHASE_PAUSED) return;
    std::array<CarInput, kCars> cars;
    const int count = MEM_BU(RACE_CAR_COUNT, RACE_STATE);
    for (int i = 0; i < kCars && i < count; ++i) cars[i] = read_car(rdram, i);
    g_world.step(cars, static_cast<uint32_t>(MEM_W(RACE_CLOCK, RACE_STATE)));
}

void put_images(uint8_t* rdram) {
    static const std::vector<uint32_t> words = images();
    overlay::Writer out(rdram, kImages, kArenas);
    for (uint32_t word : words) out.word(word);
}

void begin_pass(overlay::Writer& out) {
    constexpr uint32_t kCombineHotCore = GFX_SET_COMBINE | 0x00309861u;
    constexpr uint32_t kCombineShadeAlpha = 0x44327F3Fu;
    out.command(GFX_PIPE_SYNC, 0);
    out.command(GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    out.command(GFX_SET_RENDER_MODE, RENDER_DEPTH_TRANSLUCENT);
    out.command(GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF);
    out.command(GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    out.command(GFX_SET_TEXTURE_LOD, TEXTURE_LOD_OFF);
    out.command(GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    out.command(kCombineHotCore, kCombineShadeAlpha);
    out.command(GFX_SET_PRIMITIVE_COLOR, aero_rgba(255, 255, 255, 255));
    out.command(GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    out.command(GFX_SET_GEOMETRY_MODE, GEOMETRY_DEPTH_TEST | GEOMETRY_SHADE | GEOMETRY_SMOOTH);
    overlay::load_image(out, {kImages, kImageSize, kImageSize, 0, 0});
    overlay::load_image(out, {kImages + kImageBytes, kImageSize, kImageSize, kImageWords, 1});
}

void trace(const Mesh& mesh, int view) {
    static const bool enabled = std::getenv("AERO_FX_TRACE") != nullptr;
    static uint32_t frames = 0;
    if (!enabled || ++frames % 30 != 0) return;
    AERO_LOG_INFO("fx", "view %d: %zu groups, %zu vertices, %u triangles\n", view, mesh.groups.size(),
                  mesh.vertices.size(), mesh.triangles());
}

}

uint32_t overlay_list(uint8_t* rdram, gpr scene_camera, int view) {
    g_world.set_quality(static_cast<Quality>(aero_setting_int(AERO_SETTING_FX_QUALITY)));
    if (g_world.quality() == Quality::Original) return 0;
    step(rdram);
    const Vector eye = overlay::load_vector(rdram, scene_camera, SCENE_CAMERA_EYE);
    const Mesh mesh = g_world.mesh(eye, overlay::load_vector(rdram, scene_camera, SCENE_CAMERA_TARGET) - eye);
    trace(mesh, view);
    if (mesh.groups.empty()) return 0;
    put_images(rdram);

    const uint32_t frame = static_cast<uint32_t>(GLOBAL_W(FRAME_INDEX)) % kFrames;
    const uint32_t arena = kArenas + (frame * kViews + static_cast<uint32_t>(view)) * kArenaBytes;
    overlay::Writer out(rdram, arena, arena + kArenaBytes);
    overlay::store_scaled_matrix(out, kUnitsPerStep, eye);
    const uint32_t vertices = out.cursor();
    const Encoding encoding = encode(mesh, eye, view, vertices, arena);
    for (uint32_t word : encoding.vertices) out.word(word);
    const uint32_t start = out.cursor();
    begin_pass(out);
    for (uint32_t word : encoding.commands) out.word(word);
    out.command(GFX_PIPE_SYNC, 0);
    out.command(GFX_TEXTURE_OFF, 0);
    out.command(GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    out.command(GFX_END_LIST, 0);
    if (!out.full()) return start;
    AERO_LOG_WARN("fx", "effects did not fit in their memory; this frame goes without them\n");
    return 0;
}

}
