#include "aero_pak_access.h"

#define SAVE_ERROR            AERO_GUEST(0x80092D50u, 0x80090CB0u)
#define SAVE_STEP             AERO_GUEST(0x80092D54u, 0x80090CB4u)
#define SAVE_IMAGE_STALE      AERO_GUEST(0x80092D58u, 0x80090CB8u)
#define SAVE_SIGNATURE        AERO_GUEST(0x80092D44u, 0x80090CA4u)
#define DEFAULT_CRAFTS        AERO_GUEST(0x80092D48u, 0x80090CA8u)
#define DEFAULT_COURSES       AERO_GUEST(0x80092D4Cu, 0x80090CACu)
#define DEFAULT_TIMES         AERO_GUEST(0x800987BCu, 0x8009602Cu)
#define DEFAULT_RECORD_CRAFTS AERO_GUEST(0x800987ECu, 0x8009605Cu)
#define DEFAULT_NAMES         AERO_GUEST(0x8009880Cu, 0x8009607Cu)
#define RECORD_BLOCKS         AERO_GUEST(0x80098820u, 0x80096090u)
#define RECORD_IMAGE_WORDS    AERO_GUEST(0x80098830u, 0x800960A0u)
#define UNLOCKED_CRAFTS       AERO_GUEST(0x8008B4A8u, 0x8008B058u)
#define UNLOCKED_COURSES      AERO_GUEST(0x8008B4ACu, 0x8008B05Cu)
#define COURSE_RECORDS        AERO_GUEST(0x8008B4B0u, 0x8008B060u)
#define NEXT_SCENE            AERO_GUEST(0x8019E0F0u, 0x8019B0F0u)
#define NEW_RECORDS           AERO_GUEST(0x8019E0F4u, 0x8019B0F4u)
#define NEW_UNLOCKS           AERO_GUEST(0x8019E0F6u, 0x8019B0F6u)
#define RECORD_COURSE         AERO_GUEST(0x8019FC10u, 0x8019CC10u)
#define SAVE_IMAGE            AERO_GUEST(0x8019FC18u, 0x8019CC18u)
#define CHECK_IMAGE           AERO_GUEST(0x8019FE00u, 0x8019CE00u)
#define LAST_SAVE_ERROR       AERO_GUEST(0x8019FFE8u, 0x8019CFE8u)
#define SCENE_REQUESTED       AERO_GUEST(0x8013FF84u, 0x8013D004u)

#define SHOW_SAVE_ERROR       AERO_ADDR(0x80055B80u, 0x800565ECu)

enum {
    SAVE_READ_FAILED = 0x1F,
    SAVE_WRITE_FAILED = 0x20,
    SAVE_MEMORY_MISSING = 0x21,
    SAVE_CONTENTS_WRONG = 0x22,

    SIGNATURE_BLOCK = 0,
    SIGNATURE_BYTES = 8,
    CHECKSUM_BLOCK = 1,
    CHECKSUM_COPIES = 2,
    CHECKSUM_BYTES = 0x10,
    IMAGE_BLOCK = 3,
    IMAGE_BYTES = 0x1E8,
    UNLOCK_BLOCK = 0x3F,
    UNLOCK_BYTES = 8,

    COURSE_COUNT = 6,
    RECORD_KINDS = 2,
    PLACE_COUNT = 5,
    NAME_LENGTH = 3,

    COURSE_RECORD_SIZE = 0x60,
    RECORD_KIND_SIZE = 0x30,
    RECORD_TIMES = 0x00,
    RECORD_CRAFTS = 0x14,
    RECORD_NAMES = 0x19,

    IMAGE_RECORD_SIZE = 8,
    IMAGE_TIME = 0,
    IMAGE_CRAFT = 4,
    IMAGE_NAME = 5,
    IMAGE_CRAFT_UNLOCKS = 0x1E0,
    IMAGE_COURSE_UNLOCKS = 0x1E4,

    DEFAULT_TIME_STEP = 5000000,
    KIND_BLOCK_COUNT = 8,
};

typedef enum { RECORDS_DEFAULT, RECORDS_CURRENT } RecordSource;

typedef struct {
    int mask_shift, mask_bits, count_shift, count_bits;
    uint32_t always, count_always, count_limit;
} UnlockLayout;

static const UnlockLayout k_craft_unlocks = {22, 10, 18, 4, 0x3E, 5, 10};
static const UnlockLayout k_course_unlocks = {26, 6, 23, 3, 0x0F, 4, 6};

static int32_t write_save(uint8_t* rdram, recomp_context* ctx, int block, gpr source, int bytes) {
    return (int32_t)aero_guest_result(rdram, ctx, SDK_OS_EEPROM_LONG_WRITE, SERIAL_QUEUE, block, source, bytes);
}

static int32_t read_save(uint8_t* rdram, recomp_context* ctx, int block, gpr destination, int bytes) {
    return (int32_t)aero_guest_result(rdram, ctx, SDK_OS_EEPROM_LONG_READ, SERIAL_QUEUE, block, destination, bytes);
}

static uint64_t sum_image(uint8_t* rdram, gpr image) {
    uint64_t sum = 0;
    for (int i = 0; i < IMAGE_BYTES; i += 4) sum += (uint32_t)MEM_W(i, image);
    return sum;
}

static gpr image_record(gpr image, int course, int kind, int place) {
    return ADD32(image, ((course * RECORD_KINDS + kind) * PLACE_COUNT + place) * IMAGE_RECORD_SIZE);
}

static gpr current_record(int course, int kind) {
    return ADD32(COURSE_RECORDS, course * COURSE_RECORD_SIZE + kind * RECORD_KIND_SIZE);
}

static uint32_t unlock_mask(uint32_t word, const UnlockLayout* layout) {
    return word >> layout->mask_shift & ((1u << layout->mask_bits) - 1);
}

static uint32_t unlock_count(uint32_t word, const UnlockLayout* layout) {
    return word >> layout->count_shift & ((1u << layout->count_bits) - 1);
}

static void pack_unlocks(uint8_t* rdram, gpr image, uint32_t word, const UnlockLayout* layout) {
    MEM_H(0, image) = (int16_t)unlock_mask(word, layout);
    MEM_H(2, image) = (int16_t)unlock_count(word, layout);
}

static void pack_default_records(uint8_t* rdram) {
    for (int course = 0; course < COURSE_COUNT; ++course) {
        for (int kind = 0; kind < RECORD_KINDS; ++kind) {
            const gpr best = ADD32(DEFAULT_TIMES, (kind * COURSE_COUNT + course) * 4);
            for (int place = 0; place < PLACE_COUNT; ++place) {
                const gpr record = image_record(SAVE_IMAGE, course, kind, place);
                const uint8_t craft = MEM_BU(course * PLACE_COUNT + place, DEFAULT_RECORD_CRAFTS);
                const gpr name = ADD32(DEFAULT_NAMES, (uint8_t)(craft - 1) * 4);
                MEM_W(IMAGE_TIME, record) = (int32_t)((uint32_t)MEM_W(0, best) + (uint32_t)place * DEFAULT_TIME_STEP);
                MEM_B(IMAGE_CRAFT, record) = (int8_t)craft;
                for (int i = 0; i < NAME_LENGTH; ++i) MEM_B(IMAGE_NAME + i, record) = MEM_B(i, name);
            }
        }
    }
    pack_unlocks(rdram, ADD32(SAVE_IMAGE, IMAGE_CRAFT_UNLOCKS), MEM_W(0, DEFAULT_CRAFTS), &k_craft_unlocks);
    pack_unlocks(rdram, ADD32(SAVE_IMAGE, IMAGE_COURSE_UNLOCKS), MEM_W(0, DEFAULT_COURSES), &k_course_unlocks);
}

static void pack_current_records(uint8_t* rdram, gpr image) {
    for (int course = 0; course < COURSE_COUNT; ++course) {
        for (int kind = 0; kind < RECORD_KINDS; ++kind) {
            const gpr records = current_record(course, kind);
            for (int place = 0; place < PLACE_COUNT; ++place) {
                const gpr record = image_record(image, course, kind, place);
                const gpr name = ADD32(records, RECORD_NAMES + place * 4);
                MEM_W(IMAGE_TIME, record) = MEM_W(RECORD_TIMES + place * 4, records);
                MEM_B(IMAGE_CRAFT, record) = MEM_B(RECORD_CRAFTS + place, records);
                for (int i = 0; i < NAME_LENGTH; ++i) MEM_B(IMAGE_NAME + i, record) = MEM_B(i, name);
            }
        }
    }
    pack_unlocks(rdram, ADD32(image, IMAGE_CRAFT_UNLOCKS), MEM_W(0, UNLOCKED_CRAFTS), &k_craft_unlocks);
    pack_unlocks(rdram, ADD32(image, IMAGE_COURSE_UNLOCKS), MEM_W(0, UNLOCKED_COURSES), &k_course_unlocks);
}

static uint32_t count_bits(uint32_t value) {
    uint32_t count = 0;
    for (; value != 0; value >>= 1) count += value & 1;
    return count;
}

static int are_unlocks_valid(uint32_t mask, uint32_t count, const UnlockLayout* layout) {
    return (mask & layout->always) == layout->always && count >= layout->count_always &&
           count <= layout->count_limit && count == count_bits(mask);
}

static int unpack_unlocks(uint8_t* rdram, gpr image, gpr target, const UnlockLayout* layout) {
    const uint32_t kept = (uint32_t)MEM_W(0, target) & ((1u << layout->count_shift) - 1);
    const uint32_t saved = (uint32_t)MEM_HU(0, image) << layout->mask_shift |
                           (MEM_HU(2, image) & ((1u << layout->count_bits) - 1)) << layout->count_shift;
    const uint32_t defaults = layout->always << layout->mask_shift | layout->count_always << layout->count_shift;
    const int valid = are_unlocks_valid(unlock_mask(saved, layout), unlock_count(saved, layout), layout);
    MEM_W(0, target) = (int32_t)((valid ? saved : defaults) | kept);
    return valid;
}

static uint8_t unpack_records(uint8_t* rdram, gpr image) {
    for (int course = 0; course < COURSE_COUNT; ++course) {
        for (int kind = 0; kind < RECORD_KINDS; ++kind) {
            const gpr records = current_record(course, kind);
            for (int place = 0; place < PLACE_COUNT; ++place) {
                const gpr record = image_record(image, course, kind, place);
                const gpr name = ADD32(records, RECORD_NAMES + place * 4);
                MEM_W(RECORD_TIMES + place * 4, records) = MEM_W(IMAGE_TIME, record);
                MEM_B(RECORD_CRAFTS + place, records) = MEM_B(IMAGE_CRAFT, record);
                for (int i = 0; i < NAME_LENGTH; ++i) MEM_B(i, name) = MEM_B(IMAGE_NAME + i, record);
                MEM_B(NAME_LENGTH, name) = 0;
            }
        }
    }
    unpack_unlocks(rdram, ADD32(image, IMAGE_CRAFT_UNLOCKS), UNLOCKED_CRAFTS, &k_craft_unlocks);
    const int valid = unpack_unlocks(rdram, ADD32(image, IMAGE_COURSE_UNLOCKS), UNLOCKED_COURSES, &k_course_unlocks);
    return valid ? PAK_OK : SAVE_CONTENTS_WRONG;
}

static uint8_t read_image(uint8_t* rdram, recomp_context* ctx, gpr image) {
    enum { FRAME = 0x40, CHECKSUMS = 0x28 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr checksums = ADD32(ctx->r29, CHECKSUMS);
    uint8_t error = PAK_OK;
    if (read_save(rdram, ctx, IMAGE_BLOCK, image, IMAGE_BYTES) != 0 ||
        read_save(rdram, ctx, CHECKSUM_BLOCK, checksums, CHECKSUM_BYTES) != 0) {
        error = SAVE_READ_FAILED;
    } else {
        const uint64_t sum = sum_image(rdram, image);
        for (int i = 0; i < CHECKSUM_COPIES; ++i) {
            const uint64_t stored = (uint64_t)(uint32_t)MEM_W(i * 8, checksums) << 32 |
                                    (uint32_t)MEM_W(i * 8 + 4, checksums);
            if (stored != sum) error = SAVE_CONTENTS_WRONG;
        }
    }
    ctx->r29 = caller_stack;
    return error;
}

static int32_t write_checksum(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, CHECKSUMS = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr checksums = ADD32(ctx->r29, CHECKSUMS);
    const uint64_t sum = sum_image(rdram, SAVE_IMAGE);
    for (int i = 0; i < CHECKSUM_COPIES; ++i) {
        MEM_W(i * 8, checksums) = (int32_t)(sum >> 32);
        MEM_W(i * 8 + 4, checksums) = (int32_t)sum;
    }
    const int32_t error = write_save(rdram, ctx, CHECKSUM_BLOCK, checksums, CHECKSUM_BYTES);
    ctx->r29 = caller_stack;
    return error;
}

static uint8_t verify_image(uint8_t* rdram, recomp_context* ctx) {
    if (read_image(rdram, ctx, CHECK_IMAGE) != PAK_OK) return SAVE_READ_FAILED;
    if (unpack_records(rdram, CHECK_IMAGE) != PAK_OK) return SAVE_CONTENTS_WRONG;
    for (int i = 0; i < IMAGE_BYTES; i += 4) {
        if (MEM_W(i, SAVE_IMAGE) != MEM_W(i, CHECK_IMAGE)) return SAVE_CONTENTS_WRONG;
    }
    return PAK_OK;
}

static uint8_t write_image(uint8_t* rdram, recomp_context* ctx, RecordSource source) {
    if (source == RECORDS_CURRENT) pack_current_records(rdram, SAVE_IMAGE);
    else pack_default_records(rdram);
    if (write_save(rdram, ctx, IMAGE_BLOCK, SAVE_IMAGE, IMAGE_BYTES) != 0) return SAVE_WRITE_FAILED;
    if (write_checksum(rdram, ctx) != 0) return SAVE_WRITE_FAILED;
    return verify_image(rdram, ctx);
}

static uint8_t format_save(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t failed = write_save(rdram, ctx, SIGNATURE_BLOCK, MEM_W(0, SAVE_SIGNATURE), SIGNATURE_BYTES);
    const uint8_t error = failed != 0 ? SAVE_WRITE_FAILED : write_image(rdram, ctx, RECORDS_DEFAULT);
    ctx->r29 = caller_stack;
    return error;
}

static uint8_t load_save(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t error = read_image(rdram, ctx, SAVE_IMAGE);
    return error != PAK_OK ? error : unpack_records(rdram, SAVE_IMAGE);
}

static int is_signature(uint8_t* rdram, gpr signature) {
    const gpr expected = MEM_W(0, SAVE_SIGNATURE);
    for (int i = 0; i < SIGNATURE_BYTES; ++i) {
        if (MEM_BU(i, expected) != MEM_BU(i, signature)) return 0;
    }
    return 1;
}

static uint8_t open_save(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, SIGNATURE = 0x24 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr signature = ADD32(ctx->r29, SIGNATURE);
    uint8_t error = SAVE_MEMORY_MISSING;
    if (aero_guest_result(rdram, ctx, SDK_OS_EEPROM_PROBE, SERIAL_QUEUE, 0, 0, 0) != 0) {
        if (aero_guest_result(rdram, ctx, SDK_OS_EEPROM_READ, SERIAL_QUEUE, SIGNATURE_BLOCK, signature, 0) != 0) {
            error = SAVE_READ_FAILED;
        } else if (is_signature(rdram, signature)) {
            error = load_save(rdram, ctx);
        } else {
            error = format_save(rdram, ctx) != PAK_OK ? SAVE_WRITE_FAILED : PAK_OK;
        }
    }
    ctx->r29 = caller_stack;
    return error;
}

void aero_check_save(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    const uint8_t shown_error = MEM_BU(0, SAVE_ERROR);
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    uint8_t result;
    if (shown_error == PAK_OK) {
        aero_begin_menu_pak_access(rdram, ctx);
        result = open_save(rdram, ctx);
        MEM_B(0, SAVE_ERROR) = (int8_t)result;
        aero_end_menu_pak_access(rdram, ctx);
    } else {
        const gpr showing = aero_guest_result(rdram, ctx, SHOW_SAVE_ERROR, holder, shown_error, ctx->r6, ctx->r7);
        if (showing == 0) MEM_B(0, SAVE_ERROR) = PAK_OK;
        result = (uint8_t)showing;
    }
    ctx->r2 = result;
    ctx->r29 = caller_stack;
}

void aero_format_save(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = format_save(rdram, ctx); }
void aero_read_save_image(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = read_image(rdram, ctx, ctx->r4); }
void aero_load_save(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = load_save(rdram, ctx); }
void aero_pack_current_records(uint8_t* rdram, recomp_context* ctx) { pack_current_records(rdram, ctx->r4); }
void aero_unpack_records(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = unpack_records(rdram, ctx->r4); }

void aero_pack_default_records(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    pack_default_records(rdram);
}

static int32_t write_record_kind(uint8_t* rdram, recomp_context* ctx, int kind) {
    const int entry = kind * KIND_BLOCK_COUNT + MEM_BU(0, RECORD_COURSE);
    const gpr records = ADD32(SAVE_IMAGE, MEM_BU(entry, RECORD_IMAGE_WORDS) * 4);
    return write_save(rdram, ctx, MEM_BU(entry, RECORD_BLOCKS), records, PLACE_COUNT * IMAGE_RECORD_SIZE);
}

static uint8_t write_changed_records(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    int failed = 0;
    aero_begin_pak_access(rdram, ctx);
    if (MEM_BU(0, SAVE_IMAGE_STALE) != 0) {
        pack_current_records(rdram, SAVE_IMAGE);
        MEM_B(0, SAVE_IMAGE_STALE) = 0;
    }
    for (int kind = 0; kind < RECORD_KINDS; ++kind) {
        if (MEM_BU(kind, NEW_RECORDS) == 0) continue;
        failed |= write_record_kind(rdram, ctx, kind) != 0;
        MEM_B(kind, NEW_RECORDS) = 0;
    }
    if (MEM_BU(0, NEW_UNLOCKS) != 0) {
        failed |= write_save(rdram, ctx, UNLOCK_BLOCK, ADD32(SAVE_IMAGE, IMAGE_CRAFT_UNLOCKS), UNLOCK_BYTES) != 0;
        MEM_B(0, NEW_UNLOCKS) = 0;
    }
    failed |= write_checksum(rdram, ctx) != 0;
    aero_end_pak_access(rdram, ctx);
    MEM_B(0, SAVE_IMAGE_STALE) = 1;
    ctx->r29 = caller_stack;
    return failed ? SAVE_WRITE_FAILED : PAK_OK;
}

static uint8_t rewrite_save(uint8_t* rdram, recomp_context* ctx, RecordSource source) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_begin_menu_pak_access(rdram, ctx);
    const uint8_t error = write_image(rdram, ctx, source);
    aero_end_menu_pak_access(rdram, ctx);
    ctx->r29 = caller_stack;
    return error;
}

void aero_write_changed_records(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = write_changed_records(rdram, ctx);
}

void aero_rewrite_save(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = rewrite_save(rdram, ctx, (uint8_t)ctx->r4 != 0 ? RECORDS_CURRENT : RECORDS_DEFAULT);
}

void aero_run_save_scene(uint8_t* rdram, recomp_context* ctx) {
    enum { STEP_WRITE = 0, STEP_LEAVE = 1 };
    const uint8_t step = MEM_BU(0, SAVE_STEP);
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (step == STEP_WRITE) {
        aero_suspend_frames(rdram, ctx);
        MEM_B(0, LAST_SAVE_ERROR) = (int8_t)write_changed_records(rdram, ctx);
        aero_resume_frames(rdram, ctx);
        MEM_B(0, SAVE_STEP) = STEP_LEAVE;
    } else if (step == STEP_LEAVE) {
        if (MEM_BU(0, LAST_SAVE_ERROR) != PAK_OK) {
            rewrite_save(rdram, ctx, RECORDS_CURRENT);
            MEM_B(0, LAST_SAVE_ERROR) = PAK_OK;
        }
        MEM_W(0, SCENE_REQUESTED) = MEM_W(0, NEXT_SCENE);
        MEM_B(0, SAVE_STEP) = STEP_WRITE;
    }
    ctx->r29 = caller_stack;
}
