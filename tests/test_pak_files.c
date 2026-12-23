#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pak_operations.h"
#include "recomp.h"

enum {
    MEMORY_SIZE = 0x800000,
    BANK_SIZE = 0x8000,
    BLOCK_BYTES = 0x20,
    BANK_BLOCKS = BANK_SIZE / BLOCK_BYTES,
    PAGE_BLOCKS = 8,
    MAX_PAK_BANKS = 3,
    SELECT_BLOCK = 0x400,
    ERROR_DEVICE_CHANGED = 2,
    ERROR_TRANSFER = 4,
    PAK_CHANNEL_NUMBER = 1,
    OPERATIONS_PER_SCENARIO = 24,
    MAX_NOTE_BYTES = 0x5000,
    ACCESS_LIMIT = 20000,
};

#define GUEST(address) ((gpr)(int32_t)(address))
#define STACK GUEST(0x807FF000u)
#define WORK  GUEST(0x80400000u)
#define QUEUE GUEST(0x80418000u)

enum {
    WORK_PAK = 0x0000,
    WORK_NAME = 0x0100,
    WORK_EXTENSION = 0x0120,
    WORK_RESULT = 0x0140,
    WORK_SECOND_RESULT = 0x0144,
    WORK_DESCRIPTION = 0x0160,
    WORK_DATA = 0x1000,
    WORK_SIZE = 0x10000,
};

typedef struct {
    uint8_t* memory;
    uint8_t image[MAX_PAK_BANKS * BANK_SIZE];
    int banks, selected;
    uint32_t accesses, failing_access, failure, counter;
    uint64_t trace;
    uint32_t result;
} World;

typedef enum { OPEN, CREATE, FIND, READ, WRITE, REMOVE, COUNT, FREE, DESCRIBE, REFRESH, MOUNT, CORRUPT, OPERATIONS } Operation;

typedef struct {
    Operation kind;
    uint32_t company, game, bytes, offset, note, corrupt_at, corrupt_value;
    uint32_t failing_access, failure;
    uint8_t name[16], extension[4];
} Step;

static World worlds[2];
static World* world;
static uint32_t random_state;
static jmp_buf endless_operation;

static uint32_t draw(uint32_t limit) {
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state % limit;
}

static void trace(uint64_t value) { world->trace = (world->trace ^ value) * 0x100000001B3u; }

static int transfer_fails(recomp_context* ctx) {
    if (++world->accesses > ACCESS_LIMIT) longjmp(endless_operation, 1);
    trace((uint32_t)ctx->r4);
    trace((uint32_t)ctx->r5);
    trace((uint16_t)ctx->r6);
    ctx->r2 = world->accesses == world->failing_access ? world->failure : 0;
    return ctx->r2 != 0;
}

static uint8_t* pak_block(uint32_t block) {
    if (block >= BANK_BLOCKS || world->selected >= world->banks) return NULL;
    return world->image + world->selected * BANK_SIZE + block * BLOCK_BYTES;
}

void aero_pak_status(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    transfer_fails(ctx);
}

void aero_pak_read(uint8_t* rdram, recomp_context* ctx) {
    if (transfer_fails(ctx)) return;
    const uint8_t* block = pak_block((uint16_t)ctx->r6);
    for (int i = 0; i < BLOCK_BYTES; ++i) MEM_B(i, ctx->r7) = block != NULL ? block[i] : 0;
}

void aero_pak_write(uint8_t* rdram, recomp_context* ctx) {
    if (transfer_fails(ctx)) return;
    const uint32_t address = (uint16_t)ctx->r6;
    for (int i = 0; i < BLOCK_BYTES; ++i) trace(MEM_BU(i, ctx->r7));
    if (address == SELECT_BLOCK) {
        world->selected = MEM_BU(0, ctx->r7);
        return;
    }
    trace(MEM_W(0x10, ctx->r29) == 1);
    uint8_t* block = pak_block(address);
    for (int i = 0; block != NULL && i < BLOCK_BYTES; ++i) block[i] = MEM_BU(i, ctx->r7);
}

void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx) { (void)rdram, (void)ctx; }
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = 0; }
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = 0; }
void osGetCount_recomp(uint8_t* rdram, recomp_context* ctx) { (void)rdram; ctx->r2 = ++world->counter; }

recomp_func_t* get_function(int32_t address) {
    recomp_func_t* function = pak_dependency((uint32_t)address);
    if (function == NULL) {
        fprintf(stderr, "unexpected call to %08X\n", (uint32_t)address);
        exit(1);
    }
    return function;
}

static void format_bank(uint8_t* image, int bank, int banks) {
    const int first = bank > 0 ? 1 : 3 + banks * 2;
    uint8_t sum = 0;
    for (int copy = 0; copy < 2; ++copy) {
        uint8_t* index = image + (PAGE_BLOCKS + (banks * copy + bank) * PAGE_BLOCKS) * BLOCK_BYTES;
        memset(index, 0, 0x100);
        for (int page = first; page < 0x80; ++page) index[page * 2 + 1] = 3;
        sum = (uint8_t)((0x80 - first) * 3);
        index[1] = sum;
    }
}

static void format_pak(World* target, int banks) {
    static const int k_id_blocks[] = {1, 3, 4, 6};
    uint8_t id[BLOCK_BYTES] = {0};
    uint16_t sum = 0, inverted = 0;
    memset(target->image, 0, sizeof(target->image));
    for (int i = 0; i < 0x18; ++i) id[i] = (uint8_t)draw(256);
    id[0x19] = draw(8) != 0;
    id[0x1A] = (uint8_t)banks;
    for (int i = 0; i < 0x1C; i += 2) {
        const uint16_t half = (uint16_t)(id[i] << 8 | id[i + 1]);
        sum = (uint16_t)(sum + half);
        inverted = (uint16_t)(inverted + (uint16_t)~half);
    }
    id[0x1C] = (uint8_t)(sum >> 8);
    id[0x1D] = (uint8_t)sum;
    id[0x1E] = (uint8_t)(inverted >> 8);
    id[0x1F] = (uint8_t)inverted;
    for (int i = 0; i < 4; ++i) memcpy(target->image + k_id_blocks[i] * BLOCK_BYTES, id, BLOCK_BYTES);
    for (int bank = 0; bank < banks; ++bank) format_bank(target->image, bank, banks);
}

static Step draw_step(int number) {
    static const Operation k_common[] = {CREATE, CREATE, CREATE, WRITE, READ, REMOVE, CORRUPT};
    Step step = {0};
    step.kind = number == 0 ? OPEN : draw(2) ? k_common[draw(7)] : (Operation)draw(OPERATIONS);
    step.company = draw(20) == 0 ? 0 : 1 + draw(8) / 7;
    step.game = draw(20) == 0 ? 0 : 0x4E410000u + draw(2);
    step.bytes = draw(8) == 0 ? draw(0x20000) : draw(MAX_NOTE_BYTES);
    if (step.kind == READ || step.kind == WRITE) step.bytes &= draw(16) == 0 ? ~0u : ~0x1Fu;
    step.offset = draw(16) == 0 ? draw(64) - 32 : draw(0x40) * BLOCK_BYTES;
    step.note = draw(16) == 0 ? draw(20) - 2 : draw(3);
    step.failing_access = draw(8) == 0 ? 1 + draw(60) : 0;
    step.failure = draw(2) ? ERROR_DEVICE_CHANGED : ERROR_TRANSFER;
    step.name[0] = (uint8_t)(1 + draw(2));
    step.name[15] = draw(8) == 0;
    step.extension[3] = draw(8) == 0;
    static const uint32_t k_index_bytes = 0x500;
    step.corrupt_at = draw(4) == 0 ? draw(0x700) : 0x100 + draw(k_index_bytes);
    step.corrupt_value = draw(3) == 0 ? draw(256) : draw(8);
    return step;
}

static int has_circular_links(void) {
    const uint8_t* pak = worlds[0].image;
    const int first = 3 + worlds[0].banks * 2;
    for (int index = 0; index < worlds[0].banks * 2; ++index) {
        const uint8_t* links = pak + (PAGE_BLOCKS + index * PAGE_BLOCKS) * BLOCK_BYTES;
        for (int start = 0; start < 0x100; ++start) {
            int page = start, steps = 0;
            while (steps <= 0x100 && (links[page * 2] << 8 | links[page * 2 + 1]) >= first) {
                page = links[page * 2 + 1];
                ++steps;
            }
            if (steps > 0x100) return 1;
        }
    }
    return 0;
}

static void call(recomp_func_t* function, recomp_context* ctx) {
    if (setjmp(endless_operation) == 0) function(world->memory, ctx);
    else ctx->r2 = 0;
    world->result = (uint32_t)ctx->r2;
    trace(world->result);
}

static void put_arguments(recomp_context* ctx, const Step* step, gpr last, uint32_t bytes) {
    uint8_t* rdram = world->memory;
    ctx->r4 = WORK;
    ctx->r5 = step->company;
    ctx->r6 = GUEST(step->game);
    ctx->r7 = step->kind == FIND && step->bytes % 3 == 0 ? 0 : WORK + WORK_NAME;
    MEM_W(0x10, ctx->r29) = step->kind == FIND && step->bytes % 5 == 0 ? 0 : (int32_t)(WORK + WORK_EXTENSION);
    MEM_W(0x14, ctx->r29) = step->kind == CREATE ? (int32_t)bytes : (int32_t)last;
    MEM_W(0x18, ctx->r29) = (int32_t)last;
}

static void run_step(const PakOperations* operations, const Step* step) {
    uint8_t* rdram = world->memory;
    recomp_context ctx = {0};
    ctx.r29 = STACK;
    ctx.r4 = WORK;
    world->accesses = 0;
    world->failing_access = step->failing_access;
    world->failure = step->failure;
    for (int i = 0; i < 16; ++i) MEM_B(WORK_NAME + i, WORK) = step->name[i];
    for (int i = 0; i < 4; ++i) MEM_B(WORK_EXTENSION + i, WORK) = step->extension[i];
    const gpr result = WORK + WORK_RESULT;
    switch (step->kind) {
        case MOUNT:
        case OPEN:
            ctx.r4 = QUEUE;
            ctx.r5 = WORK;
            ctx.r6 = PAK_CHANNEL_NUMBER;
            call(step->kind == MOUNT ? operations->mount : operations->open, &ctx);
            break;
        case CREATE:
            put_arguments(&ctx, step, result, step->bytes);
            call(operations->create, &ctx);
            break;
        case FIND:
            put_arguments(&ctx, step, result, 0);
            call(operations->find, &ctx);
            break;
        case REMOVE:
            put_arguments(&ctx, step, 0, 0);
            call(operations->remove, &ctx);
            break;
        case READ:
        case WRITE:
            ctx.r5 = GUEST(step->note);
            ctx.r6 = step->kind == WRITE;
            ctx.r7 = GUEST(step->offset);
            MEM_W(0x10, STACK) = (int32_t)step->bytes;
            MEM_W(0x14, STACK) = (int32_t)(WORK + WORK_DATA);
            call(operations->transfer, &ctx);
            break;
        case COUNT:
            ctx.r5 = result;
            ctx.r6 = WORK + WORK_SECOND_RESULT;
            call(operations->count, &ctx);
            break;
        case FREE:
            ctx.r5 = result;
            call(operations->free_bytes, &ctx);
            break;
        case DESCRIBE:
            ctx.r5 = GUEST(step->note);
            ctx.r6 = WORK + WORK_DESCRIPTION;
            call(operations->describe, &ctx);
            break;
        case REFRESH:
            call(operations->refresh, &ctx);
            break;
        default:
            world->image[step->corrupt_at] = (uint8_t)step->corrupt_value;
            if (step->corrupt_value % 2) {
                world->image[step->corrupt_at + 0x100 * world->banks] = (uint8_t)step->corrupt_value;
            }
            break;
    }
}

static int same_worlds(void) {
    const uint8_t* rom = worlds[0].memory + (WORK - GUEST(0x80000000u));
    const uint8_t* native = worlds[1].memory + (WORK - GUEST(0x80000000u));
    return worlds[0].trace == worlds[1].trace && memcmp(rom, native, WORK_SIZE) == 0 &&
           memcmp(worlds[0].image, worlds[1].image, sizeof(worlds[0].image)) == 0;
}

static void begin_scenario(uint32_t seed) {
    random_state = seed * 2654435761u | 1;
    const int banks = draw(3) == 0 ? 1 + (int)draw(MAX_PAK_BANKS) : 1;
    format_pak(&worlds[0], banks);
    memcpy(worlds[1].image, worlds[0].image, sizeof(worlds[0].image));
    for (int i = 0; i < 2; ++i) {
        uint8_t* work = worlds[i].memory + (WORK - GUEST(0x80000000u));
        memset(work, 0, WORK_DATA);
        for (int j = WORK_DATA; j < WORK_SIZE; ++j) work[j] = (uint8_t)(j * 37 + seed);
        memset(worlds[i].memory + (STACK - GUEST(0x80000000u)) - 0x1000, (int)seed, 0x1000);
        worlds[i].banks = banks;
        worlds[i].selected = 0;
        worlds[i].trace = 0xCBF29CE484222325u;
    }
}

int main(int argc, char** argv) {
    const uint32_t scenarios = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 0) : 4000;
    uint32_t outcomes[OPERATIONS][16] = {0};
    for (int i = 0; i < 2; ++i) worlds[i].memory = calloc(1, MEMORY_SIZE);
    for (uint32_t seed = 1; seed <= scenarios; ++seed) {
        begin_scenario(seed);
        for (int number = 0; number < OPERATIONS_PER_SCENARIO; ++number) {
            Step step = draw_step(number);
            if (step.kind == MOUNT && native_pak_operations.mount == NULL) step.kind = OPEN;
            if (step.kind == DESCRIBE && has_circular_links()) step.kind = OPEN;
            const PakOperations* sides[] = {&rom_pak_operations, &native_pak_operations};
            for (int i = 0; i < 2; ++i) {
                world = &worlds[i];
                run_step(sides[i], &step);
            }
            if (!same_worlds()) {
                printf("FAIL scenario %u step %d operation %d\n", seed, number, step.kind);
                return 1;
            }
            if (step.kind != CORRUPT) ++outcomes[step.kind][worlds[0].result & 15];
        }
    }
    for (int kind = 0; kind < CORRUPT; ++kind) {
        printf("operation %d results:", kind);
        for (int result = 0; result < 16; ++result) printf(" %u", outcomes[kind][result]);
        putchar('\n');
    }
    printf("PASS %u Controller Pak scenarios\n", scenarios);
    return 0;
}
