#include "aero_hud_capture.h"

#include "aero_car_state.h"
#include "aero_hud_telemetry.h"
#include "aero_race.h"
#include "aero_race_options.h"

#define ROUTE_UNITS_PER_METER 10.0f

enum { NO_COURSE = -1 };

typedef struct {
    int32_t course;
    int32_t count;
    AeroHudPoint points[AERO_HUD_MAP_POINTS];
    uint16_t order[AERO_HUD_MAP_POINTS];
    uint8_t is_traced[AERO_HUD_MAP_POINTS];
} CourseRoute;

static CourseRoute route = {.course = NO_COURSE};

static AeroHudPoint route_ground_point(uint8_t* rdram, gpr point) {
    return (AeroHudPoint){aero_route_coordinate(rdram, point, 0) / ROUTE_UNITS_PER_METER,
                          aero_route_coordinate(rdram, point, 2) / ROUTE_UNITS_PER_METER};
}

static int is_junction(uint8_t kind) {
    return kind >= WAYPOINT_KIND_CEILING_FORK && kind <= WAYPOINT_KIND_WALL_MERGE;
}

static uint32_t following_waypoint(uint8_t* rdram, gpr waypoint, uint32_t steered, uint32_t from) {
    const uint32_t next = MEM_HU(WAYPOINT_NEXT, waypoint);
    const uint32_t previous = MEM_HU(WAYPOINT_PREVIOUS, waypoint);
    const int is_branch = is_junction(MEM_BU(WAYPOINT_KIND, waypoint)) &&
                          steered == MEM_HU(WAYPOINT_BRANCH, waypoint);
    if (steered != from && (steered == next || steered == previous || is_branch)) return steered;
    return from == next ? previous : next;
}

static void follow_route(uint8_t* rdram, int32_t course) {
    const gpr steering = ELEMENT_W(COURSE_ROUTES, course);
    const gpr waypoints = MEM_W(COURSE_TABLE_WAYPOINTS, GLOBAL_W(COURSE_TABLES));
    uint32_t from = MEM_BU(RACE_LAST_WAYPOINT, RACE_STATE);
    uint32_t index = from + 1;
    route = (CourseRoute){.course = course};
    while (index < AERO_HUD_MAP_POINTS && !route.is_traced[index]) {
        const gpr point = ADD32(steering, index * ROUTE_POINT_SIZE);
        route.points[route.count] = route_ground_point(rdram, point);
        route.order[index] = (uint16_t)route.count;
        route.is_traced[index] = 1;
        ++route.count;
        const uint32_t following = following_waypoint(rdram, ADD32(waypoints, index * WAYPOINT_SIZE),
                                                      MEM_HU(ROUTE_POINT_NEXT, point), from);
        from = index;
        index = following;
    }
    aero_hud_publish_map(route.points, route.count);
}

static float lap_progress(uint8_t* rdram, gpr car) {
    const uint32_t waypoint = MEM_HU(CAR_WAYPOINT, car);
    if (waypoint >= AERO_HUD_MAP_POINTS || !route.is_traced[waypoint]) return 0.0f;
    const int32_t order = route.order[waypoint];
    const AeroHudPoint from = route.points[order];
    const AeroHudPoint to = route.points[(order + 1) % route.count];
    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_POSITION);
    const float along_x = to.x - from.x;
    const float along_y = to.y - from.y;
    const float length = along_x * along_x + along_y * along_y;
    float part = length > 0.0f
        ? ((position.x - from.x) * along_x + (position.z - from.y) * along_y) / length : 0.0f;
    part = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
    return ((float)order + part) / (float)route.count;
}

static uint32_t last_lap_time(uint8_t* rdram, gpr racer, int is_endless) {
    const int32_t lap = MEM_BU(RACER_LAP, racer);
    if (lap < 2) return 0;
    if (is_endless) return (uint32_t)MEM_W(RACER_LAP_TIMES, racer);
    const int32_t finished = aero_race_lap_slot(lap) - 1;
    return (uint32_t)MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, finished), racer);
}

static float boost_left(uint8_t* rdram, gpr car) {
    const int32_t frames = MEM_BU(SETTINGS_BOOST_FRAMES, MEM_W(CAR_SETTINGS, car));
    return frames > 0 ? (float)MEM_BU(CAR_BOOST_TIMER, car) / (float)frames : 0.0f;
}

static AeroHudPlayer capture_player(uint8_t* rdram, int32_t index, int is_endless) {
    const gpr car = aero_car(index);
    const gpr racer = aero_racer(index);
    const gpr hud = index == 0 ? PLAYER_HUDS : SECOND_HUD;
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const int32_t lap = MEM_BU(RACER_LAP, racer);
    const int32_t slot = lap == 0 ? 1 : aero_race_lap_slot(lap);
    return (AeroHudPlayer){
        .kilometers_per_hour = aero_guest_load_f32(rdram, hud, HUD_SPEED) * 3.6f,
        .boost = boost_left(rdram, car),
        .heat = aero_guest_load_f32(rdram, hud, HUD_HEAT),
        .damage = (float)MEM_H(HUD_DAMAGE_PERCENT, hud),
        .altitude = aero_guest_load_f32(rdram, car, CAR_CLEARANCE),
        .pitch = aero_guest_load_f32(rdram, car, CAR_PITCH_ANGLE),
        .roll = aero_guest_load_f32(rdram, car, CAR_ROLL_ANGLE),
        .rank = MEM_BU(RACER_RANK, racer),
        .lap = (uint8_t)lap,
        .view = MEM_BU(HUD_SELECTED_VIEW, hud),
        .turn_around = MEM_BU(HUD_WRONG_WAY_TURN, hud),
        .is_repairing = (flags & CAR_FLAG_REPAIRING) != 0,
        .is_over_water = (flags & CAR_FLAG_OVER_WATER) != 0,
        .is_grounded = (flags & CAR_FLAG_GROUNDED) != 0,
        .is_wrecked = (flags & CAR_FLAG_WRECKED) != 0,
        .lap_microseconds = (uint32_t)(is_endless ? MEM_W(RACE_ELAPSED, RACE_STATE)
                                                  : MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, slot), racer)),
        .last_lap_microseconds = last_lap_time(rdram, racer, is_endless),
        .progress = lap_progress(rdram, car),
    };
}

static AeroHudMarker capture_marker(uint8_t* rdram, int32_t index) {
    const gpr car = aero_car(index);
    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_POSITION);
    const AeroVector forward = aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS);
    return (AeroHudMarker){
        .position = {position.x, position.z},
        .heading = atan2f(forward.z, forward.x),
        .color = (uint32_t)POINTEE_W(ADD32(CRAFT_COLORS, MEM_B(CAR_CRAFT, car) * COLOR_SIZE)),
        .rank = MEM_BU(CAR_RANK, car),
        .is_visible = 1,
    };
}

void aero_hud_capture(uint8_t* rdram) {
    if (aero_hud_is_classic()) return;
    static uint32_t last_clock = UINT32_MAX;
    const gpr race = RACE_STATE;
    const int32_t mode = aero_race_mode(rdram);
    const int32_t course = MEM_B(SETUP_COURSE, RACE_SETUP);
    if (course < 0 || course >= COURSE_COUNT) return;
    AeroHudFrame frame = {
        .race_microseconds = (uint32_t)MEM_W(RACE_ELAPSED, race),
        .is_versus = mode == RACE_MODE_VERSUS,
        .is_endless = mode == RACE_MODE_TIME_ATTACK && MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1,
        .is_time_short = (MEM_HU(RACE_FLAGS, race) & RACE_FLAG_TIME_WARNING) != 0,
        .is_mirrored = aero_mirror_active(rdram) != 0,
        .is_racing = GLOBAL_W(SCENE_PHASE) == PHASE_RACING,
        .course = (uint8_t)course,
        .laps = MEM_BU(RACE_LAPS, race),
        .car_count = MEM_BU(RACE_CAR_COUNT, race),
        .clock = (uint32_t)MEM_W(RACE_CLOCK, race),
    };
    frame.is_ranked = mode != RACE_MODE_CHAMPIONSHIP_QUALIFYING && mode != RACE_MODE_SINGLE_QUALIFYING &&
                      !(mode == RACE_MODE_TIME_ATTACK && MEM_BU(SETUP_GHOST_SOURCE, RACE_SETUP) == GHOST_SOURCE_NONE);
    if (route.course != course || frame.clock < last_clock) follow_route(rdram, course);
    last_clock = frame.clock;
    if (frame.car_count > AERO_HUD_CARS) frame.car_count = AERO_HUD_CARS;
    for (int32_t i = 0; i < (frame.is_versus ? 2 : 1); ++i) {
        frame.players[i] = capture_player(rdram, i, frame.is_endless);
    }
    for (int32_t i = 0; i < frame.car_count; ++i) frame.cars[i] = capture_marker(rdram, i);
    aero_hud_publish(&frame);
}
