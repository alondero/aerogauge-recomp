#include "aero_cheats.h"
#include "aero_port_seams.h"
#include "aero_region.h"
#include "recomp.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <vector>

#undef NDEBUG
#include <cassert>
#include <cmath>

int aero_japan = 0;
extern "C" void aero_update_car(uint8_t*, recomp_context*);
extern "C" void aero_update_standings(uint8_t*, recomp_context*);

static std::vector<uint8_t> ram(8 * 1024 * 1024);
static uint8_t* rdram = ram.data();
static gpr addr(uint32_t address) { return static_cast<int32_t>(address); }
static gpr cars() { return addr(AERO_ADDR(0x8013FFB0u, 0x8013D030u)); }
static unsigned stride() { return AERO_BRANCH(0x20A0u, 0x2094u); }
static gpr car(unsigned i) { return cars() + i * stride(); }
static gpr race() { return addr(AERO_ADDR(0x8013FC88u, 0x8013CD08u)); }
static gpr table() { return addr(AERO_ADDR(0x8016C478u, 0x80169478u)); }
static gpr gates() { return addr(AERO_ADDR(0x8016C470u, 0x80169470u)); }
static unsigned projections;

static unsigned haptics_ticks;

extern "C" void aero_haptics_race_tick(uint8_t*, gpr) { ++haptics_ticks; }
extern "C" void aero_craft_light_published(uint8_t*, gpr, gpr) {}

static void project(uint8_t*, recomp_context* ctx) {
    ++projections;
    ctx->f0.fl = -float((static_cast<uint32_t>(ctx->r4) - static_cast<uint32_t>(cars())) / stride());
}
static void square_root(uint8_t*, recomp_context* ctx) { ctx->f0.fl = std::sqrt(ctx->f12.fl); }
static void front_contact(uint8_t*, recomp_context* ctx) { ctx->r2 = 1; }
static void unrelated_callee(uint8_t*, recomp_context* ctx) { ctx->r2 = 0; }

extern "C" recomp_func_t* get_function(int32_t address) {
    switch (static_cast<uint32_t>(address)) {
        case 0x8001D598u: case 0x8001DDB0u: return project;
        case 0x8006ADF0u: case 0x8006B880u: return square_root;
        case 0x8005EAF0u: case 0x8005F300u: return front_contact;
        default: return unrelated_callee;
    }
}

static void reset(unsigned count = 10) {
    std::fill(ram.begin(), ram.end(), 0);
    for (const auto& entry : aero::cheats::catalog) aero::cheats::set_enabled(entry.cheat, false);
    MEM_B(9, race()) = count;
    MEM_W(0, gates()) = 1;
    MEM_W(4, gates()) = addr(0x80700000u);
    MEM_W(4, cars()) = AERO_ADDR(0x8005C750u, 0x8005CCD0u);
    MEM_W(4, car(1)) = AERO_ADDR(0x8005C878u, 0x8005CDF4u);
    projections = 0;
}
static void standings() {
    recomp_context ctx{};
    ctx.r29 = addr(0x807FF000u);
    aero_update_standings(rdram, &ctx);
}
static void put_vector(gpr base, uint32_t offset, float x, float y, float z) {
    MEM_W(offset, base) = std::bit_cast<uint32_t>(x);
    MEM_W(offset + 4, base) = std::bit_cast<uint32_t>(y);
    MEM_W(offset + 8, base) = std::bit_cast<uint32_t>(z);
}
static void damage(unsigned slot, float collision, float accumulated) {
    const gpr settings = addr(0x80600000u);
    const gpr waypoints = addr(0x80610000u);
    MEM_W(0x20, car(slot)) = settings;
    MEM_W(0x44, car(slot)) = MEM_W(0x48, car(slot)) = waypoints;
    MEM_W(0x0C, settings) = std::bit_cast<uint32_t>(50.0f);
    MEM_W(0x7C, car(slot)) = std::bit_cast<uint32_t>(collision == 0.0f ? 10.0f : collision * 10.0f);
    MEM_W(0x28, car(slot)) = std::bit_cast<uint32_t>(accumulated);
    put_vector(car(slot), 0x14C, 0.0f, 1.0f, 0.0f);
    put_vector(car(slot), 0x158, 0.0f, 0.0f, 1.0f);
    put_vector(car(slot), 0x278, 0.0f, 0.0f, 1.0f);
    recomp_context ctx{};
    ctx.r4 = addr(0x80620000u);
    ctx.r5 = car(slot);
    ctx.r29 = addr(0x807FF000u);
    const unsigned ticks = haptics_ticks;
    aero_update_car(rdram, &ctx);
    assert(haptics_ticks == ticks + 1);
    assert(MEM_W(0x24, car(slot)) == std::bit_cast<uint32_t>(collision));
}

int main() {
#ifdef TEST_JP_ROM
    aero_japan = 1;
#endif
    using aero::cheats::Cheat;
    for (const auto& entry : aero::cheats::catalog) assert(!aero::cheats::enabled(entry.cheat));
    aero::cheats::set_enabled(static_cast<Cheat>(999), true);
    assert(!aero::cheats::enabled(static_cast<Cheat>(999)));
    reset();
    damage(0, 10, 45);
    assert(MEM_W(0x28, cars()) == std::bit_cast<uint32_t>(50.0f));
    assert(MEM_W(0x2C, cars()) == std::bit_cast<uint32_t>(100.0f));
    assert((MEM_BU(0x35, cars()) & 2) != 0);
    reset();
    aero::cheats::set_enabled(Cheat::InfiniteDamage, true);
    for (float collision : {0.0f, 10.0f, 20.0f}) {
        damage(0, collision, 45);
        assert(MEM_W(0x28, cars()) == 0 && MEM_W(0x2C, cars()) == 0);
        assert((MEM_BU(0x35, cars()) & 2) == 0);
    }
    MEM_B(0x35, cars()) = 2;
    damage(0, 10, 45);
    assert(MEM_BU(0x35, cars()) == 2);
    for (unsigned slot : {1u, 2u}) {
        damage(slot, 10, 45);
        assert(MEM_W(0x28, car(slot)) == std::bit_cast<uint32_t>(50.0f));
        assert(MEM_BU(0x35, car(slot)) & 2);
    }
    aero::cheats::set_enabled(Cheat::InfiniteDamage, false);
    MEM_B(0x35, cars()) = 0;
    damage(0, 10, 0);
    assert(MEM_W(0x28, cars()) == std::bit_cast<uint32_t>(10.0f));
    aero::cheats::set_enabled(Cheat::InfiniteDamage, true);
    assert(aero_cheat_damage(rdram, static_cast<uint32_t>(cars()), 5.0f) == 0.0f);
    const auto unchanged = ram;
    for (uint32_t invalid : {0u, 0x80000001u, 0x807FFFD4u, 0xA013FFB0u}) {
        assert(aero_cheat_damage(rdram, invalid, 7.0f) == 7.0f && ram == unchanged);
    }
    assert(aero_cheat_damage(nullptr, cars(), 7.0f) == 7.0f);

    for (unsigned count = 1; count <= 10; ++count) {
        reset(count);
        standings();
        assert(projections == count);
        assert(MEM_BU(8, cars()) == count);
        std::array<std::array<uint32_t, 3>, 10> normal{};
        for (unsigned i = 0; i < count; ++i)
            for (unsigned w = 0; w < 3; ++w) normal[i][w] = MEM_W(i * 12 + w * 4, table());
        aero::cheats::set_enabled(Cheat::AlwaysFirstPosition, true);
        standings();
        assert(projections == count * 2 && MEM_BU(9, race()) == count);
        assert(MEM_BU(8, cars()) == 1 && MEM_BU(0x58, race()) == 1);
        for (unsigned i = 0; i < count; ++i) {
            const unsigned previous = i == 0 ? count - 1 : i - 1;
            for (unsigned w = 0; w < 3; ++w)
                assert(static_cast<uint32_t>(MEM_W(i * 12 + w * 4, table())) == normal[previous][w]);
            const gpr ranked_car = addr(MEM_W(i * 12, table()));
            assert(MEM_BU(8, ranked_car) == i + 1);
        }
        aero::cheats::set_enabled(Cheat::AlwaysFirstPosition, false);
        standings();
        assert(MEM_BU(8, cars()) == count);
        for (unsigned i = 0; i < count; ++i) assert(MEM_BU(9, car(i)) == 0);
    }
    reset();
    standings();
    aero::cheats::set_enabled(Cheat::AlwaysFirstPosition, true);
    for (uint32_t invalid : {0u, 0x807FFFFCu, static_cast<uint32_t>(cars()),
                             static_cast<uint32_t>(car(2)) + 1u}) {
        MEM_W(0, table()) = invalid;
        const auto before = ram;
        aero_cheat_standings(rdram);
        assert(ram == before);
    }
    for (unsigned invalid_count : {0u, 11u, 255u}) {
        MEM_B(9, race()) = invalid_count;
        const auto before = ram;
        aero_cheat_standings(rdram);
        assert(ram == before);
    }
    reset();
    MEM_W(4, cars()) = 0;
    standings();
    const auto demo = ram;
    aero::cheats::set_enabled(Cheat::AlwaysFirstPosition, true);
    aero_cheat_standings(rdram);
    assert(ram == demo);
    aero_cheat_standings(nullptr);
    std::puts("PASS: ROM damage and standings, toggles, P1 isolation and bounds");
}
