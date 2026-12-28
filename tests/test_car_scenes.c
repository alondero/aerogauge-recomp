#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aero_region.h"
#include "differential.h"

#ifdef TEST_JP_ROM
int aero_japan = 1;
#else
int aero_japan = 0;
#endif

enum {
    RAM_BYTES = 0x800000, RAM_WORDS = RAM_BYTES / 4, MAX_TOUCHED = 1 << 16,
    STACK_LOW = 0x3E0000, STACK_TOP = 0x3F0000, STACK_END = STACK_TOP + 0x100,
    ROM_START = 0x1000, ROM_SIZE = 0xF0000, CODE_START = 0x400,

    CAR = 0x500000, SETTINGS = 0x501000,
    PATH = 0x510000, TRIANGLES = 0x520000, SECTION_LISTS = 0x530000, SECTION = 0x540000,
    VECTOR_A = 0x560000, VECTOR_B = 0x560010,
    RESULTS = 0x560030,

    TRIANGLE_SIZE = 18, PLANE_SIZE = 16,
};

typedef struct { float x, y, z; } Vector;
typedef struct { uint32_t word, old; } Touch;

static uint32_t ram[RAM_WORDS], touched_in[RAM_WORDS], rom_value[RAM_WORDS], written_in[RAM_WORDS];
static uint8_t* const bytes = (uint8_t*)ram;
static Touch touches[MAX_TOUCHED], rom_touches[MAX_TOUCHED];
static unsigned touch_count, run_number, comparison;
static unsigned long failures;
static uint64_t random_state = 7;

uint32_t differential_blocks[RAM_WORDS], differential_generation = 1;

static void stop(const char* problem, uint32_t value) {
    fprintf(stderr, "%s %08X\n", problem, value);
    exit(1);
}

int aero_sim_steps_per_frame(void) { return 1; }
int32_t aero_audio_restore_frame_event(uint8_t* memory, gpr event, int16_t frame_event, gpr frame_time, int32_t delta) {
    (void)memory, (void)event, (void)frame_event, (void)frame_time;
    return delta;
}

uint8_t* differential_memory(uint8_t* memory, gpr address, unsigned size) {
    const uint32_t offset = (uint32_t)address & (RAM_BYTES - 1);
    if ((uint32_t)address >> 23 != 0x100 || offset % size != 0) stop("bad address", (uint32_t)address);
    if (touched_in[offset / 4] != run_number) {
        if (touch_count == MAX_TOUCHED) stop("too many words touched at", (uint32_t)address);
        touched_in[offset / 4] = run_number;
        touches[touch_count++] = (Touch){offset / 4, ram[offset / 4]};
    }
    return memory + (size == 4 ? offset : offset ^ (4 - size));
}

int aero_turbo_boost_start(uint8_t* memory, gpr car) {
    enum { CAR_CONTROLS = 0x40, RETAIL_CONTROL_BIT = 0x1000 };
    uint16_t* controls = (uint16_t*)differential_memory(memory, ADD32(car, CAR_CONTROLS), 2);
    *controls |= RETAIL_CONTROL_BIT;
    return 1;
}

void __sanitizer_cov_trace_pc(void) {}
void __sanitizer_cov_trace_switch(uint64_t value, uint64_t* cases) { (void)value; (void)cases; }
#define TRACE(name, type) void __sanitizer_cov_trace_##name(type a, type b) { (void)a; (void)b; }
TRACE(cmp1, uint8_t) TRACE(cmp2, uint16_t) TRACE(cmp4, uint32_t) TRACE(cmp8, uint64_t)
TRACE(const_cmp1, uint8_t) TRACE(const_cmp2, uint16_t) TRACE(const_cmp4, uint32_t) TRACE(const_cmp8, uint64_t)
TRACE(cmpf, float) TRACE(cmpd, double)

static const DifferentialFunction* find_function(uint32_t address) {
    for (unsigned i = 0; i < k_function_count; ++i) {
        if (k_functions[i].address == address) return &k_functions[i];
    }
    stop("no function at", address);
    return NULL;
}

void differential_call(uint8_t* memory, recomp_context* ctx, unsigned index) { k_functions[index].rom(memory, ctx); }
recomp_func_t* get_function(int32_t address) { return find_function((uint32_t)address)->call; }
void switch_error(const char* function, uint32_t address, uint32_t table) { (void)table; stop(function, address); }
void do_break(uint32_t address) { stop("break at", address); }
void pause_self(uint8_t* memory) { (void)memory; stop("pause", 0); }
void cop0_status_write(recomp_context* ctx, gpr value) { (void)ctx; (void)value; }
gpr cop0_status_read(recomp_context* ctx) { (void)ctx; return 0; }
void recomp_syscall_handler(uint8_t* memory, recomp_context* ctx, int32_t address) {
    (void)memory; (void)ctx;
    stop("system call at", (uint32_t)address);
}

static uint32_t next_random(void) {
    uint64_t value = random_state += 0x9E3779B97F4A7C15ull;
    value = (value ^ value >> 30) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ value >> 27) * 0x94D049BB133111EBull;
    return (uint32_t)((value ^ value >> 31) >> 32);
}
static int one_in(unsigned n) { return next_random() % n == 0; }
static float between(float low, float high) { return low + (high - low) * ((float)next_random() / 4294967296.0f); }
static Vector random_vector(float limit) {
    return (Vector){between(-limit, limit), between(-limit, limit), between(-limit, limit)};
}

static uint32_t guest(uint32_t offset) { return 0x80000000u + offset; }
static uint32_t offset_of(uint32_t us, uint32_t jp) { return AERO_ADDR(us, jp) & (RAM_BYTES - 1); }
static void put_word(uint32_t offset, uint32_t value) { ram[offset / 4] = value; }
static void put_byte(uint32_t offset, uint32_t value) { bytes[offset ^ 3] = (uint8_t)value; }
static void put_half(uint32_t offset, int32_t value) {
    const uint16_t half = (uint16_t)value;
    memcpy(bytes + (offset ^ 2), &half, sizeof(half));
}
static uint32_t get_half(uint32_t offset) {
    uint16_t half;
    memcpy(&half, bytes + (offset ^ 2), sizeof(half));
    return half;
}
static uint32_t float_bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}
static void put_float(uint32_t offset, float value) { put_word(offset, float_bits(value)); }
static float get_float(uint32_t offset) {
    float value;
    memcpy(&value, &ram[offset / 4], sizeof(value));
    return value;
}
static void put_vector(uint32_t offset, Vector value) {
    put_float(offset, value.x);
    put_float(offset + 4, value.y);
    put_float(offset + 8, value.z);
}

static float dot(Vector a, Vector b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vector along(Vector start, Vector direction, float distance) {
    return (Vector){start.x + direction.x * distance, start.y + direction.y * distance, start.z + direction.z * distance};
}
static Vector unit(Vector value) {
    const float length = sqrtf(dot(value, value)) + 1e-6f;
    return (Vector){value.x / length, value.y / length, value.z / length};
}
static Vector cross(Vector a, Vector b) {
    return (Vector){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static void put_plane(uint32_t offset, Vector normal, float distance) {
    put_vector(offset, normal);
    put_float(offset + 12, distance);
}

static uint32_t comparable(uint32_t value) { return (value & 0x7FFFFFFFu) > 0x7F800000u ? 0x7FC00000u : value; }
static int on_stack(uint32_t word) { return word * 4 >= STACK_LOW && word * 4 < STACK_END; }

static void execute(recomp_func_t* body, const uint32_t* arguments, recomp_context* ctx) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->f_odd = &ctx->f0.u32h;
    ctx->r4 = (gpr)(int32_t)arguments[0];
    ctx->r5 = (gpr)(int32_t)arguments[1];
    ctx->r6 = (gpr)(int32_t)arguments[2];
    ctx->r7 = (gpr)(int32_t)arguments[3];
    ctx->r29 = (gpr)(int32_t)guest(STACK_TOP);
    touch_count = 0;
    ++run_number;
    body(bytes, ctx);
}

static void restore(void) {
    for (unsigned i = 0; i < touch_count; ++i) ram[touches[i].word] = touches[i].old;
}

static void compare(uint32_t us, uint32_t jp, const uint32_t* arguments, int returns_value) {
    const DifferentialFunction* function = find_function(AERO_ADDR(us, jp));
    if (function->native == NULL) stop("not recovered:", function->address);
    recomp_context rom, native;
    execute(function->rom, arguments, &rom);
    ++comparison;
    const unsigned rom_touch_count = touch_count;
    memcpy(rom_touches, touches, touch_count * sizeof(touches[0]));
    for (unsigned i = 0; i < touch_count; ++i) {
        rom_value[touches[i].word] = ram[touches[i].word];
        written_in[touches[i].word] = comparison;
    }
    restore();
    execute(function->native, arguments, &native);
    int same = !returns_value || (uint32_t)rom.r2 == (uint32_t)native.r2;
    if (!same) fprintf(stderr, "%s returned %08X, ROM %08X\n", function->name, (uint32_t)native.r2, (uint32_t)rom.r2);
    for (unsigned i = 0; i < touch_count + rom_touch_count; ++i) {
        const Touch* touch = i < touch_count ? &touches[i] : &rom_touches[i - touch_count];
        if (on_stack(touch->word)) continue;
        const uint32_t expected = written_in[touch->word] == comparison ? rom_value[touch->word] : touch->old;
        if (comparable(expected) == comparable(ram[touch->word])) continue;
        if (same) fprintf(stderr, "%s at %08X: ROM %08X native %08X\n", function->name, guest(touch->word * 4), expected,
                          ram[touch->word]);
        same = 0;
    }
    restore();
    if (!same && ++failures == 10) stop("too many mismatches, last at", function->address);
}

static void make_car(void) {
    for (uint32_t field = 0; field < 0x2A0; field += 4) put_float(CAR + field, between(-3, 3));
    uint32_t flags = next_random();
    if (one_in(2)) flags &= ~0x1C000000u;
    if (one_in(2)) flags &= ~0x03800000u;
    put_word(CAR, one_in(8) ? 0x00200000 : 0);
    put_word(CAR + 0x20, guest(SETTINGS));
    put_float(SETTINGS, between(5, 60));
    put_float(SETTINGS + 0x2C, between(0, 1));
    put_word(CAR + 0x34, flags);
    put_word(CAR + 0x54, next_random());
    if (one_in(2)) put_byte(CAR + 0x59, 0);
    if (one_in(2)) put_byte(CAR + 0x5A, 0);
    put_float(CAR + 0x30, between(0, 200));
    put_float(CAR + 0x5C, between(-20, 20));
    put_float(CAR + 0x60, between(-20, 20));
    put_float(CAR + 0x78, between(-10, 60));
    put_float(CAR + 0x80, one_in(4) ? between(-200, 200) : between(-60, 60));
    put_float(CAR + 0x84, between(-90, 90));
    put_float(CAR + 0x88, (float)(next_random() % 4) * 0.5f - 0.5f);
    put_float(CAR + 0x8C, between(-90, 90));
    put_float(CAR + 0x90, between(-50, 50));
    put_float(CAR + 0x9C, one_in(2) ? between(-40, 20) : between(3, 5));
    put_float(CAR + 0x1CC, between(0.95f, 1));
    put_float(CAR + 0x228, between(0, 12));
    put_word(offset_of(0x8013FC88u, 0x8013CD08u), next_random());
    put_byte(offset_of(0x8013FF9Bu, 0x8013D01Bu), next_random() % 6);
    put_vector(VECTOR_A, random_vector(400));
    put_vector(VECTOR_B, random_vector(400));
}

static void put_triangle(uint32_t index, const Vector* corners, Vector normal) {
    const uint32_t triangle = TRIANGLES + index * TRIANGLE_SIZE;
    const uint32_t plane = offset_of(0x8010CAD0u, 0x80109BC0u) + index * PLANE_SIZE;
    for (uint32_t i = 0; i < 3; ++i) {
        put_half(triangle + i * 6, (int32_t)corners[i].x);
        put_half(triangle + i * 6 + 2, (int32_t)corners[i].y);
        put_half(triangle + i * 6 + 4, (int32_t)corners[i].z);
    }
    const Vector first = {truncf(corners[0].x), truncf(corners[0].y), truncf(corners[0].z)};
    put_plane(plane, normal, -dot(normal, first) / 10);
}

static void put_wall_ahead(uint32_t index, Vector center, Vector velocity, float radius) {
    const float size = 10 * (one_in(3) ? between(0.5f, 5) : between(5, 60));
    const Vector toward = random_vector(60);
    const Vector normal = unit((Vector){toward.x - velocity.x, toward.y - velocity.y, toward.z - velocity.z});
    const Vector across = unit((Vector){normal.y, -normal.x, 0});
    const Vector upward = cross(normal, across);
    const float ahead = between(0.2f, 1.2f) / 3, turn = between(0, 6.28f), first = between(0, 6.28f);
    const float shift = between(-1.2f, 1.2f) * size, winding = one_in(16) ? -1.0f : 1.0f;
    Vector middle = {center.x * 10, center.y * 10, center.z * 10};
    middle = along(along(middle, velocity, ahead), normal, -radius * 10 * between(0.2f, 1.1f));
    middle = along(along(middle, across, shift * cosf(turn)), upward, shift * sinf(turn));
    Vector corners[3];
    for (int i = 0; i < 3; ++i) {
        const float angle = first + winding * (float)i * 2.0944f + between(-0.4f, 0.4f);
        corners[i] = along(along(middle, across, size * cosf(angle)), upward, size * sinf(angle));
    }
    put_triangle(index, corners, normal);
}

static void make_walls(void) {
    const uint32_t list = next_random() % 8, count = 1 + next_random() % 6, first = next_random() % 5;
    float radius = between(0.5f, 3);
    const Vector center = {between(-500, 500), between(-50, 50), between(-500, 500)};
    const Vector velocity = one_in(50) ? (Vector){0, 0, 0} : random_vector(90);
    put_word(offset_of(0x8013FF68u, 0x8013CFE8u), guest(PATH));
    put_word(PATH + 8, guest(TRIANGLES));
    put_word(PATH + 12, guest(SECTION_LISTS));
    put_half(CAR + 0x42, (int32_t)list);
    put_half(SECTION_LISTS + list * 4, (int32_t)count);
    put_half(SECTION_LISTS + list * 4 + 2, (int32_t)first);
    put_vector(CAR + 0x268, center);
    put_vector(CAR + 0xA4, velocity);
    for (uint32_t i = 0; i < count; ++i) put_wall_ahead(first + i, center, velocity, radius);
    if (one_in(4)) {
        const float top = -truncf(radius * 10.1f);
        const Vector corners[] = {{-900, top, -900}, {0, top, 900}, {900, top, -900}};
        radius = -top / 10.1f;
        put_half(SECTION_LISTS + list * 4, 1);
        put_vector(CAR + 0x268, (Vector){0, 0, 0});
        put_vector(CAR + 0xA4, (Vector){0, -(float)(next_random() % 64) * 0.375f, 0});
        put_triangle(first, corners, (Vector){0, 1, 0});
    }
    put_float(CAR + 0x274, radius);
}

static void describe_step(uint32_t* arguments) {
    const uint32_t list = SECTION_LISTS + get_half(CAR + 0x42) * 4;
    for (uint32_t i = 0; i < 12; i += 4) {
        put_float(VECTOR_A + i, get_float(CAR + 0x268 + i) * 10);
        put_float(VECTOR_B + i, get_float(CAR + 0xA4 + i) / 3);
    }
    arguments[0] = get_half(list + 2);
    arguments[3] = float_bits(get_float(CAR + 0x274) * 10);
}

static void make_section(void) {
    static const uint32_t k_planes[] = {0x04, 0x38, 0x48, 0x58, 0x68, 0x78};
    const Vector center = random_vector(300);
    put_word(CAR + 0x48, guest(SECTION));
    put_byte(SECTION, next_random() % 10);
    put_vector(CAR + 0x268, center);
    put_float(CAR + 0x274, between(1, 8));
    put_vector(CAR + 0xA4, random_vector(60));
    for (unsigned i = 0; i < sizeof(k_planes) / sizeof(k_planes[0]); ++i) {
        const Vector normal = unit(random_vector(1));
        put_plane(SECTION + k_planes[i], normal, between(-2, 10) - dot(normal, center));
    }
}

static void make_lights(void) {
    const uint32_t lights = AERO_ADDR(0x8008FA30u, 0x8008D990u);
    put_word(offset_of(0x8019EE60u, 0x8019BE60u), lights + next_random() % 6 * 9);
    put_half(CAR + 0x42, (int32_t)(next_random() % 0x110));
    put_word(offset_of(0x8013FC88u, 0x8013CD08u), next_random());
}

static void make_target(void) {
    for (uint32_t i = 0; i < 12; i += 4) {
        put_float(VECTOR_A + i, one_in(3) ? get_float(CAR + 0x98 + i) * 10 : between(-3000, 3000));
    }
    put_word(STACK_TOP + 0x10, guest(RESULTS));
}

static void compare_scene(void) {
    const uint32_t car[] = {guest(CAR), guest(VECTOR_A), guest(VECTOR_B), 0};
    uint32_t step[] = {0, guest(VECTOR_A), guest(VECTOR_B), 0};
    make_car();
    compare(0x8005BDA0u, 0x8005C2B8u, car, 0);
    compare(0x8005C1A0u, 0x8005C6DCu, car, 0);
    make_walls();
    compare(0x8005EAF0u, 0x8005F300u, car, 1);
    describe_step(step);
    compare(0x8005F014u, 0x8005F894u, step, 1);
    make_section();
    compare(0x8005FAE0u, 0x80060348u, car, 1);
    make_lights();
    compare(0x8005D260u, 0x8005D924u, car, 0);
    compare(0x8005DE48u, 0x8005E56Cu, car, 0);
    compare(0x8005E380u, 0x8005EA9Cu, car, 0);
    const uint32_t lit[] = {guest(CAR), float_bits(between(0, 1.2f)), 0, 0};
    compare(0x8005D960u, 0x8005E07Cu, lit, 0);
    make_target();
    const uint32_t bearing[] = {guest(CAR), guest(VECTOR_A), guest(RESULTS + 0x10), guest(RESULTS + 0x20)};
    compare(0x8005C4C0u, 0x8005CA30u, bearing, 0);
}

static void load_rom(const char* path) {
    static uint8_t contents[ROM_SIZE];
    FILE* file = fopen(path, "rb");
    if (file == NULL || fseek(file, ROM_START, SEEK_SET) != 0 || fread(contents, 1, ROM_SIZE, file) != ROM_SIZE) {
        fprintf(stderr, "Cannot read %s\n", path);
        exit(1);
    }
    fclose(file);
    for (uint32_t i = 0; i < ROM_SIZE; ++i) put_byte(CODE_START + i, contents[i]);
}

static unsigned report_coverage(uint32_t us, uint32_t jp, unsigned unreached_allowed) {
    const DifferentialFunction* function = find_function(AERO_ADDR(us, jp));
    unsigned missed = 0;
    for (unsigned i = 0; i < function->block_count; ++i) {
        missed += differential_blocks[(function->blocks[i] & (RAM_BYTES - 1)) / 4] == 0;
    }
    printf("%s: %u of %u blocks reached\n", function->name, function->block_count - missed, function->block_count);
    return missed > unreached_allowed;
}

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    load_rom(argv[1]);
    const unsigned long scenes = argc > 2 ? strtoul(argv[2], NULL, 0) : 20000;
    for (unsigned long i = 0; i < scenes; ++i) compare_scene();
    printf("%lu scenes, %lu mismatches\n", scenes, failures);
    unsigned gaps = 0;
    gaps += report_coverage(0x8005BDA0u, 0x8005C2B8u, 0);
    gaps += report_coverage(0x8005EAF0u, 0x8005F300u, 0);
    gaps += report_coverage(0x8005F014u, 0x8005F894u, 0);
    gaps += report_coverage(0x8005FAE0u, 0x80060348u, 1);
    gaps += report_coverage(0x8005C4C0u, 0x8005CA30u, 0);
    return failures != 0 || gaps != 0;
}
