#include "aero_car_layout.h"
#include "aero_guest_math.h"
#include "aero_port_seams.h"
#include "aero_sim_rate.h"

enum {
    UPDATE_FRAME_SIZE = 0x78,
    UPDATE_NEGATED_VECTOR = 0x60,
};

#define SECONDS_PER_FRAME 0x1.1111111111111p-5

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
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
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        ctx->r4 = ADD32(car, destination + axis);
        ctx->r5 = MEM_W(target + axis, car);
        if (aero_sim_step.count == 1) {
            ctx->r6 = rate;
            AERO_CALL(aero_approach_in_steps);
        } else {
            ctx->r6 = (gpr)bits;
            AERO_CALL(aero_approach_by_ratio);
        }
    }
}

static gpr current_waypoint(uint8_t* rdram, gpr car) {
    return ADD32(MEM_W(CAR_WAYPOINTS, car), MEM_HU(CAR_WAYPOINT, car) * WAYPOINT_SIZE);
}

static void merge_contact_normals(uint8_t* rdram, recomp_context* ctx, gpr car,
                            int32_t destination, int32_t source) {
    const AeroVector first = aero_guest_load_vector(rdram, car, source);
    const AeroVector second = aero_guest_load_vector(rdram, car, CAR_WALL_NORMAL);
    store(rdram, car, destination, first.x + second.x);
    store(rdram, car, destination + VECTOR_Y, first.y + second.y);
    store(rdram, car, destination + VECTOR_Z, first.z + second.z);
    ctx->r4 = ADD32(car, destination);
    ctx->r5 = ADD32(car, destination + VECTOR_Y);
    ctx->r6 = ADD32(car, destination + VECTOR_Z);
    AERO_CALL(aero_normalize_component_pointers);
}

typedef struct { uint32_t flags; AeroVector wall, other_car, boundary; } Contacts;

static int is_impact(uint32_t level) {
    return level != CONTACT_NONE && level != CONTACT_UNDERSIDE;
}

static uint32_t wall_contact(uint32_t flags) {
    return flags >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
}

static uint32_t other_car_contact(uint32_t flags) {
    return flags >> CAR_OTHER_CAR_CONTACT_SHIFT & CAR_CONTACT_MASK;
}

static Contacts load_contacts(uint8_t* rdram, gpr car) {
    const Contacts contacts = {(uint32_t)MEM_W(CAR_FLAGS, car), aero_guest_load_vector(rdram, car, CAR_WALL_NORMAL),
                               aero_guest_load_vector(rdram, car, CAR_OTHER_CAR_NORMAL),
                               aero_guest_load_vector(rdram, car, CAR_BOUNDARY_NORMAL)};
    return contacts;
}

static void restore_contact(uint8_t* rdram, gpr car, uint32_t mask, uint32_t flags, int32_t normal, AeroVector value) {
    MEM_W(CAR_FLAGS, car) = (int32_t)(((uint32_t)MEM_W(CAR_FLAGS, car) & ~mask) | (flags & mask));
    aero_guest_store_vector(rdram, car, normal, value);
}

static void keep_frame_contacts(uint8_t* rdram, gpr car, const Contacts* earlier) {
    if (is_impact(wall_contact(earlier->flags))) {
        restore_contact(rdram, car, CAR_FLAG_WALL_CONTACT, earlier->flags, CAR_WALL_NORMAL, earlier->wall);
    }
    if (other_car_contact(earlier->flags) != 0) {
        restore_contact(rdram, car, CAR_FLAG_OTHER_CAR, earlier->flags, CAR_OTHER_CAR_NORMAL, earlier->other_car);
    }
    if ((earlier->flags & CAR_FLAG_AT_BOUNDARY) != 0) {
        restore_contact(rdram, car, CAR_FLAG_AT_BOUNDARY, earlier->flags, CAR_BOUNDARY_NORMAL, earlier->boundary);
    }
}

static void record_impact_speed(uint8_t* rdram, gpr car) {
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const int has_impact = is_impact(wall_contact(flags)) || other_car_contact(flags) != 0;
    if (!aero_sim_is_first_step() && has_impact) return;
    MEM_W(CAR_IMPACT_SPEED, car) = MEM_W(CAR_SPEED, car);
}

static void probe_track(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const int is_first = aero_sim_is_first_step();
    Contacts earlier = {0};
    if (!is_first) earlier = load_contacts(rdram, car);
    uint32_t result = call_car(rdram, ctx, car, AERO_ENTRY(aero_stay_inside_section));
    set_bits(rdram, car, CAR_FLAGS_1, CAR_FLAGS_1_BYTE(CAR_FLAG_AT_BOUNDARY),
             result << (CAR_AT_BOUNDARY_SHIFT - CAR_FLAGS_1_SHIFT));
    result = call_car(rdram, ctx, car, AERO_ENTRY(aero_collide_with_walls));
    set_bits(rdram, car, CAR_FLAGS, CAR_FLAGS_BYTE(CAR_FLAG_WALL_CONTACT),
             result << (CAR_WALL_CONTACT_SHIFT - CAR_FLAGS_SHIFT));
    result = call_car(rdram, ctx, car, AERO_ENTRY(aero_check_car_contact));
    MEM_H(CAR_FLAGS, car) = (int16_t)((MEM_HU(CAR_FLAGS, car) & ~CAR_FLAGS_HALF(CAR_FLAG_OTHER_CAR)) |
                                      ((result << (CAR_OTHER_CAR_CONTACT_SHIFT - CAR_FLAGS_HALF_SHIFT)) &
                                       CAR_FLAGS_HALF(CAR_FLAG_OTHER_CAR)));
    if (!is_first) keep_frame_contacts(rdram, car, &earlier);

    merge_contact_normals(rdram, ctx, car, CAR_TRACK_NORMAL, CAR_BOUNDARY_NORMAL);
    if (!AERO_IS_JP) {
        merge_contact_normals(rdram, ctx, car, CAR_IMPACT_NORMAL, CAR_OTHER_CAR_NORMAL);
    }
}

static void integrate_position(uint8_t* rdram, gpr car) {
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        const double velocity = load(rdram, car, CAR_VELOCITY + axis);
        const double position = load(rdram, car, CAR_POSITION + axis);
        store(rdram, car, CAR_POSITION + axis,
              (float)(position + velocity * (SECONDS_PER_FRAME / aero_sim_step.count)));
    }
}

static int is_sliding(uint8_t* rdram, gpr car) {
    const float speed = load(rdram, car, CAR_FORWARD_SPEED);
    if (!(1.0 < (double)speed)) return 0;
    const float lateral = load(rdram, car, CAR_SIDE_SPEED);
    if (!(speed < (0.0f <= lateral ? lateral : -lateral))) return 0;
    return MEM_BU(CAR_BOOST_COOLDOWN, car) == 0 && load(rdram, car, CAR_HEAT) < 80.0f;
}

static void update_boost_state(uint8_t* rdram, gpr car) {
    enum { COOLDOWN_FRAMES = 5 };
    const unsigned armed = CAR_FLAGS_2_BYTE(CAR_FLAG_BOOST_ARMED);
    const float speed = load(rdram, car, CAR_FORWARD_SPEED);
    const float threshold = load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_SPEED_THRESHOLD);
    set_bits(rdram, car, CAR_FLAGS, CAR_FLAGS_BYTE(CAR_FLAG_AT_SPEED),
             threshold < speed ? CAR_FLAGS_BYTE(CAR_FLAG_AT_SPEED) : 0);

    if (is_sliding(rdram, car)) {
        set_bits(rdram, car, CAR_FLAGS_2, CAR_FLAGS_2_BYTE(CAR_FLAG_SLIDING), CAR_FLAGS_2_BYTE(CAR_FLAG_SLIDING));
        if ((MEM_W(CAR_FLAGS, car) & CAR_FLAG_BOOST_ARMED) == 0 && MEM_BU(CAR_ACCELERATING, car) == 0 &&
            0.0f < load(rdram, car, CAR_THRUST)) {
            MEM_W(CAR_BOOST_STEER, car) = MEM_W(CAR_STEER, car);
            set_bits(rdram, car, CAR_FLAGS_2, armed, armed);
        }
    } else {
        const unsigned timer = MEM_BU(CAR_BOOST_COOLDOWN, car);
        set_bits(rdram, car, CAR_FLAGS_2, CAR_FLAGS_2_BYTE(CAR_FLAG_SLIDING) | armed, 0);
        if (timer != 0) {
            MEM_B(CAR_BOOST_COOLDOWN, car) = (int8_t)(timer - 1);
        }
    }

    if ((MEM_W(CAR_FLAGS, car) & CAR_FLAG_BOOST_ARMED) == 0) return;
    if (load(rdram, car, CAR_THRUST) <= 0.0f) {
        set_bits(rdram, car, CAR_FLAGS_2, armed, 0);
    } else if (MEM_BU(CAR_ACCELERATING, car) != 0) {
        set_bits(rdram, car, CAR_FLAGS_2, armed, 0);
        MEM_B(CAR_BOOST_COOLDOWN, car) = COOLDOWN_FRAMES;
        MEM_B(CAR_BOOST_TIMER, car) =
            MEM_B(SETTINGS_BOOST_FRAMES, MEM_W(CAR_SETTINGS, car));
    }
}

static void update_waypoint(uint8_t* rdram, recomp_context* ctx, gpr car) {
    if (!aero_sim_is_first_step() && (MEM_BU(CAR_UPDATE_FLAGS, car) & CAR_UPDATE_NEW_WAYPOINT) != 0) return;
    if (call_car(rdram, ctx, car, AERO_ENTRY(aero_advance_car_waypoint)) == 0) {
        set_bits(rdram, car, CAR_UPDATE_FLAGS, CAR_UPDATE_NEW_WAYPOINT, 0);
        return;
    }
    set_bits(rdram, car, CAR_UPDATE_FLAGS, CAR_UPDATE_NEW_WAYPOINT, CAR_UPDATE_NEW_WAYPOINT);
    MEM_W(CAR_WAYPOINT_RECORD, car) = (int32_t)current_waypoint(rdram, car);
    call_car(rdram, ctx, car, AERO_ENTRY(aero_follow_route_section));
    const unsigned kind = MEM_BU(WAYPOINT_KIND, MEM_W(CAR_WAYPOINT_RECORD, car));
    set_bits(rdram, car, CAR_FLAGS_2, CAR_FLAGS_2_BYTE(CAR_FLAG_IN_TUBE),
             kind == WAYPOINT_KIND_TUBE ? CAR_FLAGS_2_BYTE(CAR_FLAG_IN_TUBE) : 0);
    set_bits(rdram, car, CAR_FLAGS_2, CAR_FLAGS_2_BYTE(CAR_FLAG_BANKED),
             kind == WAYPOINT_KIND_BANKED ? CAR_FLAGS_2_BYTE(CAR_FLAG_BANKED) : 0);
}

static float plane_distance(uint8_t* rdram, gpr car, int32_t plane, AeroVector position) {
    const float projected = load(rdram, car, plane) * position.x +
                            load(rdram, car, plane + VECTOR_Y) * position.y +
                            load(rdram, car, plane + VECTOR_Z) * position.z;
    return load(rdram, car, plane + PLANE_DISTANCE) + projected;
}

static void update_route_position(uint8_t* rdram, gpr car) {
    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_POSITION);
    store(rdram, car, CAR_ROUTE_OFFSET, plane_distance(rdram, car, CAR_ROUTE_SIDE_PLANE, position));
    store(rdram, car, CAR_ROUTE_HEIGHT, plane_distance(rdram, car, CAR_ROUTE_RISE_PLANE, position));

    const unsigned kind = MEM_BU(WAYPOINT_KIND, MEM_W(CAR_WAYPOINT_RECORD, car));
    const float turned = load(rdram, car, CAR_YAW_ANGLE);
    unsigned side = 0;
    if (kind < WAYPOINT_KIND_CEILING_FORK || kind > WAYPOINT_KIND_WALL_MERGE) {
        if (turned < -100.0f) {
            side = CAR_FLAGS_1_BYTE(CAR_FLAG_TURN_RIGHT);
        } else if (100.0f < turned) {
            side = CAR_FLAGS_1_BYTE(CAR_FLAG_TURN_LEFT);
        }
    }
    set_bits(rdram, car, CAR_FLAGS_1, CAR_FLAGS_1_BYTE(CAR_FLAG_WRONG_WAY), side);
}

static void update_ground_contact(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const gpr negated = ADD32(ctx->r29, UPDATE_NEGATED_VECTOR);
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        store(rdram, negated, axis, (float)((double)load(rdram, car, CAR_SURFACE_NORMAL + axis) * -1.0));
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_project_onto_plane), ADD32(car, CAR_SURFACE_POINT),
                    ADD32(car, CAR_SUPPORT_PLANE), ADD32(car, CAR_POSITION), negated);
    const float height = ctx->f0.fl;
    store(rdram, car, CAR_CLEARANCE, height);

    const unsigned grounded_bit = CAR_FLAGS_BYTE(CAR_FLAG_GROUNDED);
    const unsigned was_grounded_bit = CAR_FLAGS_BYTE(CAR_FLAG_WAS_GROUNDED);
    const int was_grounded = (MEM_BU(CAR_FLAGS, car) & grounded_bit) != 0;
    const int in_tube = (MEM_BU(CAR_FLAGS_2, car) & CAR_FLAGS_2_BYTE(CAR_FLAG_IN_TUBE)) != 0;
    const float leave_height = in_tube ? 8.0f : 4.0f;
    const float enter_height = in_tube ? 8.0f : 2.5f;
    const int grounded = was_grounded ? !(leave_height < height) : height < enter_height;
    if (aero_sim_is_first_step()) {
        set_bits(rdram, car, CAR_FLAGS, was_grounded_bit, was_grounded ? was_grounded_bit : 0);
    }
    set_bits(rdram, car, CAR_FLAGS, grounded_bit, grounded ? grounded_bit : 0);
}

static void repair_damage(uint8_t* rdram, gpr car) {
    if ((MEM_HU(CAR_FLAGS, car) & CAR_FLAGS_HALF(CAR_FLAG_REPAIRING)) == 0) return;
    const int32_t rate = MEM_B(MEM_B(SETUP_DIFFICULTY, RACE_SETUP), REPAIR_RATES);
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
    if (is_impact(wall_contact(flags))) return ADD32(car, CAR_WALL_NORMAL);
    return other_car_contact(flags) != 0 ? ADD32(car, CAR_OTHER_CAR_NORMAL) : 0;
}

static float contact_severity(uint8_t* rdram, recomp_context* ctx, gpr car, gpr normal) {
    const AeroVector n = aero_guest_load_vector(rdram, normal, VECTOR_X);
    const AeroVector up = aero_guest_load_vector(rdram, car, CAR_UP_AXIS);
    AeroVector cross = {n.y * up.z - up.y * n.z, n.z * up.x - up.z * n.x, n.x * up.y - up.x * n.y};
    ctx->f12.fl = cross.x * cross.x + cross.y * cross.y + cross.z * cross.z;
    AERO_CALL(aero_sqrtf);
    const float length = ctx->f0.fl;
    if (length == 0.0f) return 0.0f;
    cross.x /= length;
    cross.y /= length;
    cross.z /= length;
    const AeroVector heading = aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS);
    const float alignment = heading.x * cross.x + cross.y * heading.y + cross.z * heading.z;
    return 1.0f - (0.0f <= alignment ? alignment : -alignment);
}

static float collision_damage(uint8_t* rdram, recomp_context* ctx, gpr car) {
    if ((MEM_W(CAR_STATUS, car) & CAR_STATUS_IN_WORD(CAR_STATUS_COMPUTER)) != 0) return 0.0f;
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
        set_bits(rdram, car, CAR_FLAGS_1, CAR_FLAGS_1_BYTE(CAR_FLAG_WRECKED), CAR_FLAGS_1_BYTE(CAR_FLAG_WRECKED));
    }
    store(rdram, car, CAR_DAMAGE, damage);
    store(rdram, car, CAR_DAMAGE_PERCENT, damage * 100.0f / limit);
}

static void publish_car_light(uint8_t* rdram, gpr car) {
    const gpr row = ADD32(RENDER_STATE, (uint32_t)MEM_W(CAR_LIGHT_SLOT, car) * LIGHT_SIZE);
    for (int32_t i = 0; i < LIGHT_SIZE; ++i) {
        MEM_B(RENDER_LIGHTS + i, row) = MEM_B(CAR_LIGHTS + i, car);
    }
    aero_craft_light_published(rdram, car, ADD32(row, RENDER_LIGHTS));
}

void aero_update_car(uint8_t* rdram, recomp_context* ctx) {
    const gpr published_flags = ctx->r4;
    const gpr car = ctx->r5;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -UPDATE_FRAME_SIZE);

    if (call_car(rdram, ctx, car, AERO_ENTRY(aero_find_support_plane)) == 0) {
        const gpr waypoint = current_waypoint(rdram, car);
        for (int32_t word = 0; word < PLANE_SIZE; word += 4) {
            MEM_W(CAR_SUPPORT_PLANE + word, car) = MEM_W(WAYPOINT_FLOOR + word, waypoint);
        }
    }
    approach_vector(rdram, ctx, car, CAR_SURFACE_NORMAL, CAR_SUPPORT_PLANE, 2);
    call_car(rdram, ctx, car, AERO_ENTRY(aero_measure_car_angles));
    call_car(rdram, ctx, car, AERO_ENTRY(aero_update_surface_axes));
    const int32_t input = MEM_W(CAR_INPUT_CALLBACK, car);
    if (input != 0 && aero_sim_is_first_step()) {
        call_car(rdram, ctx, car, (uint32_t)input);
    }
    call_car(rdram, ctx, car, AERO_ENTRY(aero_update_car_drag));
    call_car(rdram, ctx, car, AERO_ENTRY(aero_apply_car_forces));
    record_impact_speed(rdram, car);
    call_car(rdram, ctx, car, AERO_ENTRY(aero_place_bounding_sphere));

    probe_track(rdram, ctx, car);
    integrate_position(rdram, car);
    call_car(rdram, ctx, car, AERO_ENTRY(aero_measure_car_speed));
    if (aero_sim_is_last_step()) update_boost_state(rdram, car);
    update_waypoint(rdram, ctx, car);
    update_route_position(rdram, car);

    call_car(rdram, ctx, car, AERO_ENTRY(aero_find_ground_below));
    approach_vector(rdram, ctx, car, CAR_GROUND_NORMAL, CAR_GROUND_PLANE, 5);
    update_ground_contact(rdram, ctx, car);

    if (!aero_sim_is_last_step()) {
        call_car(rdram, ctx, car, AERO_ENTRY(aero_place_car_model));
        ctx->r29 = caller_stack;
        return;
    }

    call_car(rdram, ctx, car, AERO_ENTRY(aero_light_car));
    call_car(rdram, ctx, car, AERO_ENTRY(aero_rebuild_car_model));
    call_car(rdram, ctx, car, AERO_ENTRY(aero_place_car_model));
    call_car(rdram, ctx, car, AERO_ENTRY(aero_update_car_animation));
    call_car(rdram, ctx, car, AERO_ENTRY(aero_update_car_shadow));

    repair_damage(rdram, car);
    const float collision = collision_damage(rdram, ctx, car);
    store(rdram, car, CAR_COLLISION_DAMAGE, collision);
    aero_haptics_race_tick(rdram, car);
    accumulate_damage(rdram, car, aero_cheat_damage(rdram, car, collision));
    publish_car_light(rdram, car);
    POINTEE_W(published_flags) = MEM_W(CAR_FLAGS, car);
    ctx->r29 = caller_stack;
}
