#include "aero_audio_library.h"

#define COURSE_PATH           AERO_GUEST(0x8013FF68u, 0x8013CFE8u)
#define SCENE_PHASE           AERO_GUEST(0x8013FF88u, 0x8013D008u)
#define RACE_SETTINGS         AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define FIRST_CAR             AERO_GUEST(0x8013FFB0u, 0x8013D030u)
#define SECOND_CAR            AERO_GUEST(0x80142050u, 0x8013F0C4u)
#define RACE_STATE            AERO_GUEST(0x8013FC88u, 0x8013CD08u)

#define ECHO_SOUND_PLAYING    AERO_GUEST(0x80081EF8u, 0x80081C88u)
#define AMBIENCE_PLAYING      AERO_GUEST(0x80081EFCu, 0x80081C8Cu)
#define ENGINE_CRAFT          AERO_GUEST(0x80081F00u, 0x80081C90u)
#define ECHO_HISTORY_INDEX    AERO_GUEST(0x80081F04u, 0x80081C94u)
#define ECHO_START_PENDING    AERO_GUEST(0x80081F08u, 0x80081C98u)
#define ECHO_HISTORY_FULL     AERO_GUEST(0x80081F0Cu, 0x80081C9Cu)
#define ECHO_LAST_ZONE        AERO_GUEST(0x80081F10u, 0x80081CA0u)
#define UNUSED_PLAYER_FLAGS   AERO_GUEST(0x80081F14u, 0x80081CA4u)
#define MUSIC_STAGE           AERO_GUEST(0x80081F18u, 0x80081CA8u)
#define OUTCOME_MUSIC_PENDING AERO_GUEST(0x80081F1Cu, 0x80081CACu)
#define FINISH_MUSIC_PENDING  AERO_GUEST(0x80081F20u, 0x80081CB0u)
#define PAUSE_PENDING         AERO_GUEST(0x80081F24u, 0x80081CB4u)
#define COUNTDOWN_TIMER       AERO_GUEST(0x80081F28u, 0x80081CB8u)
#define AMBIENCE_VOLUME       AERO_GUEST(0x8010C9B0u, 0x80109AA0u)
#define AMBIENCE_BEARING      AERO_GUEST(0x8010C9B8u, 0x80109AA8u)
#define AMBIENCE_DISTANCE     AERO_GUEST(0x8010C9C0u, 0x80109AB0u)
#define ECHO_PITCH_HISTORY    AERO_GUEST(0x8010C9C8u, 0x80109AB8u)
#define PAUSED_VOLUMES        AERO_GUEST(0x8010C9F0u, 0x80109AE0u)
#define AMBIENCE_WAYPOINT     AERO_GUEST(0x8010CA10u, 0x80109B00u)
#define AMBIENCE_SOUND        AERO_GUEST(0x8010CA14u, 0x80109B04u)
#define COUNTDOWN_VOLUMES     AERO_GUEST(0x8010CA18u, 0x80109B08u)

#define LOCATE_SOUND          AERO_ADDR(0x8005C4C0u, 0x8005CA30u)

enum {
    SETTING_MODE = 0x00,
    SETTING_CRAFTS = 0x05,
    SETTING_TRACK = 0x0B,
    STATE_COUNTDOWN_CANCELLED = 0x2B0,
    STATE_OUTCOMES = 0x2B4,

    PHASE_SETUP = 1,
    PHASE_COUNTDOWN = 2,
    PHASE_RACING = 3,
    PHASE_PAUSED = 4,
    PHASE_FINISHED = 5,
    PHASE_EXIT = 6,

    MODE_TIME_TRIAL = 3,
    MODE_SINGLE = 4,
    MODE_VERSUS = 5,
    PLAYER_COUNT = 2,

    CAR_BOOST_SETTINGS = 0x20,
    CAR_CONTACT_FLAGS = 0x34,
    CAR_WAYPOINT = 0x42,
    CAR_BOOST_TIMER = 0x55,
    CAR_ACCELERATING = 0x57,
    CAR_SPEED = 0x7C,
    CAR_HEIGHT = 0x9C,
    BOOST_DURATION = 0x28,

    PATH_SOUND_ZONES = 0x10,
    ZONE_SIZE = 8,
    ZONE_KIND = 0,
    ZONE_SOUND = 2,
    ZONE_EMITTER = 4,
    EMITTER_NEAR = 0x0C,
    EMITTER_FAR = 0x10,

    ENGINE_SLOT = 0,
    CONTACT_SLOT = 2,
    AMBIENCE_SLOT = 4,
    FIRST_AMBIENCE_SLOT = 4,
    SECOND_AMBIENCE_SLOT = 5,
    MUSIC_SLOT = 0,

    SOUND_FIRST_ENGINE = 3,
    SOUND_CONTACT = 0x0F,
    SOUND_TUNNEL_ECHO = 0x1A,
    SOUND_BOOST = 0x1E,
    MUSIC_COUNTDOWN_INTRO = 0x15,
    MUSIC_COUNTDOWN = 0x16,
    MUSIC_FIRST_OUTCOME = 0x17,
    MUSIC_SECOND_OUTCOME = 0x18,
    MUSIC_LAST_OUTCOME = 0x19,

    CRAFT_COUNT = 10,
    NO_CRAFT = 0xFF,
    NO_WAYPOINT = 300,
    FULL_VOLUME = 0x6E14,
    COUNTDOWN_INTRO_FRAME = 30,
    COUNTDOWN_MUSIC_FRAME = 180,
    ECHO_HISTORY_LENGTH = 5,
    TUNNEL_MOUTH_WAYPOINT = 0x74,

    SIDE_CENTER = 0,
    SIDE_LEFT = 1,
    SIDE_RIGHT = 2,
};

typedef enum {
    ZONE_DIRECTIONAL,
    ZONE_DISTANT,
    ZONE_CONSTANT,
    ZONE_TUNNEL,
    ZONE_SILENT,
} AmbienceKind;

typedef enum { ECHO_NONE, ECHO_FULL, ECHO_SOFT, ECHO_MEDIUM, ECHO_TUNNEL } EchoKind;

typedef struct {
    gpr emitter;
    uint32_t sound;
    uint32_t kind;
} SoundZone;

typedef struct {
    gpr car;
    uint32_t slot;
    uint32_t pan;
    uint32_t player;
    int versus;
    gpr bearing;
    gpr distance;
} Ambience;

typedef struct {
    gpr car;
    uint32_t engine_slot;
    uint32_t echo_slot;
    uint32_t craft;
    uint32_t player;
} EngineEcho;

static gpr sound_zone(uint8_t* rdram, gpr car) {
    const gpr zones = MEM_W(PATH_SOUND_ZONES, MEM_W(0, COURSE_PATH));
    return ADD32(zones, MEM_HU(CAR_WAYPOINT, car) * ZONE_SIZE);
}

static int32_t race_mode(uint8_t* rdram) {
    return MEM_B(SETTING_MODE, RACE_SETTINGS);
}

static uint32_t player_craft(uint8_t* rdram, uint32_t player) {
    return (uint8_t)MEM_B(SETTING_CRAFTS + player, RACE_SETTINGS);
}

static void set_effect_volume(uint8_t* rdram, uint32_t slot, int32_t volume) {
    MEM_H(EFFECT_VOLUME, aero_effect_slot(slot)) = (int16_t)volume;
}

static void set_effect_pan(uint8_t* rdram, uint32_t slot, uint32_t pan) {
    MEM_B(EFFECT_PAN, aero_effect_slot(slot)) = (int8_t)pan;
}

static void set_effect_pitch(uint8_t* rdram, uint32_t slot, float pitch) {
    aero_guest_store_f32(rdram, aero_effect_slot(slot), EFFECT_PITCH, pitch);
}

static void set_music_volume(uint8_t* rdram, int32_t volume) {
    MEM_H(SEQUENCE_VOLUME, aero_sequence_slot(MUSIC_SLOT)) = (int16_t)volume;
}

static void play_music_at_full_volume(uint8_t* rdram, uint32_t sequence) {
    set_music_volume(rdram, FULL_VOLUME);
    aero_audio_play_sequence(rdram, sequence, MUSIC_SLOT);
}

static int at_tunnel_mouth(uint8_t* rdram, gpr car) {
    return MEM_B(SETTING_TRACK, RACE_SETTINGS) == 0 && MEM_HU(CAR_WAYPOINT, car) == TUNNEL_MOUTH_WAYPOINT &&
           17.0f < aero_guest_load_f32(rdram, car, CAR_HEIGHT);
}

static void select_engine_sound(uint8_t* rdram, uint32_t slot, uint32_t craft, uint32_t player) {
    if ((int8_t)craft == MEM_BU(player, ENGINE_CRAFT)) return;
    if (craft < CRAFT_COUNT) aero_audio_play_effect(rdram, SOUND_FIRST_ENGINE + craft, slot);
    MEM_B(player, ENGINE_CRAFT) = (int8_t)craft;
}

void aero_select_engine_sound(uint8_t* rdram, recomp_context* ctx) {
    select_engine_sound(rdram, (uint8_t)ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6);
}

static void update_engine_pitch(uint8_t* rdram, gpr car, uint32_t slot) {
    if (MEM_BU(CAR_ACCELERATING, car) != 0) {
        const double speed = aero_guest_load_f32(rdram, car, CAR_SPEED);
        set_effect_pitch(rdram, slot, (float)(speed * 3.6 / 650.0 + 1.0));
        return;
    }
    const double pitch = aero_guest_load_f32(rdram, aero_effect_slot(slot), EFFECT_PITCH);
    if (pitch > 1.0) set_effect_pitch(rdram, slot, (float)(pitch - 0.03));
}

void aero_update_engine_pitch(uint8_t* rdram, recomp_context* ctx) {
    update_engine_pitch(rdram, ctx->r4, (uint8_t)ctx->r5);
}

static uint32_t side_pan(uint32_t side) {
    static const uint8_t pans[] = {[SIDE_CENTER] = PAN_CENTER, [SIDE_LEFT] = PAN_LEFT, [SIDE_RIGHT] = PAN_RIGHT};
    return pans[side];
}

static uint32_t car_contact(uint8_t* rdram, gpr car) {
    enum { SURFACE_SHIFT = 26, SCRAPE_SHIFT = 23, CONTACT_MASK = 7, IGNORED_SURFACE = 5, SCRAPE_CONTACT = 6 };
    const uint32_t flags = (uint32_t)MEM_W(CAR_CONTACT_FLAGS, car);
    const uint32_t surface = flags >> SURFACE_SHIFT & CONTACT_MASK;
    if (surface == IGNORED_SURFACE) return 0;
    if (surface != 0) return surface;
    return (flags >> SCRAPE_SHIFT & CONTACT_MASK) != 0 ? SCRAPE_CONTACT : 0;
}

static void play_contact_sound(uint8_t* rdram, uint32_t slot, int variant, uint32_t contact) {
    static const uint8_t pairs[] = {0, 1, 1, 2, 3, 3};
    const uint32_t index = contact - 1;
    const uint32_t pair = index < sizeof(pairs) ? pairs[index] : 3;
    aero_audio_play_effect(rdram, SOUND_CONTACT + pair * 2 + (variant != 0), slot);
}

void aero_play_contact_sound(uint8_t* rdram, recomp_context* ctx) {
    play_contact_sound(rdram, (uint8_t)ctx->r4, (uint8_t)ctx->r5, (uint32_t)ctx->r6);
}

static EchoKind echo_kind(uint32_t zone) {
    static const uint8_t kinds[] = {
        ECHO_NONE,   ECHO_NONE, ECHO_NONE, ECHO_FULL,   ECHO_SOFT, ECHO_MEDIUM, ECHO_FULL,   ECHO_SOFT,
        ECHO_MEDIUM, ECHO_FULL, ECHO_SOFT, ECHO_MEDIUM, ECHO_NONE, ECHO_TUNNEL, ECHO_TUNNEL,
    };
    return zone < sizeof(kinds) ? (EchoKind)kinds[zone] : ECHO_NONE;
}

static void update_contact_sound(uint8_t* rdram, gpr car, uint32_t slot, uint32_t side) {
    enum { OPEN_TUNNEL_ZONE = 13 };
    const uint32_t zone = MEM_BU(ZONE_KIND, sound_zone(rdram, car));
    const uint32_t contact = car_contact(rdram, car);
    if (contact == 0) return;
    set_effect_volume(rdram, slot, aero_effect_volume(rdram, slot));
    if (side <= SIDE_RIGHT) set_effect_pan(rdram, slot, side_pan(side));
    const int enclosed = echo_kind(zone) != ECHO_NONE && zone != OPEN_TUNNEL_ZONE;
    const int variant = !(enclosed && at_tunnel_mouth(rdram, car));
    play_contact_sound(rdram, slot, variant, contact);
}

void aero_update_contact_sound(uint8_t* rdram, recomp_context* ctx) {
    update_contact_sound(rdram, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6);
}

static void update_boost_sound(uint8_t* rdram, gpr car, uint32_t slot, uint32_t side) {
    const gpr settings = MEM_W(CAR_BOOST_SETTINGS, car);
    if (MEM_B(BOOST_DURATION, settings) != MEM_BU(CAR_BOOST_TIMER, car)) return;
    if (side <= SIDE_RIGHT) set_effect_pan(rdram, slot, side_pan(side));
    aero_audio_play_effect(rdram, SOUND_BOOST, slot);
}

void aero_update_boost_sound(uint8_t* rdram, recomp_context* ctx) {
    update_boost_sound(rdram, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6);
}

static AmbienceKind ambience_kind(uint32_t zone) {
    static const uint8_t kinds[] = {
        ZONE_SILENT,      ZONE_DIRECTIONAL, ZONE_DISTANT, ZONE_SILENT,  ZONE_SILENT,
        ZONE_SILENT,      ZONE_DIRECTIONAL, ZONE_DIRECTIONAL, ZONE_DIRECTIONAL, ZONE_DISTANT,
        ZONE_DISTANT,     ZONE_DISTANT,     ZONE_CONSTANT, ZONE_TUNNEL, ZONE_TUNNEL,
    };
    return zone < sizeof(kinds) ? (AmbienceKind)kinds[zone] : ZONE_SILENT;
}

static float ambience_pitch(uint32_t sound) {
    enum { SOUND_QUARTER_PITCH = 2, SOUND_HALF_PITCH = 0x18 };
    if (sound == SOUND_QUARTER_PITCH) return 0.25f;
    return sound == SOUND_HALF_PITCH ? 0.5f : 1.0f;
}

static int32_t halve_during_countdown(uint8_t* rdram, int32_t volume) {
    return MEM_W(0, SCENE_PHASE) == PHASE_COUNTDOWN ? (int16_t)(volume * 50 / 100) : volume;
}

static int32_t bearing_volume(uint8_t* rdram, const Ambience* ambience) {
    const float bearing = aero_guest_load_f32(rdram, ambience->bearing, 0);
    const float angle = bearing >= 0.0f ? bearing : -bearing;
    const float loudest = (float)aero_effect_volume(rdram, ambience->slot);
    return (int16_t)aero_float_to_integer(loudest - angle / 180.0f * 8000.0f);
}

static int32_t distance_volume(uint8_t* rdram, const Ambience* ambience, gpr emitter, int32_t volume) {
    const float distance = aero_guest_load_f32(rdram, ambience->distance, 0);
    const float near = aero_guest_load_f32(rdram, emitter, EMITTER_NEAR);
    if (distance < near) return volume;
    const float far = aero_guest_load_f32(rdram, emitter, EMITTER_FAR);
    if (!(distance < far)) return 0;
    return aero_float_to_integer((far - distance) / (far - near) * (float)volume);
}

static uint32_t double_to_u32(double value) {
    const int32_t truncated = (int32_t)(int64_t)value;
    return truncated < 0 ? UINT32_MAX : (uint32_t)truncated;
}

static void pan_by_bearing(uint8_t* rdram, const Ambience* ambience) {
    const float bearing = aero_guest_load_f32(rdram, ambience->bearing, 0);
    float mirrored = -bearing;
    if (bearing > 90.0f) mirrored = bearing - 180.0f;
    if (bearing < -90.0f) mirrored = bearing + 180.0f;
    aero_guest_store_f32(rdram, ambience->bearing, 0, mirrored);
    set_effect_pan(rdram, ambience->slot, double_to_u32((double)(mirrored / 90.0f) * 56.0 + 64.0));
}

static void place_ambience(uint8_t* rdram, const Ambience* ambience, int directional) {
    if (ambience->versus || !directional) {
        set_effect_pan(rdram, ambience->slot, ambience->pan);
    } else {
        pan_by_bearing(rdram, ambience);
    }
}

static void mix_ambience(uint8_t* rdram, const Ambience* ambience, const SoundZone* zone) {
    int32_t volume;
    set_effect_pitch(rdram, ambience->slot, ambience_pitch(zone->sound));
    switch (ambience_kind(zone->kind)) {
        case ZONE_DIRECTIONAL:
            volume = halve_during_countdown(rdram, bearing_volume(rdram, ambience));
            place_ambience(rdram, ambience, 1);
            break;
        case ZONE_DISTANT:
            volume = bearing_volume(rdram, ambience);
            place_ambience(rdram, ambience, 1);
            volume = distance_volume(rdram, ambience, zone->emitter, halve_during_countdown(rdram, volume));
            break;
        default:
            volume = (int16_t)aero_effect_volume(rdram, ambience->slot);
            place_ambience(rdram, ambience, 0);
            volume = distance_volume(rdram, ambience, zone->emitter, halve_during_countdown(rdram, volume));
            break;
    }
    set_effect_volume(rdram, ambience->slot, volume);
}

static void play_ambience(uint8_t* rdram, const Ambience* ambience, uint32_t sound) {
    aero_audio_play_effect(rdram, (uint8_t)sound, ambience->slot);
    MEM_H(ambience->player * 2, AMBIENCE_SOUND) = (int16_t)sound;
}

static void start_ambience(uint8_t* rdram, const Ambience* ambience, const SoundZone* zone) {
    const gpr waypoint = ADD32(AMBIENCE_WAYPOINT, ambience->player * 2);
    if (MEM_BU(ambience->player, AMBIENCE_PLAYING) == 0 &&
        aero_guest_load_f32(rdram, ambience->distance, 0) <
            aero_guest_load_f32(rdram, zone->emitter, EMITTER_FAR)) {
        play_ambience(rdram, ambience, zone->sound);
        MEM_B(ambience->player, AMBIENCE_PLAYING) = 1;
    }
    if ((int16_t)zone->sound == MEM_H(ambience->player * 2, AMBIENCE_SOUND)) return;
    if (MEM_HU(CAR_WAYPOINT, ambience->car) == MEM_HU(0, waypoint)) return;
    play_ambience(rdram, ambience, zone->sound);
    MEM_H(0, waypoint) = MEM_H(CAR_WAYPOINT, ambience->car);
    MEM_B(ambience->player, AMBIENCE_PLAYING) = 1;
}

static void end_ambience(uint8_t* rdram, const Ambience* ambience, int silence) {
    if (MEM_BU(ambience->player, AMBIENCE_PLAYING) == 0) return;
    if (silence) aero_audio_stop_effect(rdram, ambience->slot);
    set_effect_pan(rdram, ambience->slot, ambience->pan);
    if (silence) {
        if (ambience->versus) set_effect_pitch(rdram, ambience->slot, 1.0f);
        set_effect_volume(rdram, ambience->slot, aero_effect_volume(rdram, ambience->slot));
    }
    MEM_B(ambience->player, AMBIENCE_PLAYING) = 0;
}

static void update_ambience(uint8_t* rdram, recomp_context* ctx, const Ambience* ambience) {
    const gpr record = sound_zone(rdram, ambience->car);
    const SoundZone zone = {
        MEM_W(ZONE_EMITTER, record), (uint32_t)MEM_H(ZONE_SOUND, record), MEM_BU(ZONE_KIND, record),
    };
    const AmbienceKind kind = ambience_kind(zone.kind);
    if (kind == ZONE_SILENT || kind == ZONE_TUNNEL) {
        end_ambience(rdram, ambience, kind == ZONE_SILENT);
        return;
    }
    MEM_W(0x10, ctx->r29) = (int32_t)ambience->distance;
    aero_guest_call(rdram, ctx, LOCATE_SOUND, ambience->car, zone.emitter, 0, ambience->bearing);
    mix_ambience(rdram, ambience, &zone);
    start_ambience(rdram, ambience, &zone);
}

static void update_single_ambience(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const Ambience ambience = {car, AMBIENCE_SLOT, PAN_CENTER, 0, 0, AMBIENCE_BEARING, AMBIENCE_DISTANCE};
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    update_ambience(rdram, ctx, &ambience);
    MEM_H(0, AMBIENCE_VOLUME) = MEM_H(EFFECT_VOLUME, aero_effect_slot(AMBIENCE_SLOT));
    ctx->r29 = caller_stack;
}

void aero_update_single_ambience(uint8_t* rdram, recomp_context* ctx) {
    update_single_ambience(rdram, ctx, ctx->r4);
}

static void update_versus_ambience(uint8_t* rdram, recomp_context* ctx, gpr car, uint32_t slot, uint32_t pan,
                                   uint32_t player) {
    const Ambience ambience = {
        car, slot, pan, player, 1, ADD32(AMBIENCE_BEARING, player * 4), ADD32(AMBIENCE_DISTANCE, player * 4),
    };
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    update_ambience(rdram, ctx, &ambience);
    ctx->r29 = caller_stack;
}

void aero_update_versus_ambience(uint8_t* rdram, recomp_context* ctx) {
    update_versus_ambience(rdram, ctx, ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7);
}

static gpr echo_history(const EngineEcho* echo, uint32_t index) {
    return ADD32(ECHO_PITCH_HISTORY, (echo->player * ECHO_HISTORY_LENGTH + index) * 4);
}

static uint32_t advance_echo_history(uint8_t* rdram, uint32_t player) {
    const uint8_t index = (uint8_t)(MEM_BU(player, ECHO_HISTORY_INDEX) + 1);
    MEM_B(player, ECHO_HISTORY_INDEX) = (int8_t)index;
    if (index != ECHO_HISTORY_LENGTH) return index;
    if (MEM_BU(player, ECHO_HISTORY_FULL) == 0) MEM_B(player, ECHO_HISTORY_FULL) = 1;
    MEM_B(player, ECHO_HISTORY_INDEX) = 0;
    return 0;
}

static int32_t echo_volume(EchoKind kind, int32_t volume) {
    if (kind == ECHO_SOFT) return volume * 4 / 5;
    return kind == ECHO_MEDIUM ? volume * 9 / 10 : volume;
}

static void delay_engine_pitch(uint8_t* rdram, const EngineEcho* echo, EchoKind kind) {
    const gpr history = echo_history(echo, advance_echo_history(rdram, echo->player));
    if (MEM_BU(echo->player, ECHO_HISTORY_FULL) != 0) {
        set_effect_pitch(rdram, echo->echo_slot, aero_guest_load_f32(rdram, history, 0));
        const int32_t volume = aero_effect_volume(rdram, echo->engine_slot);
        set_effect_volume(rdram, echo->echo_slot, echo_volume(kind, volume));
    }
    const float pitch = aero_guest_load_f32(rdram, aero_effect_slot(echo->engine_slot), EFFECT_PITCH);
    aero_guest_store_f32(rdram, history, 0, pitch);
    if (echo_kind(MEM_BU(echo->player, ECHO_LAST_ZONE)) == ECHO_TUNNEL && MEM_BU(0, ECHO_SOUND_PLAYING) != 0) {
        aero_audio_stop_effect(rdram, echo->echo_slot);
        MEM_B(0, ECHO_SOUND_PLAYING) = 0;
    }
}

static void reset_echo_settings(uint8_t* rdram, const EngineEcho* echo, uint32_t volume_slot) {
    set_effect_pitch(rdram, echo->echo_slot, 1.0f);
    set_effect_volume(rdram, echo->echo_slot, aero_effect_volume(rdram, volume_slot));
}

static void prepare_tunnel_echo(uint8_t* rdram, const EngineEcho* echo) {
    if (MEM_BU(0, ECHO_SOUND_PLAYING) != 0) return;
    reset_echo_settings(rdram, echo, echo->engine_slot);
    MEM_B(echo->player, ECHO_START_PENDING) = 1;
    MEM_B(echo->player, ECHO_HISTORY_FULL) = 1;
    MEM_B(echo->player, ECHO_HISTORY_INDEX) = 0;
}

static void leave_echo(uint8_t* rdram, const EngineEcho* echo) {
    MEM_B(echo->player, ECHO_HISTORY_INDEX) = 0;
    if (MEM_BU(echo->player, ECHO_START_PENDING) == 0) MEM_B(echo->player, ECHO_START_PENDING) = 1;
    if (MEM_BU(echo->player, ECHO_HISTORY_FULL) != 0) {
        aero_audio_stop_effect(rdram, echo->echo_slot);
        MEM_B(echo->player, ECHO_HISTORY_FULL) = 0;
    }
    const EchoKind last = echo_kind(MEM_BU(echo->player, ECHO_LAST_ZONE));
    if (last == ECHO_TUNNEL) {
        MEM_B(0, ECHO_SOUND_PLAYING) = 0;
    } else if (last != ECHO_NONE) {
        reset_echo_settings(rdram, echo, echo->echo_slot);
    }
}

static void start_echo(uint8_t* rdram, const EngineEcho* echo, EchoKind kind) {
    if (MEM_BU(echo->player, ECHO_START_PENDING) == 0 || MEM_BU(echo->player, ECHO_HISTORY_FULL) == 0) return;
    if (kind != ECHO_TUNNEL) {
        if (echo->craft < CRAFT_COUNT) {
            aero_audio_play_effect(rdram, SOUND_FIRST_ENGINE + echo->craft, echo->echo_slot);
        }
    } else if (MEM_BU(0, ECHO_SOUND_PLAYING) == 0) {
        aero_audio_play_effect(rdram, SOUND_TUNNEL_ECHO, echo->echo_slot);
        MEM_B(0, ECHO_SOUND_PLAYING) = 1;
    }
    MEM_B(echo->player, ECHO_START_PENDING) = 0;
}

static void update_engine_echo(uint8_t* rdram, const EngineEcho* echo) {
    const uint32_t zone = MEM_BU(ZONE_KIND, sound_zone(rdram, echo->car));
    const EchoKind kind = echo_kind(zone);
    if (MEM_W(0, SCENE_PHASE) == PHASE_PAUSED) {
        MEM_B(echo->player, ECHO_START_PENDING) = 1;
        return;
    }
    if (at_tunnel_mouth(rdram, echo->car)) {
        MEM_B(echo->player, ECHO_LAST_ZONE) = 0;
        return;
    }
    if (kind == ECHO_NONE) {
        leave_echo(rdram, echo);
    } else {
        if (kind == ECHO_TUNNEL) {
            prepare_tunnel_echo(rdram, echo);
        } else {
            delay_engine_pitch(rdram, echo, kind);
        }
        start_echo(rdram, echo, kind);
    }
    MEM_B(echo->player, ECHO_LAST_ZONE) = (int8_t)zone;
}

void aero_update_engine_echo(uint8_t* rdram, recomp_context* ctx) {
    const EngineEcho echo = {
        ctx->r4, (uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7, (uint8_t)MEM_W(0x10, ctx->r29),
    };
    update_engine_echo(rdram, &echo);
}

static gpr player_car(uint32_t player) {
    return player == 0 ? FIRST_CAR : SECOND_CAR;
}

static void update_player_echo(uint8_t* rdram, uint32_t player) {
    const EngineEcho echo = {
        player_car(player), ENGINE_SLOT + player, AMBIENCE_SLOT + player, player_craft(rdram, player), player,
    };
    update_engine_echo(rdram, &echo);
}

static void update_player_contact(uint8_t* rdram, uint32_t player, uint32_t side) {
    update_contact_sound(rdram, player_car(player), CONTACT_SLOT + player, side);
}

static void update_player_boost(uint8_t* rdram, uint32_t player, uint32_t side) {
    update_boost_sound(rdram, player_car(player), CONTACT_SLOT + player, side);
}

static void update_versus_sounds(uint8_t* rdram, recomp_context* ctx, int racing) {
    for (uint32_t i = 0; i < PLAYER_COUNT; ++i) select_engine_sound(rdram, ENGINE_SLOT + i, player_craft(rdram, i), i);
    for (uint32_t i = 0; i < PLAYER_COUNT; ++i) update_engine_pitch(rdram, player_car(i), ENGINE_SLOT + i);
    for (uint32_t i = 0; i < PLAYER_COUNT; ++i) update_player_echo(rdram, i);
    for (uint32_t i = 0; i < PLAYER_COUNT; ++i) update_player_contact(rdram, i, SIDE_LEFT + i);
    if (racing) {
        for (uint32_t i = 0; i < PLAYER_COUNT; ++i) update_player_boost(rdram, i, SIDE_LEFT + i);
    }
    update_versus_ambience(rdram, ctx, FIRST_CAR, FIRST_AMBIENCE_SLOT, PAN_LEFT, 0);
    update_versus_ambience(rdram, ctx, SECOND_CAR, SECOND_AMBIENCE_SLOT, PAN_RIGHT, 1);
}

static void update_single_sounds(uint8_t* rdram, recomp_context* ctx, int racing) {
    select_engine_sound(rdram, ENGINE_SLOT, player_craft(rdram, 0), 0);
    update_engine_pitch(rdram, FIRST_CAR, ENGINE_SLOT);
    update_player_echo(rdram, 0);
    update_player_contact(rdram, 0, SIDE_CENTER);
    if (racing) update_player_boost(rdram, 0, SIDE_CENTER);
    update_single_ambience(rdram, ctx, FIRST_CAR);
}

static void forget_ambience(uint8_t* rdram) {
    for (uint32_t i = 0; i < PLAYER_COUNT; ++i) {
        MEM_H(i * 2, AMBIENCE_SOUND) = -1;
        MEM_H(i * 2, AMBIENCE_WAYPOINT) = NO_WAYPOINT;
        MEM_B(i, ENGINE_CRAFT) = (int8_t)NO_CRAFT;
    }
}

static void silence_effects(uint8_t* rdram) {
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        MEM_W(i * 4, PAUSED_VOLUMES) = MEM_H(EFFECT_VOLUME, aero_effect_slot(i));
        if (i < AMBIENCE_SLOT) {
            set_effect_volume(rdram, i, 0);
            continue;
        }
        aero_audio_stop_effect(rdram, i);
        set_effect_volume(rdram, i, FULL_VOLUME);
        set_effect_pan(rdram, i, PAN_CENTER);
        set_effect_pitch(rdram, i, 1.0f);
    }
    MEM_W(EFFECT_SLOT_COUNT * 4, PAUSED_VOLUMES) = PHASE_PAUSED;
}

static void pause_sounds(uint8_t* rdram) {
    if (MEM_BU(0, PAUSE_PENDING) == 0) return;
    silence_effects(rdram);
    set_music_volume(rdram, MEM_HU(MUSIC_VOLUME, AUDIO_OUTPUT_MODE) * 7 / 10);
    forget_ambience(rdram);
    if (race_mode(rdram) == MODE_VERSUS) update_player_echo(rdram, 1);
    update_player_echo(rdram, 0);
    MEM_B(0, PAUSE_PENDING) = 0;
}

static void resume_sounds(uint8_t* rdram) {
    const gpr paused = ADD32(PAUSED_VOLUMES, EFFECT_SLOT_COUNT * 4);
    if (MEM_W(0, paused) != PHASE_PAUSED) return;
    const int versus = race_mode(rdram) == MODE_VERSUS;
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) {
        set_effect_volume(rdram, i, MEM_W(i * 4, PAUSED_VOLUMES));
        if (versus && i == FIRST_AMBIENCE_SLOT) set_effect_pan(rdram, i, PAN_LEFT);
        if (versus && i == SECOND_AMBIENCE_SLOT) set_effect_pan(rdram, i, PAN_RIGHT);
    }
    MEM_W(0, paused) = 0;
    set_music_volume(rdram, MEM_HU(MUSIC_VOLUME, AUDIO_OUTPUT_MODE));
    MEM_B(0, ECHO_SOUND_PLAYING) = 0;
    MEM_B(0, PAUSE_PENDING) = 1;
}

static void reset_race_sounds(uint8_t* rdram) {
    static const uint8_t versus_pans[] = {PAN_LEFT, PAN_RIGHT, PAN_LEFT, PAN_RIGHT, PAN_CENTER, PAN_CENTER};
    const int versus = race_mode(rdram) == MODE_VERSUS;
    MEM_B(0, COUNTDOWN_TIMER) = 1;
    MEM_H(0, COUNTDOWN_VOLUMES) = 0;
    MEM_H(2, COUNTDOWN_VOLUMES) = 0;
    MEM_B(0, MUSIC_STAGE) = 0;
    MEM_B(0, FINISH_MUSIC_PENDING) = 1;
    MEM_B(0, OUTCOME_MUSIC_PENDING) = 1;
    MEM_B(0, UNUSED_PLAYER_FLAGS) = 0;
    MEM_B(1, UNUSED_PLAYER_FLAGS) = 0;
    forget_ambience(rdram);
    set_music_volume(rdram, MEM_HU(MUSIC_VOLUME, AUDIO_OUTPUT_MODE));
    for (uint32_t i = 0; i < EFFECT_SLOT_COUNT; ++i) set_effect_volume(rdram, i, aero_effect_volume(rdram, i));
    for (uint32_t i = 0; i < sizeof(versus_pans); ++i) set_effect_pan(rdram, i, versus ? versus_pans[i] : PAN_CENTER);
    for (uint32_t i = 0; i < PLAYER_COUNT; ++i) set_effect_pitch(rdram, ENGINE_SLOT + i, 1.0f);
}

static void lower_engine_volume(uint8_t* rdram, uint32_t player) {
    set_effect_volume(rdram, ENGINE_SLOT + player, aero_effect_volume(rdram, ENGINE_SLOT + player) * 60 / 100);
}

static void play_countdown_music(uint8_t* rdram) {
    if (MEM_BU(0, COUNTDOWN_TIMER) == 0) return;
    const uint8_t frame = (uint8_t)(MEM_BU(0, COUNTDOWN_TIMER) + 1);
    MEM_B(0, COUNTDOWN_TIMER) = (int8_t)frame;
    if (MEM_W(STATE_COUNTDOWN_CANCELLED, RACE_STATE) != 0) return;
    const int32_t mode = race_mode(rdram);
    if (mode != MODE_TIME_TRIAL && mode != MODE_SINGLE) {
        if (frame != COUNTDOWN_INTRO_FRAME) return;
    } else {
        if (frame == COUNTDOWN_INTRO_FRAME) play_music_at_full_volume(rdram, MUSIC_COUNTDOWN_INTRO);
        if (MEM_BU(0, COUNTDOWN_TIMER) != COUNTDOWN_MUSIC_FRAME || race_mode(rdram) == MODE_SINGLE) return;
    }
    play_music_at_full_volume(rdram, MUSIC_COUNTDOWN);
    MEM_B(0, COUNTDOWN_TIMER) = 0;
}

static void update_countdown_sounds(uint8_t* rdram, recomp_context* ctx) {
    if (race_mode(rdram) == MODE_VERSUS) {
        if (MEM_HU(0, COUNTDOWN_VOLUMES) == 0 && MEM_HU(2, COUNTDOWN_VOLUMES) == 0) {
            for (uint32_t i = 0; i < PLAYER_COUNT; ++i) {
                MEM_H(i * 2, COUNTDOWN_VOLUMES) = (int16_t)aero_effect_volume(rdram, ENGINE_SLOT + i);
            }
        }
        for (uint32_t i = 0; i < PLAYER_COUNT; ++i) lower_engine_volume(rdram, i);
        update_versus_sounds(rdram, ctx, 0);
    } else {
        if (MEM_HU(0, COUNTDOWN_VOLUMES) == 0) {
            MEM_H(0, COUNTDOWN_VOLUMES) = (int16_t)aero_effect_volume(rdram, ENGINE_SLOT);
        }
        lower_engine_volume(rdram, 0);
        update_single_sounds(rdram, ctx, 0);
    }
    play_countdown_music(rdram);
}

static void advance_race_music(uint8_t* rdram) {
    enum { STAGE_STARTING = 0, STAGE_STARTED = 1, STAGE_PANNED = 2 };
    static const uint8_t track_music[] = {0x0E, 0x08, 0x0A, 0x04, 0x0C, 0x06};
    const uint32_t stage = MEM_BU(0, MUSIC_STAGE);
    if (stage == STAGE_STARTING) {
        set_music_volume(rdram, MEM_HU(MUSIC_VOLUME, AUDIO_OUTPUT_MODE));
        const uint32_t track = MEM_BU(SETTING_TRACK, RACE_SETTINGS);
        if (track < sizeof(track_music)) aero_audio_play_sequence(rdram, track_music[track], MUSIC_SLOT);
        MEM_B(0, MUSIC_STAGE) = STAGE_STARTED;
    } else if (stage == STAGE_STARTED) {
        if (race_mode(rdram) == MODE_VERSUS) {
            set_effect_pan(rdram, FIRST_AMBIENCE_SLOT, PAN_LEFT);
            set_effect_pan(rdram, SECOND_AMBIENCE_SLOT, PAN_RIGHT);
        }
        MEM_B(0, MUSIC_STAGE) = STAGE_PANNED;
    }
}

static void restore_engine_volumes(uint8_t* rdram, uint32_t players) {
    for (uint32_t i = 0; i < players; ++i) {
        if (MEM_HU(i * 2, COUNTDOWN_VOLUMES) == 0) return;
    }
    for (uint32_t i = 0; i < players; ++i) {
        set_effect_volume(rdram, ENGINE_SLOT + i, MEM_HU(i * 2, COUNTDOWN_VOLUMES));
        MEM_H(i * 2, COUNTDOWN_VOLUMES) = 0;
    }
}

static void update_racing_sounds(uint8_t* rdram, recomp_context* ctx) {
    advance_race_music(rdram);
    if (race_mode(rdram) == MODE_VERSUS) {
        restore_engine_volumes(rdram, PLAYER_COUNT);
        update_versus_sounds(rdram, ctx, 1);
    } else {
        restore_engine_volumes(rdram, 1);
        update_single_sounds(rdram, ctx, 1);
    }
}

static void play_finish_music(uint8_t* rdram) {
    aero_audio_stop_all_effects(rdram);
    if (MEM_BU(0, FINISH_MUSIC_PENDING) == 0) return;
    play_music_at_full_volume(rdram, MUSIC_FIRST_OUTCOME);
    aero_audio_reset_effects(rdram);
    MEM_B(0, FINISH_MUSIC_PENDING) = 0;
}

static uint32_t outcome_music(uint8_t* rdram) {
    enum { FIRST = 1, SECOND = 2, THIRD = 3 };
    const int32_t first = MEM_W(STATE_OUTCOMES, RACE_STATE);
    if (race_mode(rdram) != MODE_VERSUS) {
        if (first == FIRST) return MUSIC_FIRST_OUTCOME;
        return first == SECOND ? MUSIC_SECOND_OUTCOME : MUSIC_LAST_OUTCOME;
    }
    const int32_t second = MEM_W(STATE_OUTCOMES + 4, RACE_STATE);
    if (first == FIRST || second == FIRST) return MUSIC_FIRST_OUTCOME;
    const int placed = (first == SECOND && (second == SECOND || second == THIRD)) ||
                       (first == THIRD && second == SECOND);
    return placed ? MUSIC_SECOND_OUTCOME : MUSIC_LAST_OUTCOME;
}

static void play_outcome_music(uint8_t* rdram) {
    if (MEM_BU(0, OUTCOME_MUSIC_PENDING) == 0) return;
    play_music_at_full_volume(rdram, outcome_music(rdram));
    aero_audio_reset_effects(rdram);
    MEM_B(0, OUTCOME_MUSIC_PENDING) = 0;
}

void aero_update_race_sounds(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    const int32_t phase = MEM_W(0, SCENE_PHASE);
    if (phase == PHASE_PAUSED) {
        pause_sounds(rdram);
    } else {
        resume_sounds(rdram);
        if (phase == PHASE_SETUP) reset_race_sounds(rdram);
        if (phase == PHASE_COUNTDOWN) update_countdown_sounds(rdram, ctx);
        if (phase == PHASE_RACING) update_racing_sounds(rdram, ctx);
        if (phase == PHASE_FINISHED) play_finish_music(rdram);
        if (phase == PHASE_EXIT) play_outcome_music(rdram);
    }
    ctx->r29 = caller_stack;
}
