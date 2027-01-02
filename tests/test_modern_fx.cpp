#include "aero_fx_modern.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>

#include "aero_gfx_commands.h"
#include "aero_reserved_memory.h"

using namespace aero;
using namespace aero::fx;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

using Cars = std::array<CarInput, kCars>;

static CarInput racer(float ahead) {
    CarInput car;
    car.visible = car.grounded = true;
    car.thrust = 1;
    car.speed = 800;
    car.position = {0, 10, ahead};
    car.ground = {0, 0, ahead};
    car.water = car.ground;
    car.spray_width = 6;
    for (int i = 0; i < kPairs; ++i) {
        car.nozzles[i] = {i ? 3.0f : -3.0f, 10, ahead - 8};
        car.wingtips[i] = {i ? 6.0f : -6.0f, 10, ahead};
    }
    return car;
}

static void drive(World& world, int frames, uint32_t& clock, float& ahead, const std::function<void(CarInput&)>& change = {}) {
    for (int i = 0; i < frames; ++i) {
        Cars cars;
        cars[0] = racer(ahead += 15);
        if (change) change(cars[0]);
        world.step(cars, ++clock);
    }
}

static World high() {
    World world;
    world.set_quality(Quality::High);
    return world;
}

static bool finite(Vector v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

static void check_ribbon() {
    World world = high();
    uint32_t clock = 0;
    float ahead = 0;
    drive(world, 60, clock, ahead);
    const Trail& ribbon = world.ribbon(0, 0);
    require(ribbon.size() == 24 && ribbon.capacity() == 24, "a ribbon keeps its newest points");
    require(ribbon.at(0).position.z == ahead - 8, "a ribbon starts at the nozzle");
    require(ribbon.alpha(0) > 0.3f && ribbon.alpha(23) == 0, "a ribbon fades out");
    for (int age = 1; age < 24; ++age) require(ribbon.at(age).position.z < ribbon.at(age - 1).position.z, "points run backwards");
    require(ribbon.at(0).color.red > ribbon.at(0).color.blue, "exhaust is amber on the ground");

    drive(world, 30, clock, ahead, [](CarInput& car) { car.grounded = false; });
    require(world.ribbon(0, 0).at(0).color.blue > world.ribbon(0, 0).at(0).color.red, "exhaust is cyan in the air");
    const float cruise = world.ribbon(0, 0).at(0).strength;
    drive(world, 30, clock, ahead, [](CarInput& car) { car.boosting = true; });
    require(world.ribbon(0, 0).at(0).strength > cruise * 1.5f, "Turbo burns brighter");
    require(world.ribbon(0, 0).at(0).width > 1.5f, "Turbo burns wider");
}

static void check_breaks() {
    World world = high();
    uint32_t clock = 0;
    float ahead = 0;
    drive(world, 30, clock, ahead);
    ahead += 5000;
    drive(world, 1, clock, ahead);
    require(world.ribbon(0, 0).size() == 1, "a teleport breaks the ribbon");
    drive(world, 30, clock, ahead);
    drive(world, 1, clock, ahead, [](CarInput& car) { car.visible = false; });
    require(world.ribbon(0, 0).size() == 0, "a wreck clears the ribbon");
    drive(world, 30, clock, ahead);
    clock = 0;
    drive(world, 1, clock, ahead);
    require(world.ribbon(0, 0).size() == 1, "a restart clears the ribbon");
    drive(world, 30, clock, ahead);
    const int before = world.ribbon(0, 0).size();
    Cars still;
    still[0] = racer(ahead);
    world.step(still, clock);
    require(world.ribbon(0, 0).size() == before, "the second view of a frame changes nothing");
    drive(world, 1, clock, ahead, [](CarInput& car) { car.position.x = NAN; });
    drive(world, 2, clock, ahead, [](CarInput& car) { car.nozzles[0].y = INFINITY; });
    for (const Vertex& vertex : world.mesh({0, 20, ahead - 60}, {0, 0, 1}).vertices)
        require(finite(vertex.position) && std::isfinite(vertex.alpha), "no vertex is ever unbounded");
}

static void check_vortices() {
    World world = high();
    uint32_t clock = 0;
    float ahead = 0;
    drive(world, 30, clock, ahead);
    require(!world.vortex(0, 0).lit(), "level flight leaves no wingtip trail");
    drive(world, 30, clock, ahead, [](CarInput& car) { car.bank = -25; });
    require(world.vortex(0, 0).lit(), "a hard bank at speed leaves a wingtip trail");
}

static int alive(const std::vector<Spark>& sparks) {
    int count = 0;
    for (const Spark& spark : sparks) count += spark.age < spark.life;
    return count;
}

static void check_sparks() {
    World world = high();
    uint32_t clock = 0;
    float ahead = 0;
    drive(world, 10, clock, ahead);
    drive(world, 1, clock, ahead, [](CarInput& car) {
        car.touching = true;
        car.contact_normal = {1, 0, 0};
    });
    require(alive(world.sparks()) == 48, "a hit throws a shower");
    float away = 0, rise = 0;
    for (int i = 0; i < 48; ++i) {
        away += world.sparks()[i].velocity.x;
        rise += world.sparks()[i].velocity.y;
    }
    require(away > 0, "sparks leave the wall");
    drive(world, 5, clock, ahead);
    float later = 0;
    for (int i = 0; i < 48; ++i) later += world.sparks()[i].velocity.y;
    require(later < rise, "sparks fall");
    for (int i = 0; i < 40; ++i) {
        drive(world, 1, clock, ahead);
        for (const Spark& spark : world.sparks())
            require(spark.age >= spark.life || spark.position.y >= -0.01f, "sparks bounce on the track");
    }
    require(alive(world.sparks()) == 0, "sparks burn out");
}

static Cars crowd(float ahead, bool hit) {
    Cars cars;
    for (int i = 0; i < kCars; ++i) {
        cars[i] = racer(ahead + static_cast<float>(i) * 20);
        cars[i].boosting = cars[i].over_water = true;
        cars[i].bank = 30;
        cars[i].touching = hit;
        cars[i].contact_normal = {0, 0, 1};
    }
    return cars;
}

static void check_bounds(Quality quality) {
    constexpr uint32_t kImageBytes = 2 * kImageSize * kImageSize * 2, kSetupBytes = 0x400;
    constexpr size_t kArena = (RESERVED_MODERN_FX_END - RESERVED_MODERN_FX - kImageBytes) / 4 - 16 - kSetupBytes;
    World world;
    world.set_quality(quality);
    const size_t sparks = world.sparks().size(), spray = world.spray().size();
    float ahead = 0;
    size_t largest = 0;
    for (uint32_t clock = 1; clock <= 10000; ++clock) {
        ahead += 20;
        world.step(crowd(ahead, clock % 3 != 0), clock);
        if (clock % 97 != 0) continue;
        const Vector eye{0, 30, ahead - 80};
        const Mesh mesh = world.mesh(eye, {0, -0.2f, 1});
        const Encoding encoding = encode(mesh, eye, 1, RESERVED_MODERN_FX, RESERVED_MODERN_FX);
        largest = std::max(largest, (encoding.vertices.size() + encoding.commands.size()) * 4);
        require(mesh.triangles() > 0, "a busy race draws effects");
    }
    require(world.sparks().size() == sparks && world.spray().size() == spray, "the pools never grow");
    std::printf("largest frame: %zu of %zu bytes\n", largest, kArena);
    require(largest < kArena, "eight boosting craft in a pile-up fit in the memory for one view");
}

static void check_layout() {
    World world = high();
    uint32_t clock = 0;
    float ahead = 0;
    drive(world, 3, clock, ahead);
    const size_t young = world.mesh({0, 20, ahead - 60}, {0, 0, 1}).vertices.size();
    drive(world, 30, clock, ahead);
    const Mesh mesh = world.mesh({0, 20, ahead - 60}, {0, 0, 1});
    require(mesh.vertices.size() == young, "frame interpolation sees the same vertices every frame");
    const Encoding encoding = encode(mesh, {0, 20, ahead - 60}, 0, RESERVED_MODERN_FX, RESERVED_REFLECTIONS);
    size_t loaded = 0, opened = 0, closed = 0;
    for (size_t i = 0; i < encoding.commands.size(); i += 2) {
        const uint32_t word = encoding.commands[i];
        if (word >> 24 == 0x04) loaded += word >> 10 & 0x3F;
        if (word == kMatrixGroup) ++opened, i += 2;
        if (word == kPopMatrixGroup) ++closed;
    }
    require(loaded >= mesh.vertices.size(), "every vertex is loaded");
    require(opened == mesh.groups.size() && closed == opened, "every matrix group is closed");
}

static void check_spray() {
    World world = high();
    uint32_t clock = 0;
    float ahead = 0;
    drive(world, 10, clock, ahead, [](CarInput& car) {
        car.over_water = true;
        car.spray_width = 12;
    });
    const Mesh mesh = world.mesh({0, 20, ahead - 60}, {0, 0, 1});
    require(std::any_of(mesh.groups.begin(), mesh.groups.end(), [](const Group& group) { return group.image == Image::Mist; }),
            "a craft over water throws up spray");
}

static void check_invalid_vectors() {
    const float broken = std::nanf("");
    const auto breaks = {
        +[](CarInput& car, float value) { car.water.x = value; },
        +[](CarInput& car, float value) { car.ground.y = value; },
        +[](CarInput& car, float value) { car.ground_normal.y = value; },
        +[](CarInput& car, float value) { car.contact_normal.x = value; },
        +[](CarInput& car, float value) { car.forward.z = value; },
        +[](CarInput& car, float value) { car.side.x = value; },
        +[](CarInput& car, float value) { car.up.y = value; },
        +[](CarInput& car, float value) { car.spray_width = value; },
        +[](CarInput& car, float value) { car.nozzles[0].x = value; },
        +[](CarInput& car, float value) { car.thrust = value; },
    };
    for (const float value : {broken, HUGE_VALF, -HUGE_VALF}) {
        for (const auto change : breaks) {
            World world = high();
            uint32_t clock = 0;
            float ahead = 0;
            drive(world, 20, clock, ahead, [&](CarInput& car) {
                car.touching = car.over_water = car.boosting = true;
                change(car, value);
            });
            for (const Vertex& vertex : world.mesh({0, 20, ahead - 60}, {0, 0, 1}).vertices) {
                require(is_finite(vertex.position) && std::isfinite(vertex.alpha), "a broken input draws nothing broken");
            }
        }
    }
}

static void check_original() {
    World world;
    uint32_t clock = 0;
    float ahead = 0;
    drive(world, 60, clock, ahead, [](CarInput& car) { car.touching = car.boosting = car.over_water = true; });
    const Mesh mesh = world.mesh({0, 20, ahead - 60}, {0, 0, 1});
    require(mesh.vertices.empty() && mesh.groups.empty(), "Original draws nothing new");
    require(encode(mesh, {}, 0, 0, 0).commands.empty(), "Original emits no commands");
    require(world.ribbon(0, 0).capacity() == 0 && world.sparks().capacity() == 0, "Original keeps no history");
    world.set_quality(Quality::High);
    world.set_quality(Quality::Original);
    require(world.sparks().empty() && world.ribbon(0, 0).capacity() == 0, "turning effects off frees them");
}

int main() {
    check_ribbon();
    check_breaks();
    check_vortices();
    check_sparks();
    check_bounds(Quality::Enhanced);
    check_bounds(Quality::High);
    check_layout();
    check_spray();
    check_invalid_vectors();
    check_original();
    std::puts("PASS modern effects: ribbons, breaks, sparks, limits and layout");
}
