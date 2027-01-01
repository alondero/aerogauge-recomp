#ifndef AERO_HUD_TELEMETRY_H
#define AERO_HUD_TELEMETRY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    AERO_HUD_PLAYERS = 2,
    AERO_HUD_CARS = 8,
    AERO_HUD_SECTORS = 3,
    AERO_HUD_MAP_POINTS = 256,
    AERO_HUD_TURBO_LIMIT = 80,
};

typedef enum { AERO_TURN_NONE, AERO_TURN_RIGHT, AERO_TURN_LEFT } AeroHudTurn;
typedef enum { AERO_HEAT_COOL, AERO_HEAT_WARM, AERO_HEAT_HOT, AERO_HEAT_LOCKED } AeroHeatLevel;
typedef enum { AERO_HUD_VIEW_COCKPIT, AERO_HUD_VIEW_NEAR, AERO_HUD_VIEW_FAR } AeroHudView;

typedef struct {
    float x;
    float y;
} AeroHudPoint;

typedef struct {
    float kilometers_per_hour;
    float boost;
    float heat;
    float damage;
    float altitude;
    float pitch;
    float roll;
    uint8_t rank;
    uint8_t lap;
    uint8_t view;
    uint8_t turn_around;
    uint8_t is_repairing;
    uint8_t is_over_water;
    uint8_t is_grounded;
    uint8_t is_wrecked;
    uint32_t lap_microseconds;
    uint32_t last_lap_microseconds;
    uint32_t best_lap_microseconds;
    float progress;
    int32_t lap_delta_milliseconds;
    int32_t split_delta_milliseconds;
    uint32_t split_serial;
    uint8_t has_lap_delta;
    uint8_t has_split_delta;
    uint8_t split_is_lap;
    uint8_t sector;
} AeroHudPlayer;

typedef struct {
    AeroHudPoint position;
    float heading;
    uint32_t color;
    uint8_t rank;
    uint8_t is_visible;
} AeroHudMarker;

typedef struct {
    uint32_t serial;
    uint32_t race_serial;
    uint32_t race_microseconds;
    uint8_t is_live;
    uint8_t is_versus;
    uint8_t is_ranked;
    uint8_t is_endless;
    uint8_t is_time_short;
    uint8_t is_mirrored;
    uint8_t is_racing;
    uint8_t course;
    uint8_t laps;
    uint8_t car_count;
    uint32_t clock;
    AeroHudPlayer players[AERO_HUD_PLAYERS];
    AeroHudMarker cars[AERO_HUD_CARS];
} AeroHudFrame;

typedef struct {
    uint32_t serial;
    int count;
    AeroHudPoint points[AERO_HUD_MAP_POINTS];
} AeroHudMap;

typedef struct {
    float left;
    float top;
    float scale;
    uint8_t is_turned;
} AeroHudMapScale;

int aero_hud_is_classic(void);

void aero_hud_publish(AeroHudFrame* frame);
void aero_hud_withdraw(void);
int aero_hud_latest(AeroHudFrame* frame);

AeroHudMapScale aero_hud_fit_map(const AeroHudPoint* points, int count, int is_turned);
AeroHudPoint aero_hud_place_on_map(const AeroHudMapScale* scale, AeroHudPoint world);
void aero_hud_publish_map(const AeroHudPoint* points, int count);
uint32_t aero_hud_latest_map(AeroHudMap* map);

float aero_hud_shown_speed(float kilometers_per_hour, int unit);
AeroHeatLevel aero_hud_heat_level(float heat);
void aero_hud_format_delta(int32_t milliseconds, char text[16]);
void aero_hud_format_time(uint32_t microseconds, char text[16]);

#ifdef __cplusplus
}
#endif

#endif
