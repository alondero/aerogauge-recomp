#include "aero_cheats.h"
#include "aero_player.h"

extern "C" void aero_cheat_damage(uint8_t* rdram, recomp_context* ctx) {
    if (!rdram || !ctx || !aero::cheats::enabled(aero::cheats::Cheat::InfiniteDamage)) return;
    const uint32_t address = static_cast<uint32_t>(ctx->r16);
    if (address < 0x80000000u || address > 0x807FFFD0u || (address & 3u)) return;
    const gpr car = static_cast<int32_t>(address);
    if (aero_car_player(rdram, car) != 0) return;
    ctx->f12.u32l = 0;
    MEM_W(0x28, car) = 0;
    MEM_W(0x2C, car) = 0;
}

extern "C" void aero_cheat_standings(uint8_t* rdram, recomp_context*) {
    if (!rdram || !aero::cheats::enabled(aero::cheats::Cheat::AlwaysFirstPosition)) return;
    const gpr race = static_cast<int32_t>(AERO_ADDR(0x8013FC88u, 0x8013CD08u));
    const gpr cars = static_cast<int32_t>(AERO_ADDR(0x8013FFB0u, 0x8013D030u));
    const gpr standings = static_cast<int32_t>(AERO_ADDR(0x8016C478u, 0x80169478u));
    const uint32_t stride = AERO_BRANCH(0x20A0u, 0x2094u);
    const unsigned count = MEM_BU(9, race);
    if (count < 1 || count > 10 || aero_car_player(rdram, cars) != 0) return;
    unsigned seen = 0;
    unsigned player_index = 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t pointer = MEM_W(i * 12, standings);
        const uint32_t base = static_cast<uint32_t>(cars);
        if (pointer < base || (pointer - base) % stride != 0) return;
        const unsigned slot = (pointer - base) / stride;
        if (slot >= count || (seen & (1u << slot))) return;
        seen |= 1u << slot;
        if (slot == 0) player_index = i;
    }
    uint32_t player[3];
    for (unsigned word = 0; word < 3; ++word)
        player[word] = MEM_W(player_index * 12 + word * 4, standings);
    for (unsigned i = player_index; i > 0; --i)
        for (unsigned word = 0; word < 3; ++word)
            MEM_W(i * 12 + word * 4, standings) = MEM_W((i - 1) * 12 + word * 4, standings);
    for (unsigned word = 0; word < 3; ++word)
        MEM_W(word * 4, standings) = player[word];
}
