#include "aero_cheats.h"
#include "aero_player.h"
#include "aero_port_seams.h"
#include "aero_guest.h"

extern "C" float aero_cheat_damage(uint8_t* rdram, gpr car, float collision) {
    if (!rdram || !aero::cheats::enabled(aero::cheats::Cheat::InfiniteDamage)) return collision;
    const uint32_t address = static_cast<uint32_t>(car);
    if (!aero_is_guest_word_record(address, CAR_DAMAGE_PERCENT + 4)) return collision;
    car = static_cast<int32_t>(address);
    if (aero_car_player(rdram, car) != 0) return collision;
    MEM_W(CAR_DAMAGE, car) = 0;
    MEM_W(CAR_DAMAGE_PERCENT, car) = 0;
    return 0.0f;
}

extern "C" void aero_cheat_standings(uint8_t* rdram) {
    if (!rdram || !aero::cheats::enabled(aero::cheats::Cheat::AlwaysFirstPosition)) return;
    const gpr race = RACE_STATE;
    const gpr cars = CARS;
    const gpr standings = RACE_ORDER_TABLE;
    const uint32_t stride = CAR_STRIDE;
    constexpr unsigned kMaxCars = 10;
    constexpr unsigned kEntryWords = RACE_ORDER_SIZE / 4;
    const unsigned count = MEM_BU(RACE_CAR_COUNT, race);
    if (count < 1 || count > kMaxCars || aero_car_player(rdram, cars) != 0) return;
    unsigned seen = 0;
    unsigned player_index = 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t pointer = MEM_W(i * RACE_ORDER_SIZE + RACE_ORDER_CAR, standings);
        const uint32_t base = static_cast<uint32_t>(cars);
        if (pointer < base || (pointer - base) % stride != 0) return;
        const unsigned slot = (pointer - base) / stride;
        if (slot >= count || (seen & (1u << slot))) return;
        seen |= 1u << slot;
        if (slot == 0) player_index = i;
    }
    uint32_t player[kEntryWords];
    for (unsigned word = 0; word < kEntryWords; ++word)
        player[word] = ELEMENT_W(standings, player_index * kEntryWords + word);
    for (unsigned i = player_index; i > 0; --i)
        for (unsigned word = 0; word < kEntryWords; ++word)
            ELEMENT_W(standings, i * kEntryWords + word) = ELEMENT_W(standings, (i - 1) * kEntryWords + word);
    for (unsigned word = 0; word < kEntryWords; ++word)
        ELEMENT_W(standings, word) = player[word];
}
