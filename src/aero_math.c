#include "aero_guest_math.h"

#define SINE_TABLE         AERO_GUEST(0x80092E70u, 0x80090DC0u)
#define RADIANS_GLOBAL     AERO_GUEST(0x801AAC20u, 0x801A7C40u)
#define RANDOM_STATE       AERO_GUEST(0x8019E040u, 0x8019B040u)

enum {
    TINY_EXPONENT = 0xE6,
    SMALL_EXPONENT = 0xFF,
    LARGE_EXPONENT = 0x136,

    TABLE_INDEX_MASK = 0x3FF,
    TABLE_DESCENDING = 0x400,
    TABLE_NEGATIVE = 0x800,

    RANDOM_MULTIPLIER = 0x41C64E6D,
    RANDOM_INCREMENT = 12345,
    RANDOM_MASK = 0x7FFF,
};

static const double INVERSE_PI = 0.3183098861837907;
static const double PI_HIGH = 3.1415926218032837;
static const double PI_LOW = 3.178650954705639e-08;

static uint32_t exponent_field(float value) {
    return (uint32_t)aero_float_to_word(value) >> 22 & 0x1FF;
}

static double sine_polynomial(double x) {
    const double square = x * x;
    const double series = -0.16666659550427756 +
        ((2.605780637968037e-06 * square + -0.0001980960290193795) * square + 0.008333066246082155) * square;
    return x * square * series + x;
}

static int32_t round_half_away(double value) {
    return value >= 0.0 ? (int32_t)(value + 0.5) : (int32_t)(value - 0.5);
}

static float outside_circle(float value) {
    return value == value ? 0.0f : NAN;
}

float aero_sine(float radians) {
    const uint32_t exponent = exponent_field(radians);
    if (exponent < TINY_EXPONENT) return radians;
    if (exponent < SMALL_EXPONENT) return (float)sine_polynomial(radians);
    if (exponent >= LARGE_EXPONENT) return outside_circle(radians);
    const double x = radians;
    const int32_t turns = round_half_away(x * INVERSE_PI);
    const float result = (float)sine_polynomial(x - turns * PI_HIGH - turns * PI_LOW);
    return (turns & 1) != 0 ? -result : result;
}

float aero_cosine(float radians) {
    if (exponent_field(radians) >= LARGE_EXPONENT) return outside_circle(radians);
    const double x = radians > 0.0f ? radians : -radians;
    const int32_t turns = round_half_away(x * INVERSE_PI + 0.5);
    const double half_turns = turns - 0.5;
    const float result = (float)sine_polynomial(x - half_turns * PI_HIGH - half_turns * PI_LOW);
    return (turns & 1) != 0 ? -result : result;
}

float aero_arctangent(float ratio) {
    double offset = 0.0;
    int inverted = 0;
    float x = ratio;
    if (x > 1.0f) {
        offset = AERO_PI / 2.0;
        inverted = 1;
        x = 1.0f / x;
    } else if (x < -1.0f) {
        offset = -AERO_PI / 2.0;
        inverted = 1;
        x = 1.0f / x;
    }
    double fraction = 0.0;
    for (int32_t term = 5; term > 0; --term) {
        fraction = (double)((float)(term * term) * x * x) / ((double)(2 * term + 1) + fraction);
    }
    const double angle = (double)x / (1.0 + fraction);
    return (float)(inverted ? offset - angle : angle);
}

float aero_direction_angle(float y, float x) {
    if (x == 0.0f) {
        if (y > 0.0f) return 1.5707964f;
        if (y < 0.0f) return 4.712389f;
    }
    if (x < 0.0f) return (float)((double)aero_arctangent(y / x) + AERO_PI);
    if (!(x > 0.0f)) return 0.0f;
    if (y >= 0.0f) return aero_arctangent(y / x);
    return (float)((double)aero_arctangent(y / x) + 2.0 * AERO_PI);
}

void aero_sinf(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = aero_sine(ctx->f12.fl);
}

void aero_cosf(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = aero_cosine(ctx->f12.fl);
}

void aero_sqrtf(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = sqrtf(ctx->f12.fl);
}

void aero_atanf(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = aero_arctangent(ctx->f12.fl);
}

void aero_atan2f(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = aero_direction_angle(ctx->f12.fl, ctx->f14.fl);
}

void aero_sins(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t step = ((uint32_t)ctx->r4 & 0xFFFF) >> 4;
    const uint32_t index = step & TABLE_INDEX_MASK;
    const uint32_t entry = (step & TABLE_DESCENDING) != 0 ? TABLE_INDEX_MASK - index : index;
    const int32_t value = MEM_H(entry * 2, SINE_TABLE);
    ctx->r2 = (gpr)(int64_t)(int16_t)((step & TABLE_NEGATIVE) != 0 ? -value : value);
}

uint32_t aero_random(uint8_t* rdram) {
    const uint32_t state = (uint32_t)MEM_W(0, RANDOM_STATE) * RANDOM_MULTIPLIER + RANDOM_INCREMENT;
    MEM_W(0, RANDOM_STATE) = (int32_t)state;
    return state >> 16 & RANDOM_MASK;
}

void aero_rand(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = aero_random(rdram);
}

void aero_srand(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, RANDOM_STATE) = (int32_t)ctx->r4;
}

AeroMatrix aero_identity_matrix(void) {
    return (AeroMatrix){{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
}

AeroMatrix aero_scale_matrix(float x, float y, float z) {
    AeroMatrix out = aero_identity_matrix();
    out.m[0][0] = x;
    out.m[1][1] = y;
    out.m[2][2] = z;
    return out;
}

AeroMatrix aero_translation_matrix(float x, float y, float z) {
    AeroMatrix out = aero_identity_matrix();
    out.m[3][0] = x;
    out.m[3][1] = y;
    out.m[3][2] = z;
    return out;
}

AeroMatrix aero_multiply_matrix(const AeroMatrix* first, const AeroMatrix* second) {
    AeroMatrix out;
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            out.m[row][column] = 0.0f;
            for (int i = 0; i < 4; ++i) out.m[row][column] += first->m[row][i] * second->m[i][column];
        }
    }
    return out;
}

static AeroMatrix rotation_rows(float m00, float m01, float m02, float m10, float m11, float m12,
                                float m20, float m21, float m22) {
    return (AeroMatrix){{{m00, m01, m02, 0}, {m10, m11, m12, 0}, {m20, m21, m22, 0}, {0, 0, 0, 1}}};
}

AeroMatrix aero_rotation_matrix(AeroRotationOrder order, float x, float y, float z) {
    x *= AERO_RADIANS_PER_DEGREE;
    y *= AERO_RADIANS_PER_DEGREE;
    z *= AERO_RADIANS_PER_DEGREE;
    const float sx = aero_sine(x), cx = aero_cosine(x);
    const float sy = aero_sine(y), cy = aero_cosine(y);
    const float sz = aero_sine(z), cz = aero_cosine(z);
    switch (order) {
        case AERO_ROTATE_0:
            return rotation_rows(cy * cz, cy * sz, -sy,
                                 sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy,
                                 cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy);
        case AERO_ROTATE_1:
            return rotation_rows(cy * cz, sz, -sy * cz,
                                 -cx * cy * sz + sx * sy, cx * cz, cx * sy * sz + sx * cy,
                                 sx * cy * sz + cx * sy, -cx * cz, -sx * sy * sz + cx * cy);
        case AERO_ROTATE_2:
            return rotation_rows(cz * cy, cx * sz * cy + sx * sy, sx * sz * cy - cx * sy,
                                 -sz, cx * cz, sx * cz,
                                 cz * sy, cx * sz * sy - sx * cy, sx * sz * sy + cx * cy);
        case AERO_ROTATE_3:
            return rotation_rows(cz * cy - sz * sx * sy, sz * cy + cz * sx * sy, -cx * sy,
                                 -sz * cx, cz * cx, sx,
                                 cz * sy + sz * sx * cy, sz * sy - cz * sx * cy, cx * cy);
        case AERO_ROTATE_4:
            return rotation_rows(sz * sx * sy + cz * cy, sz * cx, sz * sx * cy - cz * sy,
                                 cz * sx * sy - sz * cy, cz * cx, cz * sx * cy + sz * sy,
                                 cx * sy, -sx, cx * cy);
        default:
            return rotation_rows(cy * cz, cx * sz + sx * sy * cz, sx * sz - cx * sy * cz,
                                 -cy * sz, cx * cz - sx * sy * sz, sx * cz + cx * sy * sz,
                                 sy, -sx * cy, cx * cy);
    }
}

static AeroMatrix axis_rotation(float angle, AeroVector axis) {
    const float s = aero_sine(angle), c = aero_cosine(angle);
    const float xy = axis.x * axis.y * (1.0f - c);
    const float yz = axis.y * axis.z * (1.0f - c);
    const float zx = axis.z * axis.x * (1.0f - c);
    const float xx = axis.x * axis.x, yy = axis.y * axis.y, zz = axis.z * axis.z;
    return rotation_rows((1.0f - xx) * c + xx, axis.z * s + xy, zx - axis.y * s,
                         xy - axis.z * s, (1.0f - yy) * c + yy, axis.x * s + yz,
                         axis.y * s + zx, yz - axis.x * s, (1.0f - zz) * c + zz);
}

static void store_fixed_pair(uint8_t* rdram, gpr base, int index, float first, float second) {
    const uint32_t left = (uint32_t)(int32_t)(first * 65536.0f);
    const uint32_t right = (uint32_t)(int32_t)(second * 65536.0f);
    MEM_W(index * 4, base) = (int32_t)((left & 0xFFFF0000u) | right >> 16);
    MEM_W(index * 4 + 0x20, base) = (int32_t)(left << 16 | (right & 0xFFFF));
}

void aero_store_fixed_matrix(uint8_t* rdram, gpr base, const AeroMatrix* value) {
    for (int i = 0; i < 8; ++i) {
        store_fixed_pair(rdram, base, i, value->m[i / 2][i % 2 * 2], value->m[i / 2][i % 2 * 2 + 1]);
    }
}

static AeroVector vector_arguments(const recomp_context* ctx) {
    return (AeroVector){aero_word_to_float(ctx->r5), aero_word_to_float(ctx->r6), aero_word_to_float(ctx->r7)};
}

void aero_matrix_identity(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = aero_identity_matrix();
    aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_identity_fixed(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = aero_identity_matrix();
    aero_store_fixed_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_scale(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector scale = vector_arguments(ctx);
    const AeroMatrix out = aero_scale_matrix(scale.x, scale.y, scale.z);
    aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_scale_fixed(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector scale = vector_arguments(ctx);
    const AeroMatrix out = aero_scale_matrix(scale.x, scale.y, scale.z);
    aero_store_fixed_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_translate(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector position = vector_arguments(ctx);
    const AeroMatrix out = aero_translation_matrix(position.x, position.y, position.z);
    aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_translate_fixed(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector position = vector_arguments(ctx);
    const AeroMatrix out = aero_translation_matrix(position.x, position.y, position.z);
    aero_store_fixed_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_multiply(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix first = aero_guest_load_matrix(rdram, ctx->r4);
    const AeroMatrix second = aero_guest_load_matrix(rdram, ctx->r5);
    const AeroMatrix out = aero_multiply_matrix(&first, &second);
    aero_guest_store_matrix(rdram, ctx->r6, &out);
}

void aero_matrix_concatenate(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix first = aero_guest_load_matrix(rdram, ctx->r4);
    const AeroMatrix second = aero_guest_load_matrix(rdram, ctx->r5);
    AeroMatrix out;
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            out.m[row][column] = first.m[row][0] * second.m[0][column] + first.m[row][1] * second.m[1][column] +
                                 first.m[row][2] * second.m[2][column] + first.m[row][3] * second.m[3][column];
        }
    }
    aero_guest_store_matrix(rdram, ctx->r6, &out);
}

void aero_matrix_to_fixed(uint8_t* rdram, recomp_context* ctx) {
    for (int i = 0; i < 8; ++i) {
        store_fixed_pair(rdram, ctx->r5, i, aero_guest_load_f32(rdram, ctx->r4, i * 8),
                         aero_guest_load_f32(rdram, ctx->r4, i * 8 + 4));
    }
}

void aero_matrix_from_fixed(uint8_t* rdram, recomp_context* ctx) {
    for (int i = 0; i < 8; ++i) {
        const uint32_t whole = (uint32_t)MEM_W(i * 4, ctx->r5);
        const uint32_t fraction = (uint32_t)MEM_W(i * 4 + 0x20, ctx->r5);
        const int32_t first = (int32_t)((whole & 0xFFFF0000u) | fraction >> 16);
        const int32_t second = (int32_t)(whole << 16 | (fraction & 0xFFFF));
        aero_guest_store_f32(rdram, ctx->r4, i * 8, (float)first * (1.0f / 65536.0f));
        aero_guest_store_f32(rdram, ctx->r4, i * 8 + 4, (float)second * (1.0f / 65536.0f));
    }
}

void aero_matrix_transform(uint8_t* rdram, recomp_context* ctx) {
    const gpr matrix = ctx->r4;
    const AeroVector in = vector_arguments(ctx);
    for (int column = 0; column < 3; ++column) {
        const float value = aero_guest_load_f32(rdram, matrix, 0x30 + column * 4) +
            (aero_guest_load_f32(rdram, matrix, column * 4) * in.x +
             aero_guest_load_f32(rdram, matrix, 0x10 + column * 4) * in.y +
             aero_guest_load_f32(rdram, matrix, 0x20 + column * 4) * in.z);
        aero_guest_store_f32(rdram, (gpr)(int64_t)MEM_W(0x10 + column * 4, ctx->r29), 0, value);
    }
}

static AeroVector scaled(AeroVector value, float scale) {
    return (AeroVector){value.x * scale, value.y * scale, value.z * scale};
}

static AeroVector cross(AeroVector a, AeroVector b) {
    return (AeroVector){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static float dot(AeroVector a, AeroVector b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static float vector_length(AeroVector value) {
    return sqrtf(dot(value, value));
}

static AeroVector resized(AeroVector value, double length) {
    return scaled(value, (float)(length / (double)vector_length(value)));
}

static AeroMatrix rotation_about(uint8_t* rdram, recomp_context* ctx) {
    AeroVector axis = {aero_word_to_float(ctx->r6), aero_word_to_float(ctx->r7),
                       aero_guest_load_f32(rdram, ctx->r29, 0x10)};
    aero_guest_store_f32(rdram, RADIANS_GLOBAL, 0, AERO_RADIANS_PER_DEGREE);
    axis = scaled(axis, 1.0f / vector_length(axis));
    return axis_rotation(aero_word_to_float(ctx->r5) * AERO_RADIANS_PER_DEGREE, axis);
}

void aero_matrix_rotate(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = rotation_about(rdram, ctx);
    aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_rotate_fixed(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = rotation_about(rdram, ctx);
    aero_store_fixed_matrix(rdram, ctx->r4, &out);
}

static AeroMatrix unit_axis_rotation(uint8_t* rdram, const recomp_context* ctx) {
    const AeroVector axis = {aero_word_to_float(ctx->r6), aero_word_to_float(ctx->r7),
                             aero_guest_load_f32(rdram, ctx->r29, 0x10)};
    return axis_rotation(aero_word_to_float(ctx->r5) * AERO_RADIANS_PER_DEGREE, axis);
}

void aero_matrix_rotate_unit_axis(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = unit_axis_rotation(rdram, ctx);
    aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_rotate_unit_axis_fixed(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = unit_axis_rotation(rdram, ctx);
    aero_store_fixed_matrix(rdram, ctx->r4, &out);
}

AeroMatrix aero_look_at_matrix(AeroVector eye, AeroVector target, AeroVector guide) {
    const AeroVector back = resized((AeroVector){target.x - eye.x, target.y - eye.y, target.z - eye.z}, -1.0);
    const AeroVector right = resized(cross(guide, back), 1.0);
    const AeroVector up = resized(cross(back, right), 1.0);
    return (AeroMatrix){{{right.x, up.x, back.x, 0}, {right.y, up.y, back.y, 0}, {right.z, up.z, back.z, 0},
                         {-dot(eye, right), -dot(eye, up), -dot(eye, back), 1}}};
}

static AeroMatrix look_at(uint8_t* rdram, const recomp_context* ctx) {
    return aero_look_at_matrix(vector_arguments(ctx), aero_guest_load_vector(rdram, ctx->r29, 0x10),
                               aero_guest_load_vector(rdram, ctx->r29, 0x1C));
}

void aero_matrix_look_at(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = look_at(rdram, ctx);
    aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_look_at_fixed(uint8_t* rdram, recomp_context* ctx) {
    const AeroMatrix out = look_at(rdram, ctx);
    aero_store_fixed_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_perspective_fixed(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x68, MATRIX = 0x28 };
    const gpr out = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr matrix = ADD32(ctx->r29, MATRIX);
    for (int offset = 0x10; offset < 0x1C; offset += 4) {
        MEM_W(offset, ctx->r29) = MEM_W(offset, caller_stack);
    }
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, matrix, ctx->r5, ctx->r6, ctx->r7);
    const AeroMatrix value = aero_guest_load_matrix(rdram, matrix);
    aero_store_fixed_matrix(rdram, out, &value);
    ctx->r29 = caller_stack;
}

void aero_normalize_components(uint8_t* rdram, recomp_context* ctx) {
    const gpr components[] = {ctx->r4, ctx->r5, ctx->r6};
    const AeroVector value = {aero_guest_load_f32(rdram, components[0], 0), aero_guest_load_f32(rdram, components[1], 0),
                              aero_guest_load_f32(rdram, components[2], 0)};
    const float scale = 1.0f / vector_length(value);
    for (int i = 0; i < 3; ++i) {
        aero_guest_store_f32(rdram, components[i], 0, aero_guest_load_f32(rdram, components[i], 0) * scale);
    }
}

static void store_rotation(uint8_t* rdram, const recomp_context* ctx, AeroRotationOrder order, int fixed) {
    const AeroVector angles = vector_arguments(ctx);
    const AeroMatrix out = aero_rotation_matrix(order, angles.x, angles.y, angles.z);
    if (fixed) aero_store_fixed_matrix(rdram, ctx->r4, &out);
    else aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_matrix_rotation_0(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_0, 0); }
void aero_matrix_rotation_1(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_1, 0); }
void aero_matrix_rotation_2(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_2, 0); }
void aero_matrix_rotation_3(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_3, 0); }
void aero_matrix_rotation_4(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_4, 0); }
void aero_matrix_rotation_5(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_5, 0); }
void aero_matrix_rotation_0_fixed(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_0, 1); }
void aero_matrix_rotation_1_fixed(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_1, 1); }
void aero_matrix_rotation_2_fixed(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_2, 1); }
void aero_matrix_rotation_3_fixed(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_3, 1); }
void aero_matrix_rotation_4_fixed(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_4, 1); }
void aero_matrix_rotation_5_fixed(uint8_t* rdram, recomp_context* ctx) { store_rotation(rdram, ctx, AERO_ROTATE_5, 1); }

AeroMatrix aero_node_matrix(const AeroVector* position, const AeroVector* rotation, const AeroVector* scale,
                            uint32_t order) {
    const AeroMatrix identity = aero_identity_matrix();
    const AeroMatrix translated = position != NULL ? aero_translation_matrix(position->x, position->y, position->z)
                                                   : identity;
    AeroMatrix rotated = identity;
    if (rotation != NULL && order < AERO_ROTATE_ORDERS) {
        rotated = aero_rotation_matrix((AeroRotationOrder)order, rotation->x, rotation->y, rotation->z);
    } else if (rotation != NULL) {
        memset(&rotated, 0, sizeof(rotated));
    }
    const AeroMatrix sized = scale != NULL ? aero_scale_matrix(scale->x, scale->y, scale->z) : identity;
    const AeroMatrix local = aero_multiply_matrix(&sized, &rotated);
    return aero_multiply_matrix(&local, &translated);
}

void aero_compose_node_matrix(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t order = (uint32_t)MEM_W(0x10, ctx->r29);
    const gpr sources[] = {ctx->r5, ctx->r6, ctx->r7};
    AeroVector vectors[3];
    const AeroVector* present[3];
    for (int i = 0; i < 3; ++i) {
        present[i] = sources[i] != 0 ? &vectors[i] : NULL;
        vectors[i] = (AeroVector){0};
        if (sources[i] == 0 || (i == 1 && order >= AERO_ROTATE_ORDERS)) continue;
        vectors[i] = aero_guest_load_vector(rdram, sources[i], 0);
    }
    const AeroMatrix out = aero_node_matrix(present[0], present[1], present[2], order);
    aero_guest_store_matrix(rdram, ctx->r4, &out);
}

void aero_copy_matrix(uint8_t* rdram, recomp_context* ctx) {
    for (int offset = 0; offset < 0x40; offset += 4) MEM_W(offset, ctx->r5) = MEM_W(offset, ctx->r4);
}

void aero_midpoint_direction(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector first = vector_arguments(ctx);
    const AeroVector second = aero_guest_load_vector(rdram, ctx->r29, 0x10);
    AeroVector middle = {(float)((double)(first.x + second.x) * 0.5), (float)((double)(first.y + second.y) * 0.5),
                         (float)((double)(first.z + second.z) * 0.5)};
    const float inverse = 1.0f / vector_length(middle);
    middle.x = middle.x * inverse * inverse * inverse;
    aero_guest_store_vector(rdram, ctx->r4, 0, middle);
    ctx->r2 = ctx->r4;
}

void aero_normalize_vector(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector value = aero_guest_load_vector(rdram, ctx->r4, 0);
    const float length = vector_length(value);
    if (length != 0.0f) aero_guest_store_vector(rdram, ctx->r4, 0, scaled(value, 1.0f / length));
    ctx->f0.fl = length;
}

void aero_plane_distance(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector normal = aero_guest_load_vector(rdram, ctx->r4, 0);
    const AeroVector point = aero_guest_load_vector(rdram, ctx->r5, 0);
    ctx->f0.fl = aero_guest_load_f32(rdram, ctx->r4, 0xC) + normal.x * point.x + normal.y * point.y +
                 normal.z * point.z;
}

void aero_point_distance(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector from = aero_guest_load_vector(rdram, ctx->r4, 0);
    const AeroVector to = aero_guest_load_vector(rdram, ctx->r5, 0);
    ctx->f0.fl = vector_length((AeroVector){to.x - from.x, to.y - from.y, to.z - from.z});
}

void aero_swap_words(uint8_t* rdram, recomp_context* ctx) {
    const gpr first = ADD32(ctx->r4, (uint32_t)ctx->r5 * 4);
    const gpr second = ADD32(ctx->r4, (uint32_t)ctx->r6 * 4);
    const int32_t held = MEM_W(0, first);
    MEM_W(0, first) = MEM_W(0, second);
    MEM_W(0, second) = held;
}

void aero_coss(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = (uint16_t)(ctx->r4 + 0x4000);
    aero_sins(rdram, ctx);
}
