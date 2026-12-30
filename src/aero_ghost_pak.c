#include "aero_ghost_layout.h"
#include "aero_menu_sprite.h"
#include "aero_pak_access.h"
#include "aero_race.h"

enum {
    SAVE_NOTE_PAGES = 0x5D,
    PAGE_BYTES = 0x100,

    GHOST_COUNT = 2,
    GHOST_BYTES = 0x2DE0,
    GHOST_SAMPLE_PAIR_BYTES = 4,
    GHOST_SAMPLE_PAIRS = GHOST_BYTES / GHOST_SAMPLE_PAIR_BYTES,
    FIRST_GHOST_OFFSET = 0x100,
    SECOND_GHOST_OFFSET = 0x2F00,

    STEP_CONTINUES = 0,
    STEP_FAILED = 1,
};

typedef enum { NOTE_READ = 0, NOTE_WRITE = 1 } NoteDirection;
typedef struct { int32_t offset; uint8_t index; } GhostSlot;

static uint8_t open_save_pak(uint8_t* rdram, recomp_context* ctx, uint8_t channel) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr error = ADD32(PAK_MENU_STATE, PAK_ERROR_CODE);
    POINTEE_H(error) = (int16_t)aero_open_pak_channel(rdram, ctx, PAK_ACCESS_SERIAL_QUEUE, PAK_MENU_STATE, channel,
                                                     GHOST_PAK_OPEN_MESSAGE);
    if (POINTEE_HU(error) == PAK_CHANGED) {
        POINTEE_H(error) = (int16_t)aero_open_pak_channel(rdram, ctx, PAK_ACCESS_SERIAL_QUEUE, PAK_MENU_STATE, channel,
                                                         GHOST_PAK_OPEN_MESSAGE);
    } else if (POINTEE_HU(error) != PAK_OK) {
        GLOBAL_H(SAVE_PAK_READY) = 0;
    }
    ctx->r29 = caller_stack;
    return (uint8_t)POINTEE_HU(error);
}

static int32_t find_save_note(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18, SUFFIX = 0x10, NUMBER = 0x14 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(SUFFIX, ctx->r29) = (int32_t)ADD32(CONTROLLER_SAVE_NOTE, NOTE_SUFFIX);
    MEM_W(NUMBER, ctx->r29) = (int32_t)ADD32(PAK_MENU_STATE, PAK_NOTE_NUMBER);
    const int32_t error = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_find_pak_note), PAK_MENU_STATE,
                                                     MEM_HU(NOTE_COMPANY_CODE, CONTROLLER_SAVE_NOTE),
                                                     MEM_W(NOTE_GAME_CODE, CONTROLLER_SAVE_NOTE),
                                                     ADD32(CONTROLLER_SAVE_NOTE, NOTE_NAME));
    ctx->r29 = caller_stack;
    return error;
}

static int32_t create_save_note(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, SUFFIX = 0x10, BYTES = 0x14, NUMBER = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(SUFFIX, ctx->r29) = (int32_t)ADD32(CONTROLLER_SAVE_NOTE, NOTE_SUFFIX);
    MEM_W(BYTES, ctx->r29) = MEM_W(NOTE_BYTES, CONTROLLER_SAVE_NOTE);
    MEM_W(NUMBER, ctx->r29) = (int32_t)ADD32(PAK_MENU_STATE, PAK_NOTE_NUMBER);
    const int32_t error = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_create_pak_note), PAK_MENU_STATE,
                                                     MEM_HU(NOTE_COMPANY_CODE, CONTROLLER_SAVE_NOTE),
                                                     MEM_W(NOTE_GAME_CODE, CONTROLLER_SAVE_NOTE),
                                                     ADD32(CONTROLLER_SAVE_NOTE, NOTE_NAME));
    ctx->r29 = caller_stack;
    return error;
}

static int32_t transfer_save_note(uint8_t* rdram, recomp_context* ctx, NoteDirection direction, int32_t offset,
                                  int32_t bytes, gpr buffer) {
    enum { FRAME = 0x18, BYTES = 0x10, BUFFER = 0x14 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(BYTES, ctx->r29) = bytes;
    MEM_W(BUFFER, ctx->r29) = (int32_t)buffer;
    const int32_t error = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_transfer_pak_note), PAK_MENU_STATE,
                                                     MEM_W(PAK_NOTE_NUMBER, PAK_MENU_STATE), direction, offset);
    ctx->r29 = caller_stack;
    return error;
}

static void describe_notes(uint8_t* rdram, recomp_context* ctx) {
    for (int i = 0; i < PAK_NOTE_COUNT; ++i) {
        MEM_W(PAK_NOTE_ERRORS + i * PAK_NOTE_ERROR_SIZE, PAK_MENU_STATE) = (int32_t)aero_guest_result(
            rdram, ctx, AERO_ENTRY(aero_describe_pak_note), PAK_MENU_STATE, i, aero_pak_note(PAK_MENU_STATE, i), 0);
    }
}

static int is_save_header(uint8_t* rdram) {
    for (int i = 0; i < HEADER_TITLE_LENGTH; ++i) {
        if (MEM_BU(i, DEFAULT_HEADER) != MEM_BU(i, PAK_GHOST_HEADER)) return 0;
    }
    return 1;
}

static void copy_words(uint8_t* rdram, gpr destination, gpr source, int count) {
    for (int i = 0; i < count; ++i) ELEMENT_W(destination, i) = ELEMENT_W(source, i);
}

static uint8_t read_save_header(uint8_t* rdram, recomp_context* ctx) {
    if (transfer_save_note(rdram, ctx, NOTE_READ, 0, HEADER_BYTES, PAK_GHOST_HEADER) != PAK_OK) return ERROR_READ;
    return is_save_header(rdram) ? PAK_OK : ERROR_OTHER_CONTENTS;
}

static uint8_t find_ghosts(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38, UNSET_RESULT = 0x36 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t missing = find_save_note(rdram, ctx);
    uint8_t error = missing == PAK_NOTE_NOT_FOUND ? PAK_NOTE_NOT_FOUND : MEM_BU(UNSET_RESULT, ctx->r29);
    if (missing == PAK_OK) {
        describe_notes(rdram, ctx);
        error = read_save_header(rdram, ctx);
        if (error == PAK_OK) copy_words(rdram, KNOWN_CHECKSUMS, ADD32(PAK_GHOST_HEADER, HEADER_CHECKSUMS), 4);
    }
    ctx->r29 = caller_stack;
    return error;
}

static void copy_text(uint8_t* rdram, recomp_context* ctx, gpr destination, gpr source) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_copy_string), destination, source, 0, 0);
}

static void reset_ghost_headers(uint8_t* rdram, recomp_context* ctx) {
    static const uint8_t k_fields[] = {HEADER_CRAFT, HEADER_PAINT, HEADER_COURSE, HEADER_PRESENT, HEADER_DIFFICULTY};
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    copy_text(rdram, ctx, PAK_GHOST_HEADER, DEFAULT_HEADER);
    for (int i = 0; i < GHOST_COUNT; ++i) {
        const int32_t checksum = HEADER_CHECKSUMS + i * HEADER_CHECKSUM_SIZE;
        copy_words(rdram, ADD32(PAK_GHOST_HEADER, checksum), ADD32(DEFAULT_HEADER, checksum), 2);
        for (unsigned field = 0; field < sizeof(k_fields); ++field) {
            MEM_B(k_fields[field] + i, PAK_GHOST_HEADER) = MEM_B(k_fields[field] + i, DEFAULT_HEADER);
        }
        const int32_t time = HEADER_TIME + i * HEADER_TIME_SIZE;
        MEM_W(time, PAK_GHOST_HEADER) = MEM_W(time, DEFAULT_HEADER);
    }
    copy_text(rdram, ctx, ADD32(PAK_GHOST_HEADER, HEADER_END), HEADER_END_TEXT);
    ctx->r29 = caller_stack;
}

static uint8_t no_notes_error(void) {
    return aero_japan ? ERROR_NO_PAGES : ERROR_NO_NOTES_USA;
}

static uint8_t creation_error(int32_t error) {
    if (error == PAK_DATA_FULL) return ERROR_NO_PAGES;
    return error == PAK_DIRECTORY_FULL ? no_notes_error() : (uint8_t)error;
}

static uint8_t create_empty_note(uint8_t* rdram, recomp_context* ctx) {
    const int32_t error = create_save_note(rdram, ctx);
    if (error == PAK_NOTE_EXISTS) return PAK_OK;
    if (error != PAK_OK) return creation_error(error);
    describe_notes(rdram, ctx);
    const int32_t written = transfer_save_note(rdram, ctx, NOTE_WRITE, 0, HEADER_BYTES, DEFAULT_HEADER);
    if (written != PAK_OK) return (uint8_t)written;
    reset_ghost_headers(rdram, ctx);
    return PAK_OK;
}

static uint8_t create_ghosts(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50, CAPACITY = 0x48, USED = 0x44, FREE_BYTES = 0x40, UNSET_RESULT = 0x4E };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr stack = ctx->r29;
    uint8_t error = MEM_BU(UNSET_RESULT, stack);
    if (aero_guest_result(rdram, ctx, AERO_ENTRY(aero_count_pak_notes), PAK_MENU_STATE, ADD32(stack, CAPACITY),
                          ADD32(stack, USED), 0) == PAK_OK) {
        const int32_t capacity = MEM_W(CAPACITY, stack);
        const int32_t used = MEM_W(USED, stack);
        MEM_W(PAK_NOTES_USED, PAK_MENU_STATE) = used;
        MEM_W(PAK_NOTE_CAPACITY, PAK_MENU_STATE) = capacity;
        if ((int32_t)((uint32_t)capacity - (uint32_t)used) <= 0) {
            error = no_notes_error();
        } else if (aero_guest_result(rdram, ctx, AERO_ENTRY(aero_count_free_pak_bytes), PAK_MENU_STATE,
                                     ADD32(stack, FREE_BYTES), 0, 0) == PAK_OK) {
            const int32_t free_bytes = MEM_W(FREE_BYTES, stack);
            MEM_W(PAK_FREE_BYTES, PAK_MENU_STATE) = free_bytes;
            error = free_bytes / PAGE_BYTES < SAVE_NOTE_PAGES ? ERROR_NO_PAGES : create_empty_note(rdram, ctx);
        }
    }
    ctx->r29 = caller_stack;
    return error;
}

static uint8_t finish_open(uint8_t* rdram, uint8_t error, gpr failed) {
    GLOBAL_H(GHOST_PAK_ERROR) = error;
    GLOBAL_B(GHOST_PAK_STATE) = error == PAK_OK ? PAK_STATE_READ_HEADERS : PAK_STATE_IDLE;
    POINTEE_B(failed) = error == PAK_OK ? STEP_CONTINUES : STEP_FAILED;
    return error == PAK_OK ? STEP_CONTINUES : STEP_FAILED;
}

static uint8_t finish_reading(uint8_t* rdram, uint8_t error, gpr failed) {
    GLOBAL_H(GHOST_PAK_ERROR) = error;
    if (error != PAK_OK && error != PAK_NOTE_NOT_FOUND) {
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
        return STEP_FAILED;
    }
    if (error == PAK_OK) {
        GLOBAL_H(SAVE_PAK_READY) = 1;
        GLOBAL_B(PAK_HEADERS_READ) = 1;
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
    } else {
        GLOBAL_H(GHOST_PAK_ERROR) = PAK_OK;
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_CREATE_NOTE;
    }
    POINTEE_B(failed) = STEP_CONTINUES;
    return STEP_CONTINUES;
}

static uint8_t finish_creating(uint8_t* rdram, uint8_t error, gpr failed) {
    GLOBAL_H(GHOST_PAK_ERROR) = error;
    GLOBAL_H(SAVE_PAK_READY) = error == PAK_OK;
    if (aero_japan && error == PAK_OK) GLOBAL_B(PAK_HEADERS_READ) = 1;
    GLOBAL_B(GHOST_PAK_STATE) = !aero_japan && error == PAK_OK ? PAK_STATE_NOTE_CREATED : PAK_STATE_IDLE;
    POINTEE_B(failed) = STEP_CONTINUES;
    return STEP_CONTINUES;
}

static uint8_t finish_created(uint8_t* rdram, gpr failed) {
    GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
    GLOBAL_B(PAK_HEADERS_READ) = 1;
    POINTEE_B(failed) = STEP_CONTINUES;
    return STEP_CONTINUES;
}

void aero_step_ghost_pak(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, RESULT = 0x1F };
    const uint8_t channel = (uint8_t)ctx->r4;
    const gpr failed = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr result = ADD32(ctx->r29, RESULT);
    aero_begin_menu_pak_access(rdram, ctx);
    const uint8_t state = GLOBAL_BU(GHOST_PAK_STATE);
    if (state == PAK_STATE_OPEN) {
        POINTEE_B(result) = finish_open(rdram, open_save_pak(rdram, ctx, channel), failed);
    } else if (state == PAK_STATE_READ_HEADERS) {
        POINTEE_B(result) = finish_reading(rdram, find_ghosts(rdram, ctx), failed);
    } else if (state == PAK_STATE_CREATE_NOTE) {
        POINTEE_B(result) = finish_creating(rdram, create_ghosts(rdram, ctx), failed);
    } else if (state == PAK_STATE_NOTE_CREATED && !aero_japan) {
        POINTEE_B(result) = finish_created(rdram, failed);
    }
    aero_end_menu_pak_access(rdram, ctx);
    ctx->r2 = POINTEE_BU(result);
    ctx->r29 = caller_stack;
}

void aero_open_ghost_pak(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = open_save_pak(rdram, ctx, (uint8_t)ctx->r4);
}

void aero_find_ghosts(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = find_ghosts(rdram, ctx);
}

void aero_create_ghosts(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = create_ghosts(rdram, ctx);
}

void aero_reset_ghost_headers(uint8_t* rdram, recomp_context* ctx) {
    reset_ghost_headers(rdram, ctx);
}

static uint32_t sum_sample_fields(uint16_t sample) {
    return (sample >> 15) + (sample >> 14 & 1) + (sample >> 13 & 1) + (sample >> 12 & 1) + (sample >> 6 & 0x3F) +
           (sample & 0x3F);
}

static gpr saved_ghost(uint8_t* rdram) {
    return ADD32(GHOST_BUFFERS, (uint32_t)GLOBAL_W(SAVED_GHOST_SLOT) * GHOST_BYTES);
}

static uint32_t sum_ghost(uint8_t* rdram, gpr ghost) {
    uint32_t sum = 0;
    for (int i = 0; i < GHOST_SAMPLE_PAIRS; ++i) {
        const gpr samples = ADD32(ghost, i * GHOST_SAMPLE_PAIR_BYTES);
        sum += sum_sample_fields(ELEMENT_HU(samples, 0)) + sum_sample_fields(ELEMENT_HU(samples, 1));
    }
    return sum;
}

static void describe_ghost(uint8_t* rdram, recomp_context* ctx, uint8_t index) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    const gpr header = ADD32(PAK_GHOST_HEADER, index);
    const gpr checksum = ADD32(PAK_GHOST_HEADER, HEADER_CHECKSUMS + index * HEADER_CHECKSUM_SIZE);
    copy_text(rdram, ctx, PAK_GHOST_HEADER, DEFAULT_HEADER);
    MEM_W(U64_LOW, checksum) = (int32_t)sum_ghost(rdram, saved_ghost(rdram));
    POINTEE_W(checksum) = 0;
    MEM_B(HEADER_CRAFT, header) = MEM_B(SETUP_CRAFT, RACE_SETUP);
    MEM_B(HEADER_PAINT, header) = MEM_B(SETUP_PAINT, RACE_SETUP);
    MEM_B(HEADER_COURSE, header) = MEM_B(SETUP_COURSE, RACE_SETUP);
    MEM_W(HEADER_TIME + index * HEADER_TIME_SIZE, PAK_GHOST_HEADER) = MEM_W(RESULT_TOTAL_TIME, RACE_RESULT);
    MEM_B(HEADER_PRESENT, header) = 1;
    MEM_B(HEADER_DIFFICULTY, header) = MEM_B(SETUP_DIFFICULTY, RACE_SETUP);
    copy_text(rdram, ctx, ADD32(PAK_GHOST_HEADER, HEADER_END), HEADER_END_TEXT);
    copy_words(rdram, ADD32(KNOWN_CHECKSUMS, index * HEADER_CHECKSUM_SIZE), checksum, 2);
    ctx->r29 = caller_stack;
}

void aero_describe_ghost(uint8_t* rdram, recomp_context* ctx) {
    describe_ghost(rdram, ctx, (uint8_t)ctx->r4);
}

static GhostSlot choose_slot(uint8_t choice, uint8_t first_choice, GhostSlot unset) {
    if (choice == first_choice) return (GhostSlot){FIRST_GHOST_OFFSET, 0};
    if (choice == first_choice + 1) return (GhostSlot){SECOND_GHOST_OFFSET, 1};
    return unset;
}

static uint8_t write_ghost(uint8_t* rdram, recomp_context* ctx, GhostSlot slot) {
    if ((uint8_t)transfer_save_note(rdram, ctx, NOTE_WRITE, slot.offset, GHOST_BYTES, saved_ghost(rdram)) != PAK_OK) {
        return ERROR_WRITE;
    }
    describe_ghost(rdram, ctx, slot.index);
    const uint8_t error = (uint8_t)transfer_save_note(rdram, ctx, NOTE_WRITE, 0, HEADER_BYTES, PAK_GHOST_HEADER);
    return error == PAK_OK ? PAK_OK : ERROR_WRITE;
}

static uint8_t save_ghost(uint8_t* rdram, recomp_context* ctx, GhostSlot slot) {
    uint8_t error = (uint8_t)find_save_note(rdram, ctx);
    if (error == PAK_NOTE_NOT_FOUND) error = creation_error((uint8_t)create_save_note(rdram, ctx));
    return error == PAK_OK ? write_ghost(rdram, ctx, slot) : error;
}

void aero_save_ghost(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, UNSET_OFFSET = 0x28, UNSET_INDEX = 0x2E, FIRST_CHOICE = 2 };
    const uint8_t choice = (uint8_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const GhostSlot unset = {MEM_W(UNSET_OFFSET, ctx->r29), MEM_BU(UNSET_INDEX, ctx->r29)};
    aero_begin_menu_pak_access(rdram, ctx);
    const uint8_t error = save_ghost(rdram, ctx, choose_slot(choice, FIRST_CHOICE, unset));
    aero_end_menu_pak_access(rdram, ctx);
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}

static int is_checksum_known(uint8_t* rdram, uint8_t index) {
    const gpr stored = ADD32(PAK_GHOST_HEADER, HEADER_CHECKSUMS + index * HEADER_CHECKSUM_SIZE);
    const gpr known = ADD32(KNOWN_CHECKSUMS, index * HEADER_CHECKSUM_SIZE);
    return POINTEE_W(stored) == POINTEE_W(known) && MEM_W(U64_LOW, stored) == MEM_W(U64_LOW, known);
}

static uint8_t load_ghost(uint8_t* rdram, recomp_context* ctx, GhostSlot slot, gpr destination) {
    const uint8_t missing = (uint8_t)find_save_note(rdram, ctx);
    if (missing != PAK_OK) return missing;
    if ((uint8_t)transfer_save_note(rdram, ctx, NOTE_READ, 0, HEADER_BYTES, PAK_GHOST_HEADER) != PAK_OK) {
        return ERROR_READ;
    }
    if (!is_save_header(rdram) || !is_checksum_known(rdram, slot.index)) return ERROR_OTHER_CONTENTS;
    const uint8_t error = (uint8_t)transfer_save_note(rdram, ctx, NOTE_READ, slot.offset, GHOST_BYTES, destination);
    return error == PAK_OK ? PAK_OK : ERROR_READ;
}

void aero_load_ghost(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, UNSET_OFFSET = 0x20, UNSET_INDEX = 0x26, FIRST_CHOICE = 3 };
    const uint8_t channel = (uint8_t)ctx->r4;
    const uint8_t choice = (uint8_t)ctx->r5;
    const gpr destination = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const GhostSlot unset = {MEM_W(UNSET_OFFSET, ctx->r29), MEM_BU(UNSET_INDEX, ctx->r29)};
    aero_begin_menu_pak_access(rdram, ctx);
    uint8_t error =
        (uint8_t)aero_open_pak_channel(rdram, ctx, PAK_ACCESS_SERIAL_QUEUE, PAK_MENU_STATE, channel, LOAD_MESSAGE);
    const int is_open = error == PAK_OK;
    if (is_open) error = load_ghost(rdram, ctx, choose_slot(choice, FIRST_CHOICE, unset), destination);
    aero_end_menu_pak_access(rdram, ctx);
    if (!is_open) GLOBAL_B(PAK_HEADERS_READ) = 0;
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}
