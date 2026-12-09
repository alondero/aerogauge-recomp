#ifndef AERO_INPUT_H
#define AERO_INPUT_H

#include <algorithm>
#include <cstdint>
#include <cstdlib>


static constexpr int N64_STICK_MAX = 80;

static constexpr int PAD_AXIS_DEADZONE = 8000;

static constexpr float ULTRAMODERN_STICK_INRADIUS = 82.0f;

static inline int8_t aero_pad_axis_to_n64(int v) {
    if (v > -PAD_AXIS_DEADZONE && v < PAD_AXIS_DEADZONE) return 0;
    float f = v / 32767.0f;
    if (f >  1.0f) f =  1.0f;
    if (f < -1.0f) f = -1.0f;
    return (int8_t)(f * N64_STICK_MAX);
}

static inline int8_t aero_normalized_stick_to_n64(float value) {
    if (value > 1.0f) value = 1.0f;
    if (value < -1.0f) value = -1.0f;
    return static_cast<int8_t>(value * N64_STICK_MAX);
}

static inline int8_t aero_touch_axis_to_n64(int value) {
    return static_cast<int8_t>(std::clamp(value, -N64_STICK_MAX, N64_STICK_MAX));
}

struct AeroSampledInput {
    uint16_t buttons;
    int8_t stick_x;
    int8_t stick_y;
};

static inline AeroSampledInput aero_merge_gyro(AeroSampledInput input, float steering) {
    if (input.stick_x == 0) input.stick_x = aero_normalized_stick_to_n64(steering);
    return input;
}

static inline AeroSampledInput aero_sample_input(uint16_t frontend_buttons,
                                                  float normalized_x,
                                                  float normalized_y,
                                                  uint16_t touch_buttons = 0,
                                                  int touch_x = 0,
                                                  int touch_y = 0) {
    const bool use_touch_x = normalized_x == 0.0f && touch_x != 0;
    const bool use_touch_y = normalized_y == 0.0f && touch_y != 0;
    return {
        static_cast<uint16_t>(frontend_buttons | touch_buttons),
        use_touch_x ? aero_touch_axis_to_n64(touch_x) : aero_normalized_stick_to_n64(normalized_x),
        use_touch_y ? aero_touch_axis_to_n64(touch_y) : aero_normalized_stick_to_n64(normalized_y),
    };
}

static inline float aero_n64_stick_to_normalized(int8_t v) {
    return v / ULTRAMODERN_STICK_INRADIUS;
}

static constexpr uint32_t AERO_INPUT_SNAPSHOT_BUTTONS = 0x0000FFFFu;
static constexpr int AERO_INPUT_SNAPSHOT_STICK_X_SHIFT = 16;
static constexpr int AERO_INPUT_SNAPSHOT_STICK_Y_SHIFT = 24;

static inline uint32_t aero_input_pack(uint16_t buttons, int8_t sx, int8_t sy) {
    return (uint32_t)buttons
         | ((uint32_t)(uint8_t)sx << AERO_INPUT_SNAPSHOT_STICK_X_SHIFT)
         | ((uint32_t)(uint8_t)sy << AERO_INPUT_SNAPSHOT_STICK_Y_SHIFT);
}

static inline uint16_t aero_input_snapshot_buttons(uint32_t snapshot) {
    return (uint16_t)(snapshot & AERO_INPUT_SNAPSHOT_BUTTONS);
}

static inline int8_t aero_input_snapshot_stick_x(uint32_t snapshot) {
    return (int8_t)((snapshot >> AERO_INPUT_SNAPSHOT_STICK_X_SHIFT) & 0xFFu);
}

static inline int8_t aero_input_snapshot_stick_y(uint32_t snapshot) {
    return (int8_t)((snapshot >> AERO_INPUT_SNAPSHOT_STICK_Y_SHIFT) & 0xFFu);
}

struct AeroInputScriptEvent {
    int vi;
    uint8_t controller;
    uint16_t buttons;
    int8_t stick_x;
    int8_t stick_y;
};

static inline bool aero_input_parse_script_event(const char* text, AeroInputScriptEvent* event) {
    if (text == nullptr || event == nullptr || *text == '\0') return false;
    char* end = nullptr;
    const long vi = std::strtol(text, &end, 10);
    if (end == text || vi < 0 || vi > 0x7FFFFFFF) return false;
    long controller = 0;
    if (*end == '@') {
        const char* controller_start = end + 1;
        controller = std::strtol(controller_start, &end, 10);
        if (end == controller_start || controller < 0 || controller > 3) return false;
    }
    if (*end != ':') return false;
    const char* buttons_start = end + 1;
    const unsigned long buttons = std::strtoul(buttons_start, &end, 16);
    if (end == buttons_start || buttons > 0xFFFFul) return false;
    long sx = 0;
    long sy = 0;
    if (*end != '\0') {
        if (*end != ':') return false;
        const char* sx_start = end + 1;
        sx = std::strtol(sx_start, &end, 10);
        if (end == sx_start || *end != ':') return false;
        const char* sy_start = end + 1;
        sy = std::strtol(sy_start, &end, 10);
        if (end == sy_start || *end != '\0') return false;
    }
    if (sx < -127 || sx > 127 || sy < -127 || sy > 127) return false;
    *event = {(int)vi, (uint8_t)controller, (uint16_t)buttons, (int8_t)sx, (int8_t)sy};
    return true;
}

static inline bool aero_input_script_state(int vi, int controller, const AeroInputScriptEvent* events,
                                           size_t count, AeroInputScriptEvent* state) {
    bool found = false;
    for (size_t i = 0; i < count; ++i) {
        if (events[i].controller == controller && events[i].vi <= vi &&
            (!found || events[i].vi >= state->vi)) {
            *state = events[i];
            found = true;
        }
    }
    return found;
}

static inline int aero_input_pulse_active(int vi, int period, int duty, int start, int count) {
    if (period <= 0 || vi < start) return 0;
    if (count > 0 && (vi - start) / period >= count) return 0;
    return ((vi - start) % period) < duty;
}

#endif
