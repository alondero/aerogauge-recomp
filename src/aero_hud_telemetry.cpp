#include "aero_hud_telemetry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <mutex>

#include "aero_settings.h"
#include "aero_vector.h"

namespace {

constexpr int kSplitSteps = 240;
constexpr uint32_t kNoTime = 0;
constexpr uint32_t kMicrosecondsPerMillisecond = 1000;
constexpr uint32_t kShortestLap = 5'000'000;
constexpr float kKilometersPerMile = 1.609344f;

struct LapTrace {
    std::array<uint32_t, kSplitSteps + 1> times{};
    int reached = 0;
};

struct SplitTimer {
    LapTrace current;
    LapTrace best;
    uint32_t best_time = kNoTime;
    uint32_t last_time = kNoTime;
    uint32_t previous_time = 0;
    uint32_t split_serial = 0;
    int32_t split_delta = 0;
    int lap = 0;
    int sector = 0;
    bool has_split = false;
    bool split_is_lap = false;

    void begin_race() {
        current = {};
        last_time = kNoTime;
        previous_time = 0;
        lap = 0;
        sector = 0;
        has_split = false;
    }

    void show_split(int32_t delta, bool is_lap) {
        split_delta = delta;
        split_is_lap = is_lap;
        has_split = true;
        ++split_serial;
    }

    void finish_lap(uint32_t time) {
        if (time < kShortestLap) return;
        if (best_time != kNoTime) show_split(difference(time, best_time), true);
        last_time = time;
        if (best_time == kNoTime || time < best_time) {
            extend(current, kSplitSteps, time);
            best = current;
            best_time = time;
        }
    }

    static int32_t difference(uint32_t time, uint32_t reference) {
        return int32_t((int64_t(time) - int64_t(reference)) / kMicrosecondsPerMillisecond);
    }

    static void extend(LapTrace& trace, int step, uint32_t time) {
        const uint32_t from = trace.times[trace.reached];
        if (step <= trace.reached || time < from) return;
        const int span = step - trace.reached;
        for (int i = 1; i <= span; ++i) {
            trace.times[trace.reached + i] = from + uint32_t((uint64_t(time) - from) * uint64_t(i) / uint64_t(span));
        }
        trace.reached = step;
    }

    static uint32_t time_at(const LapTrace& trace, float progress) {
        const float place = aero::clamped(progress, 0.0f, 1.0f) * float(kSplitSteps);
        const int step = std::min(int(place), kSplitSteps - 1);
        const float rest = place - float(step);
        return uint32_t(float(trace.times[step]) + float(trace.times[step + 1] - trace.times[step]) * rest);
    }

    void update(AeroHudPlayer& player) {
        const float progress = aero::clamped(player.progress, 0.0f, 1.0f);
        if (player.lap != lap) {
            if (lap > 0 && player.lap == lap + 1) {
                finish_lap(player.last_lap_microseconds != kNoTime ? player.last_lap_microseconds : previous_time);
            }
            lap = player.lap;
            sector = 0;
            current = {};
        }
        previous_time = player.lap_microseconds;
        const int step = int(progress * float(kSplitSteps));
        const bool moved_on = step > current.reached && step - current.reached < kSplitSteps / 4;
        if (lap > 0 && moved_on) extend(current, step, player.lap_microseconds);

        const bool on_pace = lap > 0 && current.reached > 0 && std::abs(step - current.reached) <= 2;
        player.has_lap_delta = best_time != kNoTime && on_pace;
        if (player.has_lap_delta) {
            player.lap_delta_milliseconds = difference(player.lap_microseconds, time_at(best, progress));
        }
        const int now_in = std::min(current.reached * AERO_HUD_SECTORS / kSplitSteps, AERO_HUD_SECTORS - 1);
        if (now_in > sector) {
            if (player.has_lap_delta) show_split(player.lap_delta_milliseconds, false);
            sector = now_in;
        }
        player.sector = uint8_t(sector);
        player.last_lap_microseconds = last_time;
        player.best_lap_microseconds = best_time;
        player.has_split_delta = has_split;
        player.split_is_lap = split_is_lap;
        player.split_delta_milliseconds = split_delta;
        player.split_serial = split_serial;
    }
};

void drop_invalid_readings(AeroHudFrame& frame) {
    for (AeroHudPlayer& player : frame.players) {
        for (float* reading : {&player.kilometers_per_hour, &player.boost, &player.heat, &player.damage,
                               &player.altitude, &player.pitch, &player.roll, &player.progress}) {
            if (!std::isfinite(*reading)) *reading = 0.0f;
        }
    }
    for (AeroHudMarker& car : frame.cars) {
        if (!std::isfinite(car.heading)) car.heading = 0.0f;
    }
}

struct Exchange {
    std::mutex mutex;
    std::array<AeroHudFrame, 2> frames{};
    int front = 0;
    AeroHudMap map{};
};

Exchange& exchange() {
    static Exchange instance;
    return instance;
}

struct Session {
    std::array<SplitTimer, AERO_HUD_PLAYERS> timers;
    uint32_t clock = 0;
    uint32_t serial = 0;
    uint32_t race_serial = 0;
    int course = -1;
    bool is_versus = false;
};

Session& session() {
    static Session instance;
    return instance;
}

}

extern "C" int aero_hud_is_classic(void) { return aero_setting_int(AERO_SETTING_HUD_STYLE) == HUD_STYLE_CLASSIC; }

extern "C" void aero_hud_publish(AeroHudFrame* frame) {
    Session& race = session();
    drop_invalid_readings(*frame);
    const bool is_versus = frame->is_versus != 0;
    if (race.course != frame->course || race.is_versus != is_versus) {
        race.timers = {};
        race.course = frame->course;
        race.is_versus = is_versus;
        race.clock = UINT32_MAX;
    }
    if (frame->clock < race.clock) {
        for (SplitTimer& timer : race.timers) timer.begin_race();
        ++race.race_serial;
    }
    race.clock = frame->clock;
    for (int i = 0; i < (is_versus ? 2 : 1); ++i) race.timers[i].update(frame->players[i]);
    frame->serial = ++race.serial;
    frame->race_serial = race.race_serial;
    frame->is_live = 1;

    Exchange& shared = exchange();
    std::lock_guard lock(shared.mutex);
    const int back = 1 - shared.front;
    shared.frames[back] = *frame;
    shared.front = back;
}

extern "C" void aero_hud_withdraw(void) {
    Exchange& shared = exchange();
    std::lock_guard lock(shared.mutex);
    shared.frames[shared.front].is_live = 0;
}

extern "C" int aero_hud_latest(AeroHudFrame* frame) {
    Exchange& shared = exchange();
    std::lock_guard lock(shared.mutex);
    *frame = shared.frames[shared.front];
    return frame->is_live;
}

extern "C" AeroHudMapScale aero_hud_fit_map(const AeroHudPoint* points, int count, int is_turned) {
    AeroHudMapScale fit{0.0f, 0.0f, 1.0f, uint8_t(is_turned != 0)};
    if (count <= 0) return fit;
    float right = -INFINITY;
    float bottom = -INFINITY;
    fit.left = INFINITY;
    fit.top = INFINITY;
    for (int i = 0; i < count; ++i) {
        const float x = is_turned ? points[i].y : points[i].x;
        const float y = is_turned ? -points[i].x : points[i].y;
        fit.left = std::min(fit.left, x);
        right = std::max(right, x);
        fit.top = std::min(fit.top, y);
        bottom = std::max(bottom, y);
    }
    constexpr float margin = 0.08f;
    const float span = std::max({right - fit.left, bottom - fit.top, 1.0f});
    fit.scale = (1.0f - 2.0f * margin) / span;
    fit.left -= (1.0f / fit.scale - (right - fit.left)) * 0.5f;
    fit.top -= (1.0f / fit.scale - (bottom - fit.top)) * 0.5f;
    return fit;
}

extern "C" AeroHudPoint aero_hud_place_on_map(const AeroHudMapScale* fit, AeroHudPoint world) {
    const float x = fit->is_turned ? world.y : world.x;
    const float y = fit->is_turned ? -world.x : world.y;
    return {aero::clamped((x - fit->left) * fit->scale, 0.0f, 1.0f),
            aero::clamped((y - fit->top) * fit->scale, 0.0f, 1.0f)};
}

extern "C" void aero_hud_publish_map(const AeroHudPoint* points, int count) {
    Exchange& shared = exchange();
    std::lock_guard lock(shared.mutex);
    shared.map.count = std::clamp(count, 0, int(AERO_HUD_MAP_POINTS));
    std::copy_n(points, shared.map.count, shared.map.points);
    ++shared.map.serial;
}

extern "C" uint32_t aero_hud_latest_map(AeroHudMap* map) {
    Exchange& shared = exchange();
    std::lock_guard lock(shared.mutex);
    if (map->serial != shared.map.serial) *map = shared.map;
    return map->serial;
}

extern "C" float aero_hud_shown_speed(float kilometers_per_hour, int unit) {
    return unit == HUD_SPEED_MPH ? kilometers_per_hour / kKilometersPerMile : kilometers_per_hour;
}

extern "C" AeroHeatLevel aero_hud_heat_level(float heat) {
    if (heat >= float(AERO_HUD_TURBO_LIMIT)) return AERO_HEAT_LOCKED;
    if (heat >= 65.0f) return AERO_HEAT_HOT;
    return heat >= 40.0f ? AERO_HEAT_WARM : AERO_HEAT_COOL;
}

extern "C" void aero_hud_format_delta(int32_t milliseconds, char text[16]) {
    const int64_t size = std::min<int64_t>(std::abs(int64_t(milliseconds)), 99'990);
    std::snprintf(text, 16, "%c%02d.%02d", milliseconds < 0 ? '-' : '+', int(size / 1000), int(size % 1000 / 10));
}

extern "C" void aero_hud_format_time(uint32_t microseconds, char text[16]) {
    const uint32_t milliseconds = microseconds / kMicrosecondsPerMillisecond;
    std::snprintf(text, 16, "%02u:%02u.%03u", std::min(milliseconds / 60'000, 99u), milliseconds / 1000 % 60,
                  milliseconds % 1000);
}
