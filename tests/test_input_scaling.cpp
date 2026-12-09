#undef NDEBUG
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#include "aero_input.h"

void convert_to_n64_range(float x, float y, int8_t& stick_x, int8_t& stick_y);

namespace ultramodern {
void send_si_message() { std::abort(); }
}

namespace {

constexpr int kRomMenuDirectionThreshold = 41;
constexpr int kRomDeadzone = 7;
constexpr int kRomMenuRawMinimum = kRomMenuDirectionThreshold + kRomDeadzone;

struct N64Pair {
    int8_t x;
    int8_t y;
};

N64Pair round_trip(int8_t x, int8_t y) {
    int8_t out_x = 0;
    int8_t out_y = 0;
    convert_to_n64_range(aero_n64_stick_to_normalized(x), aero_n64_stick_to_normalized(y),
                         out_x, out_y);
    return {out_x, out_y};
}

void check_normalization_uses_the_octagon_inradius() {
    const float normalized_full = aero_n64_stick_to_normalized((int8_t)N64_STICK_MAX);
    assert(normalized_full > 0.97f && normalized_full < 0.98f);
    assert(aero_n64_stick_to_normalized(0) == 0.0f);
    assert(aero_n64_stick_to_normalized((int8_t)-N64_STICK_MAX) < 0.0f);
}

void check_cardinal_round_trip() {
    for (int v : {0, 20, 48, 53, 74, 76, 80, -53, -80}) {
        const N64Pair px = round_trip((int8_t)v, 0);
        const N64Pair py = round_trip(0, (int8_t)v);
        assert(std::abs(px.x - v) <= 1 && px.y == 0);
        assert(std::abs(py.y - v) <= 1 && py.x == 0);
    }
}

void check_full_deflection_clears_the_rom_menu_threshold() {
    const N64Pair cardinal = round_trip((int8_t)N64_STICK_MAX, 0);
    assert(cardinal.x >= kRomMenuRawMinimum);

    const N64Pair diagonal = round_trip((int8_t)N64_STICK_MAX, (int8_t)N64_STICK_MAX);
    assert(diagonal.x >= kRomMenuRawMinimum && diagonal.y >= kRomMenuRawMinimum);

    const N64Pair most_of_the_way = round_trip(74, 0);
    assert(most_of_the_way.x >= kRomMenuRawMinimum);
}

void check_sdl_axis_mapping() {
    assert(aero_pad_axis_to_n64(0) == 0);
    assert(aero_pad_axis_to_n64(PAD_AXIS_DEADZONE - 1) == 0);
    assert(aero_pad_axis_to_n64(-(PAD_AXIS_DEADZONE - 1)) == 0);

    assert(aero_pad_axis_to_n64(PAD_AXIS_DEADZONE) > 0);
    assert(aero_pad_axis_to_n64(32767) == N64_STICK_MAX);
    assert(aero_pad_axis_to_n64(-32767) == -N64_STICK_MAX);
    assert(aero_pad_axis_to_n64(-32768) == -N64_STICK_MAX);

    const int8_t half = aero_pad_axis_to_n64(16383);
    assert(half > 0 && half < N64_STICK_MAX);
}

void check_normalized_sampling() {
    assert(aero_normalized_stick_to_n64(1.0f) == N64_STICK_MAX);
    assert(aero_normalized_stick_to_n64(-1.0f) == -N64_STICK_MAX);
    assert(aero_normalized_stick_to_n64(0.5f) == N64_STICK_MAX / 2);
    assert(aero_normalized_stick_to_n64(0.0f) == 0);
}

void check_touch_sampling() {
    assert(aero_touch_axis_to_n64(80) == N64_STICK_MAX);
    assert(aero_touch_axis_to_n64(-80) == -N64_STICK_MAX);
    assert(aero_touch_axis_to_n64(200) == N64_STICK_MAX);
    assert(aero_touch_axis_to_n64(-200) == -N64_STICK_MAX);
}

void check_normalized_snapshot_sampling() {
    const uint32_t snapshot = aero_input_pack(
        0, aero_normalized_stick_to_n64(1.0f), aero_normalized_stick_to_n64(-0.5f));
    assert(aero_input_snapshot_stick_x(snapshot) == N64_STICK_MAX);
    assert(aero_input_snapshot_stick_y(snapshot) == -(N64_STICK_MAX / 2));
}

void check_sample_input_merge() {
    const AeroSampledInput frontend = aero_sample_input(0x4000, 0.5f, -0.5f, 0x0001, 80, -80);
    assert(frontend.buttons == 0x4001);
    assert(frontend.stick_x == N64_STICK_MAX / 2);
    assert(frontend.stick_y == -(N64_STICK_MAX / 2));

    const AeroSampledInput touch_fallback = aero_sample_input(0, 0.0f, 0.0f, 0x0200, 80, -80);
    assert(touch_fallback.buttons == 0x0200);
    assert(touch_fallback.stick_x == N64_STICK_MAX);
    assert(touch_fallback.stick_y == -N64_STICK_MAX);
}

void check_snapshot_handoff() {
    const uint32_t snapshot = aero_input_pack((uint16_t)0x9000, (int8_t)-80, (int8_t)53);
    assert(aero_input_snapshot_buttons(snapshot) == 0x9000);
    assert(aero_input_snapshot_stick_x(snapshot) == -80);
    assert(aero_input_snapshot_stick_y(snapshot) == 53);

    const uint32_t negative = aero_input_pack((uint16_t)0xFFFF, (int8_t)-1, (int8_t)-128);
    assert(aero_input_snapshot_buttons(negative) == 0xFFFF);
    assert(aero_input_snapshot_stick_x(negative) == -1);
    assert(aero_input_snapshot_stick_y(negative) == -128);
}

void check_pulse_window() {
    assert(!aero_input_pulse_active(99, 60, 6, 100, 0));
    assert(aero_input_pulse_active(100, 60, 6, 100, 0));
    assert(aero_input_pulse_active(105, 60, 6, 100, 0));
    assert(!aero_input_pulse_active(106, 60, 6, 100, 0));
    assert(!aero_input_pulse_active(166, 60, 6, 100, 0));
    assert(aero_input_pulse_active(160, 60, 6, 100, 0));

    assert(aero_input_pulse_active(160, 60, 6, 100, 2));
    assert(!aero_input_pulse_active(220, 60, 6, 100, 2));

    assert(!aero_input_pulse_active(100, 0, 6, 100, 0));
}

void check_input_script_events() {
    AeroInputScriptEvent event{};
    assert(aero_input_parse_script_event("260:1000", &event));
    assert(event.vi == 260 && event.controller == 0 && event.buttons == 0x1000 && event.stick_x == 0 && event.stick_y == 0);

    assert(aero_input_parse_script_event("261@1:8000", &event));
    assert(event.vi == 261 && event.controller == 1 && event.buttons == 0x8000);

    assert(aero_input_parse_script_event("300:0400:0:-80", &event));
    assert(event.vi == 300 && event.buttons == 0x0400 && event.stick_x == 0 && event.stick_y == -80);

    assert(!aero_input_parse_script_event("", &event));
    assert(!aero_input_parse_script_event("300", &event));
    assert(!aero_input_parse_script_event("-1:1000", &event));
    assert(!aero_input_parse_script_event("300:10000", &event));
    assert(!aero_input_parse_script_event("300:1000:0:-128", &event));
    assert(!aero_input_parse_script_event("300:1000:0:0:0", &event));
    assert(!aero_input_parse_script_event("300@4:1000", &event));
    assert(!aero_input_parse_script_event("300@x:1000", &event));
    assert(!aero_input_parse_script_event("300@:1000", &event));
    assert(!aero_input_parse_script_event("300:", &event));
    assert(!aero_input_parse_script_event("300:1000::0", &event));
    assert(!aero_input_parse_script_event("300:1000:0:", &event));

    const AeroInputScriptEvent events[] = {
        {260, 0, 0x1000, 0, 0},
        {266, 0, 0x0000, 0, 0},
        {300, 0, 0x0000, 0, -80},
        {270, 1, 0x8000, 0, 0},
    };
    AeroInputScriptEvent state{};
    assert(!aero_input_script_state(259, 0, events, 4, &state));
    assert(aero_input_script_state(260, 0, events, 4, &state));
    assert(state.buttons == 0x1000);
    assert(aero_input_script_state(299, 0, events, 4, &state));
    assert(state.buttons == 0 && state.stick_y == 0);
    assert(aero_input_script_state(400, 0, events, 4, &state));
    assert(state.buttons == 0 && state.stick_y == -80);
    assert(!aero_input_script_state(269, 1, events, 4, &state));
    assert(aero_input_script_state(400, 1, events, 4, &state));
    assert(state.buttons == 0x8000);
}

}

int main() {
    check_normalization_uses_the_octagon_inradius();
    check_cardinal_round_trip();
    check_full_deflection_clears_the_rom_menu_threshold();
    check_sdl_axis_mapping();
    check_normalized_sampling();
    check_touch_sampling();
    check_normalized_snapshot_sampling();
    check_sample_input_merge();
    check_snapshot_handoff();
    check_pulse_window();
    check_input_script_events();
    std::printf("PASS: host stick mapping round-trips through convert_to_n64_range; "
                "full deflection clears the ROM menu threshold (%d raw)\n",
                kRomMenuRawMinimum);
    return 0;
}
