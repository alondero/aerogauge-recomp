#include "aero_course_record_layout.h"
#include "aero_pak_access.h"
#include "aero_save_layout.h"

enum {
    SAVE_READ_FAILED = 0x1F,
    SAVE_WRITE_FAILED = 0x20,
    SAVE_MEMORY_MISSING = 0x21,
    SAVE_CONTENTS_WRONG = 0x22,

    NAME_LENGTH = 3,
    DEFAULT_TIME_STEP = 5000000,
    KIND_BLOCK_COUNT = 8,
};

typedef enum { RECORDS_DEFAULT, RECORDS_CURRENT } RecordSource;

typedef struct {
    int mask_shift, mask_bits, count_shift, count_bits;
    uint32_t always, count_always, count_limit;
} UnlockLayout;

static const UnlockLayout k_craft_unlocks = {
    CRAFT_UNLOCK_SHIFT, CRAFT_UNLOCK_BITS,    CRAFT_UNLOCK_COUNT_SHIFT, CRAFT_UNLOCK_COUNT_BITS,
    STARTING_CRAFTS,    STARTING_CRAFT_COUNT, UNLOCKABLE_CRAFT_COUNT,
};
static const UnlockLayout k_course_unlocks = {
    COURSE_UNLOCK_SHIFT, COURSE_UNLOCK_BITS,    COURSE_UNLOCK_COUNT_SHIFT, COURSE_UNLOCK_COUNT_BITS,
    STARTING_COURSES,    STARTING_COURSE_COUNT, UNLOCKABLE_COURSE_COUNT,
};

static int32_t write_save(uint8_t* rdram, recomp_context* ctx, int block, gpr source, int bytes) {
    return (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(osEepromLongWrite), PAK_ACCESS_SERIAL_QUEUE, block, source,
                                      bytes);
}

static int32_t read_save(uint8_t* rdram, recomp_context* ctx, int block, gpr destination, int bytes) {
    return (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(osEepromLongRead), PAK_ACCESS_SERIAL_QUEUE, block,
                                      destination, bytes);
}

static uint64_t sum_image(uint8_t* rdram, gpr image) {
    uint64_t sum = 0;
    for (int i = 0; i < SAVE_IMAGE_BYTES; i += 4) sum += (uint32_t)MEM_W(i, image);
    return sum;
}

static gpr image_record(gpr image, int course, int kind, int place) {
    return ADD32(image, ((course * RECORD_KINDS + kind) * RECORD_PLACES + place) * IMAGE_RECORD_SIZE);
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
    MEM_H(IMAGE_UNLOCK_MASK, image) = (int16_t)unlock_mask(word, layout);
    MEM_H(IMAGE_UNLOCK_COUNT, image) = (int16_t)unlock_count(word, layout);
}

static void pack_default_records(uint8_t* rdram) {
    for (int course = 0; course < COURSE_COUNT; ++course) {
        for (int kind = 0; kind < RECORD_KINDS; ++kind) {
            const gpr best = ELEMENT_ADDRESS_W(DEFAULT_TIMES, kind * COURSE_COUNT + course);
            for (int place = 0; place < RECORD_PLACES; ++place) {
                const gpr record = image_record(SAVE_IMAGE, course, kind, place);
                const uint8_t craft = MEM_BU(course * RECORD_PLACES + place, DEFAULT_RECORD_CRAFTS);
                const int first_letter = (uint8_t)(craft - 1) * RECORD_NAME_SIZE;
                const gpr name = ADD32(DEFAULT_NAMES, first_letter);
                MEM_W(IMAGE_TIME, record) = (int32_t)((uint32_t)POINTEE_W(best) + (uint32_t)place * DEFAULT_TIME_STEP);
                MEM_B(IMAGE_CRAFT, record) = (int8_t)craft;
                for (int i = 0; i < NAME_LENGTH; ++i) MEM_B(IMAGE_NAME + i, record) = MEM_B(i, name);
            }
        }
    }
    pack_unlocks(rdram, ADD32(SAVE_IMAGE, IMAGE_CRAFT_UNLOCKS), GLOBAL_W(DEFAULT_CRAFTS), &k_craft_unlocks);
    pack_unlocks(rdram, ADD32(SAVE_IMAGE, IMAGE_COURSE_UNLOCKS), GLOBAL_W(DEFAULT_COURSES), &k_course_unlocks);
}

static void pack_current_records(uint8_t* rdram, gpr image) {
    for (int course = 0; course < COURSE_COUNT; ++course) {
        for (int kind = 0; kind < RECORD_KINDS; ++kind) {
            const gpr records = current_record(course, kind);
            for (int place = 0; place < RECORD_PLACES; ++place) {
                const gpr record = image_record(image, course, kind, place);
                const gpr name = ADD32(records, RECORD_NAMES + place * RECORD_NAME_SIZE);
                MEM_W(IMAGE_TIME, record) = MEM_W(RECORD_TIMES + place * RECORD_TIME_SIZE, records);
                MEM_B(IMAGE_CRAFT, record) = MEM_B(RECORD_CRAFTS + place, records);
                for (int i = 0; i < NAME_LENGTH; ++i) MEM_B(IMAGE_NAME + i, record) = MEM_B(i, name);
            }
        }
    }
    pack_unlocks(rdram, ADD32(image, IMAGE_CRAFT_UNLOCKS), GLOBAL_W(UNLOCKED_CRAFTS), &k_craft_unlocks);
    pack_unlocks(rdram, ADD32(image, IMAGE_COURSE_UNLOCKS), GLOBAL_W(UNLOCKED_COURSES), &k_course_unlocks);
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
    const uint32_t kept = (uint32_t)POINTEE_W(target) & ((1u << layout->count_shift) - 1);
    const uint32_t saved = (uint32_t)MEM_HU(IMAGE_UNLOCK_MASK, image) << layout->mask_shift |
                           (MEM_HU(IMAGE_UNLOCK_COUNT, image) & ((1u << layout->count_bits) - 1))
                               << layout->count_shift;
    const uint32_t defaults = layout->always << layout->mask_shift | layout->count_always << layout->count_shift;
    const int valid = are_unlocks_valid(unlock_mask(saved, layout), unlock_count(saved, layout), layout);
    POINTEE_W(target) = (int32_t)((valid ? saved : defaults) | kept);
    return valid;
}

static uint8_t unpack_records(uint8_t* rdram, gpr image) {
    for (int course = 0; course < COURSE_COUNT; ++course) {
        for (int kind = 0; kind < RECORD_KINDS; ++kind) {
            const gpr records = current_record(course, kind);
            for (int place = 0; place < RECORD_PLACES; ++place) {
                const gpr record = image_record(image, course, kind, place);
                const gpr name = ADD32(records, RECORD_NAMES + place * RECORD_NAME_SIZE);
                MEM_W(RECORD_TIMES + place * RECORD_TIME_SIZE, records) = MEM_W(IMAGE_TIME, record);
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
    if (read_save(rdram, ctx, SAVE_IMAGE_BLOCK, image, SAVE_IMAGE_BYTES) != 0 ||
        read_save(rdram, ctx, SAVE_CHECKSUM_BLOCK, checksums, SAVE_CHECKSUM_BYTES) != 0) {
        error = SAVE_READ_FAILED;
    } else {
        const uint64_t sum = sum_image(rdram, image);
        for (int i = 0; i < SAVE_CHECKSUM_COPIES; ++i) {
            const uint64_t stored = (uint64_t)(uint32_t)MEM_W(i * CHECKSUM_SIZE + CHECKSUM_HIGH, checksums) << 32 |
                                    (uint32_t)MEM_W(i * CHECKSUM_SIZE + CHECKSUM_LOW, checksums);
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
    for (int i = 0; i < SAVE_CHECKSUM_COPIES; ++i) {
        MEM_W(i * CHECKSUM_SIZE + CHECKSUM_HIGH, checksums) = (int32_t)(sum >> 32);
        MEM_W(i * CHECKSUM_SIZE + CHECKSUM_LOW, checksums) = (int32_t)sum;
    }
    const int32_t error = write_save(rdram, ctx, SAVE_CHECKSUM_BLOCK, checksums, SAVE_CHECKSUM_BYTES);
    ctx->r29 = caller_stack;
    return error;
}

static uint8_t verify_image(uint8_t* rdram, recomp_context* ctx) {
    if (read_image(rdram, ctx, CHECK_IMAGE) != PAK_OK) return SAVE_READ_FAILED;
    if (unpack_records(rdram, CHECK_IMAGE) != PAK_OK) return SAVE_CONTENTS_WRONG;
    for (int i = 0; i < SAVE_IMAGE_BYTES; i += 4) {
        if (MEM_W(i, SAVE_IMAGE) != MEM_W(i, CHECK_IMAGE)) return SAVE_CONTENTS_WRONG;
    }
    return PAK_OK;
}

static uint8_t write_image(uint8_t* rdram, recomp_context* ctx, RecordSource source) {
    if (source == RECORDS_CURRENT) pack_current_records(rdram, SAVE_IMAGE);
    else pack_default_records(rdram);
    if (write_save(rdram, ctx, SAVE_IMAGE_BLOCK, SAVE_IMAGE, SAVE_IMAGE_BYTES) != 0) return SAVE_WRITE_FAILED;
    if (write_checksum(rdram, ctx) != 0) return SAVE_WRITE_FAILED;
    return verify_image(rdram, ctx);
}

static uint8_t format_save(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t failed = write_save(rdram, ctx, SAVE_SIGNATURE_BLOCK, GLOBAL_W(SAVE_SIGNATURE), SAVE_SIGNATURE_BYTES);
    const uint8_t error = failed != 0 ? SAVE_WRITE_FAILED : write_image(rdram, ctx, RECORDS_DEFAULT);
    ctx->r29 = caller_stack;
    return error;
}

static uint8_t load_save(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t error = read_image(rdram, ctx, SAVE_IMAGE);
    return error != PAK_OK ? error : unpack_records(rdram, SAVE_IMAGE);
}

static int is_signature(uint8_t* rdram, gpr signature) {
    const gpr expected = GLOBAL_W(SAVE_SIGNATURE);
    for (int i = 0; i < SAVE_SIGNATURE_BYTES; ++i) {
        if (MEM_BU(i, expected) != MEM_BU(i, signature)) return 0;
    }
    return 1;
}

static uint8_t open_save(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, SIGNATURE = 0x24 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr signature = ADD32(ctx->r29, SIGNATURE);
    uint8_t error = SAVE_MEMORY_MISSING;
    if (aero_guest_result(rdram, ctx, AERO_ENTRY(osEepromProbe), PAK_ACCESS_SERIAL_QUEUE, 0, 0, 0) != 0) {
        if (aero_guest_result(rdram, ctx, AERO_ENTRY(osEepromRead), PAK_ACCESS_SERIAL_QUEUE, SAVE_SIGNATURE_BLOCK,
                              signature, 0) != 0) {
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
    const uint8_t shown_error = GLOBAL_BU(SAVE_ERROR);
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    uint8_t result;
    if (shown_error == PAK_OK) {
        aero_begin_menu_pak_access(rdram, ctx);
        result = open_save(rdram, ctx);
        GLOBAL_B(SAVE_ERROR) = (int8_t)result;
        aero_end_menu_pak_access(rdram, ctx);
    } else {
        const gpr showing =
            aero_guest_result(rdram, ctx, AERO_ENTRY(aero_draw_save_error), holder, shown_error, ctx->r6, ctx->r7);
        if (showing == 0) GLOBAL_B(SAVE_ERROR) = PAK_OK;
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
    const int entry = kind * KIND_BLOCK_COUNT + GLOBAL_BU(RECORD_COURSE);
    const gpr records = ELEMENT_ADDRESS_W(SAVE_IMAGE, MEM_BU(entry, RECORD_IMAGE_WORDS));
    return write_save(rdram, ctx, MEM_BU(entry, RECORD_BLOCKS), records, RECORD_PLACES * IMAGE_RECORD_SIZE);
}

static uint8_t write_changed_records(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    int failed = 0;
    aero_begin_pak_access(rdram, ctx);
    if (GLOBAL_BU(SAVE_IMAGE_STALE) != 0) {
        pack_current_records(rdram, SAVE_IMAGE);
        GLOBAL_B(SAVE_IMAGE_STALE) = 0;
    }
    for (int kind = 0; kind < RECORD_KINDS; ++kind) {
        if (MEM_BU(kind, NEW_RECORDS) == 0) continue;
        failed |= write_record_kind(rdram, ctx, kind) != 0;
        MEM_B(kind, NEW_RECORDS) = 0;
    }
    if (GLOBAL_BU(NEW_UNLOCKS) != 0) {
        failed |= write_save(rdram, ctx, SAVE_UNLOCK_BLOCK, ADD32(SAVE_IMAGE, IMAGE_CRAFT_UNLOCKS),
                             SAVE_UNLOCK_BYTES) != 0;
        GLOBAL_B(NEW_UNLOCKS) = 0;
    }
    failed |= write_checksum(rdram, ctx) != 0;
    aero_end_pak_access(rdram, ctx);
    GLOBAL_B(SAVE_IMAGE_STALE) = 1;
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
    const uint8_t step = GLOBAL_BU(SAVE_STEP);
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (step == STEP_WRITE) {
        aero_suspend_frames(rdram, ctx);
        GLOBAL_B(LAST_SAVE_ERROR) = (int8_t)write_changed_records(rdram, ctx);
        aero_resume_frames(rdram, ctx);
        GLOBAL_B(SAVE_STEP) = STEP_LEAVE;
    } else if (step == STEP_LEAVE) {
        if (GLOBAL_BU(LAST_SAVE_ERROR) != PAK_OK) {
            rewrite_save(rdram, ctx, RECORDS_CURRENT);
            GLOBAL_B(LAST_SAVE_ERROR) = PAK_OK;
        }
        GLOBAL_W(SCENE_REQUESTED) = GLOBAL_W(NEXT_SCENE);
        GLOBAL_B(SAVE_STEP) = STEP_WRITE;
    }
    ctx->r29 = caller_stack;
}
