#include "aero_hud_telemetry.h"
#include "aero_settings.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
}

std::string delta(int32_t milliseconds) {
    char text[16];
    aero_hud_format_delta(milliseconds, text);
    return text;
}

std::string time_text(uint32_t microseconds) {
    char text[16];
    aero_hud_format_time(microseconds, text);
    return text;
}

void test_text() {
    check(delta(-420) == "-00.42", "a faster split is signed");
    check(delta(1180) == "+01.18", "a slower split is signed");
    check(delta(0) == "+00.00", "a level split");
    check(delta(INT32_MIN) == "-99.99", "a huge split is bounded");
    check(time_text(0) == "00:00.000", "zero time");
    check(time_text(83'456'789) == "01:23.456", "a time is cut to milliseconds");
    check(time_text(UINT32_MAX) == "71:34.967", "the longest time fits");
}

void test_units_and_heat() {
    check(aero_hud_shown_speed(900.0f, HUD_SPEED_KMH) == 900.0f, "km/h is unchanged");
    check(std::fabs(aero_hud_shown_speed(160.9344f, HUD_SPEED_MPH) - 100.0f) < 0.001f, "mph conversion");
    check(aero_hud_heat_level(0.0f) == AERO_HEAT_COOL, "a cold engine");
    check(aero_hud_heat_level(40.0f) == AERO_HEAT_WARM, "a warm engine");
    check(aero_hud_heat_level(79.9f) == AERO_HEAT_HOT, "an engine near its limit");
    check(aero_hud_heat_level(80.0f) == AERO_HEAT_LOCKED, "Turbo locks at the game's limit");
}

AeroHudFrame frame_at(uint32_t clock, int lap, float progress, uint32_t lap_time, uint32_t last_lap = 0) {
    AeroHudFrame frame{};
    frame.clock = clock;
    frame.players[0].lap = uint8_t(lap);
    frame.players[0].progress = progress;
    frame.players[0].lap_microseconds = lap_time;
    frame.players[0].last_lap_microseconds = last_lap;
    return frame;
}

AeroHudPlayer drive_lap(uint32_t& clock, int lap, uint32_t duration, uint32_t last_lap, float until = 1.0f) {
    AeroHudPlayer player{};
    for (int step = 0; step < int(300 * until); ++step) {
        const float progress = float(step) / 300.0f;
        AeroHudFrame frame = frame_at(++clock, lap, progress, uint32_t(float(duration) * progress), last_lap);
        aero_hud_publish(&frame);
        player = frame.players[0];
    }
    return player;
}

void test_splits() {
    uint32_t clock = 0;
    AeroHudPlayer first = drive_lap(clock, 1, 40'000'000, 0);
    check(!first.has_lap_delta && !first.has_split_delta, "the first lap has nothing to compare with");
    AeroHudPlayer second = drive_lap(clock, 2, 44'000'000, 40'000'000, 0.5f);
    check(second.best_lap_microseconds == 40'000'000, "the first lap becomes the best");
    check(second.has_lap_delta && std::abs(second.lap_delta_milliseconds - 2000) < 60, "the live delta follows the lap");
    check(second.has_split_delta && std::abs(second.split_delta_milliseconds - 1333) < 60, "the first sector is timed");
    check(second.sector == 1 && !second.split_is_lap, "the sector advances");
    drive_lap(clock, 2, 44'000'000, 40'000'000);
    AeroHudFrame third = frame_at(++clock, 3, 0.0f, 0, 38'500'000);
    aero_hud_publish(&third);
    check(third.players[0].split_is_lap && third.players[0].split_delta_milliseconds == -1500, "a lap is compared");
    check(third.players[0].best_lap_microseconds == 38'500'000, "a faster lap replaces the best");

    const uint32_t race = third.race_serial;
    AeroHudFrame again = frame_at(1, 1, 0.0f, 0);
    aero_hud_publish(&again);
    check(again.race_serial != race, "a restart begins a new race");
    check(!again.players[0].has_split_delta && again.players[0].last_lap_microseconds == 0, "a restart clears splits");
    check(again.players[0].best_lap_microseconds == 38'500'000, "a restart keeps the session best");
    AeroHudFrame elsewhere = frame_at(2, 1, 0.0f, 0);
    elsewhere.course = 3;
    aero_hud_publish(&elsewhere);
    check(elsewhere.players[0].best_lap_microseconds == 0, "another course has its own best");
}

void test_visibility() {
    AeroHudFrame frame = frame_at(1, 1, 0.0f, 0);
    aero_hud_publish(&frame);
    AeroHudFrame seen{};
    check(aero_hud_latest(&seen) && seen.serial == frame.serial, "the newest frame is read");
    aero_hud_withdraw();
    check(!aero_hud_latest(&seen), "a paused race hides the display");
}

void test_threads() {
    std::atomic<bool> done{false};
    std::atomic<int> torn{0};
    std::thread reader([&] {
        AeroHudFrame seen{};
        uint32_t last = 0;
        while (!done.load()) {
            aero_hud_latest(&seen);
            const AeroHudPlayer& player = seen.players[0];
            if (player.kilometers_per_hour != player.heat || seen.cars[7].heading != player.heat) ++torn;
            if (seen.serial < last) ++torn;
            last = seen.serial;
        }
    });
    for (uint32_t i = 1; i <= 50'000; ++i) {
        AeroHudFrame frame = frame_at(i, 1, 0.0f, 0);
        frame.players[0].kilometers_per_hour = frame.players[0].heat = frame.cars[7].heading = float(i);
        aero_hud_publish(&frame);
    }
    done.store(true);
    reader.join();
    check(torn.load() == 0, "a reader never sees a half-written frame");
}

std::vector<AeroHudPoint> course_shape(int course) {
    std::vector<AeroHudPoint> points;
    const float width = 200.0f + 900.0f * float(course);
    const float depth = 2600.0f - 400.0f * float(course);
    for (int i = 0; i < 120; ++i) {
        const float turn = float(i) * 0.0523599f;
        const float wobble = 1.0f + 0.3f * std::sin(turn * float(course + 2));
        points.push_back({std::cos(turn) * width * wobble - 4000.0f, std::sin(turn) * depth * wobble + 700.0f});
    }
    return points;
}

void test_map() {
    for (int course = 0; course < 6; ++course) {
        for (const int is_turned : {0, 1}) {
            const auto points = course_shape(course);
            const AeroHudMapScale scale = aero_hud_fit_map(points.data(), int(points.size()), is_turned);
            float left = 1, right = 0, top = 1, bottom = 0;
            for (const AeroHudPoint& point : points) {
                const AeroHudPoint place = aero_hud_place_on_map(&scale, point);
                left = std::min(left, place.x);
                right = std::max(right, place.x);
                top = std::min(top, place.y);
                bottom = std::max(bottom, place.y);
            }
            check(left >= 0.07f && top >= 0.07f && right <= 0.93f && bottom <= 0.93f, "a course fits with a margin");
            check(std::max(right - left, bottom - top) > 0.83f, "a course fills its map");
            check(std::fabs(left + right - 1.0f) < 0.01f && std::fabs(top + bottom - 1.0f) < 0.01f, "a course is centred");
            const AeroHudPoint stray = aero_hud_place_on_map(&scale, {1e7f, -1e7f});
            check(stray.x >= 0 && stray.x <= 1 && stray.y >= 0 && stray.y <= 1, "a stray car stays on the map");
        }
    }
    const AeroHudPoint still[2] = {{5, 5}, {5, 5}};
    const AeroHudMapScale scale = aero_hud_fit_map(still, 2, 0);
    check(std::isfinite(aero_hud_place_on_map(&scale, still[0]).x), "a degenerate course is finite");

    const auto points = course_shape(2);
    aero_hud_publish_map(points.data(), int(points.size()));
    static AeroHudMap map;
    const uint32_t serial = aero_hud_latest_map(&map);
    check(map.count == int(points.size()) && map.points[7].x == points[7].x, "a course is shared");
    const std::vector<AeroHudPoint> long_course(400);
    aero_hud_publish_map(long_course.data(), int(long_course.size()));
    check(aero_hud_latest_map(&map) != serial && map.count == AERO_HUD_MAP_POINTS, "a course is bounded");
}

void test_invalid_readings() {
    const float broken = std::nanf("");
    AeroHudFrame frame = frame_at(90'000, 1, broken, 1'000'000);
    frame.players[0].kilometers_per_hour = HUGE_VALF;
    frame.players[0].heat = broken;
    frame.cars[0].heading = broken;
    aero_hud_publish(&frame);
    AeroHudFrame shown;
    aero_hud_latest(&shown);
    check(shown.players[0].progress == 0.0f && shown.players[0].kilometers_per_hour == 0.0f &&
          shown.players[0].heat == 0.0f && shown.cars[0].heading == 0.0f, "broken readings become zero");
    const AeroHudMapScale scale{0.0f, 0.0f, 1.0f, 0};
    check(aero_hud_place_on_map(&scale, {broken, broken}).x == 0.0f, "a broken position stays on the map");
}

void test_style() {
    check(aero_hud_is_classic(), "Classic is the default");
    aero::options::store(AERO_SETTING_HUD_STYLE, HUD_STYLE_MODERN);
    check(!aero_hud_is_classic(), "Modern replaces the gauges");
    check(aero::options::describe(AERO_SETTING_HUD_STYLE).authentic == float(HUD_STYLE_CLASSIC), "1997 is Classic");
}

}

int main() {
    test_text();
    test_units_and_heat();
    test_splits();
    test_visibility();
    test_threads();
    test_style();
    test_map();
    test_invalid_readings();
    if (failures == 0) std::puts("modern_hud: PASS");
    return failures == 0 ? 0 : 1;
}
