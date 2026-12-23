#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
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
    RAM_BYTES = 0x800000, RAM_WORDS = RAM_BYTES / 4,
    ARENA = 0x400000, ARENA_BYTES = 0x300000,
    STACK_LOW = 0x3E0000, STACK_TOP = 0x3F0000, STACK_ARGUMENTS = STACK_TOP + 0x10,
    STACK_END = STACK_TOP + 0x100,
    MAX_MUTATIONS = 48, MAX_PROBES = 32, MAX_CORPUS = 512, MAX_UNFINISHED = 64, MAX_OWN_TOUCHES = 96, MAX_EVENTS = 256,
    EXTENSION = 8,
    MAX_TOUCHED = 1 << 18, MAP_SIZE = 1 << 16, EDGE_BUDGET = 150000, MAX_BLOCKS = 4096,
};

typedef struct { uint32_t address, size, value; } Mutation;
typedef struct { uint32_t word, old, size; } Touch;
typedef struct {
    uint64_t stub_seed;
    uint32_t arguments[4], f12, f14;
    Mutation mutations[MAX_MUTATIONS];
    unsigned mutation_count;
    uint32_t probes[MAX_PROBES];
    unsigned probe_count;
    Touch own[MAX_OWN_TOUCHES];
    unsigned own_count;
} Input;
typedef struct { uint32_t address, arguments[4], floats[2], stack[8]; uint64_t digest; } Event;
typedef enum { FINISHED = 0, TRAPPED, EXHAUSTED, CRASHED, PAUSED, ENDLESS } Outcome;

static uint8_t* rdram;
static uint8_t touched_size[RAM_WORDS];
static int mixed_sizes;
static uint32_t touched_stamp[RAM_WORDS], rom_stamp[RAM_WORDS], rom_value[RAM_WORDS];
uint32_t differential_blocks[RAM_WORDS], differential_generation;
static Touch touches[MAX_TOUCHED], rom_touches[MAX_TOUCHED];
static unsigned touch_count, rom_touch_count;
static Event events[MAX_EVENTS], rom_events[MAX_EVENTS];
static unsigned event_count, rom_event_count, event_limit, deepest_touch;
static uint8_t coverage[MAP_SIZE], run_map[MAP_SIZE];
static uint8_t partial_coverage[MAP_SIZE];
static uint16_t run_edges[MAP_SIZE];
static unsigned run_edge_count;
static uintptr_t previous_pc;
static int64_t budget;
static int running, unknown_seen;
static sigjmp_buf escape;
static uint64_t random_state, stub_state;
static const Input* active;
static const DifferentialFunction* subject;
static uint32_t pending_unknown;
static Input corpus[MAX_CORPUS], candidate;
static unsigned corpus_count;
static Input unfinished[MAX_UNFINISHED];
static unsigned unfinished_count;
static Touch pool[4096];
static unsigned pool_count;

static uint32_t next_random(uint64_t* state) {
    uint64_t value = *state += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((value ^ (value >> 31)) >> 32);
}

static uint32_t physical(gpr address) { return (uint32_t)address & (RAM_BYTES - 1); }
static int excluded(uint32_t address) { return address >= STACK_LOW && address < STACK_END; }

static void touch(uint32_t word, unsigned size) {
    if (touched_stamp[word] == differential_generation) {
        if (touched_size[word] != size && !excluded(word * 4)) mixed_sizes = 1;
        return;
    }
    if (touch_count >= MAX_TOUCHED) siglongjmp(escape, EXHAUSTED);
    touched_stamp[word] = differential_generation;
    touched_size[word] = (uint8_t)size;
    touches[touch_count++] = (Touch){word, ((uint32_t*)rdram)[word], size};
}

uint8_t* differential_memory(uint8_t* memory, gpr address, unsigned size) {
    if (memory != rdram) siglongjmp(escape, CRASHED);
    if (((uint32_t)address & 0xDF800000u) != 0x80000000u) siglongjmp(escape, TRAPPED);
    const uint32_t offset = physical(address);
    if (offset & (size - 1)) siglongjmp(escape, TRAPPED);
    if (offset > RAM_BYTES - 8) siglongjmp(escape, TRAPPED);
    touch(offset / 4, size);
    if (size == 4) return rdram + offset;
    return rdram + (offset ^ (size == 2 ? 2 : 3));
}

void __sanitizer_cov_trace_pc(void) {
    if (!running) return;
    if (--budget < 0) siglongjmp(escape, EXHAUSTED);
    const uintptr_t pc = (uintptr_t)__builtin_return_address(0) - (uintptr_t)&__sanitizer_cov_trace_pc;
    const uint16_t edge = (uint16_t)((pc * 0x9E3779B1u) >> 12 ^ previous_pc);
    previous_pc = (pc * 0x9E3779B1u) >> 13;
    if (run_map[edge] == 0) run_edges[run_edge_count++] = edge;
    if (run_map[edge] != 255) ++run_map[edge];
}

static float any_float(uint64_t* state) {
    const uint32_t bits = next_random(state);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static float nice_float(uint64_t* state) {
    static const float values[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 2.0f, 10.0f, 100.0f, -100.0f, 1000.0f,
                                   3.1415927f, 90.0f, 180.0f, 360.0f, 0.001f, 1e6f, 255.0f, 65536.0f};
    if (next_random(state) % 32 == 0) return any_float(state);
    if (next_random(state) % 2) return values[next_random(state) % (sizeof(values) / sizeof(values[0]))];
    const float spread[] = {1.0f, 10.0f, 1000.0f, 50000.0f};
    return ((int32_t)(next_random(state) % 200001) - 100000) / 100000.0f * spread[next_random(state) % 4];
}

static uint32_t float_word(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t literal(uint64_t* state) {
    if (subject == NULL || subject->literal_count == 0) return next_random(state) % 16;
    return (uint32_t)subject->literals[next_random(state) % subject->literal_count] + next_random(state) % 3 - 1;
}

static uint32_t existing_word(uint64_t* state) {
    const uint32_t choice = next_random(state);
    if (pool_count == 0 || choice % 2 == 0) return candidate.arguments[choice / 2 % 4];
    return ((const uint32_t*)rdram)[pool[choice / 2 % pool_count].word];
}

static uint32_t pick_value(uint64_t* state, uint32_t current, unsigned size) {
    if (size == 4) {
        switch (next_random(state) % 12) {
            case 0: case 1: return next_random(state) % 16 - 2;
            case 2: return current + next_random(state) % 5 - 2;
            case 3: return next_random(state);
            case 4: case 5: case 6: return float_word(nice_float(state));
            case 7: return current ^ 1u << next_random(state) % 32;
            case 8: return literal(state);
            case 9: return existing_word(state);
            default: return 0x80000000u + ARENA + next_random(state) % (ARENA_BYTES / 16) * 8;
        }
    }
    switch (next_random(state) % 6) {
        case 0: case 1: return next_random(state) % 16 - 2;
        case 2: return current + next_random(state) % 5 - 2;
        case 3: return current ^ 1u << next_random(state) % (size * 8);
        case 4: return literal(state);
        default: return next_random(state);
    }
}

static void raw_store(uint32_t address, unsigned size, uint32_t value) {
    touch(address / 4, size);
    if (size == 1) *(rdram + (address ^ 3)) = (uint8_t)value;
    else if (size == 2) *(uint16_t*)(rdram + ((address & ~1u) ^ 2)) = (uint16_t)value;
    else ((uint32_t*)rdram)[address / 4] = value;
}

static uint32_t raw_load(uint32_t address, unsigned size) {
    if (size == 1) return *(rdram + (address ^ 3));
    if (size == 2) return *(uint16_t*)(rdram + ((address & ~1u) ^ 2));
    return ((uint32_t*)rdram)[address / 4];
}

static uint32_t comparable(uint32_t word) {
    return (word & 0x7FFFFFFFu) > 0x7F800000u ? 0x7FC00000u : word;
}

static uint32_t comparable_argument(gpr value) {
    const uint32_t word = (uint32_t)value;
    if (word >= 0x80000000u + STACK_LOW && word < 0x80000000u + STACK_END) return 0x5AC0u;
    return comparable(word);
}

static int points_to_stack(const recomp_context* ctx, unsigned flags) {
    const gpr values[] = {ctx->r4, ctx->r5, ctx->r6, ctx->r7};
    for (unsigned i = 0; i < 4; ++i) {
        if ((flags >> i & 1) && comparable_argument(values[i]) == 0x5AC0u) return 1;
    }
    return 0;
}

static void record(const recomp_context* ctx, uint32_t address, unsigned flags, unsigned stack_words) {
    if (event_count >= event_limit) siglongjmp(escape, ENDLESS);
    Event* event = &events[event_count++];
    memset(event, 0, sizeof(*event));
    event->address = address;
    const gpr values[] = {ctx->r4, ctx->r5, ctx->r6, ctx->r7};
    for (unsigned i = 0; i < 4; ++i) if (flags >> i & 1) event->arguments[i] = comparable_argument(values[i]);
    if (flags & DIFF_F12) event->floats[0] = comparable(ctx->f12.u32l);
    if (flags & DIFF_F14) event->floats[1] = comparable(ctx->f14.u32l);
    for (unsigned i = 0; i < stack_words && i < 8; ++i) {
        event->stack[i] = comparable_argument((gpr)raw_load(physical(ctx->r29 + 0x10 + i * 4), 4));
    }
    uint64_t hash = 14695981039346656037ull;
    for (unsigned i = 0; i < active->probe_count; ++i) {
        hash = (hash ^ comparable(raw_load(active->probes[i], 4))) * 1099511628211ull;
    }
    event->digest = hash;
}

static void stub(recomp_context* ctx, unsigned flags) {
    const gpr pointers[] = {ctx->r4, ctx->r5, ctx->r6, ctx->r7};
    for (unsigned i = 0; i < 4; ++i) {
        const uint32_t address = (uint32_t)pointers[i] - 0x80000000u;
        const uint32_t choice = next_random(&stub_state);
        const uint32_t value = choice % 4 == 0 ? pick_value(&stub_state, 0, 4) : 0x80000000u + ARENA + choice % (ARENA_BYTES / 16) * 8;
        if ((flags >> i & 1) && address >= STACK_LOW && address < STACK_TOP && address % 4 == 0) raw_store(address, 4, value);
    }
    for (unsigned changes = next_random(&stub_state) % 3; changes > 0 && active->probe_count > 0; --changes) {
        const uint32_t address = active->probes[next_random(&stub_state) % active->probe_count];
        raw_store(address, 4, pick_value(&stub_state, raw_load(address, 4), 4));
    }
    ctx->r2 = (gpr)(int32_t)pick_value(&stub_state, 0, 4);
    ctx->r3 = (gpr)(int32_t)next_random(&stub_state);
    ctx->f0.u32l = float_word(nice_float(&stub_state));
    ctx->f0.u32h = 0;
}

void differential_call(uint8_t* memory, recomp_context* ctx, unsigned index) {
    const DifferentialFunction* function = &k_functions[index];
    if (memory != rdram) siglongjmp(escape, CRASHED);
    uint64_t choice = active->stub_seed ^ index * 0xD1342543DE82EF95ull;
    const int stubbed = function->rom == NULL ||
                        (function->native == NULL && active->stub_seed % 3 != 0 && next_random(&choice) % 4 != 0 &&
                         !points_to_stack(ctx, function->flags));
    if (!stubbed) {
        function->rom(memory, ctx);
        return;
    }
    record(ctx, function->address, function->flags, function->stack_words);
    stub(ctx, function->flags);
}

static void unknown_call(uint8_t* memory, recomp_context* ctx) {
    (void)memory;
    unknown_seen = 1;
    record(ctx, pending_unknown, 1, 0);
    stub(ctx, 0);
}

recomp_func_t* get_function(int32_t address) {
    unsigned low = 0, high = k_function_count;
    while (low < high) {
        const unsigned middle = (low + high) / 2;
        if (k_functions[middle].address < (uint32_t)address) low = middle + 1;
        else high = middle;
    }
    if (low < k_function_count && k_functions[low].address == (uint32_t)address) return k_functions[low].call;
    pending_unknown = (uint32_t)address;
    return unknown_call;
}

void switch_error(const char* function, uint32_t vram, uint32_t table) {
    (void)function; (void)vram; (void)table;
    siglongjmp(escape, TRAPPED);
}
void do_break(uint32_t vram) { (void)vram; siglongjmp(escape, TRAPPED); }
void pause_self(uint8_t* memory) { (void)memory; siglongjmp(escape, PAUSED); }
void cop0_status_write(recomp_context* ctx, gpr value) { (void)ctx; (void)value; }
gpr cop0_status_read(recomp_context* ctx) { (void)ctx; return 0; }
void recomp_syscall_handler(uint8_t* memory, recomp_context* ctx, int32_t vram) {
    (void)memory; (void)ctx; (void)vram;
    siglongjmp(escape, TRAPPED);
}
static void on_signal(int number) { (void)number; siglongjmp(escape, CRASHED); }

static void undo(void) {
    while (touch_count > 0) {
        --touch_count;
        ((uint32_t*)rdram)[touches[touch_count].word] = touches[touch_count].old;
    }
}

static int comparable_outcome(Outcome outcome) {
    return outcome == FINISHED || outcome == PAUSED || outcome == ENDLESS;
}

static Outcome execute(recomp_func_t* body, const Input* input, recomp_context* ctx, int64_t limit) {
    if (++differential_generation == 0) {
        memset(touched_stamp, 0, sizeof(touched_stamp));
        memset(rom_stamp, 0, sizeof(rom_stamp));
        memset(differential_blocks, 0, sizeof(differential_blocks));
        differential_generation = 1;
    }
    active = input;
    touch_count = event_count = run_edge_count = 0;
    mixed_sizes = 0;
    previous_pc = 0;
    memset(ctx, 0, sizeof(*ctx));
    ctx->f_odd = &ctx->f0.u32h;
    ctx->r4 = (gpr)(int32_t)input->arguments[0];
    ctx->r5 = (gpr)(int32_t)input->arguments[1];
    ctx->r6 = (gpr)(int32_t)input->arguments[2];
    ctx->r7 = (gpr)(int32_t)input->arguments[3];
    ctx->r16 = 0x16; ctx->r17 = 0x17; ctx->r18 = 0x18; ctx->r19 = 0x19; ctx->r20 = 0x20;
    ctx->r21 = 0x21; ctx->r22 = 0x22; ctx->r23 = 0x23; ctx->r30 = 0x30;
    ctx->f20.u64 = 0x2020; ctx->f22.u64 = 0x2222; ctx->f24.u64 = 0x2424;
    ctx->r10 = ctx->r18 = ctx->r4;
    ctx->r11 = ctx->r19 = ctx->r5;
    ctx->r29 = (gpr)(int32_t)(0x80000000u + STACK_TOP);
    ctx->f12.u32l = input->f12;
    ctx->f14.u32l = input->f14;
    stub_state = input->stub_seed;
    event_limit = MAX_EVENTS >> input->stub_seed % 5 * 2;
    for (unsigned i = 0; i < input->mutation_count; ++i) {
        raw_store(input->mutations[i].address, input->mutations[i].size, input->mutations[i].value);
    }
    budget = limit;
    const Outcome outcome = (Outcome)sigsetjmp(escape, 1);
    if (outcome == FINISHED) {
        mixed_sizes = 0;
        running = 1;
        body(rdram, ctx);
    }
    running = 0;
    return outcome;
}

static unsigned take_coverage(uint8_t* seen) {
    unsigned found = 0;
    for (unsigned i = 0; i < run_edge_count; ++i) {
        const uint16_t edge = run_edges[i];
        const unsigned count = run_map[edge];
        const uint8_t bucket = count == 1 ? 1 : count == 2 ? 2 : count == 3 ? 4 : count < 8 ? 8 : count < 32 ? 16 : 32;
        if ((seen[edge] & bucket) == 0) {
            seen[edge] |= bucket;
            ++found;
        }
        run_map[edge] = 0;
    }
    return found;
}

static void describe(const Input* input) {
    fprintf(stderr, "  arguments %08X %08X %08X %08X f12 %08X f14 %08X\n", input->arguments[0],
            input->arguments[1], input->arguments[2], input->arguments[3], input->f12, input->f14);
    for (unsigned i = 0; i < input->mutation_count; ++i) {
        fprintf(stderr, "  set %u bytes at %08X to %08X\n", input->mutations[i].size,
                input->mutations[i].address + 0x80000000u, input->mutations[i].value);
    }
}

static int quiet;

static void complain(const char* format, ...) {
    if (quiet) return;
    va_list arguments;
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
}

static unsigned check_registers(const recomp_context* rom, const recomp_context* native) {
    unsigned errors = 0;
#define KEPT(name) if (native->name != rom->name) { ++errors; complain("  register " #name " differs\n"); }
    KEPT(r16) KEPT(r17) KEPT(r18) KEPT(r19) KEPT(r20) KEPT(r21) KEPT(r22) KEPT(r23) KEPT(r29) KEPT(r30)
    KEPT(f20.u64) KEPT(f22.u64) KEPT(f24.u64) KEPT(f26.u64) KEPT(f28.u64) KEPT(f30.u64)
#undef KEPT
    if ((subject->flags & DIFF_RETURNS_V0) &&
        comparable_argument(rom->r2) != comparable_argument(native->r2)) {
        ++errors;
        complain("  result v0: ROM %08X native %08X\n", (uint32_t)rom->r2, (uint32_t)native->r2);
    }
    if ((subject->flags & DIFF_RETURNS_F0) && comparable(rom->f0.u32l) != comparable(native->f0.u32l)) {
        ++errors;
        complain("  result f0: ROM %08X native %08X\n", rom->f0.u32l, native->f0.u32l);
    }
    return errors;
}

static unsigned check_events(void) {
    unsigned errors = 0;
    const unsigned count = event_count > rom_event_count ? event_count : rom_event_count;
    for (unsigned i = 0; i < count && errors < 4; ++i) {
        const Event* rom = i < rom_event_count ? &rom_events[i] : NULL;
        const Event* native = i < event_count ? &events[i] : NULL;
        if (rom != NULL && native != NULL && memcmp(rom, native, sizeof(*rom)) == 0) continue;
        ++errors;
        for (int side = 0; side < 2; ++side) {
            const Event* event = side ? native : rom;
            complain("  call %u %s ", i, side ? "native" : "ROM   ");
            if (event == NULL) { complain("none\n"); continue; }
            complain("%08X(%08X %08X %08X %08X) f %08X %08X stack %08X %08X %08X memory %08X\n",
                    event->address, event->arguments[0], event->arguments[1], event->arguments[2],
                    event->arguments[3], event->floats[0], event->floats[1], event->stack[0], event->stack[1],
                    event->stack[2], (uint32_t)event->digest);
        }
    }
    return errors;
}

static unsigned check_memory(uint32_t rom_generation) {
    unsigned errors = 0;
    const uint32_t* words = (const uint32_t*)rdram;
    for (unsigned i = 0; i < rom_touch_count && errors < 12; ++i) {
        const uint32_t word = rom_touches[i].word;
        if (excluded(word * 4) || comparable(rom_value[word]) == comparable(words[word])) continue;
        ++errors;
        complain("  memory %08X: ROM %08X native %08X\n", word * 4 + 0x80000000u, rom_value[word], words[word]);
    }
    for (unsigned i = 0; i < touch_count && errors < 12; ++i) {
        const uint32_t word = touches[i].word;
        if (excluded(word * 4) || rom_stamp[word] == rom_generation ||
            comparable(words[word]) == comparable(touches[i].old)) continue;
        ++errors;
        complain("  memory %08X: ROM kept %08X native %08X\n", word * 4 + 0x80000000u, touches[i].old, words[word]);
    }
    return errors;
}

static void make_candidate(uint64_t iteration) {
    if (corpus_count + unfinished_count == 0 || next_random(&random_state) % 16 == 0) {
        memset(&candidate, 0, sizeof(candidate));
        for (unsigned i = 0; i < 4; ++i) {
            candidate.arguments[i] = next_random(&random_state) % 4
                ? 0x80000000u + ARENA + next_random(&random_state) % (ARENA_BYTES / 16) * 8
                : pick_value(&random_state, 0, 4);
        }
    } else if (unfinished_count > 0 && (corpus_count == 0 || next_random(&random_state) % 4 == 0)) {
        candidate = unfinished[next_random(&random_state) % unfinished_count];
    } else {
        const unsigned recent = corpus_count > 8 && next_random(&random_state) % 2 ? corpus_count - 8 : 0;
        candidate = corpus[recent + next_random(&random_state) % (corpus_count - recent)];
    }
    for (unsigned i = 0; i < 4; ++i) {
        if ((subject->flags >> i & 1) && next_random(&random_state) % 8 == 0) {
            candidate.arguments[i] = pick_value(&random_state, candidate.arguments[i], 4);
        }
    }
    if (candidate.stub_seed == 0 || next_random(&random_state) % 2 == 0) {
        candidate.stub_seed = (uint64_t)next_random(&random_state) << 32 | next_random(&random_state);
    }
    if (corpus_count == 0 && pool_count == 0) return;
    if (next_random(&random_state) % 3 == 0) candidate.f12 = float_word(nice_float(&random_state));
    if (next_random(&random_state) % 3 == 0) candidate.f14 = float_word(nice_float(&random_state));
    if (pool_count == 0) return;
    for (unsigned count = 1 + next_random(&random_state) % 5; count > 0; --count) {
        const Touch* target = candidate.own_count > 0 && next_random(&random_state) % 4 != 0
            ? &candidate.own[next_random(&random_state) % candidate.own_count]
            : &pool[next_random(&random_state) % pool_count];
        Mutation mutation = {target->word * 4, target->size, 0};
        if (mutation.size == 1) mutation.address += next_random(&random_state) % 4;
        if (mutation.size == 2) mutation.address += next_random(&random_state) % 2 * 2;
        mutation.value = pick_value(&random_state, raw_load(mutation.address, mutation.size), mutation.size);
        unsigned slot = candidate.mutation_count;
        for (unsigned i = 0; i < candidate.mutation_count; ++i) {
            if (candidate.mutations[i].address == mutation.address) slot = i;
        }
        if (slot == MAX_MUTATIONS) slot = next_random(&random_state) % MAX_MUTATIONS;
        else if (slot == candidate.mutation_count) ++candidate.mutation_count;
        candidate.mutations[slot] = mutation;
    }
    candidate.probe_count = 0;
    for (unsigned i = 0; i < MAX_PROBES; ++i) {
        const uint32_t address = pool[next_random(&random_state) % pool_count].word * 4;
        if (!excluded(address)) candidate.probes[candidate.probe_count++] = address;
    }
}

static int is_float_literal(uint32_t address) {
    unsigned low = 0, high = k_float_literal_count;
    while (low < high) {
        const unsigned middle = (low + high) / 2;
        if (k_float_literals[middle] < address) low = middle + 1;
        else high = middle;
    }
    return low < k_float_literal_count && k_float_literals[low] == address;
}

static void add_to_pool(Input* input) {
    input->own_count = 0;
    unsigned eligible = 0;
    for (unsigned i = 0; i < rom_touch_count && i < 1024; ++i) {
        const uint32_t address = rom_touches[i].word * 4;
        if (address >= STACK_LOW && address < STACK_ARGUMENTS) continue;
        if (is_float_literal(address + 0x80000000u)) continue;
        if (address < STACK_END && address >= STACK_ARGUMENTS + subject->stack_words * 4u) continue;
        ++eligible;
        if (input->own_count < MAX_OWN_TOUCHES) input->own[input->own_count++] = rom_touches[i];
        else if (next_random(&random_state) % eligible < MAX_OWN_TOUCHES) {
            input->own[next_random(&random_state) % MAX_OWN_TOUCHES] = rom_touches[i];
        }
        if (pool_count < 4096) pool[pool_count++] = rom_touches[i];
        else pool[next_random(&random_state) % 4096] = rom_touches[i];
    }
}

static uint8_t reached[MAX_BLOCKS];
static unsigned reached_count;

static unsigned take_blocks(uint32_t rom_generation) {
    unsigned found = 0;
    for (unsigned i = 0; i < subject->block_count && i < MAX_BLOCKS; ++i) {
        if (differential_blocks[physical(subject->blocks[i]) / 4] != rom_generation || reached[i] != 0) continue;
        reached[i] = 1;
        ++found;
    }
    reached_count += found;
    return found;
}

static void report_blocks(int list) {
    printf("%u/%u blocks", reached_count, subject->block_count);
    for (unsigned i = 0; list && i < subject->block_count && i < MAX_BLOCKS; ++i) {
        if (reached[i] == 0) printf(" %08X", subject->blocks[i]);
    }
    printf("\n");
}

static void forget_inputs(void) {
    memset(coverage, 0, sizeof(coverage));
    memset(partial_coverage, 0, sizeof(partial_coverage));
    corpus_count = unfinished_count = pool_count = deepest_touch = 0;
}

static int run_function(unsigned long iterations, int list) {
    memset(reached, 0, sizeof(reached));
    reached_count = 0;
    recomp_context rom_ctx, native_ctx;
    unsigned completed = 0, trapped = 0, exhausted = 0, edges = 0, calls = 0, overlapped = 0;
    random_state = subject->address;
    unsigned long iteration = 0;
    for (; iteration < iterations || (iteration < iterations * EXTENSION && reached_count < subject->block_count); ++iteration) {
        if (iteration % iterations == 0) forget_inputs();
        make_candidate(iteration);
        const Outcome outcome = execute(subject->rom, &candidate, &rom_ctx, EDGE_BUDGET);
        const uint32_t rom_generation = differential_generation;
        const int aliased = mixed_sizes;
        rom_touch_count = touch_count;
        memcpy(rom_touches, touches, touch_count * sizeof(touches[0]));
        for (unsigned i = 0; i < touch_count; ++i) {
            rom_stamp[touches[i].word] = differential_generation;
            rom_value[touches[i].word] = ((uint32_t*)rdram)[touches[i].word];
        }
        undo();
        if (!comparable_outcome(outcome)) {
            if (outcome == EXHAUSTED) ++exhausted;
            else ++trapped;
            const int deeper = rom_touch_count > deepest_touch;
            if (deeper) deepest_touch = rom_touch_count;
            if (take_coverage(partial_coverage) > 0 || deeper) {
                add_to_pool(&candidate);
                unfinished[unfinished_count < MAX_UNFINISHED ? unfinished_count++ : next_random(&random_state) % MAX_UNFINISHED] = candidate;
            }
            if (exhausted > 400 && exhausted > completed * 4) break;
            continue;
        }
        const unsigned found = take_coverage(coverage);
        const unsigned new_blocks = take_blocks(rom_generation);
        rom_event_count = event_count;
        memcpy(rom_events, events, event_count * sizeof(events[0]));
        const Outcome native_outcome = execute(subject->native, &candidate, &native_ctx, EDGE_BUDGET * 8ll);
        for (unsigned i = 0; i < run_edge_count; ++i) run_map[run_edges[i]] = 0;
        unsigned errors = 0;
        quiet = aliased;
        if (native_outcome != outcome) {
            complain("  native stopped with outcome %d\n", native_outcome);
            ++errors;
        } else {
            errors = (outcome == FINISHED ? check_registers(&rom_ctx, &native_ctx) : 0) + check_events() + check_memory(rom_generation);
        }
        if (errors != 0 && aliased) {
            ++overlapped;
            undo();
            continue;
        }
        if (errors != 0) {
            fprintf(stderr, "FAIL %s (%08X) iteration %lu\n", subject->name, subject->address, iteration);
            describe(&candidate);
            undo();
            return 1;
        }
        undo();
        ++completed;
        calls += event_count;
        if (found > 0 && (!aliased || new_blocks > 0)) {
            edges += found;
            add_to_pool(&candidate);
            if (corpus_count < MAX_CORPUS) corpus[corpus_count++] = candidate;
            else corpus[next_random(&random_state) % MAX_CORPUS] = candidate;
        }
    }
    const int inconclusive = completed < iteration / 20 || overlapped > completed / 50;
    printf("%s %s: %u compared, %u features, %u inputs kept, %u calls, %u trapped, %u unbounded, %u overlapped, ",
           inconclusive ? "FAIL (too few usable comparisons)" : "PASS", subject->name, completed, edges, corpus_count,
           calls, trapped, exhausted, overlapped);
    report_blocks(list);
    return inconclusive;
}

static void prepare_memory(const char* path) {
    enum { ROM_START = 0x1000, IMAGE = 0xC78D0, LOAD = 0x400 };
    FILE* file = fopen(path, "rb");
    if (file == NULL || fseek(file, ROM_START, SEEK_SET) != 0) {
        fprintf(stderr, "Cannot read %s\n", path);
        exit(1);
    }
    uint8_t* bytes = malloc(IMAGE);
    rdram = calloc(1, RAM_BYTES + 16);
    assert(bytes != NULL && rdram != NULL && fread(bytes, 1, IMAGE, file) == IMAGE);
    fclose(file);
    for (unsigned i = 0; i < IMAGE; ++i) rdram[(LOAD + i) ^ 3] = bytes[i];
    free(bytes);
    uint64_t state = 1;
    for (unsigned i = 0; i < ARENA_BYTES / 4; ++i) {
        ((uint32_t*)rdram)[ARENA / 4 + i] = pick_value(&state, 0, 4);
    }
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, BUFSIZ);
    if (argc < 2) return 2;
    prepare_memory(argv[1]);
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = on_signal;
    action.sa_flags = SA_NODEFER;
    sigaction(SIGFPE, &action, NULL);
    sigaction(SIGSEGV, &action, NULL);
    const unsigned long forced = argc > 3 ? strtoul(argv[3], NULL, 0) : 0;
    unsigned executed = 0, failed = 0, shard = 0, shards = 1, position = 0;
    const char* only = argc > 2 && strcmp(argv[2], "all") != 0 ? argv[2] : NULL;
    if (only != NULL && sscanf(only, "%u/%u", &shard, &shards) == 2) only = NULL;
    for (unsigned i = 0; i < k_function_count; ++i) {
        subject = &k_functions[i];
        if (subject->native == NULL) continue;
        if (only != NULL ? strcmp(only, subject->name) != 0 : position++ % shards != shard) continue;
        failed += (unsigned)run_function(forced ? forced : 2000 + subject->size * 40ul, only != NULL);
        ++executed;
    }
    printf("%u functions, %u failed\n", executed, failed);
    return executed == 0 || failed != 0;
}
