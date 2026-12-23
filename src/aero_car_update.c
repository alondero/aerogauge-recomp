#include "aero_guest.h"
#include "aero_port_seams.h"
#include "aero_sim_rate.h"

#define HUD_STATE          AERO_GUEST(0x8019DDF0u, 0x8019ADF0u)
#define RACE_REPAIR_LEVEL  AERO_GUEST(0x8013FF94u, 0x8013D014u)
#define REPAIR_RATES       AERO_GUEST(0x8008FA28u, 0x8008D988u)

enum {
    UPDATE_FRAME_SIZE = 0x78,
    UPDATE_NEGATED_VECTOR = 0x60,
    WAYPOINT_SIZE = 0x8C,
    HUD_CAR_BYTES = 15,
    HUD_CAR_TABLE = 0x110,

    CAR_STATUS = 0x00,
    CAR_ZONE_FLAGS = 0x01,
    CAR_INPUT_CALLBACK = 0x04,
    CAR_SLOT = 0x0C,
    CAR_HUD_BYTES = 0x10,
    CAR_SETTINGS = 0x20,
    CAR_COLLISION_DAMAGE = 0x24,
    CAR_DAMAGE = 0x28,
    CAR_DAMAGE_PERCENT = 0x2C,
    CAR_IMPACT_SPEED = 0x30,
    CAR_FLAGS = 0x34,
    CAR_FLAGS_1 = 0x35,
    CAR_FLAGS_2 = 0x36,
    CAR_WAYPOINT_INDEX = 0x42,
    CAR_WAYPOINTS = 0x44,
    CAR_ZONE = 0x48,
    CAR_BOOST_TIMER = 0x55,
    CAR_EFFECT_TIMER = 0x56,
    CAR_BOOST_BLOCK = 0x57,
    CAR_POSITION = 0x98,
    CAR_VELOCITY = 0xA4,
    CAR_HEAT = 0x22C,
    CAR_WALL_NORMAL = 0x278,
    CAR_OTHER_CAR_NORMAL = 0x284,
    CAR_SECTION_NORMAL = 0x290,

    CONTACT_FROM_ABOVE = 5,
    FLAG_WALL_CONTACT = 0x1C000000,
    FLAG_OTHER_CAR_CONTACT = 0x03800000,
    FLAG_NEAR_WALL = 0x00400000,

    SETTINGS_DAMAGE_LIMIT = 0x0C,
    SETTINGS_SPEED_THRESHOLD = 0x10,
    SETTINGS_BOOST_DURATION = 0x28,
};

typedef struct {
    float x, y, z;
} Vector;

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static Vector load_vector(uint8_t* rdram, gpr base, int32_t offset) {
    const Vector value = {load(rdram, base, offset), load(rdram, base, offset + 4),
                          load(rdram, base, offset + 8)};
    return value;
}

static void set_bits(uint8_t* rdram, gpr car, int32_t offset, unsigned mask, unsigned value) {
    MEM_B(offset, car) = (int8_t)((MEM_BU(offset, car) & ~mask) | (value & mask));
}

static uint32_t call_car(uint8_t* rdram, recomp_context* ctx, gpr car, uint32_t function) {
    ctx->r4 = car;
    LOOKUP_FUNC(function)(rdram, ctx);
    return (uint32_t)ctx->r2;
}

static void approach_vector(uint8_t* rdram, recomp_context* ctx, gpr car,
                            int32_t destination, int32_t target, int32_t rate) {
    const float ratio = aero_sim_approach_ratio(rate);
    int32_t bits;
    memcpy(&bits, &ratio, sizeof(bits));
    for (int32_t axis = 0; axis < 12; axis += 4) {
        ctx->r4 = ADD32(car, destination + axis);
        ctx->r5 = MEM_W(target + axis, car);
        if (aero_sim_step.count == 1) {
            ctx->r6 = rate;
            AERO_CALL(0x800254F0u, 0x80026130u);
        } else {
            ctx->r6 = (gpr)bits;
            AERO_CALL(0x80025578u, 0x800261B8u);
        }
    }
}

static gpr current_waypoint(uint8_t* rdram, gpr car) {
    return ADD32(MEM_W(CAR_WAYPOINTS, car), MEM_HU(CAR_WAYPOINT_INDEX, car) * WAYPOINT_SIZE);
}

static void average_vectors(uint8_t* rdram, recomp_context* ctx, gpr car,
                            int32_t destination, int32_t source) {
    const Vector first = load_vector(rdram, car, source);
    const Vector second = load_vector(rdram, car, 0x278);
    store(rdram, car, destination, first.x + second.x);
    store(rdram, car, destination + 4, first.y + second.y);
    store(rdram, car, destination + 8, first.z + second.z);
    ctx->r4 = ADD32(car, destination);
    ctx->r5 = ADD32(car, destination + 4);
    ctx->r6 = ADD32(car, destination + 8);
    AERO_CALL(0x80025320u, 0x80025F60u);
}

typedef struct { uint32_t flags; Vector wall, other_car, section; } Contacts;

static int is_impact(uint32_t level) {
    return level != 0 && level != CONTACT_FROM_ABOVE;
}

static uint32_t wall_contact(uint32_t flags) {
    return flags >> 26 & 7;
}

static uint32_t other_car_contact(uint32_t flags) {
    return flags >> 23 & 7;
}

static Contacts load_contacts(uint8_t* rdram, gpr car) {
    const Contacts contacts = {(uint32_t)MEM_W(CAR_FLAGS, car), load_vector(rdram, car, CAR_WALL_NORMAL),
                               load_vector(rdram, car, CAR_OTHER_CAR_NORMAL),
                               load_vector(rdram, car, CAR_SECTION_NORMAL)};
    return contacts;
}

static void store_vector(uint8_t* rdram, gpr car, int32_t offset, Vector value) {
    store(rdram, car, offset, value.x);
    store(rdram, car, offset + 4, value.y);
    store(rdram, car, offset + 8, value.z);
}

static void restore_contact(uint8_t* rdram, gpr car, uint32_t mask, uint32_t flags, int32_t normal, Vector value) {
    MEM_W(CAR_FLAGS, car) = (int32_t)(((uint32_t)MEM_W(CAR_FLAGS, car) & ~mask) | (flags & mask));
    store_vector(rdram, car, normal, value);
}

static void keep_frame_contacts(uint8_t* rdram, gpr car, const Contacts* earlier) {
    if (is_impact(wall_contact(earlier->flags))) {
        restore_contact(rdram, car, FLAG_WALL_CONTACT, earlier->flags, CAR_WALL_NORMAL, earlier->wall);
    }
    if (other_car_contact(earlier->flags) != 0) {
        restore_contact(rdram, car, FLAG_OTHER_CAR_CONTACT, earlier->flags, CAR_OTHER_CAR_NORMAL, earlier->other_car);
    }
    if ((earlier->flags & FLAG_NEAR_WALL) != 0) {
        restore_contact(rdram, car, FLAG_NEAR_WALL, earlier->flags, CAR_SECTION_NORMAL, earlier->section);
    }
}

static void record_impact_speed(uint8_t* rdram, gpr car) {
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const int has_impact = is_impact(wall_contact(flags)) || other_car_contact(flags) != 0;
    if (!aero_sim_is_first_step() && has_impact) return;
    MEM_W(CAR_IMPACT_SPEED, car) = MEM_W(0x7C, car);
}

static void probe_track(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const int is_first = aero_sim_is_first_step();
    Contacts earlier = {0};
    if (!is_first) earlier = load_contacts(rdram, car);
    uint32_t result = call_car(rdram, ctx, car, AERO_ADDR(0x8005FAE0u, 0x80060348u));
    set_bits(rdram, car, CAR_FLAGS_1, 0x40, result << 6);
    result = call_car(rdram, ctx, car, AERO_ADDR(0x8005EAF0u, 0x8005F300u));
    set_bits(rdram, car, CAR_FLAGS, 0x1C, result << 2);
    result = call_car(rdram, ctx, car, AERO_ADDR(0x80060790u, 0x8006112Cu));
    MEM_H(CAR_FLAGS, car) =
        (int16_t)((MEM_HU(CAR_FLAGS, car) & 0xFC7Fu) | ((result << 7) & 0x380u));
    if (!is_first) keep_frame_contacts(rdram, car, &earlier);

    average_vectors(rdram, ctx, car, 0x29C, 0x290);
    if (!AERO_IS_JP) {
        average_vectors(rdram, ctx, car, 0x2A8, 0x284);
    }
}

static void integrate_position(uint8_t* rdram, gpr car) {
    for (int32_t axis = 0; axis < 12; axis += 4) {
        const double velocity = load(rdram, car, CAR_VELOCITY + axis);
        const double position = load(rdram, car, CAR_POSITION + axis);
        store(rdram, car, CAR_POSITION + axis,
              (float)(position + velocity * (0x1.1111111111111p-5 / aero_sim_step.count)));
    }
}

static int slide_effect_starts(uint8_t* rdram, gpr car) {
    const float speed = load(rdram, car, 0x78);
    if (!(1.0 < (double)speed)) return 0;
    const float lateral = load(rdram, car, 0x70);
    if (!(speed < (0.0f <= lateral ? lateral : -lateral))) return 0;
    return MEM_BU(CAR_EFFECT_TIMER, car) == 0 && load(rdram, car, CAR_HEAT) < 80.0f;
}

static void update_boost_state(uint8_t* rdram, gpr car) {
    const float speed = load(rdram, car, 0x78);
    const float threshold = load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_SPEED_THRESHOLD);
    set_bits(rdram, car, CAR_FLAGS, 0x20, threshold < speed ? 0x20 : 0);

    if (slide_effect_starts(rdram, car)) {
        set_bits(rdram, car, CAR_FLAGS_2, 0x20, 0x20);
        if ((MEM_W(CAR_FLAGS, car) & 0x1000) == 0 && MEM_BU(CAR_BOOST_BLOCK, car) == 0 &&
            0.0f < load(rdram, car, 0xC8)) {
            MEM_W(0x6C, car) = MEM_W(0x5C, car);
            set_bits(rdram, car, CAR_FLAGS_2, 0x10, 0x10);
        }
    } else {
        const unsigned timer = MEM_BU(CAR_EFFECT_TIMER, car);
        set_bits(rdram, car, CAR_FLAGS_2, 0x30, 0);
        if (timer != 0) {
            MEM_B(CAR_EFFECT_TIMER, car) = (int8_t)(timer - 1);
        }
    }

    if ((MEM_W(CAR_FLAGS, car) & 0x1000) == 0) return;
    if (load(rdram, car, 0xC8) <= 0.0f) {
        set_bits(rdram, car, CAR_FLAGS_2, 0x10, 0);
    } else if (MEM_BU(CAR_BOOST_BLOCK, car) != 0) {
        set_bits(rdram, car, CAR_FLAGS_2, 0x10, 0);
        MEM_B(CAR_EFFECT_TIMER, car) = 5;
        MEM_B(CAR_BOOST_TIMER, car) =
            MEM_B(SETTINGS_BOOST_DURATION, MEM_W(CAR_SETTINGS, car));
    }
}

static void update_track_zone(uint8_t* rdram, recomp_context* ctx, gpr car) {
    if (!aero_sim_is_first_step() && (MEM_BU(CAR_ZONE_FLAGS, car) & 0x40) != 0) return;
    if (call_car(rdram, ctx, car, AERO_ADDR(0x8005A6FCu, 0x8005AAA0u)) == 0) {
        set_bits(rdram, car, CAR_ZONE_FLAGS, 0x40, 0);
        return;
    }
    set_bits(rdram, car, CAR_ZONE_FLAGS, 0x40, 0x40);
    MEM_W(CAR_ZONE, car) = (int32_t)current_waypoint(rdram, car);
    call_car(rdram, ctx, car, AERO_ADDR(0x8005E820u, 0x8005F020u));
    const unsigned kind = MEM_BU(0, MEM_W(CAR_ZONE, car));
    set_bits(rdram, car, CAR_FLAGS_2, 0x80, kind == 7 ? 0x80 : 0);
    set_bits(rdram, car, CAR_FLAGS_2, 0x40, kind == 8 ? 0x40 : 0);
}

static float plane_distance(uint8_t* rdram, gpr car, int32_t plane, Vector position) {
    const float projected = load(rdram, car, plane) * position.x +
                            load(rdram, car, plane + 4) * position.y +
                            load(rdram, car, plane + 8) * position.z;
    return load(rdram, car, plane + 12) + projected;
}

static void update_plane_state(uint8_t* rdram, gpr car) {
    const Vector position = load_vector(rdram, car, CAR_POSITION);
    store(rdram, car, 0x260, plane_distance(rdram, car, 0x240, position));
    store(rdram, car, 0x264, plane_distance(rdram, car, 0x250, position));

    const unsigned kind = MEM_BU(0, MEM_W(CAR_ZONE, car));
    const float offset = load(rdram, car, 0x1DC);
    unsigned side = 0;
    if (kind < 2 || kind > 5) {
        if (offset < -100.0f) {
            side = 4;
        } else if (100.0f < offset) {
            side = 8;
        }
    }
    set_bits(rdram, car, CAR_FLAGS_1, 0x0C, side);
}

static void update_ground_contact(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const gpr negated = ADD32(ctx->r29, UPDATE_NEGATED_VECTOR);
    for (int32_t axis = 0; axis < 12; axis += 4) {
        store(rdram, negated, axis, (float)((double)load(rdram, car, 0x1E4 + axis) * -1.0));
    }
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80009620u, 0x80009BC0u), ADD32(car, 0x1F0),
                    ADD32(car, 0x1C8), ADD32(car, CAR_POSITION), negated);
    const float height = ctx->f0.fl;
    store(rdram, car, 0x1FC, height);

    const int was_airborne = (MEM_BU(CAR_FLAGS, car) & 0x80) != 0;
    const int wide_zone = (MEM_BU(CAR_FLAGS_2, car) & 0x80) != 0;
    const float leave_height = wide_zone ? 8.0f : 4.0f;
    const float enter_height = wide_zone ? 8.0f : 2.5f;
    const int airborne = was_airborne ? !(leave_height < height) : height < enter_height;
    if (aero_sim_is_first_step()) set_bits(rdram, car, CAR_FLAGS, 0x40, was_airborne ? 0x40 : 0);
    set_bits(rdram, car, CAR_FLAGS, 0x80, airborne ? 0x80 : 0);
}

static void repair_damage(uint8_t* rdram, gpr car) {
    if ((MEM_HU(CAR_FLAGS, car) & 1) == 0) return;
    const int32_t rate = MEM_B(MEM_B(0, RACE_REPAIR_LEVEL), REPAIR_RATES);
    float damage = load(rdram, car, CAR_DAMAGE) - (float)rate;
    if (damage < 0.0f) {
        damage = 0.0f;
    }
    store(rdram, car, CAR_DAMAGE, damage);
    const double limit = load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_DAMAGE_LIMIT);
    store(rdram, car, CAR_DAMAGE_PERCENT, (float)((double)damage * 100.0 / limit));
}

static gpr contact_normal(uint8_t* rdram, gpr car) {
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const unsigned primary = (flags >> 26) & 7;
    if (primary != 0 && primary != 5) return ADD32(car, 0x278);
    return ((flags >> 23) & 7) != 0 ? ADD32(car, 0x284) : 0;
}

static float contact_severity(uint8_t* rdram, recomp_context* ctx, gpr car, gpr normal) {
    const Vector n = load_vector(rdram, normal, 0);
    const Vector up = load_vector(rdram, car, 0x14C);
    Vector cross = {n.y * up.z - up.y * n.z, n.z * up.x - up.z * n.x, n.x * up.y - up.x * n.y};
    ctx->f12.fl = cross.x * cross.x + cross.y * cross.y + cross.z * cross.z;
    AERO_CALL(0x8006ADF0u, 0x8006B880u);
    const float length = ctx->f0.fl;
    if (length == 0.0f) return 0.0f;
    cross.x /= length;
    cross.y /= length;
    cross.z /= length;
    const Vector heading = load_vector(rdram, car, 0x158);
    const float alignment = heading.x * cross.x + cross.y * heading.y + cross.z * heading.z;
    return 1.0f - (0.0f <= alignment ? alignment : -alignment);
}

static float collision_damage(uint8_t* rdram, recomp_context* ctx, gpr car) {
    if ((MEM_W(CAR_STATUS, car) & 0x10000000) != 0) return 0.0f;
    const gpr normal = contact_normal(rdram, car);
    if (normal == 0) return 0.0f;
    const float severity = contact_severity(rdram, ctx, car, normal);
    const float damage = (float)((double)severity * 10.0);
    const float speed = load(rdram, car, CAR_IMPACT_SPEED);
    if (speed < 28.0f) return 0.0f;
    if (speed < 50.0f) return (float)((double)damage * 0.5);
    if (speed < 140.0f) return damage;
    return (float)((double)damage + (double)damage);
}

static void accumulate_damage(uint8_t* rdram, gpr car, float collision) {
    if (collision == 0.0f) return;
    const float limit = load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_DAMAGE_LIMIT);
    float damage = load(rdram, car, CAR_DAMAGE) + collision;
    if (limit < damage) {
        damage = limit;
        set_bits(rdram, car, CAR_FLAGS_1, 2, 2);
    }
    store(rdram, car, CAR_DAMAGE, damage);
    store(rdram, car, CAR_DAMAGE_PERCENT, damage * 100.0f / limit);
}

static void publish_hud_bytes(uint8_t* rdram, gpr car) {
    const gpr row = ADD32(HUD_STATE, (uint32_t)MEM_W(CAR_SLOT, car) * HUD_CAR_BYTES);
    for (int32_t i = 0; i < HUD_CAR_BYTES; ++i) {
        MEM_B(HUD_CAR_TABLE + i, row) = MEM_B(CAR_HUD_BYTES + i, car);
    }
}

void aero_update_car(uint8_t* rdram, recomp_context* ctx) {
    const gpr published_flags = ctx->r4;
    const gpr car = ctx->r5;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -UPDATE_FRAME_SIZE);

    if (call_car(rdram, ctx, car, AERO_ADDR(0x80058CDCu, 0x80058F38u)) == 0) {
        const gpr waypoint = current_waypoint(rdram, car);
        for (int32_t word = 0; word < 16; word += 4) {
            MEM_W(0x1C8 + word, car) = MEM_W(4 + word, waypoint);
        }
    }
    approach_vector(rdram, ctx, car, 0x1E4, 0x1C8, 2);
    call_car(rdram, ctx, car, AERO_ADDR(0x80059250u, 0x800594F8u));
    call_car(rdram, ctx, car, AERO_ADDR(0x80059CA0u, 0x80059FDCu));
    const int32_t input = MEM_W(CAR_INPUT_CALLBACK, car);
    if (input != 0 && aero_sim_is_first_step()) {
        call_car(rdram, ctx, car, (uint32_t)input);
    }
    call_car(rdram, ctx, car, AERO_ADDR(0x8005A980u, 0x8005AD34u));
    call_car(rdram, ctx, car, AERO_ADDR(0x8005ABE4u, 0x8005AFCCu));
    record_impact_speed(rdram, car);
    call_car(rdram, ctx, car, AERO_ADDR(0x8005A92Cu, 0x8005ACDCu));

    probe_track(rdram, ctx, car);
    integrate_position(rdram, car);
    call_car(rdram, ctx, car, AERO_ADDR(0x8005A878u, 0x8005AC1Cu));
    if (aero_sim_is_last_step()) update_boost_state(rdram, car);
    update_track_zone(rdram, ctx, car);
    update_plane_state(rdram, car);

    call_car(rdram, ctx, car, AERO_ADDR(0x80059878u, 0x80059B64u));
    approach_vector(rdram, ctx, car, 0x21C, 0x20C, 5);
    update_ground_contact(rdram, ctx, car);

    if (!aero_sim_is_last_step()) {
        call_car(rdram, ctx, car, AERO_ADDR(0x80059DB0u, 0x8005A0F0u));
        ctx->r29 = caller_stack;
        return;
    }

    call_car(rdram, ctx, car, AERO_ADDR(0x8005D260u, 0x8005D924u));
    call_car(rdram, ctx, car, AERO_ADDR(0x8005A034u, 0x8005A38Cu));
    call_car(rdram, ctx, car, AERO_ADDR(0x80059DB0u, 0x8005A0F0u));
    call_car(rdram, ctx, car, AERO_ADDR(0x8005A2D4u, 0x8005A660u));
    call_car(rdram, ctx, car, AERO_ADDR(0x800118B4u, 0x80011E98u));

    repair_damage(rdram, car);
    const float collision = collision_damage(rdram, ctx, car);
    store(rdram, car, CAR_COLLISION_DAMAGE, collision);
    aero_haptics_race_tick(rdram, car);
    accumulate_damage(rdram, car, aero_cheat_damage(rdram, car, collision));
    publish_hud_bytes(rdram, car);
    MEM_W(0, published_flags) = MEM_W(CAR_FLAGS, car);
    ctx->r29 = caller_stack;
}
