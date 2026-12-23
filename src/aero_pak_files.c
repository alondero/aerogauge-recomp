#include "aero_guest_sdk.h"

#define PAK_STATUS     AERO_ADDR(0x800742F0u, 0x8006C234u)
#define PAK_READ       AERO_ADDR(0x80075290u, 0x80075260u)
#define PAK_WRITE      AERO_ADDR(0x80077260u, 0x80077FE0u)
#define ACQUIRE_SERIAL AERO_ADDR(0x800740F0u, 0x80074410u)
#define RELEASE_SERIAL AERO_ADDR(0x80074134u, 0x80074454u)

enum {
    PAK_FLAGS = 0x00,
    PAK_QUEUE = 0x04,
    PAK_CHANNEL = 0x08,
    PAK_ID = 0x0C,
    PAK_LABEL = 0x2C,
    PAK_VERSION = 0x4C,
    PAK_NOTE_COUNT = 0x50,
    PAK_INDEX_BLOCK = 0x54,
    PAK_INDEX_COPY_BLOCK = 0x58,
    PAK_NOTE_BLOCK = 0x5C,
    PAK_FIRST_DATA_PAGE = 0x60,
    PAK_BANK_COUNT = 0x64,
    PAK_ACTIVE_BANK = 0x65,
    FLAG_READY = 1,
    FLAG_NOTES_REMOVED = 2,

    BLOCK_SIZE = 0x20,
    BLOCKS_PER_PAGE = 8,
    PAGES_PER_BANK = 0x80,
    PAGE_BYTES = 0x100,
    BANK_SELECT_BLOCK = 0x400,

    ID_REPAIRED = 0x00,
    ID_RANDOM = 0x04,
    ID_SERIAL = 0x08,
    ID_SERIAL_WORDS = 4,
    ID_DEVICE = 0x18,
    ID_BANKS = 0x1A,
    ID_VERSION = 0x1B,
    ID_SUM = 0x1C,
    ID_INVERTED_SUM = 0x1E,
    ID_BLOCK = 1,
    ID_COPIES = 4,
    LABEL_BLOCK = 7,
    INDEX_BLOCK = 8,
    MAX_NOTES = 16,
    MAX_BANKS = 0x3E,

    NOTE_GAME = 0x00,
    NOTE_COMPANY = 0x04,
    NOTE_START_BANK = 0x06,
    NOTE_START_PAGE = 0x07,
    NOTE_STATUS = 0x08,
    NOTE_DATA_SUM = 0x0A,
    NOTE_EXTENSION = 0x0C,
    NOTE_NAME = 0x10,
    EXTENSION_LENGTH = 4,
    NAME_LENGTH = 16,
    NOTE_WRITTEN = 2,

    LINK_END = 1,
    LINK_FREE = 3,

    INDEX_READ = 0,
    INDEX_WRITE = 1,

    MAP_LOADED_BANK = 0x100,
    MAP_REFERENCES = 0x101,
    MAP_SIZE = 0x100,

    PAK_OK = 0,
    PAK_CHANGED = 2,
    PAK_INCONSISTENT = 3,
    PAK_INVALID = 5,
    PAK_BAD_DATA = 6,
    PAK_DATA_FULL = 7,
    PAK_NOTES_FULL = 8,
    PAK_NOTE_EXISTS = 9,
    PAK_ID_DAMAGED = 10,
    PAK_UNSUPPORTED = 11,
    NO_NOTE = -1,
    NO_PAGE = -1,
};

static const uint8_t k_id_blocks[ID_COPIES] = {ID_BLOCK, 3, 4, 6};

typedef struct {
    uint8_t* rdram;
    recomp_context* ctx;
    gpr file;
} Pak;

static int32_t pak_word(Pak pak, int32_t field) {
    uint8_t* rdram = pak.rdram;
    return MEM_W(field, pak.file);
}

static int32_t bank_count(Pak pak) {
    uint8_t* rdram = pak.rdram;
    return MEM_BU(PAK_BANK_COUNT, pak.file);
}

static gpr block_argument(uint32_t block) { return aero_japan ? (uint16_t)block : S32(block); }

static int32_t read_block(Pak pak, uint32_t block, gpr buffer) {
    return (int32_t)aero_guest_result(pak.rdram, pak.ctx, PAK_READ, pak_word(pak, PAK_QUEUE),
                                      pak_word(pak, PAK_CHANNEL), block_argument(block), buffer);
}

static int32_t write_block(Pak pak, uint32_t block, gpr buffer, int32_t allow_id_area) {
    uint8_t* rdram = pak.rdram;
    MEM_W(0x10, pak.ctx->r29) = allow_id_area;
    return (int32_t)aero_guest_result(rdram, pak.ctx, PAK_WRITE, pak_word(pak, PAK_QUEUE),
                                      pak_word(pak, PAK_CHANNEL), block_argument(block), buffer);
}

static int32_t select_active_bank(Pak pak) {
    const int32_t FRAME = (int32_t)AERO_ADDR(0x48, 0x58);
    const int32_t BUFFER = (int32_t)AERO_ADDR(0x28, 0x38);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr buffer = ADD32(pak.ctx->r29, BUFFER);
    for (int32_t i = 0; i < BLOCK_SIZE; ++i) MEM_B(i, buffer) = MEM_B(PAK_ACTIVE_BANK, pak.file);
    const int32_t error = write_block(pak, BANK_SELECT_BLOCK, buffer, 0);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t switch_bank(Pak pak, uint8_t bank) {
    uint8_t* rdram = pak.rdram;
    MEM_B(PAK_ACTIVE_BANK, pak.file) = (int8_t)bank;
    return select_active_bank(pak);
}

static int32_t return_to_first_bank(Pak pak) {
    uint8_t* rdram = pak.rdram;
    return MEM_BU(PAK_ACTIVE_BANK, pak.file) != 0 ? switch_bank(pak, 0) : PAK_OK;
}

static int32_t first_page(Pak pak, uint8_t bank) { return bank > 0 ? 1 : pak_word(pak, PAK_FIRST_DATA_PAGE); }
static uint32_t note_block(Pak pak, int32_t note) { return (uint32_t)pak_word(pak, PAK_NOTE_BLOCK) + (uint32_t)note; }
static uint8_t link_bank(uint16_t link) { return (uint8_t)(link >> 8); }
static uint8_t link_page(uint16_t link) { return (uint8_t)link; }

static uint16_t get_link(uint8_t* rdram, gpr index, int32_t page) { return MEM_HU(0, ADD32(index, (uint32_t)page * 2)); }

static void set_link(uint8_t* rdram, gpr index, int32_t page, uint16_t link) {
    MEM_H(0, ADD32(index, page * 2)) = (int16_t)link;
}

static int is_data_link(Pak pak, uint16_t link) { return link >= pak_word(pak, PAK_FIRST_DATA_PAGE); }

static int is_stored_page(Pak pak, uint16_t link) {
    return is_data_link(pak, link) && link_bank(link) < bank_count(pak) && link_page(link) > 0 &&
           link_page(link) < PAGES_PER_BANK;
}

static uint16_t sum_bytes(uint8_t* rdram, gpr bytes, int32_t count) {
    uint16_t sum = 0;
    for (int32_t i = 0; i < count; ++i) sum = (uint16_t)(sum + MEM_BU(i, bytes));
    return sum;
}

static void sum_id(uint8_t* rdram, gpr id, gpr sum, gpr inverted_sum) {
    MEM_H(0, inverted_sum) = 0;
    MEM_H(0, sum) = MEM_H(0, inverted_sum);
    for (int32_t i = 0; i < ID_SUM; i += 2) {
        const uint16_t half = MEM_HU(i, id);
        MEM_H(0, sum) = (int16_t)(MEM_HU(0, sum) + half);
        MEM_H(0, inverted_sum) = (int16_t)(MEM_HU(0, inverted_sum) + (uint16_t)~half);
    }
}

static int blocks_match(uint8_t* rdram, gpr left, gpr right, int32_t count) {
    for (int32_t i = 0; i < count; ++i) {
        if (MEM_BU(i, left) != MEM_BU(i, right)) return 0;
    }
    return 1;
}

static void copy_bytes(uint8_t* rdram, gpr target, gpr source, int32_t count) {
    for (int32_t i = 0; i < count; ++i) MEM_B(i, target) = MEM_B(i, source);
}

static int32_t check_id(Pak pak) {
    const int32_t FRAME = (int32_t)AERO_ADDR(0x40, 0x50);
    const int32_t BUFFER = (int32_t)AERO_ADDR(0x1C, 0x2C);
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr buffer = ADD32(pak.ctx->r29, BUFFER);
    int32_t error = return_to_first_bank(pak);
    if (error == PAK_OK) {
        error = read_block(pak, ID_BLOCK, buffer);
        if (error == PAK_CHANGED) error = read_block(pak, ID_BLOCK, buffer);
    }
    if (error == PAK_OK && !blocks_match(pak.rdram, ADD32(pak.file, PAK_ID), buffer, BLOCK_SIZE)) {
        error = PAK_CHANGED;
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t check_ready(Pak pak) {
    if ((pak_word(pak, PAK_FLAGS) & FLAG_READY) == 0) return PAK_INVALID;
    return check_id(pak) == PAK_CHANGED ? PAK_CHANGED : PAK_OK;
}

static int32_t restore_id_from_copy(Pak pak, gpr id) {
    const int32_t SUM = (int32_t)AERO_ADDR(0x2A, 0x52);
    const int32_t INVERTED_SUM = (int32_t)AERO_ADDR(0x28, 0x50);
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    int32_t error = return_to_first_bank(pak);
    if (error != PAK_OK) return error;
    int good = 1;
    for (; good < ID_COPIES; ++good) {
        error = read_block(pak, k_id_blocks[good], id);
        if (error != PAK_OK) return error;
        sum_id(rdram, id, ADD32(stack, SUM), ADD32(stack, INVERTED_SUM));
        if (MEM_HU(ID_SUM, id) == MEM_HU(SUM, stack) &&
            MEM_HU(ID_INVERTED_SUM, id) == MEM_HU(INVERTED_SUM, stack)) break;
    }
    if (good == ID_COPIES) return PAK_ID_DAMAGED;
    for (int i = 0; i < ID_COPIES; ++i) {
        if (i == good) continue;
        error = write_block(pak, k_id_blocks[i], id, 1);
        if (error != PAK_OK) return error;
    }
    return PAK_OK;
}

static int32_t probe_bank(Pak pak, int32_t bank, gpr pattern, gpr readback, int* present) {
    enum { MARKER = 0x80 };
    uint8_t* rdram = pak.rdram;
    *present = 0;
    int32_t error = switch_bank(pak, (uint8_t)bank);
    if (error == PAK_OK) error = read_block(pak, 0, pattern);
    if (error != PAK_OK) return error;
    MEM_B(0, pattern) = (int8_t)(bank | MARKER);
    for (int32_t i = 1; i < BLOCK_SIZE; ++i) MEM_B(i, pattern) = (int8_t)~MEM_BU(i, pattern);
    error = write_block(pak, 0, pattern, 0);
    if (error == PAK_OK) error = read_block(pak, 0, readback);
    if (error != PAK_OK) return error;
    *present = blocks_match(rdram, pattern, readback, BLOCK_SIZE);
    if (!*present || bank == 0) return PAK_OK;
    error = switch_bank(pak, 0);
    if (error == PAK_OK) error = read_block(pak, 0, pattern);
    if (error == PAK_OK) *present = MEM_BU(0, pattern) == MARKER;
    return error;
}

static int32_t count_banks(Pak pak, gpr pattern, gpr readback, int32_t* banks) {
    for (*banks = 0; *banks < MAX_BANKS; ++*banks) {
        int present;
        const int32_t error = probe_bank(pak, *banks, pattern, readback, &present);
        if (error != PAK_OK) return error;
        if (!present) break;
    }
    return switch_bank(pak, 0);
}

static int32_t rebuild_id(Pak pak, gpr damaged, gpr id) {
    const int32_t PATTERN = (int32_t)AERO_ADDR(0x54, 0x7C);
    const int32_t READBACK = (int32_t)AERO_ADDR(0x34, 0x5C);
    uint8_t* rdram = pak.rdram;
    const gpr pattern = ADD32(pak.ctx->r29, PATTERN);
    int32_t banks;
    int32_t error = return_to_first_bank(pak);
    if (error != PAK_OK) return error;
    MEM_W(ID_REPAIRED, id) = -1;
    LOOKUP_FUNC(SDK_OS_GET_COUNT)(rdram, pak.ctx);
    MEM_W(ID_RANDOM, id) = (int32_t)pak.ctx->r2;
    for (int32_t i = 0; i < ID_SERIAL_WORDS; ++i) MEM_W(ID_SERIAL + i * 4, id) = MEM_W(ID_SERIAL + i * 4, damaged);
    error = count_banks(pak, pattern, ADD32(pak.ctx->r29, READBACK), &banks);
    if (error != PAK_OK) return error;
    MEM_H(ID_DEVICE, id) = (int16_t)((MEM_HU(ID_DEVICE, damaged) & ~1) | (banks > 0));
    MEM_B(ID_BANKS, id) = (int8_t)banks;
    MEM_B(ID_VERSION, id) = MEM_B(ID_VERSION, damaged);
    sum_id(rdram, id, ADD32(id, ID_SUM), ADD32(id, ID_INVERTED_SUM));
    for (int i = 0; i < ID_COPIES; ++i) {
        error = write_block(pak, k_id_blocks[i], id, 1);
        if (error != PAK_OK) return error;
    }
    error = read_block(pak, ID_BLOCK, pattern);
    if (error != PAK_OK) return error;
    return blocks_match(rdram, id, pattern, BLOCK_SIZE) ? PAK_OK : PAK_ID_DAMAGED;
}

static int32_t restore_id(Pak pak, gpr id) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_ADDR(0x38, 0x60));
    const int32_t error = restore_id_from_copy(pak, id);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t repair_id(Pak pak, gpr damaged, gpr id) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_ADDR(0x78, 0xA0));
    const int32_t error = rebuild_id(pak, damaged, id);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t apply_id(Pak pak, gpr id) {
    uint8_t* rdram = pak.rdram;
    const gpr file = pak.file;
    copy_bytes(rdram, ADD32(file, PAK_ID), id, BLOCK_SIZE);
    MEM_W(PAK_VERSION, file) = MEM_BU(ID_VERSION, id);
    MEM_B(PAK_BANK_COUNT, file) = MEM_B(ID_BANKS, id);
    const int32_t index_blocks = bank_count(pak) * BLOCKS_PER_PAGE;
    MEM_W(PAK_FIRST_DATA_PAGE, file) = bank_count(pak) * 2 + 3;
    MEM_W(PAK_NOTE_COUNT, file) = MAX_NOTES;
    MEM_W(PAK_INDEX_BLOCK, file) = INDEX_BLOCK;
    MEM_W(PAK_INDEX_COPY_BLOCK, file) = INDEX_BLOCK + index_blocks;
    MEM_W(PAK_NOTE_BLOCK, file) = INDEX_BLOCK + index_blocks * 2;
    return read_block(pak, LABEL_BLOCK, ADD32(file, PAK_LABEL));
}

typedef struct {
    gpr id, repaired, sum, inverted_sum;
} IdBuffers;

static int32_t accept_id(Pak pak, IdBuffers buffers, int rebuild_damaged) {
    uint8_t* rdram = pak.rdram;
    gpr id = buffers.id;
    int32_t error;
    sum_id(rdram, id, buffers.sum, buffers.inverted_sum);
    if (MEM_HU(ID_SUM, id) != MEM_HU(0, buffers.sum) ||
        MEM_HU(ID_INVERTED_SUM, id) != MEM_HU(0, buffers.inverted_sum)) {
        error = restore_id(pak, id);
        if (error == PAK_ID_DAMAGED && rebuild_damaged) {
            error = repair_id(pak, id, buffers.repaired);
            id = buffers.repaired;
        }
        if (error != PAK_OK) return error;
    }
    if ((MEM_HU(ID_DEVICE, id) & 1) == 0) {
        error = repair_id(pak, id, buffers.repaired);
        if (error != PAK_OK) return error;
        id = buffers.repaired;
        if ((MEM_HU(ID_DEVICE, id) & 1) == 0) return PAK_UNSUPPORTED;
    }
    return apply_id(pak, id);
}

static int32_t load_id(Pak pak, IdBuffers buffers, int rebuild_damaged) {
    const int32_t error = read_block(pak, ID_BLOCK, buffers.id);
    return error != PAK_OK ? error : accept_id(pak, buffers, rebuild_damaged);
}

static int32_t reload_id(Pak pak) {
    const int32_t FRAME = (int32_t)AERO_ADDR(0x68, 0x88);
    const int32_t REPAIRED = (int32_t)AERO_ADDR(0x20, 0x40);
    const int32_t ID = (int32_t)AERO_ADDR(0x40, 0x60);
    const int32_t INVERTED_SUM = (int32_t)AERO_ADDR(0x60, 0x80);
    const int32_t SUM = (int32_t)AERO_ADDR(0x62, 0x82);
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr stack = pak.ctx->r29;
    int32_t error = return_to_first_bank(pak);
    if (error == PAK_OK) {
        const IdBuffers buffers = {ADD32(stack, ID), ADD32(stack, REPAIRED), ADD32(stack, SUM),
                                   ADD32(stack, INVERTED_SUM)};
        error = load_id(pak, buffers, 1);
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

static uint8_t sum_index(Pak pak, gpr index, uint8_t bank) {
    const uint32_t skipped = (uint32_t)first_page(pak, bank) * 2;
    return (uint8_t)sum_bytes(pak.rdram, ADD32(index, skipped), (int32_t)(PAGE_BYTES - skipped));
}

static int32_t transfer_index(Pak pak, gpr index, uint8_t mode, uint8_t bank) {
    uint8_t* rdram = pak.rdram;
    const uint32_t offset = bank * BLOCKS_PER_PAGE;
    int32_t error = return_to_first_bank(pak);
    if (error != PAK_OK) return error;
    if (mode == INDEX_WRITE) MEM_B(1, index) = (int8_t)sum_index(pak, index, bank);
    for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
        const gpr block = ADD32(index, i * BLOCK_SIZE);
        if (mode == INDEX_WRITE) {
            write_block(pak, pak_word(pak, PAK_INDEX_BLOCK) + offset + i, block, 0);
            error = write_block(pak, pak_word(pak, PAK_INDEX_COPY_BLOCK) + offset + i, block, 0);
        } else {
            error = read_block(pak, pak_word(pak, PAK_INDEX_BLOCK) + offset + i, block);
        }
        if (error != PAK_OK) return error;
    }
    if (mode != INDEX_READ) return PAK_OK;
    const uint8_t sum = sum_index(pak, index, bank);
    int32_t outdated = PAK_INDEX_COPY_BLOCK;
    if (MEM_BU(1, index) != sum) {
        for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
            read_block(pak, pak_word(pak, PAK_INDEX_COPY_BLOCK) + offset + i, ADD32(index, i * BLOCK_SIZE));
        }
        if (MEM_BU(1, index) != sum) return PAK_INCONSISTENT;
        outdated = PAK_INDEX_BLOCK;
    }
    for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
        write_block(pak, pak_word(pak, outdated) + offset + i, ADD32(index, i * BLOCK_SIZE), 0);
    }
    return PAK_OK;
}

static int32_t access_index(Pak pak, gpr index, uint8_t mode, uint8_t bank) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_ADDR(0x38, 0x50));
    const int32_t error = transfer_index(pak, index, mode, bank);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t read_damaged_index(Pak pak, gpr index, uint8_t bank) {
    const int32_t error = access_index(pak, index, INDEX_READ, bank);
    return error == PAK_INCONSISTENT ? PAK_OK : error;
}

static int32_t reference_slot(uint16_t link) { return link_page(link) / 4 + link_bank(link) % 8 * 32; }

static int32_t scan_start(Pak pak, uint8_t bank) {
    const int32_t first = first_page(pak, bank);
    return aero_japan && first < PAGES_PER_BANK ? S32((uint32_t)first * 2) / 2 : first;
}

static int32_t map_bank_references(Pak pak, gpr map, gpr index, uint8_t bank) {
    uint8_t* rdram = pak.rdram;
    const int32_t first = scan_start(pak, bank);
    const int32_t error = read_damaged_index(pak, index, bank);
    if (error != PAK_OK) return error;
    for (int32_t page = first; page < PAGES_PER_BANK; ++page) {
        const uint16_t link = get_link(rdram, index, page);
        if (!is_data_link(pak, link) || link_bank(link) == bank) continue;
        const gpr slot = ADD32(map, reference_slot(link));
        MEM_B(MAP_REFERENCES, slot) = (int8_t)(MEM_BU(MAP_REFERENCES, slot) | 1 << bank % 8);
    }
    return PAK_OK;
}

static int32_t map_references(Pak pak, gpr map) {
    enum { NOTHING_LOADED = 0xFF };
    const int32_t FRAME = (int32_t)AERO_ADDR(0x130, 0x168);
    const int32_t INDEX = (int32_t)AERO_ADDR(0x20, 0x58);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr index = ADD32(pak.ctx->r29, INDEX);
    int32_t error = PAK_OK;
    for (int32_t i = 0; i < MAP_SIZE; ++i) MEM_B(MAP_REFERENCES + i, map) = 0;
    MEM_B(MAP_LOADED_BANK, map) = (int8_t)NOTHING_LOADED;
    for (uint8_t bank = 0; error == PAK_OK && bank < bank_count(pak); ++bank) {
        error = map_bank_references(pak, map, index, bank);
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t count_links_to(Pak pak, uint16_t target, gpr map) {
    enum { MANY = 2 };
    const int32_t FRAME = (int32_t)AERO_ADDR(0x30, 0x38);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr slot = ADD32(map, reference_slot(target));
    int32_t count = 0;
    for (uint8_t bank = 0; count < MANY && bank < bank_count(pak); ++bank) {
        const int32_t first = scan_start(pak, bank);
        if (bank != link_bank(target) && (MEM_BU(MAP_REFERENCES, slot) & 1 << bank % 8) == 0) continue;
        if (bank != MEM_BU(MAP_LOADED_BANK, map)) {
            const int32_t error = read_damaged_index(pak, map, bank);
            if (error != PAK_OK) {
                count = error;
                break;
            }
            MEM_B(MAP_LOADED_BANK, map) = (int8_t)bank;
        }
        for (int32_t page = first; count < MANY && page < PAGES_PER_BANK; ++page) {
            count += get_link(rdram, map, page) == target;
        }
    }
    pak.ctx->r29 = caller_stack;
    return count;
}

#define CHECK_FRAME     ((int32_t)AERO_ADDR(0x488u, 0x4C8u))
#define CHECK_MAP       ((int32_t)AERO_ADDR(0x38u, 0x78u))
#define CHECK_STARTS    ((int32_t)AERO_ADDR(0x23Cu, 0x27Cu))
#define CHECK_NOTE      ((int32_t)AERO_ADDR(0x25Cu, 0x29Cu))
#define CHECK_INDEX     ((int32_t)AERO_ADDR(0x27Cu, 0x2BCu))
#define CHECK_NEW_INDEX ((int32_t)AERO_ADDR(0x37Cu, 0x3BCu))

static int32_t follow_note(Pak pak, uint16_t link, int* intact) {
    const gpr index = ADD32(pak.ctx->r29, CHECK_INDEX);
    const gpr map = ADD32(pak.ctx->r29, CHECK_MAP);
    int32_t expected = 0;
    int32_t extra = 0;
    uint8_t loaded = 0xFF;
    while (extra == 0 && is_stored_page(pak, link)) {
        if (loaded != link_bank(link)) {
            loaded = link_bank(link);
            const int32_t error = read_damaged_index(pak, index, loaded);
            if (error != PAK_OK) return error;
        }
        extra = count_links_to(pak, link, map) - expected;
        if (extra == 0) {
            expected = 1;
            link = get_link(pak.rdram, index, link_page(link));
        }
    }
    *intact = extra == 0 && link == LINK_END;
    return PAK_OK;
}

static int32_t erase_note(Pak pak, int32_t number, gpr note) {
    uint8_t* rdram = pak.rdram;
    MEM_H(NOTE_COMPANY, note) = 0;
    MEM_W(NOTE_GAME, note) = 0;
    MEM_H(NOTE_START_BANK, note) = 0;
    MEM_B(NOTE_STATUS, note) = 0;
    MEM_H(NOTE_DATA_SUM, note) = 0;
    const int32_t error = return_to_first_bank(pak);
    return error != PAK_OK ? error : write_block(pak, note_block(pak, number), note, 0);
}

static int32_t check_note(Pak pak, int32_t number, int32_t* removed) {
    uint8_t* rdram = pak.rdram;
    const gpr note = ADD32(pak.ctx->r29, CHECK_NOTE);
    int32_t error = read_block(pak, note_block(pak, number), note);
    if (error != PAK_OK) return error;
    const int has_company = MEM_HU(NOTE_COMPANY, note) != 0;
    const int has_game = MEM_W(NOTE_GAME, note) != 0;
    if (!has_company && !has_game) return PAK_OK;
    int intact = 0;
    if (has_company && has_game) {
        error = follow_note(pak, MEM_HU(NOTE_START_BANK, note), &intact);
        if (error != PAK_OK) return error;
    }
    if (intact) return PAK_OK;
    error = erase_note(pak, number, note);
    if (error == PAK_OK) ++*removed;
    return error;
}

static int is_note_page(Pak pak, uint16_t link) {
    uint8_t* rdram = pak.rdram;
    return link >= MEM_HU(PAK_FIRST_DATA_PAGE + 2, pak.file);
}

static int32_t collect_note_starts(Pak pak, gpr starts, gpr note) {
    uint8_t* rdram = pak.rdram;
    for (int32_t i = 0; i < pak_word(pak, PAK_NOTE_COUNT); ++i) {
        const int32_t error = read_block(pak, note_block(pak, i), note);
        if (error != PAK_OK) return error;
        const uint16_t start = MEM_HU(NOTE_START_BANK, note);
        const int used = MEM_HU(NOTE_COMPANY, note) != 0 && MEM_W(NOTE_GAME, note) != 0;
        set_link(rdram, starts, i, used && is_note_page(pak, start) ? start : 0);
    }
    return PAK_OK;
}

static int32_t rebuild_index(Pak pak, uint8_t bank) {
    uint8_t* rdram = pak.rdram;
    const gpr starts = ADD32(pak.ctx->r29, CHECK_STARTS);
    const gpr index = ADD32(pak.ctx->r29, CHECK_INDEX);
    const gpr new_index = ADD32(pak.ctx->r29, CHECK_NEW_INDEX);
    const int32_t error = read_damaged_index(pak, index, bank);
    if (error != PAK_OK) return error;
    const int32_t first = first_page(pak, bank);
    int32_t page = 0;
    for (; page < first; ++page) set_link(rdram, new_index, page, get_link(rdram, index, page));
    for (; page < PAGES_PER_BANK; ++page) set_link(rdram, new_index, page, LINK_FREE);
    for (int32_t i = 0; i < pak_word(pak, PAK_NOTE_COUNT); ++i) {
        uint16_t link = get_link(rdram, starts, i);
        while (link_bank(link) == bank && is_note_page(pak, link)) {
            const uint16_t next = get_link(rdram, index, link_page(link));
            set_link(rdram, new_index, link_page(link), next);
            set_link(rdram, starts, i, next);
            link = get_link(rdram, starts, i);
        }
    }
    return access_index(pak, new_index, INDEX_WRITE, bank);
}

static int32_t check_files(Pak pak) {
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    int32_t removed = 0;
    int32_t error = check_id(pak);
    if (error == PAK_CHANGED) error = reload_id(pak);
    if (error == PAK_OK) error = map_references(pak, ADD32(stack, CHECK_MAP));
    if (error != PAK_OK) return error;
    for (int32_t i = 0; i < pak_word(pak, PAK_NOTE_COUNT); ++i) {
        error = check_note(pak, i, &removed);
        if (error != PAK_OK) return error;
    }
    error = collect_note_starts(pak, ADD32(stack, CHECK_STARTS), ADD32(stack, CHECK_NOTE));
    if (error != PAK_OK) return error;
    for (uint8_t bank = 0; bank < bank_count(pak); ++bank) {
        error = rebuild_index(pak, bank);
        if (error != PAK_OK) return error;
    }
    const int32_t flags = pak_word(pak, PAK_FLAGS);
    MEM_W(PAK_FLAGS, pak.file) = removed != 0 ? flags | FLAG_NOTES_REMOVED : flags & ~FLAG_NOTES_REMOVED;
    return PAK_OK;
}

static int32_t repair_files(Pak pak) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, CHECK_FRAME);
    const int32_t error = check_files(pak);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t connect_pak(Pak pak, gpr queue, gpr channel) {
    uint8_t* rdram = pak.rdram;
    LOOKUP_FUNC(ACQUIRE_SERIAL)(rdram, pak.ctx);
    pak.ctx->r4 = queue;
    pak.ctx->r5 = channel;
    LOOKUP_FUNC(PAK_STATUS)(rdram, pak.ctx);
    const int32_t error = (int32_t)pak.ctx->r2;
    LOOKUP_FUNC(RELEASE_SERIAL)(rdram, pak.ctx);
    if (error != PAK_OK) return error;
    MEM_W(PAK_QUEUE, pak.file) = (int32_t)queue;
    MEM_W(PAK_CHANNEL, pak.file) = (int32_t)channel;
    MEM_W(PAK_FLAGS, pak.file) = 0;
    return PAK_OK;
}

static int32_t finish_opening(Pak pak) {
    uint8_t* rdram = pak.rdram;
    const int32_t error = repair_files(pak);
    MEM_W(PAK_FLAGS, pak.file) = pak_word(pak, PAK_FLAGS) | FLAG_READY;
    return error;
}

static int32_t open_pak(Pak pak, gpr queue, gpr channel) {
    const int32_t REPAIRED = (int32_t)AERO_ADDR(0x18, 0x38);
    const int32_t ID = (int32_t)AERO_ADDR(0x3C, 0x5C);
    const int32_t INVERTED_SUM = (int32_t)AERO_ADDR(0x5C, 0x7C);
    const int32_t SUM = (int32_t)AERO_ADDR(0x5E, 0x7E);
    const gpr stack = pak.ctx->r29;
    int32_t error = connect_pak(pak, queue, channel);
    if (error == PAK_OK) error = switch_bank(pak, 0);
    if (error != PAK_OK) return error;
    const IdBuffers buffers = {ADD32(stack, ID), ADD32(stack, REPAIRED), ADD32(stack, SUM),
                               ADD32(stack, INVERTED_SUM)};
    error = aero_japan ? accept_id(pak, buffers, 0) : load_id(pak, buffers, 0);
    return error != PAK_OK ? error : finish_opening(pak);
}

static int32_t mount_pak(Pak pak, gpr queue, gpr channel) {
    enum { UNKNOWN_BANK = 0xFF };
    uint8_t* rdram = pak.rdram;
    int32_t error = connect_pak(pak, queue, channel);
    if (error != PAK_OK) return error;
    MEM_B(PAK_ACTIVE_BANK, pak.file) = (int8_t)UNKNOWN_BANK;
    error = reload_id(pak);
    return error != PAK_OK ? error : finish_opening(pak);
}

typedef struct {
    uint16_t company;
    int32_t game;
    gpr name, extension, result;
} NoteQuery;

static int note_matches(uint8_t* rdram, gpr note, NoteQuery query) {
    if (MEM_HU(NOTE_COMPANY, note) != query.company || MEM_W(NOTE_GAME, note) != query.game) return 0;
    if (query.name != 0 && !blocks_match(rdram, query.name, ADD32(note, NOTE_NAME), NAME_LENGTH)) return 0;
    return query.extension == 0 ||
           blocks_match(rdram, query.extension, ADD32(note, NOTE_EXTENSION), EXTENSION_LENGTH);
}

static int32_t find_note(Pak pak, NoteQuery query) {
    const int32_t FRAME = (int32_t)AERO_ADDR(0x48, 0x78);
    const int32_t NOTE = (int32_t)AERO_ADDR(0x20, 0x50);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr note = ADD32(pak.ctx->r29, NOTE);
    int32_t error = check_id(pak) == PAK_CHANGED ? PAK_CHANGED : PAK_OK;
    int32_t found = NO_NOTE;
    for (int32_t i = 0; error == PAK_OK && found == NO_NOTE && i < pak_word(pak, PAK_NOTE_COUNT); ++i) {
        error = read_block(pak, note_block(pak, i), note);
        if (error == PAK_OK && note_matches(rdram, note, query)) found = i;
    }
    if (error == PAK_OK) {
        MEM_W(0, query.result) = found;
        if (found == NO_NOTE) error = PAK_INVALID;
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t begin_operation(Pak pak) {
    const int32_t error = check_ready(pak);
    return error != PAK_OK ? error : return_to_first_bank(pak);
}

static int32_t count_notes(Pak pak, gpr capacity, gpr used) {
    const int32_t NOTE = (int32_t)AERO_ADDR(0x20, 0x30);
    uint8_t* rdram = pak.rdram;
    const gpr note = ADD32(pak.ctx->r29, NOTE);
    int32_t count = 0;
    int32_t error = begin_operation(pak);
    if (error != PAK_OK) return error;
    for (int32_t i = 0; i < pak_word(pak, PAK_NOTE_COUNT); ++i) {
        error = read_block(pak, note_block(pak, i), note);
        if (error != PAK_OK) return error;
        count += MEM_HU(NOTE_COMPANY, note) != 0 && MEM_W(NOTE_GAME, note) != 0;
    }
    MEM_W(0, used) = count;
    MEM_W(0, capacity) = pak_word(pak, PAK_NOTE_COUNT);
    return PAK_OK;
}

static int32_t count_free_bytes(Pak pak, gpr result) {
    const int32_t FRAME = (int32_t)AERO_ADDR(0x130, 0x150);
    const int32_t INDEX = (int32_t)AERO_ADDR(0x28, 0x48);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr index = ADD32(pak.ctx->r29, INDEX);
    int32_t pages = 0;
    int32_t error = check_ready(pak);
    for (uint8_t bank = 0; error == PAK_OK && bank < bank_count(pak); ++bank) {
        error = access_index(pak, index, INDEX_READ, bank);
        if (error != PAK_OK) break;
        for (int32_t page = first_page(pak, bank); page < PAGES_PER_BANK; ++page) {
            pages += get_link(rdram, index, page) == LINK_FREE;
        }
    }
    if (error == PAK_OK) MEM_W(0, result) = pages * PAGE_BYTES;
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t measure_note(Pak pak, gpr note, gpr index, gpr last_link, int32_t* pages) {
    uint8_t* rdram = pak.rdram;
    uint8_t page = MEM_BU(NOTE_START_PAGE, note);
    uint8_t bank = MEM_BU(NOTE_START_BANK, note);
    *pages = 0;
    while (bank < bank_count(pak)) {
        const uint8_t loaded = bank;
        const int32_t error = access_index(pak, index, INDEX_READ, loaded);
        if (error != PAK_OK) return error;
        uint16_t link = get_link(rdram, index, page);
        ++*pages;
        while (bank == loaded && is_data_link(pak, link)) {
            ++*pages;
            link = get_link(rdram, index, link_page(link));
            if (aero_japan || link_bank(link) != loaded) page = link_page(link);
            bank = link_bank(link);
        }
        MEM_H(0, last_link) = (int16_t)link;
        if (link == LINK_END) break;
    }
    return MEM_HU(0, last_link) == LINK_END ? PAK_OK : PAK_INCONSISTENT;
}

static int32_t describe_note(Pak pak, int32_t number, gpr description) {
    const int32_t LAST_LINK = (int32_t)AERO_ADDR(0x24, 0x44);
    const int32_t NOTE = (int32_t)AERO_ADDR(0x28, 0x48);
    const int32_t INDEX = (int32_t)AERO_ADDR(0x48, 0x68);
    enum { BYTES = 0x00, GAME = 0x04, COMPANY = 0x08, EXTENSION = 0x0A, NAME = 0x0E };
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    const gpr note = ADD32(stack, NOTE);
    int32_t pages;
    if (number >= pak_word(pak, PAK_NOTE_COUNT) || number < 0) return PAK_INVALID;
    int32_t error = begin_operation(pak);
    if (error == PAK_OK) error = read_block(pak, note_block(pak, number), note);
    if (error != PAK_OK) return error;
    if (MEM_HU(NOTE_COMPANY, note) == 0 || MEM_W(NOTE_GAME, note) == 0) return PAK_INVALID;
    if (!is_data_link(pak, MEM_HU(NOTE_START_BANK, note))) return PAK_INCONSISTENT;
    error = measure_note(pak, note, ADD32(stack, INDEX), ADD32(stack, LAST_LINK), &pages);
    if (error != PAK_OK) return error;
    MEM_W(BYTES, description) = pages * PAGE_BYTES;
    MEM_H(COMPANY, description) = MEM_H(NOTE_COMPANY, note);
    MEM_W(GAME, description) = MEM_W(NOTE_GAME, note);
    copy_bytes(rdram, ADD32(description, NAME), ADD32(note, NOTE_NAME), NAME_LENGTH);
    copy_bytes(rdram, ADD32(description, EXTENSION), ADD32(note, NOTE_EXTENSION), EXTENSION_LENGTH);
    return PAK_OK;
}

static int32_t sum_page(Pak pak, uint8_t page, gpr sum, uint8_t bank) {
    const int32_t FRAME = (int32_t)AERO_ADDR(0x40, 0x60);
    const int32_t BUFFER = (int32_t)AERO_ADDR(0x18, 0x38);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr buffer = ADD32(pak.ctx->r29, BUFFER);
    int32_t error = switch_bank(pak, bank);
    if (error == PAK_OK) {
        for (int32_t i = 0; error == PAK_OK && i < BLOCKS_PER_PAGE; ++i) {
            error = read_block(pak, page * BLOCKS_PER_PAGE + i, buffer);
            if (error == PAK_OK) MEM_H(0, sum) = (int16_t)(sum_bytes(rdram, buffer, BLOCK_SIZE) + MEM_HU(0, sum));
        }
        const int32_t restored = switch_bank(pak, 0);
        if (error == PAK_OK) error = restored;
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

typedef struct {
    gpr index, sum, next;
    uint8_t start, bank;
    int release;
} PageChain;

static int32_t release_pages(Pak pak, PageChain chain) {
    uint8_t* rdram = pak.rdram;
    uint16_t link = get_link(rdram, chain.index, chain.start);
    if (link != LINK_END && link_page(link) < first_page(pak, link_bank(link))) return PAK_INCONSISTENT;
    MEM_H(0, chain.next) = (int16_t)link;
    if (chain.release) set_link(rdram, chain.index, chain.start, LINK_FREE);
    int32_t error = sum_page(pak, chain.start, chain.sum, chain.bank);
    if (error != PAK_OK || link == LINK_END) return error;
    if (is_data_link(pak, link)) {
        do {
            const uint8_t page = link_page(link);
            link = get_link(rdram, chain.index, page);
            set_link(rdram, chain.index, page, LINK_FREE);
            error = sum_page(pak, page, chain.sum, chain.bank);
            if (error != PAK_OK) return error;
        } while (link_bank(link) == chain.bank && is_data_link(pak, link));
        if (aero_japan && is_data_link(pak, link)) set_link(rdram, chain.index, link_page(link), LINK_FREE);
    }
    MEM_H(0, chain.next) = (int16_t)link;
    return PAK_OK;
}

static int32_t release_chain(Pak pak, PageChain chain) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_ADDR(0x28, 0x50));
    const int32_t error = release_pages(pak, chain);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t delete_note(Pak pak, NoteQuery query) {
    const int32_t NEXT = (int32_t)AERO_ADDR(0x30, 0x50);
    const int32_t SUM = (int32_t)AERO_ADDR(0x32, 0x52);
    const int32_t NOTE = (int32_t)AERO_ADDR(0x34, 0x54);
    const int32_t INDEX = (int32_t)AERO_ADDR(0x54, 0x74);
    const int32_t NUMBER = (int32_t)AERO_ADDR(0x15C, 0x17C);
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    const gpr note = ADD32(stack, NOTE);
    const gpr index = ADD32(stack, INDEX);
    MEM_H(SUM, stack) = 0;
    if (query.company == 0 || query.game == 0) return PAK_INVALID;
    int32_t error = begin_operation(pak);
    if (error != PAK_OK) return error;
    query.result = ADD32(stack, NUMBER);
    error = find_note(pak, query);
    if (error != PAK_OK) return error;
    if (MEM_W(NUMBER, stack) == NO_NOTE) return PAK_INVALID;
    error = read_block(pak, note_block(pak, MEM_W(NUMBER, stack)), note);
    if (error != PAK_OK) return error;
    PageChain chain = {index, ADD32(stack, SUM), ADD32(stack, NEXT), MEM_BU(NOTE_START_PAGE, note),
                       MEM_BU(NOTE_START_BANK, note), 1};
    while (chain.bank < bank_count(pak)) {
        error = access_index(pak, index, INDEX_READ, chain.bank);
        if (error == PAK_OK) error = release_chain(pak, chain);
        if (error == PAK_OK) error = access_index(pak, index, INDEX_WRITE, chain.bank);
        if (error != PAK_OK) return error;
        const uint16_t next = MEM_HU(NEXT, stack);
        if (next == LINK_END) break;
        chain.bank = link_bank(next);
        chain.start = link_page(next);
    }
    if (chain.bank >= bank_count(pak)) return PAK_INCONSISTENT;
    MEM_W(NOTE_GAME, note) = 0;
    MEM_H(NOTE_COMPANY, note) = 0;
    MEM_H(NOTE_START_BANK, note) = 0;
    MEM_H(NOTE_DATA_SUM, note) = 0;
    for (int32_t i = 0; i < NAME_LENGTH; ++i) MEM_B(NOTE_NAME + i, note) = 0;
    for (int32_t i = 0; i < EXTENSION_LENGTH; ++i) MEM_B(NOTE_EXTENSION + i, note) = 0;
    MEM_B(NOTE_STATUS, note) = 0;
    return write_block(pak, note_block(pak, MEM_W(NUMBER, stack)), note, 0);
}

static int32_t follow_link(Pak pak, gpr loaded_bank, gpr index, gpr link) {
    enum { FRAME = 0x20 };
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const uint8_t loaded = MEM_BU(0, loaded_bank);
    const uint8_t bank = MEM_BU(0, link);
    int32_t error = PAK_OK;
    MEM_B(0, loaded_bank) = (int8_t)bank;
    if (loaded != bank) error = access_index(pak, index, INDEX_READ, MEM_BU(0, loaded_bank));
    if (error == PAK_OK) {
        set_link(rdram, link, 0, get_link(rdram, index, MEM_BU(1, link)));
        const uint16_t next = MEM_HU(0, link);
        if (!is_stored_page(pak, next)) error = next == LINK_END ? PAK_INVALID : PAK_INCONSISTENT;
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

typedef struct {
    int32_t note, offset, bytes;
    gpr data;
    uint8_t writing;
} NoteTransfer;

static int32_t transfer_blocks(Pak pak, NoteTransfer transfer, uint16_t start) {
    const int32_t LOADED_BANK = (int32_t)AERO_ADDR(0x23, 0x43);
    const int32_t LINK = (int32_t)AERO_ADDR(0x30, 0x50);
    const int32_t INDEX = (int32_t)AERO_ADDR(0x34, 0x54);
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    const gpr loaded_bank = ADD32(stack, LOADED_BANK);
    const gpr index = ADD32(stack, INDEX);
    const gpr link = ADD32(stack, LINK);
    gpr data = transfer.data;
    int32_t block = transfer.offset / BLOCK_SIZE;
    int32_t error;
    MEM_B(0, loaded_bank) = (int8_t)0xFF;
    MEM_H(0, link) = (int16_t)start;
    for (; block >= BLOCKS_PER_PAGE; block -= BLOCKS_PER_PAGE) {
        error = follow_link(pak, loaded_bank, index, link);
        if (error != PAK_OK) return error;
    }
    for (int32_t remaining = transfer.bytes / BLOCK_SIZE; remaining > 0; --remaining) {
        if (block == BLOCKS_PER_PAGE) {
            error = follow_link(pak, loaded_bank, index, link);
            if (error != PAK_OK) return error;
            block = 0;
        }
        if (MEM_BU(PAK_ACTIVE_BANK, pak.file) != MEM_BU(0, link)) {
            error = switch_bank(pak, MEM_BU(0, link));
            if (error != PAK_OK) return error;
        }
        const uint32_t address = MEM_BU(1, link) * BLOCKS_PER_PAGE + block;
        error = transfer.writing ? write_block(pak, address, data, 0) : read_block(pak, address, data);
        if (error != PAK_OK) return error;
        data = ADD32(data, BLOCK_SIZE);
        ++block;
    }
    return PAK_OK;
}

static int32_t transfer_note(Pak pak, NoteTransfer transfer) {
    const int32_t NOTE = (int32_t)AERO_ADDR(0x134, 0x154);
    uint8_t* rdram = pak.rdram;
    const gpr note = ADD32(pak.ctx->r29, NOTE);
    if (transfer.note >= pak_word(pak, PAK_NOTE_COUNT) || transfer.note < 0) return PAK_INVALID;
    if (transfer.bytes <= 0 || transfer.bytes % BLOCK_SIZE != 0) return PAK_INVALID;
    if (transfer.offset < 0 || transfer.offset % BLOCK_SIZE != 0) return PAK_INVALID;
    int32_t error = begin_operation(pak);
    if (error == PAK_OK) error = read_block(pak, note_block(pak, transfer.note), note);
    if (error != PAK_OK) return error;
    if (!aero_japan && (MEM_HU(NOTE_COMPANY, note) == 0 || MEM_W(NOTE_GAME, note) == 0)) return PAK_INVALID;
    const uint16_t start = MEM_HU(NOTE_START_BANK, note);
    if (!is_stored_page(pak, start)) return start == LINK_END ? PAK_INVALID : PAK_INCONSISTENT;
    if (!transfer.writing && (MEM_BU(NOTE_STATUS, note) & NOTE_WRITTEN) == 0) return PAK_BAD_DATA;
    error = transfer_blocks(pak, transfer, start);
    if (error != PAK_OK) return error;
    const uint8_t status = MEM_BU(NOTE_STATUS, note);
    if (transfer.writing != 1 || (status & NOTE_WRITTEN) != 0) return PAK_OK;
    MEM_B(NOTE_STATUS, note) = (int8_t)(status | NOTE_WRITTEN);
    error = switch_bank(pak, 0);
    return error != PAK_OK ? error : write_block(pak, note_block(pak, transfer.note), note, 0);
}

static int32_t clear_page(Pak pak, int32_t page, gpr zeros, uint8_t bank) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_ADDR(0x28, 0x38));
    int32_t error = switch_bank(pak, bank);
    if (error == PAK_OK) {
        for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
            if (write_block(pak, (uint32_t)page * BLOCKS_PER_PAGE + i, zeros, 0) != PAK_OK) break;
        }
        error = switch_bank(pak, 0);
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

typedef struct {
    gpr index, first, reserved, unfinished;
    int32_t pages;
    uint8_t bank;
} PageRequest;

static int32_t reserve_pages(Pak pak, PageRequest request) {
    const int32_t ZEROS = (int32_t)AERO_ADDR(0x24, 0x54);
    uint8_t* rdram = pak.rdram;
    const gpr zeros = ADD32(pak.ctx->r29, ZEROS);
    int32_t page = first_page(pak, request.bank);
    while (page < PAGES_PER_BANK && get_link(rdram, request.index, page) != LINK_FREE) ++page;
    if (page == PAGES_PER_BANK) {
        MEM_W(0, request.first) = NO_PAGE;
        return PAK_OK;
    }
    for (int32_t i = 0; i < BLOCK_SIZE; ++i) MEM_B(i, zeros) = 0;
    const int32_t first = page;
    int32_t previous = page++;
    MEM_W(0, request.reserved) = 1;
    for (; MEM_W(0, request.reserved) < request.pages && page < PAGES_PER_BANK; ++page) {
        if (get_link(rdram, request.index, page) != LINK_FREE) continue;
        set_link(rdram, request.index, previous, (uint16_t)(request.bank << 8 | page));
        const int32_t error = clear_page(pak, previous, zeros, request.bank);
        if (error != PAK_OK) return error;
        previous = page;
        MEM_W(0, request.reserved) = (int32_t)ADD32(MEM_W(0, request.reserved), 1);
    }
    MEM_W(0, request.first) = first;
    if (page == PAGES_PER_BANK && MEM_W(0, request.reserved) < request.pages) {
        MEM_W(0, request.unfinished) = previous;
        return PAK_OK;
    }
    set_link(rdram, request.index, previous, LINK_END);
    const int32_t error = clear_page(pak, previous, zeros, request.bank);
    MEM_W(0, request.unfinished) = 0;
    return error;
}

static int32_t allocate_pages(Pak pak, PageRequest request) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_ADDR(0x50, 0x80));
    const int32_t error = reserve_pages(pak, request);
    pak.ctx->r29 = caller_stack;
    return error;
}

#define CREATE_FRAME        ((int32_t)AERO_ADDR(0x278u, 0x2A8u))
#define CREATE_FREE_BYTES   ((int32_t)AERO_ADDR(0x30u, 0x60u))
#define CREATE_NOTE         ((int32_t)AERO_ADDR(0x3Cu, 0x6Cu))
#define CREATE_LINKED_INDEX ((int32_t)AERO_ADDR(0x5Cu, 0x8Cu))
#define CREATE_INDEX        ((int32_t)AERO_ADDR(0x15Cu, 0x18Cu))
#define CREATE_UNFINISHED   ((int32_t)AERO_ADDR(0x26Cu, 0x29Cu))
#define CREATE_RESERVED     ((int32_t)AERO_ADDR(0x270u, 0x2A0u))
#define CREATE_FIRST        ((int32_t)AERO_ADDR(0x274u, 0x2A4u))

static void keep_unfinished_page(Pak pak, int32_t page) {
    enum { LAST_UNFINISHED = 0x298 };
    uint8_t* rdram = pak.rdram;
    if (aero_japan) MEM_W(LAST_UNFINISHED, pak.ctx->r29) = page;
}

static int32_t reserve_note_pages(Pak pak, int32_t pages, uint16_t* start) {
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    const gpr linked = ADD32(stack, CREATE_LINKED_INDEX);
    PageRequest request = {ADD32(stack, CREATE_INDEX), ADD32(stack, CREATE_FIRST), ADD32(stack, CREATE_RESERVED),
                           ADD32(stack, CREATE_UNFINISHED), pages, 0};
    int linked_banks = 0;
    int32_t unfinished = 0;
    uint8_t linked_bank = 0;
    for (; request.bank < bank_count(pak); ++request.bank) {
        int32_t error = access_index(pak, request.index, INDEX_READ, request.bank);
        if (error == PAK_OK) error = allocate_pages(pak, request);
        if (error != PAK_OK) return error;
        const int32_t first = MEM_W(0, request.first);
        if (first == NO_PAGE) continue;
        const uint16_t link = (uint16_t)(request.bank << 8 | (uint8_t)first);
        if (linked_banks++ == 0) {
            *start = link;
        } else {
            set_link(rdram, linked, unfinished, link);
            error = access_index(pak, linked, INDEX_WRITE, linked_bank);
            if (error != PAK_OK) return error;
        }
        for (int32_t i = 0; i < PAGES_PER_BANK; ++i) set_link(rdram, linked, i, get_link(rdram, request.index, i));
        unfinished = MEM_W(0, request.unfinished);
        keep_unfinished_page(pak, unfinished);
        linked_bank = request.bank;
        const int32_t reserved = MEM_W(0, request.reserved);
        request.pages = reserved < request.pages ? request.pages - reserved : 0;
        if (request.pages == 0) break;
    }
    const int32_t first = MEM_W(0, request.first);
    if (request.pages > 0 || first == NO_PAGE) return PAK_INCONSISTENT;
    set_link(rdram, linked, unfinished, (uint16_t)(request.bank << 8 | (uint8_t)first));
    return access_index(pak, linked, INDEX_WRITE, linked_bank);
}

static int32_t create_note(Pak pak, NoteQuery query, int32_t bytes) {
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    const gpr note = ADD32(stack, CREATE_NOTE);
    const int32_t pages = (int32_t)((uint32_t)bytes + PAGE_BYTES - 1) / PAGE_BYTES;
    uint16_t start = 0;
    keep_unfinished_page(pak, 0);
    if (query.company == 0 || query.game == 0) return PAK_INVALID;
    int32_t error = check_ready(pak);
    if (error != PAK_OK) return error;
    error = find_note(pak, query);
    if (error != PAK_OK && error != PAK_INVALID) return error;
    if (MEM_W(0, query.result) != NO_NOTE) return PAK_NOTE_EXISTS;
    count_free_bytes(pak, ADD32(stack, CREATE_FREE_BYTES));
    if (MEM_W(CREATE_FREE_BYTES, stack) < bytes) return PAK_DATA_FULL;
    if (pages == 0) return PAK_INVALID;
    error = find_note(pak, (NoteQuery){.result = query.result});
    if (error != PAK_OK && error != PAK_INVALID) return error;
    if (MEM_W(0, query.result) == NO_NOTE) return PAK_NOTES_FULL;
    error = reserve_note_pages(pak, pages, &start);
    if (error != PAK_OK) return error;
    MEM_H(NOTE_DATA_SUM, note) = 0;
    MEM_H(NOTE_START_BANK, note) = (int16_t)start;
    MEM_H(NOTE_COMPANY, note) = (int16_t)query.company;
    MEM_W(NOTE_GAME, note) = query.game;
    copy_bytes(rdram, ADD32(note, NOTE_NAME), query.name, NAME_LENGTH);
    copy_bytes(rdram, ADD32(note, NOTE_EXTENSION), query.extension, EXTENSION_LENGTH);
    return write_block(pak, note_block(pak, MEM_W(0, query.result)), note, 0);
}

static Pak opened_pak(uint8_t* rdram, recomp_context* ctx) { return (Pak){rdram, ctx, ctx->r4}; }

static NoteQuery note_query(uint8_t* rdram, recomp_context* ctx, gpr result) {
    return (NoteQuery){(uint16_t)ctx->r5, (int32_t)ctx->r6, ctx->r7, MEM_W(0x10, ctx->r29), result};
}

void aero_open_pak(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = {rdram, ctx, ctx->r5};
    const gpr queue = ctx->r4;
    const gpr channel = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x68, 0x88));
    ctx->r2 = open_pak(pak, queue, channel);
    ctx->r29 = caller_stack;
}

void aero_mount_pak(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = {rdram, ctx, ctx->r5};
    const gpr queue = ctx->r4;
    const gpr channel = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    ctx->r2 = mount_pak(pak, queue, channel);
    ctx->r29 = caller_stack;
}

void aero_find_pak_note(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = find_note(opened_pak(rdram, ctx), note_query(rdram, ctx, MEM_W(0x14, ctx->r29)));
}

void aero_count_pak_notes(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const gpr capacity = ctx->r5;
    const gpr used = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x48, 0x58));
    ctx->r2 = count_notes(pak, capacity, used);
    ctx->r29 = caller_stack;
}

void aero_count_free_pak_bytes(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = count_free_bytes(opened_pak(rdram, ctx), ctx->r5);
}

void aero_describe_pak_note(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const int32_t number = (int32_t)ctx->r5;
    const gpr description = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x150, 0x170));
    ctx->r2 = describe_note(pak, number, description);
    ctx->r29 = caller_stack;
}

void aero_refresh_pak_id(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = reload_id(opened_pak(rdram, ctx)); }
void aero_reload_pak_id(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = reload_id(opened_pak(rdram, ctx)); }

void aero_delete_pak_note(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const NoteQuery query = note_query(rdram, ctx, 0);
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x160, 0x180));
    ctx->r2 = delete_note(pak, query);
    ctx->r29 = caller_stack;
}

void aero_release_pak_pages(uint8_t* rdram, recomp_context* ctx) {
    const gpr stack = ctx->r29;
    const PageChain chain = {ctx->r5, ctx->r7, MEM_W(0x14, stack), (uint8_t)ctx->r6, MEM_BU(0x13, stack),
                             MEM_W(0x18, stack) == 1};
    ctx->r2 = release_chain(opened_pak(rdram, ctx), chain);
}

void aero_sum_pak_page(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = sum_page(opened_pak(rdram, ctx), (uint8_t)ctx->r5, ctx->r6, (uint8_t)ctx->r7);
}

void aero_follow_pak_link(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = follow_link(opened_pak(rdram, ctx), ctx->r5, ctx->r6, ctx->r7);
}

void aero_transfer_pak_note(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const NoteTransfer transfer = {(int32_t)ctx->r5, (int32_t)ctx->r7, MEM_W(0x10, ctx->r29), MEM_W(0x14, ctx->r29),
                                   (uint8_t)ctx->r6};
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x158, 0x178));
    ctx->r2 = transfer_note(pak, transfer);
    ctx->r29 = caller_stack;
}

void aero_create_pak_note(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const NoteQuery query = note_query(rdram, ctx, MEM_W(0x18, ctx->r29));
    const int32_t bytes = MEM_W(0x14, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, CREATE_FRAME);
    ctx->r2 = create_note(pak, query, bytes);
    ctx->r29 = caller_stack;
}

void aero_allocate_pak_pages(uint8_t* rdram, recomp_context* ctx) {
    const gpr stack = ctx->r29;
    const PageRequest request = {ctx->r5, ctx->r7, MEM_W(0x14, stack), MEM_W(0x18, stack), (int32_t)ctx->r6,
                                 MEM_BU(0x13, stack)};
    ctx->r2 = allocate_pages(opened_pak(rdram, ctx), request);
}

void aero_clear_pak_page(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = clear_page(opened_pak(rdram, ctx), (int32_t)ctx->r5, ctx->r6, (uint8_t)ctx->r7);
}

void aero_sum_pak_bytes(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = sum_bytes(rdram, ctx->r4, (int32_t)ctx->r5);
}

void aero_sum_pak_id(uint8_t* rdram, recomp_context* ctx) {
    sum_id(rdram, ctx->r4, ctx->r5, ctx->r6);
    ctx->r2 = PAK_OK;
}

void aero_repair_pak_id(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = repair_id(opened_pak(rdram, ctx), ctx->r5, ctx->r6);
}

void aero_restore_pak_id(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = restore_id(opened_pak(rdram, ctx), ctx->r5);
}

void aero_check_pak_id(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = check_id(opened_pak(rdram, ctx)); }

void aero_access_pak_index(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = access_index(opened_pak(rdram, ctx), ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7);
}

void aero_select_pak_bank(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = select_active_bank(opened_pak(rdram, ctx));
}

void aero_repair_pak_files(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = repair_files(opened_pak(rdram, ctx)); }

void aero_map_pak_links(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = map_references(opened_pak(rdram, ctx), ctx->r5);
}

void aero_count_pak_links(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = count_links_to(opened_pak(rdram, ctx), (uint16_t)((uint32_t)ctx->r5 >> 16), ctx->r6);
}
