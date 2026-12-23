#include "aero_guest_math.h"
#include "aero_race.h"

#define SQUARE_ROOT        AERO_ADDR(0x8006ADF0u, 0x8006B880u)
#define NORMALIZE_VECTOR   AERO_ADDR(0x80024240u, 0x80024DE0u)
#define GRADE_IMPACT_SPEED AERO_ADDR(0x8005F790u, 0x8005FFF4u)
#define TOUCHING_DISTANCE  1.8

enum {
    CAR_FLAGS = 0x00,
    CAR_IMPACT_SPEED = 0x30,
    CAR_POSITION = 0x98,
    CAR_PUSH_DIRECTION = 0x284,
    CAR_INTANGIBLE = 0x20000000,
};

static float measure(uint8_t* rdram, recomp_context* ctx, AeroVector value) {
    ctx->f12.fl = value.x * value.x + value.y * value.y + value.z * value.z;
    aero_guest_call(rdram, ctx, SQUARE_ROOT, ctx->r4, ctx->r5, ctx->r6, ctx->r7);
    return ctx->f0.fl;
}

static AeroVector unit_vector(AeroVector value, float length) {
    if (length == 0.0f) return (AeroVector){0.0f, 1.0f, 0.0f};
    const float scale = (float)(1.0 / (double)length);
    return (AeroVector){value.x * scale, value.y * scale, value.z * scale};
}

static void add_push(uint8_t* rdram, recomp_context* ctx, gpr car, AeroVector push) {
    const AeroVector total = aero_guest_load_vector(rdram, car, CAR_PUSH_DIRECTION);
    aero_guest_store_vector(rdram, car, CAR_PUSH_DIRECTION,
                            (AeroVector){total.x + push.x, total.y + push.y, total.z + push.z});
    aero_guest_call(rdram, ctx, NORMALIZE_VECTOR, ADD32(car, CAR_PUSH_DIRECTION), ctx->r5, ctx->r6, ctx->r7);
}

static int is_solid(uint8_t* rdram, gpr car) {
    return (MEM_W(CAR_FLAGS, car) & CAR_INTANGIBLE) == 0;
}

void aero_check_car_contact(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    if (!is_solid(rdram, car)) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x60);
    int contacts = 0;
    aero_guest_store_vector(rdram, car, CAR_PUSH_DIRECTION, (AeroVector){0.0f, 0.0f, 0.0f});
    for (int i = 0; i < MEM_BU(RACE_CAR_COUNT, RACE_STATE); ++i) {
        const gpr other = aero_car(i);
        if (other == car || !is_solid(rdram, other)) continue;
        const AeroVector here = aero_guest_load_vector(rdram, car, CAR_POSITION);
        const AeroVector there = aero_guest_load_vector(rdram, other, CAR_POSITION);
        const AeroVector apart = {here.x - there.x, here.y - there.y, here.z - there.z};
        const float distance = measure(rdram, ctx, apart);
        if (!((double)distance < TOUCHING_DISTANCE)) continue;
        add_push(rdram, ctx, car, unit_vector(apart, distance));
        ++contacts;
    }
    if (contacts != 0) {
        ctx->f12.fl = aero_guest_load_f32(rdram, car, CAR_IMPACT_SPEED);
        aero_guest_call(rdram, ctx, GRADE_IMPACT_SPEED, ctx->r4, ctx->r5, ctx->r6, ctx->r7);
    } else {
        ctx->r2 = 0;
    }
    ctx->r29 = caller_stack;
}
