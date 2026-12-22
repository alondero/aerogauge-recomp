#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aero_port_seams.h"
#include "aero_region.h"
#include "recomp.h"

#ifdef TEST_JP_ROM
int aero_japan = 1;
#else
int aero_japan = 0;
#endif

#define RAM_SIZE 0x250000u
#define GUEST(us, jp) ((gpr)(int32_t)AERO_ADDR(us, jp))
#define FIXED(address) ((gpr)(int32_t)(address))
#define STACK_TOP 0x80240000u
#define STACK_LOW 0x8023F000u
#define DISPLAY_LIST 0x80230000u
#define OBJECTS 0x80220000u
#define CALLBACK_ONE 0x80210000u
#define CALLBACK_TWO 0x80210010u
#define MAX_CALLS 1024
#define MAX_SEAMS 8

enum {
    CURSOR = 1, HOLDER = 2, SPLIT = 4, FORMAT = 8, SQRT = 16, VECTOR = 32, TEXT = 64,
    TRACK = 128,
};

typedef struct {
    uint32_t us, jp;
    unsigned args, stack_args, flags;
} Callee;

static const Callee k_callees[] = {
    {0x80015F2C, 0x800168A0, 0, 0, 0}, {0x8000CCF0, 0x8000D400, 0, 0, 0},
    {0x80015D70, 0x800166E4, 0, 0, 0}, {0x80015FD0, 0x80016940, 0, 0, 0},
    {0x8001E4A4, 0x8001ED1C, 0, 0, 0},

    {0x8001EC78, 0x8001F524, 3, 0, HOLDER}, {0x800222C0, 0x80022CE0, 1, 0, HOLDER},
    {0x8001F2E8, 0x8001FB88, 2, 0, HOLDER}, {0x80022788, 0x800231DC, 2, 0, HOLDER},
    {0x800227E4, 0x80023238, 2, 0, HOLDER}, {0x80021674, 0x80022064, 1, 0, HOLDER},
    {0x80022B40, 0x800235FC, 1, 0, HOLDER}, {0x80022C30, 0x80023700, 1, 0, HOLDER},
    {CALLBACK_ONE, CALLBACK_ONE, 1, 0, HOLDER}, {CALLBACK_TWO, CALLBACK_TWO, 2, 0, HOLDER},

    {0x8001C268, 0x8001CA04, 0, 0, 0}, {0x80009460, 0x800099E0, 1, 0, 0},
    {0x80020EFC, 0x800218E8, 4, 3, CURSOR}, {0x8001C29C, 0x8001CA38, 3, 0, CURSOR},
    {0x8001C758, 0x8001CF10, 3, 0, CURSOR}, {0x80019D0C, 0x8001A750, 4, 1, CURSOR},
    {0x8001F75C, 0x80020014, 4, 0, 0}, {0x8001F6B4, 0x8001FF64, 2, 0, 0},
    {0x8001F6C8, 0x8001FF78, 2, 0, 0}, {0x8001F790, 0x80020048, 3, 0, CURSOR | TEXT},
    {0x80016238, 0x80016BCC, 4, 0, SPLIT}, {0x8006BA04, 0x8006D324, 4, 1, FORMAT},

    {0x80009438, 0x800099B4, 1, 0, 0}, {0x800093E8, 0x8000995C, 1, 0, 0},
    {0x80009410, 0x80009988, 1, 0, 0}, {0x8005C9E4, 0x8005CF60, 4, 1, 0},
    {0x8005CD40, 0x8005D36C, 1, 0, 0}, {0x8005CED4, 0x8005D520, 1, 0, 0},
    {0x8005D04C, 0x8005D6A8, 1, 0, 0}, {0x8005D14C, 0x8005D7BC, 1, 0, 0},
    {0x80010628, 0x80010B8C, 2, 0, 0},

    {0x8001D598, 0x8001DDB0, 2, 0, TRACK},

    {0x80058CDC, 0x80058F38, 1, 0, 0}, {0x800254F0, 0x80026130, 3, 0, 0},
    {0x80059250, 0x800594F8, 1, 0, 0}, {0x80059CA0, 0x80059FDC, 1, 0, 0},
    {0x8005A980, 0x8005AD34, 1, 0, 0}, {0x8005ABE4, 0x8005AFCC, 1, 0, 0},
    {0x8005A92C, 0x8005ACDC, 1, 0, 0}, {0x8005FAE0, 0x80060348, 1, 0, 0},
    {0x8005EAF0, 0x8005F300, 1, 0, 0}, {0x80060790, 0x8006112C, 1, 0, 0},
    {0x80025320, 0x80025F60, 3, 0, 0}, {0x8005A878, 0x8005AC1C, 1, 0, 0},
    {0x8005A6FC, 0x8005AAA0, 1, 0, 0}, {0x8005E820, 0x8005F020, 1, 0, 0},
    {0x80059878, 0x80059B64, 1, 0, 0}, {0x80009620, 0x80009BC0, 4, 0, VECTOR},
    {0x8005D260, 0x8005D924, 1, 0, 0}, {0x8005A034, 0x8005A38C, 1, 0, 0},
    {0x80059DB0, 0x8005A0F0, 1, 0, 0}, {0x8005A2D4, 0x8005A660, 1, 0, 0},
    {0x800118B4, 0x80011E98, 1, 0, 0}, {0x8006ADF0, 0x8006B880, 0, 0, SQRT},
};

typedef struct {
    uint32_t address;
    uint64_t sp, args[4], values[7], digest;
} Call;

typedef enum {
    SEAM_HAPTICS_FRAME, SEAM_WARP, SEAM_SAVESTATE, SEAM_TURBO, SEAM_HAPTICS_RACE,
    SEAM_CHEAT_DAMAGE, SEAM_CHEAT_STANDINGS, SEAM_AUDIO, SEAM_HUD_BEGIN, SEAM_HUD_END,
    SEAM_MESSAGE_BEGIN, SEAM_MESSAGE_END,
} SeamId;

typedef struct {
    SeamId id;
    unsigned call;
    gpr value;
} Seam;

typedef struct {
    gpr address;
    unsigned size;
} Window;

typedef struct {
    gpr address;
    unsigned size;
    uint32_t (*value)(void);
} Mutation;

typedef struct {
    const char* name;
    recomp_func_t* rom;
    recomp_func_t* native;
    void (*prepare)(recomp_context*);
    void (*check_seams)(void);
    unsigned iterations;
    int returns_value;
} Case;

static uint8_t *base_ram, *rom_ram, *native_ram, *rdram;
static Call rom_calls[MAX_CALLS], native_calls[MAX_CALLS];
static Call* calls;
static unsigned call_count, rom_call_count;
static Seam seams[MAX_SEAMS];
static unsigned seam_count;
static Window windows[8];
static unsigned window_count;
static Mutation mutations[24];
static unsigned mutation_count;
static uint64_t fixture_state, stub_state;
static uint32_t pending_callee;
static const char* case_name;
static unsigned case_iteration;
static uint64_t callee_hits[sizeof(k_callees) / sizeof(k_callees[0])];

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s fixture %u call %u: %s\n", case_name, case_iteration, call_count, #condition); \
    abort(); } } while (0)

static uint32_t next_random(uint64_t* state) {
    uint64_t value = *state += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((value ^ (value >> 31)) >> 32);
}
static uint32_t rnd(void) { return next_random(&fixture_state); }
static uint32_t below(uint32_t limit) { return rnd() % limit; }
static uint32_t pick(const uint32_t* values, unsigned count) { return values[below(count)]; }
#define PICK(...) pick((const uint32_t[]){__VA_ARGS__}, \
                       sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t float_bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}
static uint32_t random_float(void) {
    return float_bits(((int32_t)below(400001) - 200000) / (float)PICK(1000, 4000, 100000));
}
static uint32_t random_word(void) { return rnd(); }

static void watch(gpr address, unsigned size) {
    assert(window_count < sizeof(windows) / sizeof(windows[0]));
    windows[window_count++] = (Window){address, size};
}
static void mutate(gpr address, unsigned size, uint32_t (*value)(void)) {
    assert(mutation_count < sizeof(mutations) / sizeof(mutations[0]));
    mutations[mutation_count++] = (Mutation){address, size, value};
}
static void put(gpr address, unsigned size, uint32_t value) {
    if (size == 1) MEM_B(0, address) = (int8_t)value;
    else if (size == 2) MEM_H(0, address) = (int16_t)value;
    else MEM_W(0, address) = (int32_t)value;
}
static void randomize(gpr address, unsigned size, uint32_t (*value)(void)) {
    for (unsigned offset = 0; offset < size; offset += 4) MEM_W(offset, address) = (int32_t)value();
}

static int canonical_nans;

static uint32_t comparable(uint32_t word) {
    return canonical_nans && (word & 0x7FFFFFFFu) > 0x7F800000u ? 0x7FC00000u : word;
}

static uint64_t digest_windows(void) {
    uint64_t hash = 14695981039346656037ull;
    for (unsigned i = 0; i < window_count; ++i) {
        for (unsigned offset = 0; offset < windows[i].size; offset += 4) {
            hash = (hash ^ comparable((uint32_t)MEM_W(offset, windows[i].address))) * 1099511628211ull;
        }
    }
    return hash;
}

static int on_stack(gpr address) {
    return (uint32_t)address >= STACK_LOW && (uint32_t)address < STACK_TOP + 0x1000;
}

static void append_commands(gpr cursor) {
    for (unsigned count = next_random(&stub_state) % 3; count > 0; --count) {
        const gpr command = MEM_W(0, cursor);
        MEM_W(0, command) = (int32_t)next_random(&stub_state);
        MEM_W(4, command) = (int32_t)next_random(&stub_state);
        MEM_W(0, cursor) = (int32_t)(command + 8);
    }
}

static void clobber_caller_saved(recomp_context* ctx) {
    gpr* const registers[] = {
        &ctx->r1, &ctx->r3, &ctx->r4, &ctx->r5, &ctx->r6, &ctx->r7, &ctx->r8, &ctx->r9,
        &ctx->r10, &ctx->r11, &ctx->r12, &ctx->r13, &ctx->r14, &ctx->r15, &ctx->r24, &ctx->r25,
    };
    for (unsigned i = 0; i < sizeof(registers) / sizeof(registers[0]); ++i) {
        *registers[i] = (gpr)(int32_t)next_random(&stub_state);
    }
    fpr* const floats[] = {&ctx->f2, &ctx->f4, &ctx->f6, &ctx->f8, &ctx->f10,
                           &ctx->f12, &ctx->f14, &ctx->f16, &ctx->f18};
    for (unsigned i = 0; i < sizeof(floats) / sizeof(floats[0]); ++i) {
        floats[i]->u32l = float_bits((float)(next_random(&stub_state) % 1000));
        floats[i]->u32h = next_random(&stub_state);
    }
}

static void recorded_call(uint8_t* memory, recomp_context* ctx) {
    REQUIRE(memory == rdram);
    REQUIRE(call_count < MAX_CALLS);
    const Callee* callee = NULL;
    for (unsigned i = 0; i < sizeof(k_callees) / sizeof(k_callees[0]); ++i) {
        if (pending_callee == AERO_ADDR(k_callees[i].us, k_callees[i].jp)) {
            callee = &k_callees[i];
            ++callee_hits[i];
        }
    }
    if (callee == NULL) {
        fprintf(stderr, "%s: unexpected callee %08X\n", case_name, pending_callee);
        abort();
    }
    Call* call = &calls[call_count];
    memset(call, 0, sizeof(*call));
    call->address = pending_callee;
    call->sp = ctx->r29;
    const gpr args[] = {ctx->r4, ctx->r5, ctx->r6, ctx->r7};
    for (unsigned i = 0; i < callee->args; ++i) {
        const uint32_t word = comparable((uint32_t)args[i]);
        call->args[i] = word == (uint32_t)args[i] ? args[i] : word;
    }
    for (unsigned i = 0; i < callee->stack_args; ++i) {
        call->values[i] = (uint32_t)MEM_W(0x10 + i * 4, ctx->r29);
    }
    if (callee->flags & CURSOR) call->values[3] = (uint32_t)MEM_W(0, args[0]);
    if (callee->flags & SQRT) call->values[3] = comparable(ctx->f12.u32l);
    if (callee->flags & (TEXT | VECTOR)) {
        const gpr pointer = args[callee->flags & TEXT ? 1 : 3];
        if (on_stack(pointer)) {
            for (unsigned i = 0; i < 3; ++i) call->values[4 + i] = comparable((uint32_t)MEM_W(i * 4, pointer));
        }
    }
    if ((callee->flags & FORMAT) && args[1] == GUEST(0x80096C78u, 0x80094558u)) {
        call->values[1] = (uint32_t)MEM_W(0x14, ctx->r29);
    }
    call->digest = digest_windows();
    if (calls == native_calls) {
        REQUIRE(call_count < rom_call_count);
        const Call* expected = &rom_calls[call_count];
        if (memcmp(call, expected, sizeof(*call)) != 0) {
            fprintf(stderr, "%s fixture %u call %u: ROM %08X, native %08X\n", case_name,
                    case_iteration, call_count, expected->address, call->address);
            for (unsigned i = 0; i < 4; ++i) {
                fprintf(stderr, "  a%u %016llX %016llX\n", i, (unsigned long long)expected->args[i],
                        (unsigned long long)call->args[i]);
            }
            for (unsigned i = 0; i < 7; ++i) {
                fprintf(stderr, "  v%u %08X %08X\n", i, (unsigned)expected->values[i],
                        (unsigned)call->values[i]);
            }
            fprintf(stderr, "  sp %d, memory %d\n", expected->sp == call->sp,
                    expected->digest == call->digest);
            for (gpr address = FIXED(0x80000400u); address < FIXED(STACK_LOW); address += 4) {
                const size_t offset = (uint32_t)address - 0x80000000u;
                if (call_count + 1 == rom_call_count && memcmp(rom_ram + offset, native_ram + offset, 4)) {
                    fprintf(stderr, "  %08X\n", (uint32_t)address);
                }
            }
            abort();
        }
    }
    ++call_count;

    if (callee->flags & CURSOR) append_commands(args[0]);
    if (callee->flags & HOLDER) append_commands(GUEST(0x8016C508u, 0x80169508u));
    if (callee->flags & SPLIT) {
        for (unsigned i = 0; i < 3; ++i) MEM_W(0, args[i]) = (int32_t)next_random(&stub_state);
    }
    if (callee->flags & FORMAT) {
        for (unsigned i = 0; i < 3; ++i) MEM_W(i * 4, args[0]) = (int32_t)next_random(&stub_state);
    }
    if (mutation_count != 0) {
        const uint64_t saved_fixture = fixture_state;
        fixture_state = stub_state ^ 0x9E3779B97F4A7C15ull;
        for (unsigned count = below(3); count > 0; --count) {
            const Mutation* mutation = &mutations[below(mutation_count)];
            put(mutation->address, mutation->size, mutation->value());
        }
        fixture_state = saved_fixture;
    }
    const float root = sqrtf(ctx->f12.fl);
    clobber_caller_saved(ctx);
    const uint32_t result = next_random(&stub_state);
    ctx->r2 = (gpr)(int32_t)((result & 0x300) == 0 ? 0 : result);
    ctx->f0.u32l = float_bits(((int32_t)(next_random(&stub_state) % 80) - 24) * 0.25f);
    if (callee->flags & SQRT) ctx->f0.fl = root;
}

recomp_func_t* get_function(int32_t address) {
    pending_callee = (uint32_t)address;
    return recorded_call;
}

void switch_error(const char* function, uint32_t vram, uint32_t table) {
    fprintf(stderr, "Unexpected jump in %s at %08X, table %08X\n", function, vram, table);
    abort();
}

void do_break(uint32_t vram) {
    fprintf(stderr, "Unexpected break at %08X\n", vram);
    abort();
}

static void record_seam(SeamId id, gpr value) {
    REQUIRE(seam_count < MAX_SEAMS && rdram == native_ram);
    seams[seam_count++] = (Seam){id, call_count, value};
}
void aero_haptics_frame(uint8_t* memory) { (void)memory; record_seam(SEAM_HAPTICS_FRAME, 0); }
void aero_warp_tick(uint8_t* memory, recomp_context* ctx) { (void)memory; record_seam(SEAM_WARP, ctx->r29); }
void aero_savestate_tick(uint8_t* memory) { (void)memory; record_seam(SEAM_SAVESTATE, 0); }
void aero_turbo_boost_tick(uint8_t* memory, gpr car) { (void)memory; record_seam(SEAM_TURBO, car); }
void aero_haptics_race_tick(uint8_t* memory, gpr car) { (void)memory; record_seam(SEAM_HAPTICS_RACE, car); }
float aero_cheat_damage(uint8_t* memory, gpr car, float collision) {
    (void)memory;
    record_seam(SEAM_CHEAT_DAMAGE, car);
    REQUIRE(float_bits(collision) == (uint32_t)MEM_W(0x24, car));
    return collision;
}
void aero_cheat_standings(uint8_t* memory) { (void)memory; record_seam(SEAM_CHEAT_STANDINGS, 0); }
void aero_audio_sched_schedule(uint8_t* memory, gpr scheduler) { (void)memory; record_seam(SEAM_AUDIO, scheduler); }
void aero_ws_hud_scan_begin(uint8_t* memory) { (void)memory; record_seam(SEAM_HUD_BEGIN, 0); }
void aero_ws_hud_frame_end(uint8_t* memory) { (void)memory; record_seam(SEAM_HUD_END, 0); }
void aero_ws_message_begin(uint8_t* memory, gpr cursor) { (void)memory; record_seam(SEAM_MESSAGE_BEGIN, cursor); }
void aero_ws_message_end(uint8_t* memory, gpr cursor) { (void)memory; record_seam(SEAM_MESSAGE_END, cursor); }

static void expect_seam(unsigned index, SeamId id, unsigned call, gpr value) {
    REQUIRE(index < seam_count);
    REQUIRE(seams[index].id == id && seams[index].call == call && seams[index].value == value);
}

static gpr initial_a0, initial_a1;

static void scene_seams(void) {
    REQUIRE(seam_count == 3);
    expect_seam(0, SEAM_HAPTICS_FRAME, 0, 0);
    expect_seam(1, SEAM_WARP, 0, FIXED(STACK_TOP));
    expect_seam(2, SEAM_SAVESTATE, 0, 0);
}
static void hud_seams(void) {
    REQUIRE(seam_count == 2);
    expect_seam(0, SEAM_HUD_BEGIN, 0, 0);
    expect_seam(1, SEAM_HUD_END, call_count, 0);
}
static void message_seams(void) {
    REQUIRE(seam_count == 2);
    expect_seam(0, SEAM_MESSAGE_BEGIN, 0, FIXED(DISPLAY_LIST));
    expect_seam(1, SEAM_MESSAGE_END, call_count, MEM_W(0, initial_a0));
}
static void lap_time_seams(void) {
    REQUIRE(seam_count == 2);
    REQUIRE(seams[0].id == SEAM_MESSAGE_BEGIN && seams[0].call < call_count);
    const Call* color = &native_calls[seams[0].call];
    REQUIRE(color->address == AERO_ADDR(0x8001F75Cu, 0x80020014u));
    REQUIRE(color->args[0] == 0 && color->args[1] == 200 && color->args[2] == 0 && color->args[3] == 255);
    expect_seam(1, SEAM_MESSAGE_END, call_count, MEM_W(0, initial_a0));
}
static void input_seams(void) {
    REQUIRE(seam_count == 1);
    expect_seam(0, SEAM_TURBO, 4, initial_a0);
}
static void standings_seams(void) {
    const int active = MEM_W(0, GUEST(0x8016C470u, 0x80169470u)) != 0 &&
                       MEM_W(0, GUEST(0x8016C474u, 0x80169474u)) != 0;
    REQUIRE(seam_count == (active ? 1u : 0u));
    if (active) expect_seam(0, SEAM_CHEAT_STANDINGS, call_count, 0);
}
static void scheduler_seams(void) {
    REQUIRE(seam_count == 1);
    expect_seam(0, SEAM_AUDIO, 0, initial_a0);
}
static void car_seams(void) {
    REQUIRE(seam_count == 2);
    expect_seam(0, SEAM_HAPTICS_RACE, call_count, initial_a1);
    expect_seam(1, SEAM_CHEAT_DAMAGE, call_count, initial_a1);
}

static uint32_t random_scene(void) { return PICK(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0xFFFFFFFF); }

static void prepare_scene(recomp_context* ctx) {
    (void)ctx;
    const gpr scene = GUEST(0x8013FF80u, 0x8013D000u);
    MEM_W(0, scene) = (int32_t)random_scene();
    MEM_W(4, scene) = (int32_t)random_scene();
    watch(scene, 8);
    mutate(scene, 4, random_scene);
    mutate(scene + 4, 4, random_scene);
}

static uint32_t random_object(void) { return below(3) == 0 ? 0 : OBJECTS + below(6) * 0x400; }
static uint32_t random_callback_one(void) { return below(3) == 0 ? 0 : CALLBACK_ONE; }
static uint32_t random_callback_two(void) { return below(3) == 0 ? 0 : CALLBACK_TWO; }

static void prepare_hud(recomp_context* ctx) {
    const gpr state = GUEST(0x8019DDF0u, 0x8019ADF0u);
    const gpr holder = GUEST(0x8016C508u, 0x80169508u);
    ctx->r4 = FIXED(OBJECTS + 0x4000);
    randomize(state, 0x260, random_word);
    randomize(FIXED(OBJECTS), 6 * 0x400, random_word);
    MEM_W(0, holder) = (int32_t)DISPLAY_LIST;
    for (unsigned layer = 0; layer < 4; ++layer) {
        const gpr base = state + 0x18 + layer * 0x38;
        for (unsigned i = 0; i < 4; ++i) MEM_W(0x20 + i * 4, base) = (int32_t)random_object();
        MEM_W(0x34, base) = (int32_t)random_callback_two();
    }
    MEM_W(0x248, state) = (int32_t)random_callback_two();
    for (unsigned object = 0; object < 6; ++object) {
        const gpr base = FIXED(OBJECTS + object * 0x400);
        MEM_W(0x104, base) = (int32_t)random_callback_one();
        MEM_W(0x108, base) = (int32_t)random_callback_two();
        for (unsigned i = 0; i < 100; ++i) {
            if (below(12) != 0) MEM_W(0x10C + i * 4, base) = 0;
        }
    }
    watch(state, 0x260);
    watch(holder, 4);
    watch(FIXED(DISPLAY_LIST), 0x1000);
    const gpr layer = state + 0x18 + below(4) * 0x38;
    const gpr object = FIXED(OBJECTS + below(6) * 0x400);
    mutate(layer, 1, random_word);
    mutate(layer + 0x20 + below(4) * 4, 4, random_object);
    mutate(layer + 0x34, 4, random_callback_two);
    mutate(state + 0x248, 4, random_callback_two);
    mutate(object + 0x3C, 2, random_word);
    mutate(object + 0x100, 4, random_word);
    mutate(object + 0x108, 4, random_callback_two);
    mutate(object + 0x10C + below(100) * 4, 4, random_word);
}

static gpr prepare_panel(recomp_context* ctx) {
    const gpr panel = FIXED(OBJECTS + 0x100);
    ctx->r4 = FIXED(OBJECTS);
    ctx->r5 = panel;
    MEM_W(0, ctx->r4) = (int32_t)DISPLAY_LIST;
    randomize(panel, 0x20, random_word);
    if (below(3) == 0) MEM_W(0x10, panel) = 0;
    watch(FIXED(DISPLAY_LIST), 0x1000);
    watch(FIXED(OBJECTS), 0x200);
    return panel;
}

static void prepare_message(recomp_context* ctx) { prepare_panel(ctx); }

static uint32_t random_arrow(void) { return PICK(0, 1, 2, 3, 255); }
static void prepare_wrong_way(recomp_context* ctx) {
    const gpr panel = prepare_panel(ctx);
    MEM_H(8, panel) = (int16_t)PICK(0, 64, 128, 0xFFC0, 0xFFFF, 1, 63, rnd());
    MEM_B(0xC, panel) = (int8_t)random_arrow();
    mutate(panel, 2, random_word);
    mutate(panel + 2, 2, random_word);
    mutate(panel + 0xC, 1, random_arrow);
    mutate(panel + 0x10, 4, random_word);
}

static void prepare_outcome(recomp_context* ctx) {
    prepare_panel(ctx);
    const gpr outcome = GUEST(0x8013FF3Cu, 0x8013CFBCu);
    MEM_B(0, GUEST(0x8013FF90u, 0x8013D010u)) = (int8_t)PICK(0, 1, 5, 5, 7);
    MEM_W(0, outcome) = (int32_t)PICK(0, 1, 2, 3, 4, 4, 5);
    MEM_W(4, outcome) = (int32_t)PICK(3, 4);
    randomize(FIXED(STACK_TOP - 0x40), 0x40, random_word);
}

static uint32_t random_laps(void) { return PICK(0, 1, 2, 3, 4, 5, 6, 7, 9); }
static uint32_t random_total_laps(void) { return PICK(0, 1, 3, 3, 5, 7, 0xFF); }
static uint32_t random_timer(void) { return below(2) ? below(64) : PICK(0, 20, 21, 31, 0x80, rnd()); }
static uint32_t random_variant(void) { return PICK(0, 1, 1, 2); }
static uint32_t random_mode(void) { return PICK(0, 0, 0, 1, 2, 5); }

static void prepare_lap_times(recomp_context* ctx) {
    const gpr panel = prepare_panel(ctx);
    const gpr timing = FIXED(OBJECTS + 0x180);
    const gpr race = GUEST(0x8013FC88u, 0x8013CD08u);
    const gpr mode = GUEST(0x8013FF90u, 0x8013D010u);
    const gpr variant = GUEST(0x8013FFA8u, 0x8013D028u);
    ctx->r6 = timing;
    randomize(timing, 0x60, random_word);
    MEM_B(0, timing) = (int8_t)random_laps();
    MEM_B(0x20, timing) = (int8_t)random_laps();
    MEM_B(0x4C, timing) = (int8_t)random_timer();
    MEM_B(7, race) = (int8_t)random_total_laps();
    MEM_W(0, race) = (int32_t)rnd();
    MEM_B(0, mode) = (int8_t)random_mode();
    MEM_B(0, variant) = (int8_t)random_variant();
    if (below(2)) return;
    mutate(panel, 2, random_word);
    mutate(panel + 2, 2, random_word);
    mutate(panel + 0xC, 4, random_word);
    mutate(timing, 1, random_laps);
    mutate(timing + 1, 1, random_word);
    mutate(timing + 4 + below(6) * 4, 4, random_word);
    mutate(timing + 0x20, 1, random_laps);
    mutate(timing + 0x4C, 1, random_timer);
    mutate(race, 4, random_word);
}

static uint32_t random_clock(void) {
    return below(3) == 0 ? PICK(0, 1, 2, 300, 0xFFFFFFFF)
                         : below(6) * 300 + PICK(0, 1, 15, 29, 30, 31, 209, 210, 225, 239, 240, 241, 299);
}
static uint32_t random_rounds(void) { return PICK(0, 1, 2, 3, 4, 5, 0xFFFFFFFF); }
static void prepare_results(recomp_context* ctx) {
    prepare_panel(ctx);
    const gpr race = GUEST(0x8013FC88u, 0x8013CD08u);
    const gpr results = GUEST(0x8016C420u, 0x80169440u);
    const gpr exit_wait = GUEST(0x8013FF90u, 0x8013D010u);
    MEM_W(0, race) = (int32_t)random_clock();
    MEM_W(0, results) = (int32_t)random_rounds();
    MEM_W(4, results) = (int32_t)rnd();
    MEM_W(8, results) = (int32_t)rnd();
    MEM_W(0, exit_wait) = (int32_t)rnd();
    watch(race, 4);
    watch(results, 12);
    watch(exit_wait, 4);
    if (below(2)) return;
    mutate(race, 4, random_clock);
    mutate(results, 4, random_rounds);
    mutate(results + 4, 4, random_rounds);
    mutate(results + 8, 4, random_word);
}

static uint32_t random_control_mode(void) { return PICK(0, 1, 2, 3, 4, 255); }
static uint32_t random_replay_buffer(void) { return below(4) == 0 ? 0 : OBJECTS + 0x1000; }
static uint32_t random_replay_clock(void) { return PICK(0, 1, 0x16E2, 0x16E3, 0xFFFFFFFF, below(0x1800)); }
static void prepare_input(recomp_context* ctx) {
    const gpr car = GUEST(0x8013FFB0u, 0x8013D030u);
    const gpr race = GUEST(0x8013FC80u, 0x8013CD00u);
    const gpr mode = GUEST(0x8013FF90u, 0x8013D010u);
    const gpr buffer = GUEST(0x8008FA04u, 0x8008D964u);
    ctx->r4 = car;
    randomize(car, 0x80, random_word);
    randomize(race, 0x10, random_word);
    randomize(mode, 0x20, random_word);
    MEM_B(2, car) = (int8_t)random_control_mode();
    MEM_B(0, mode) = (int8_t)random_mode();
    MEM_W(8, race) = (int32_t)random_replay_clock();
    MEM_W(0, buffer) = (int32_t)random_replay_buffer();
    watch(car, 0x80);
    watch(FIXED(OBJECTS + 0x1000), 0x40);
    mutate(car + 2, 1, random_control_mode);
    mutate(car + 0x40, 2, random_word);
    mutate(race, 4, random_word);
    mutate(race + 4, 4, random_word);
    mutate(race + 8, 4, random_replay_clock);
    mutate(mode, 1, random_mode);
    mutate(mode + 0x10, 4, random_word);
    mutate(mode + 0x14, 4, random_word);
    mutate(buffer, 4, random_replay_buffer);
}

static uint32_t random_count(void) { return PICK(1, 2, 8, 10, below(11)); }
static void prepare_standings(recomp_context* ctx) {
    (void)ctx;
    const gpr race = GUEST(0x8013FC88u, 0x8013CD08u);
    const gpr cars = GUEST(0x8013FFB0u, 0x8013D030u);
    const gpr gates = GUEST(0x8016C470u, 0x80169470u);
    const gpr order = FIXED(OBJECTS);
    const unsigned stride = AERO_BRANCH(0x20A0, 0x2094);
    randomize(race, 10 * 0x54 + 0x64, random_word);
    randomize(gates, 8 + 10 * 12, random_word);
    randomize(order, 0x100, random_word);
    MEM_B(9, race) = (int8_t)random_count();
    MEM_W(0, gates) = below(16) == 0 ? 0 : (int32_t)OBJECTS;
    MEM_W(4, gates) = below(16) == 0 ? 0 : (int32_t)order;
    const uint32_t spread = PICK(1, 3, 200);
    for (unsigned i = 0; i < 10; ++i) {
        MEM_H(0x42, cars + i * stride) = (int16_t)below(spread == 200 ? 0x100 : 6);
        MEM_B(8, cars + i * stride) = (int8_t)rnd();
        MEM_B(0x54 * i + 0x10, race) = (int8_t)(below(spread) + 100);
        MEM_B(0x54 * i + 0x5B, race) = (int8_t)(below(2) ? below(spread) : rnd());
        MEM_B(0x54 * i + 0x58, race) = (int8_t)below(11);
        MEM_B(0x54 * i + 0x60, race) = (int8_t)PICK(0, 1, 0xFF, 30, 0xE2, rnd());
    }
    watch(race, 10 * 0x54 + 0x64);
    watch(gates, 8 + 10 * 12);
    if (below(2)) return;
    mutate(race + 9, 1, random_count);
    mutate(race + 0x54 * below(10) + 0x10, 1, random_word);
}

static void prepare_scheduler(recomp_context* ctx) {
    const gpr scheduler = FIXED(OBJECTS);
    const gpr outputs = FIXED(OBJECTS + 0x400);
    for (unsigned i = 0; i < 4; ++i) {
        const gpr task = FIXED(OBJECTS + 0x500 + i * 0x80);
        randomize(task, 0x80, random_word);
        MEM_W(0, task) = (i & 1) || below(2) ? 0 : (int32_t)(task + 0x80);
        MEM_W(4, task) = (int32_t)(below(64) | (rnd() & 0xFFFFFF00));
        MEM_W(8, task) = (int32_t)(below(32) | (rnd() & 0xFFFFFF00));
    }
    randomize(scheduler, 0x288, random_word);
    MEM_W(0x264, scheduler) = (int32_t)(OBJECTS + 0x500);
    MEM_W(0x268, scheduler) = below(6) == 0 ? 0 : (int32_t)(OBJECTS + 0x600);
    MEM_W(0x280, scheduler) = (int32_t)PICK(0, 0, 1);
    ctx->r4 = scheduler;
    ctx->r5 = outputs;
    ctx->r6 = outputs + 4;
    ctx->r7 = PICK(0, 1, 2, 3, 3, 3);
}

static uint32_t random_near_float(void) {
    static const float values[] = {0.0f, -0.0f, 1.0f, 2.5f, 4.0f, 8.0f, 28.0f, 50.0f, 80.0f,
                                   100.0f, -100.0f, 140.0f, 200.0f};
    const float base = values[below(sizeof(values) / sizeof(values[0]))];
    return float_bits(below(2) ? base : base + ((int32_t)below(2001) - 1000) / 256.0f);
}
static uint32_t random_state_word(void) {
    return below(2) ? rnd() : rnd() & 0x03FFFFFFu;
}
static uint32_t random_waypoint(void) { return below(8); }
static uint32_t random_input_callback(void) { return below(3) == 0 ? 0 : CALLBACK_ONE; }

static void prepare_slide(gpr car) {
    MEM_W(0x78, car) = (int32_t)float_bits(below(3) ? 1.0f + below(3) / 512.0f : 2.0f);
    MEM_W(0x70, car) = (int32_t)float_bits(PICK(0, 1) ? 2.0f + below(2) : -3.0f);
    MEM_W(0x22C, car) = (int32_t)float_bits(79.5f + below(3) * 0.5f);
    MEM_W(0xC8, car) = (int32_t)float_bits((float)below(3) - 1.0f);
    MEM_B(0x56, car) = (int8_t)(below(4) == 0);
    MEM_B(0x57, car) = (int8_t)(below(3) == 0);
    MEM_W(0x34, car) &= ~0x1000;
}

static void prepare_impact(gpr car) {
    MEM_W(0, car) &= ~0x10000000;
    MEM_W(0x7C, car) = (int32_t)float_bits((float)PICK(60, 100, 139, 140, 200));
    MEM_W(0x28, car) = (int32_t)float_bits(below(500) / 97.0f);
    randomize(car + 0x14C, 24, random_float);
}

static void prepare_car(recomp_context* ctx) {
    enum { WAYPOINT = 0x8C, SETTINGS = 0x1000 };
    const unsigned stride = AERO_BRANCH(0x20A0, 0x2094);
    const gpr car = GUEST(0x8013FFB0u, 0x8013D030u) + below(10) * stride;
    const gpr waypoints = FIXED(OBJECTS);
    const gpr settings = FIXED(OBJECTS + SETTINGS);
    const gpr hud = GUEST(0x8019DDF0u, 0x8019ADF0u);
    canonical_nans = 1;
    ctx->r4 = FIXED(OBJECTS + 0x2000);
    ctx->r5 = car;
    randomize(car, 0x300, random_float);
    randomize(waypoints, 8 * WAYPOINT, random_float);
    randomize(settings, 0x40, random_word);
    for (unsigned i = 0; i < 8; ++i) MEM_B(i * WAYPOINT, waypoints) = (int8_t)below(10);
    MEM_W(0, car) = (int32_t)(rnd() & (below(4) ? 0xEFFFFFFFu : 0xFFFFFFFFu));
    MEM_W(4, car) = (int32_t)random_input_callback();
    MEM_W(0xC, car) = (int32_t)below(10);
    MEM_W(0x20, car) = (int32_t)settings;
    MEM_W(0x34, car) = (int32_t)random_state_word();
    MEM_H(0x42, car) = (int16_t)random_waypoint();
    MEM_W(0x44, car) = (int32_t)waypoints;
    MEM_W(0x48, car) = (int32_t)(waypoints + below(8) * WAYPOINT);
    MEM_W(0x54, car) = (int32_t)(below(2) ? rnd() & 0xFF00FF00u : rnd());
    MEM_W(0x70, car) = (int32_t)random_near_float();
    MEM_W(0x78, car) = (int32_t)random_near_float();
    MEM_W(0x7C, car) = (int32_t)random_near_float();
    MEM_W(0xC8, car) = (int32_t)random_near_float();
    MEM_W(0x1DC, car) = (int32_t)random_near_float();
    MEM_W(0x22C, car) = (int32_t)random_near_float();
    MEM_W(0x28, car) = (int32_t)float_bits((float)below(60));
    if (below(2)) prepare_slide(car);
    if (below(3) == 0) prepare_impact(car);
    if (below(8) == 0) randomize(car + 0x278, 12, random_word);
    if (below(8) == 0) for (unsigned i = 0; i < 24; i += 4) MEM_W(0x278 + i, car) = 0;
    if (below(12) == 0) randomize(car + 0x290, 12, random_word);
    if (below(40) == 0) MEM_W(PICK(0x70, 0x78, 0x7C, 0xC8, 0x1DC, 0x22C, 0x28), car) = 0x7FC00000;
    MEM_W(0xC, settings) = (int32_t)float_bits(below(8) ? 50.0f : (float)below(20));
    MEM_W(0x10, settings) = (int32_t)random_near_float();
    if (below(16) == 0) {
        MEM_W(0x28, car) = MEM_W(0xC, settings) = (int32_t)float_bits(3.0e8f);
        MEM_B(0x35, car) &= ~2;
        MEM_H(0x34, car) &= ~1;
    }
    MEM_B(0, GUEST(0x8013FF94u, 0x8013D014u)) = (int8_t)below(4);
    watch(car, 0x300);
    watch(hud, 0x1C0);
    mutate(car, 4, random_word);
    mutate(car + 0x34, 4, random_state_word);
    mutate(car + 0x36, 1, random_word);
    mutate(car + 0x42, 2, random_waypoint);
    mutate(car + 0x4, 4, random_input_callback);
    mutate(car + 0x56, 1, random_word);
    mutate(car + 0x70, 4, random_near_float);
    mutate(car + 0x78, 4, random_near_float);
    mutate(car + 0x7C, 4, random_near_float);
    mutate(car + 0xC8, 4, random_near_float);
    mutate(car + 0x1DC, 4, random_near_float);
    mutate(car + 0x98 + below(6) * 4, 4, random_float);
    mutate(car + 0x1C8 + below(12) * 4, 4, random_float);
    mutate(car + 0x20C + below(9) * 4, 4, random_float);
    mutate(car + 0x240 + below(8) * 4, 4, random_float);
    mutate(car + 0x278 + below(12) * 4, 4, random_float);
    mutate(car + 0x14C + below(6) * 4, 4, random_float);
}

#define DECLARE(us, jp, name) \
    extern recomp_func_t name; \
    extern recomp_func_t ROM_NAME(us, jp)
#ifdef TEST_JP_ROM
#define ROM_NAME(us, jp) rom_##jp
#else
#define ROM_NAME(us, jp) rom_##us
#endif
#define FUNCTIONS(X) \
    X(80015C8C, 800165FC, aero_run_scene_frame, prepare_scene, scene_seams, 600, 0) \
    X(80022408, 80022E38, aero_draw_hud_layers, prepare_hud, hud_seams, 300, 0) \
    X(8001AB94, 8001B628, aero_draw_race_message, prepare_message, message_seams, 100, 0) \
    X(8001AC64, 8001B6FC, aero_draw_wrong_way, prepare_wrong_way, message_seams, 400, 0) \
    X(80019508, 80019FB4, aero_draw_race_outcome, prepare_outcome, message_seams, 400, 0) \
    X(8001A020, 8001AA6C, aero_draw_lap_times, prepare_lap_times, lap_time_seams, 1500, 0) \
    X(8001C030, 8001C7C0, aero_draw_championship_results, prepare_results, message_seams, 1500, 0) \
    X(8005C750, 8005CCD0, aero_player1_vehicle_input, prepare_input, input_seams, 600, 0) \
    X(8005C878, 8005CDF4, aero_player2_vehicle_input, prepare_input, input_seams, 400, 0) \
    X(8001CF48, 8001D720, aero_update_standings, prepare_standings, standings_seams, 1500, 0) \
    X(80065240, 80065BE8, aero_schedule_rcp_tasks, prepare_scheduler, scheduler_seams, 2000, 1) \
    X(80058114, 80058308, aero_update_car, prepare_car, car_seams, 6000, 0)

#define DECLARE_CASE(us, jp, name, prepare, check, count, returns) DECLARE(us, jp, name);
FUNCTIONS(DECLARE_CASE)
#define DEFINE_CASE(us, jp, name, prepare, check, count, returns) \
    {#name, ROM_NAME(us, jp), name, prepare, check, count, returns},
static const Case k_cases[] = {FUNCTIONS(DEFINE_CASE)};

static void load_rom(const char* path) {
    enum { ROM_START = 0x1000, ROM_SIZE = 0x100000 };
    FILE* file = fopen(path, "rb");
    if (file == NULL || fseek(file, ROM_START, SEEK_SET) != 0) {
        fprintf(stderr, "Cannot read %s\n", path);
        exit(1);
    }
    uint8_t* bytes = malloc(ROM_SIZE);
    assert(bytes != NULL && fread(bytes, 1, ROM_SIZE, file) == ROM_SIZE);
    fclose(file);
    rdram = base_ram;
    for (unsigned i = 0; i < ROM_SIZE; ++i) MEM_B(i, FIXED(0x80000400u)) = (int8_t)bytes[i];
    free(bytes);
}

static void run(const Case* test, int native, recomp_context* ctx, uint64_t stub_seed) {
    rdram = native ? native_ram : rom_ram;
    calls = native ? native_calls : rom_calls;
    call_count = seam_count = 0;
    stub_state = stub_seed;
    ctx->f_odd = &ctx->f0.u32h;
    (native ? test->native : test->rom)(rdram, ctx);
}

static void check_callee_saved(const recomp_context* before, const recomp_context* after) {
    REQUIRE(before->r16 == after->r16 && before->r17 == after->r17 && before->r18 == after->r18);
    REQUIRE(before->r19 == after->r19 && before->r20 == after->r20 && before->r21 == after->r21);
    REQUIRE(before->r22 == after->r22 && before->r23 == after->r23 && before->r29 == after->r29);
    REQUIRE(before->r30 == after->r30 && before->f20.u64 == after->f20.u64);
    REQUIRE(before->f22.u64 == after->f22.u64 && before->f24.u64 == after->f24.u64);
}

static void check_memory(void) {
    const size_t stack_low = STACK_LOW - 0x80000000u, stack_high = STACK_TOP + 0x20 - 0x80000000u;
    if (memcmp(rom_ram, native_ram, stack_low) == 0 &&
        memcmp(rom_ram + stack_high, native_ram + stack_high, RAM_SIZE - stack_high) == 0) return;
    int different = 0;
    for (size_t i = 0; i < RAM_SIZE; i += 4) {
        if ((i < stack_low || i >= stack_high) && comparable(*(uint32_t*)(rom_ram + i)) !=
                                                  comparable(*(uint32_t*)(native_ram + i))) {
            different = 1;
            fprintf(stderr, "%s fixture %u: %08zX ROM %08X native %08X\n", case_name, case_iteration,
                    i + 0x80000000u, *(uint32_t*)(rom_ram + i), *(uint32_t*)(native_ram + i));
        }
    }
    if (different) abort();
}

static void run_case(const Case* test) {
    uint64_t total_calls = 0;
    case_name = test->name;
    for (case_iteration = 0; case_iteration < test->iterations; ++case_iteration) {
        fixture_state = case_iteration * 0xD1342543DE82EF95ull;
        window_count = mutation_count = 0;
        canonical_nans = 0;
        recomp_context before;
        memset(&before, 0, sizeof(before));
        before.r16 = 0x16; before.r17 = 0x17; before.r18 = 0x18; before.r19 = 0x19;
        before.r20 = 0x20; before.r21 = 0x21; before.r22 = 0x22; before.r23 = 0x23;
        before.r30 = 0x30; before.f20.u64 = 0x2020; before.f22.u64 = 0x2222; before.f24.u64 = 0x2424;
        before.r29 = FIXED(STACK_TOP);
        rdram = base_ram;
        test->prepare(&before);
        initial_a0 = before.r4;
        initial_a1 = before.r5;
        memcpy(rom_ram, base_ram, RAM_SIZE);
        memcpy(native_ram, base_ram, RAM_SIZE);
        const uint64_t stub_seed = ((uint64_t)rnd() << 32) | rnd();
        recomp_context rom = before, native = before;
        run(test, 0, &rom, stub_seed);
        rom_call_count = call_count;
        run(test, 1, &native, stub_seed);
        REQUIRE(call_count == rom_call_count);
        check_memory();
        check_callee_saved(&before, &rom);
        check_callee_saved(&before, &native);
        if (test->returns_value) REQUIRE(rom.r2 == native.r2);
        test->check_seams();
        total_calls += call_count;
    }
    printf("PASS %s: %u fixtures, %llu calls\n", test->name, test->iterations,
           (unsigned long long)total_calls);
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, BUFSIZ);
    assert(argc >= 2);
    base_ram = calloc(1, RAM_SIZE);
    rom_ram = malloc(RAM_SIZE);
    native_ram = malloc(RAM_SIZE);
    assert(base_ram != NULL && rom_ram != NULL && native_ram != NULL);
    load_rom(argv[1]);
    unsigned executed = 0;
    for (unsigned i = 0; i < sizeof(k_cases) / sizeof(k_cases[0]); ++i) {
        if (argc > 2 && strcmp(argv[2], k_cases[i].name) != 0) continue;
        run_case(&k_cases[i]);
        ++executed;
    }
    assert(executed != 0);
    for (unsigned i = 0; argc == 2 && i < sizeof(k_callees) / sizeof(k_callees[0]); ++i) {
        if (callee_hits[i] == 0) {
            fprintf(stderr, "callee %08X was never reached\n", AERO_ADDR(k_callees[i].us, k_callees[i].jp));
            return 1;
        }
    }
    return 0;
}
