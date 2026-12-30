#ifndef AERO_GUEST_MATH_H
#define AERO_GUEST_MATH_H

#include <math.h>

#include "aero_guest_sdk.h"

#define AERO_PI 3.141592653589793
#define AERO_RADIANS_PER_DEGREE 0.017453292f

enum {
    VECTOR_X = 0x00,
    VECTOR_Y = 0x04,
    VECTOR_Z = 0x08,
    VECTOR_SIZE = 0x0C,

    COLOR_RED = 0,
    COLOR_GREEN = 1,
    COLOR_BLUE = 2,
    COLOR_ALPHA = 3,
    COLOR_SIZE = 4,

    PLANE_DISTANCE = 0x0C,
    PLANE_SIZE = 0x10,

    MATRIX_ROW_SIZE = 0x10,
    MATRIX_TRANSLATION = 0x30,
    MATRIX_SIZE = 0x40,
    FIXED_MATRIX_FRACTIONS = 0x20,
};

#define MATRIX_ELEMENT(row, column) ((row) * MATRIX_ROW_SIZE + (column) * 4)

typedef struct { float x, y, z; } AeroVector;
typedef struct { float m[4][4]; } AeroMatrix;

typedef enum {
    AERO_ROTATE_0, AERO_ROTATE_1, AERO_ROTATE_2, AERO_ROTATE_3, AERO_ROTATE_4, AERO_ROTATE_5,
    AERO_ROTATE_ORDERS,
} AeroRotationOrder;

static inline float aero_word_to_float(gpr word) {
    const uint32_t bits = (uint32_t)word;
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline gpr aero_float_to_word(float value) {
    int32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return (gpr)bits;
}

static inline float aero_u32_to_float(uint32_t value) {
    const float converted = (float)(int32_t)value;
    return (int32_t)value < 0 ? converted + 4294967296.0f : converted;
}

static inline int32_t aero_double_to_integer(double value) {
    return aero_japan ? (int32_t)(int64_t)value : (int32_t)value;
}

static inline int32_t aero_float_to_integer(float value) {
    return aero_japan ? (int32_t)(int64_t)value : (int32_t)value;
}

static inline uint32_t aero_float_to_u32(float value) {
    const int32_t truncated = (int32_t)(int64_t)value;
    return truncated < 0 ? UINT32_MAX : (uint32_t)truncated;
}

static inline uint32_t aero_double_to_u32(double value) {
    const int32_t truncated = (int32_t)(int64_t)value;
    return truncated < 0 ? UINT32_MAX : (uint32_t)truncated;
}

static inline void aero_guest_store_f64(uint8_t* rdram, gpr base, int32_t offset, double value) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    MEM_W(offset, base) = (int32_t)(bits >> 32);
    MEM_W(offset + U64_LOW, base) = (int32_t)bits;
}

static inline AeroVector aero_guest_load_vector(uint8_t* rdram, gpr base, int32_t offset) {
    return (AeroVector){aero_guest_load_f32(rdram, base, offset), aero_guest_load_f32(rdram, base, offset + VECTOR_Y),
                        aero_guest_load_f32(rdram, base, offset + VECTOR_Z)};
}

static inline void aero_guest_store_vector(uint8_t* rdram, gpr base, int32_t offset, AeroVector value) {
    aero_guest_store_f32(rdram, base, offset, value.x);
    aero_guest_store_f32(rdram, base, offset + VECTOR_Y, value.y);
    aero_guest_store_f32(rdram, base, offset + VECTOR_Z, value.z);
}

#define aero_load_vector(rdram, pointer) aero_guest_load_vector(rdram, pointer, VECTOR_X)
#define aero_store_vector(rdram, pointer, ...) aero_guest_store_vector(rdram, pointer, VECTOR_X, __VA_ARGS__)

static inline AeroMatrix aero_guest_load_matrix(uint8_t* rdram, gpr base) {
    AeroMatrix value;
    for (int i = 0; i < 16; ++i) value.m[i / 4][i % 4] = ELEMENT_F32(base, i);
    return value;
}

static inline void aero_guest_store_matrix(uint8_t* rdram, gpr base, const AeroMatrix* value) {
    for (int i = 0; i < 16; ++i) STORE_ELEMENT_F32(base, i, value->m[i / 4][i % 4]);
}

#define GLOBAL_F64(name)              aero_guest_load_f64(rdram, name, 0)
#define STORE_GLOBAL_F64(name, value) aero_guest_store_f64(rdram, name, 0, value)

float aero_sine(float radians);
float aero_cosine(float radians);
float aero_arctangent(float ratio);
float aero_direction_angle(float y, float x);
int16_t aero_table_sine(uint32_t angle);
uint32_t aero_random(uint8_t* rdram);

AeroMatrix aero_identity_matrix(void);
AeroMatrix aero_scale_matrix(float x, float y, float z);
AeroMatrix aero_translation_matrix(float x, float y, float z);
AeroMatrix aero_rotation_matrix(AeroRotationOrder order, float x, float y, float z);
AeroMatrix aero_look_at_matrix(AeroVector eye, AeroVector target, AeroVector guide);
AeroMatrix aero_multiply_matrix(const AeroMatrix* first, const AeroMatrix* second);
AeroMatrix aero_node_matrix(const AeroVector* position, const AeroVector* rotation, const AeroVector* scale,
                            uint32_t order);
void aero_store_fixed_matrix(uint8_t* rdram, gpr base, const AeroMatrix* value);

#endif
