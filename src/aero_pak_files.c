#include "aero_guest_sdk.h"
#include "aero_pak_layout.h"

enum {
    BLOCK_SIZE = 0x20,
    BLOCKS_PER_PAGE = 8,
    PAGES_PER_BANK = 0x80,
    PAGE_BYTES = 0x100,

    ID_REPAIRED = 0x00,
    ID_RANDOM = 0x04,
    ID_SERIAL = 0x08,
    ID_SERIAL_WORDS = 4,
    ID_DEVICE = 0x18,
    ID_DEVICE_IS_PAK = 0x1,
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

    ENTRY_GAME_CODE = 0x00,
    ENTRY_COMPANY_CODE = 0x04,
    ENTRY_START_BANK = 0x06,
    ENTRY_START_PAGE = 0x07,
    ENTRY_STATUS = 0x08,
    ENTRY_DATA_SUM = 0x0A,
    ENTRY_SUFFIX = 0x0C,
    ENTRY_NAME = 0x10,
    ENTRY_STATUS_WRITTEN = 0x2,

    LINK_BANK = 0,
    LINK_PAGE = 1,
    LINK_SIZE = 2,
    LINK_END = 1,
    LINK_FREE = 3,

    INDEX_READ = 0,
    INDEX_WRITE = 1,
    INDEX_SUM = 1,

    MAP_LOADED_BANK = 0x100,
    MAP_REFERENCES = 0x101,
    MAP_SIZE = 0x100,
    MAP_BANKS_PER_BYTE = 8,

    NO_NOTE = -1,
    NO_PAGE = -1,
    NO_BANK = 0xFF,
    ID_AREA_PROTECTED = 0,
    ID_AREA_ALLOWED = 1,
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
    return (int32_t)aero_guest_result(pak.rdram, pak.ctx, AERO_ENTRY(aero_pak_read), pak_word(pak, PAK_QUEUE),
                                      pak_word(pak, PAK_CHANNEL), block_argument(block), buffer);
}

static int32_t write_block(Pak pak, uint32_t block, gpr buffer, int32_t allow_id_area) {
    uint8_t* rdram = pak.rdram;
    MEM_W(STACK_ARGUMENT(4), pak.ctx->r29) = allow_id_area;
    return (int32_t)aero_guest_result(rdram, pak.ctx, AERO_ENTRY(aero_pak_write), pak_word(pak, PAK_QUEUE),
                                      pak_word(pak, PAK_CHANNEL), block_argument(block), buffer);
}

static int32_t select_active_bank(Pak pak) {
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x48, 0x58);
    const int32_t BUFFER = (int32_t)AERO_BRANCH(0x28, 0x38);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr buffer = ADD32(pak.ctx->r29, BUFFER);
    for (int32_t i = 0; i < BLOCK_SIZE; ++i) MEM_B(i, buffer) = MEM_B(PAK_ACTIVE_BANK, pak.file);
    const int32_t error = write_block(pak, BANK_SELECT_BLOCK, buffer, ID_AREA_PROTECTED);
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
static uint32_t note_block(Pak pak, int32_t note) {
    return (uint32_t)pak_word(pak, PAK_DIRECTORY_BLOCK) + (uint32_t)note;
}
static uint8_t link_bank(uint16_t link) { return (uint8_t)(link >> 8); }
static uint8_t link_page(uint16_t link) { return (uint8_t)link; }

static uint16_t get_link(uint8_t* rdram, gpr index, int32_t page) {
    return POINTEE_HU(ADD32(index, (uint32_t)page * LINK_SIZE));
}

static void set_link(uint8_t* rdram, gpr index, int32_t page, uint16_t link) {
    POINTEE_H(ADD32(index, page * LINK_SIZE)) = (int16_t)link;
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
    enum { HALF_SIZE = 2 };
    POINTEE_H(inverted_sum) = 0;
    POINTEE_H(sum) = POINTEE_H(inverted_sum);
    for (int32_t i = 0; i < ID_SUM; i += HALF_SIZE) {
        const uint16_t half = MEM_HU(i, id);
        POINTEE_H(sum) = (int16_t)(POINTEE_HU(sum) + half);
        POINTEE_H(inverted_sum) = (int16_t)(POINTEE_HU(inverted_sum) + (uint16_t)~half);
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
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x40, 0x50);
    const int32_t BUFFER = (int32_t)AERO_BRANCH(0x1C, 0x2C);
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
    if ((pak_word(pak, PAK_FLAGS) & PAK_FLAG_READY) == 0) return PAK_INVALID;
    return check_id(pak) == PAK_CHANGED ? PAK_CHANGED : PAK_OK;
}

static int32_t restore_id_from_copy(Pak pak, gpr id) {
    const int32_t SUM = (int32_t)AERO_BRANCH(0x2A, 0x52);
    const int32_t INVERTED_SUM = (int32_t)AERO_BRANCH(0x28, 0x50);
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
    if (good == ID_COPIES) return PAK_DAMAGED;
    for (int i = 0; i < ID_COPIES; ++i) {
        if (i == good) continue;
        error = write_block(pak, k_id_blocks[i], id, ID_AREA_ALLOWED);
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
    POINTEE_B(pattern) = (int8_t)(bank | MARKER);
    for (int32_t i = 1; i < BLOCK_SIZE; ++i) MEM_B(i, pattern) = (int8_t)~MEM_BU(i, pattern);
    error = write_block(pak, 0, pattern, ID_AREA_PROTECTED);
    if (error == PAK_OK) error = read_block(pak, 0, readback);
    if (error != PAK_OK) return error;
    *present = blocks_match(rdram, pattern, readback, BLOCK_SIZE);
    if (!*present || bank == 0) return PAK_OK;
    error = switch_bank(pak, 0);
    if (error == PAK_OK) error = read_block(pak, 0, pattern);
    if (error == PAK_OK) *present = POINTEE_BU(pattern) == MARKER;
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
    const int32_t PATTERN = (int32_t)AERO_BRANCH(0x54, 0x7C);
    const int32_t READBACK = (int32_t)AERO_BRANCH(0x34, 0x5C);
    uint8_t* rdram = pak.rdram;
    const gpr pattern = ADD32(pak.ctx->r29, PATTERN);
    int32_t banks;
    int32_t error = return_to_first_bank(pak);
    if (error != PAK_OK) return error;
    MEM_W(ID_REPAIRED, id) = -1;
    LOOKUP_FUNC(AERO_ENTRY(osGetCount))(rdram, pak.ctx);
    MEM_W(ID_RANDOM, id) = (int32_t)pak.ctx->r2;
    for (int32_t i = 0; i < ID_SERIAL_WORDS; ++i) {
        MEM_W(ID_SERIAL + i * WORD_SIZE, id) = MEM_W(ID_SERIAL + i * WORD_SIZE, damaged);
    }
    error = count_banks(pak, pattern, ADD32(pak.ctx->r29, READBACK), &banks);
    if (error != PAK_OK) return error;
    MEM_H(ID_DEVICE, id) = (int16_t)((MEM_HU(ID_DEVICE, damaged) & ~ID_DEVICE_IS_PAK) | (banks > 0));
    MEM_B(ID_BANKS, id) = (int8_t)banks;
    MEM_B(ID_VERSION, id) = MEM_B(ID_VERSION, damaged);
    sum_id(rdram, id, ADD32(id, ID_SUM), ADD32(id, ID_INVERTED_SUM));
    for (int i = 0; i < ID_COPIES; ++i) {
        error = write_block(pak, k_id_blocks[i], id, ID_AREA_ALLOWED);
        if (error != PAK_OK) return error;
    }
    error = read_block(pak, ID_BLOCK, pattern);
    if (error != PAK_OK) return error;
    return blocks_match(rdram, id, pattern, BLOCK_SIZE) ? PAK_OK : PAK_DAMAGED;
}

static int32_t restore_id(Pak pak, gpr id) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_BRANCH(0x38, 0x60));
    const int32_t error = restore_id_from_copy(pak, id);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t repair_id(Pak pak, gpr damaged, gpr id) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_BRANCH(0x78, 0xA0));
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
    MEM_W(PAK_DIRECTORY_SIZE, file) = MAX_NOTES;
    MEM_W(PAK_INDEX_BLOCK, file) = INDEX_BLOCK;
    MEM_W(PAK_INDEX_COPY_BLOCK, file) = INDEX_BLOCK + index_blocks;
    MEM_W(PAK_DIRECTORY_BLOCK, file) = INDEX_BLOCK + index_blocks * 2;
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
    if (MEM_HU(ID_SUM, id) != POINTEE_HU(buffers.sum) ||
        MEM_HU(ID_INVERTED_SUM, id) != POINTEE_HU(buffers.inverted_sum)) {
        error = restore_id(pak, id);
        if (error == PAK_DAMAGED && rebuild_damaged) {
            error = repair_id(pak, id, buffers.repaired);
            id = buffers.repaired;
        }
        if (error != PAK_OK) return error;
    }
    if ((MEM_HU(ID_DEVICE, id) & ID_DEVICE_IS_PAK) == 0) {
        error = repair_id(pak, id, buffers.repaired);
        if (error != PAK_OK) return error;
        id = buffers.repaired;
        if ((MEM_HU(ID_DEVICE, id) & ID_DEVICE_IS_PAK) == 0) return PAK_WRONG_DEVICE;
    }
    return apply_id(pak, id);
}

static int32_t load_id(Pak pak, IdBuffers buffers, int rebuild_damaged) {
    const int32_t error = read_block(pak, ID_BLOCK, buffers.id);
    return error != PAK_OK ? error : accept_id(pak, buffers, rebuild_damaged);
}

static int32_t reload_id(Pak pak) {
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x68, 0x88);
    const int32_t REPAIRED = (int32_t)AERO_BRANCH(0x20, 0x40);
    const int32_t ID = (int32_t)AERO_BRANCH(0x40, 0x60);
    const int32_t INVERTED_SUM = (int32_t)AERO_BRANCH(0x60, 0x80);
    const int32_t SUM = (int32_t)AERO_BRANCH(0x62, 0x82);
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
    if (mode == INDEX_WRITE) MEM_B(INDEX_SUM, index) = (int8_t)sum_index(pak, index, bank);
    for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
        const gpr block = ADD32(index, i * BLOCK_SIZE);
        if (mode == INDEX_WRITE) {
            write_block(pak, pak_word(pak, PAK_INDEX_BLOCK) + offset + i, block, ID_AREA_PROTECTED);
            error = write_block(pak, pak_word(pak, PAK_INDEX_COPY_BLOCK) + offset + i, block, ID_AREA_PROTECTED);
        } else {
            error = read_block(pak, pak_word(pak, PAK_INDEX_BLOCK) + offset + i, block);
        }
        if (error != PAK_OK) return error;
    }
    if (mode != INDEX_READ) return PAK_OK;
    const uint8_t sum = sum_index(pak, index, bank);
    int32_t outdated = PAK_INDEX_COPY_BLOCK;
    if (MEM_BU(INDEX_SUM, index) != sum) {
        for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
            read_block(pak, pak_word(pak, PAK_INDEX_COPY_BLOCK) + offset + i, ADD32(index, i * BLOCK_SIZE));
        }
        if (MEM_BU(INDEX_SUM, index) != sum) return PAK_INCONSISTENT;
        outdated = PAK_INDEX_BLOCK;
    }
    for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
        write_block(pak, pak_word(pak, outdated) + offset + i, ADD32(index, i * BLOCK_SIZE), ID_AREA_PROTECTED);
    }
    return PAK_OK;
}

static int32_t access_index(Pak pak, gpr index, uint8_t mode, uint8_t bank) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_BRANCH(0x38, 0x50));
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
        MEM_B(MAP_REFERENCES, slot) = (int8_t)(MEM_BU(MAP_REFERENCES, slot) | 1 << bank % MAP_BANKS_PER_BYTE);
    }
    return PAK_OK;
}

static int32_t map_references(Pak pak, gpr map) {
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x130, 0x168);
    const int32_t INDEX = (int32_t)AERO_BRANCH(0x20, 0x58);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr index = ADD32(pak.ctx->r29, INDEX);
    int32_t error = PAK_OK;
    for (int32_t i = 0; i < MAP_SIZE; ++i) MEM_B(MAP_REFERENCES + i, map) = 0;
    MEM_B(MAP_LOADED_BANK, map) = (int8_t)NO_BANK;
    for (uint8_t bank = 0; error == PAK_OK && bank < bank_count(pak); ++bank) {
        error = map_bank_references(pak, map, index, bank);
    }
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t count_links_to(Pak pak, uint16_t target, gpr map) {
    enum { MANY = 2 };
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x30, 0x38);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr slot = ADD32(map, reference_slot(target));
    int32_t count = 0;
    for (uint8_t bank = 0; count < MANY && bank < bank_count(pak); ++bank) {
        const int32_t first = scan_start(pak, bank);
        if (bank != link_bank(target) && (MEM_BU(MAP_REFERENCES, slot) & 1 << bank % MAP_BANKS_PER_BYTE) == 0) continue;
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
    uint8_t loaded = NO_BANK;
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
    MEM_H(ENTRY_COMPANY_CODE, note) = 0;
    MEM_W(ENTRY_GAME_CODE, note) = 0;
    MEM_H(ENTRY_START_BANK, note) = 0;
    MEM_B(ENTRY_STATUS, note) = 0;
    MEM_H(ENTRY_DATA_SUM, note) = 0;
    const int32_t error = return_to_first_bank(pak);
    return error != PAK_OK ? error : write_block(pak, note_block(pak, number), note, ID_AREA_PROTECTED);
}

static int32_t check_note(Pak pak, int32_t number, int32_t* removed) {
    uint8_t* rdram = pak.rdram;
    const gpr note = ADD32(pak.ctx->r29, CHECK_NOTE);
    int32_t error = read_block(pak, note_block(pak, number), note);
    if (error != PAK_OK) return error;
    const int has_company = MEM_HU(ENTRY_COMPANY_CODE, note) != 0;
    const int has_game = MEM_W(ENTRY_GAME_CODE, note) != 0;
    if (!has_company && !has_game) return PAK_OK;
    int intact = 0;
    if (has_company && has_game) {
        error = follow_note(pak, MEM_HU(ENTRY_START_BANK, note), &intact);
        if (error != PAK_OK) return error;
    }
    if (intact) return PAK_OK;
    error = erase_note(pak, number, note);
    if (error == PAK_OK) ++*removed;
    return error;
}

static int is_note_page(Pak pak, uint16_t link) {
    enum { LOW_HALF = 2 };
    uint8_t* rdram = pak.rdram;
    return link >= MEM_HU(PAK_FIRST_DATA_PAGE + LOW_HALF, pak.file);
}

static int32_t collect_note_starts(Pak pak, gpr starts, gpr note) {
    uint8_t* rdram = pak.rdram;
    for (int32_t i = 0; i < pak_word(pak, PAK_DIRECTORY_SIZE); ++i) {
        const int32_t error = read_block(pak, note_block(pak, i), note);
        if (error != PAK_OK) return error;
        const uint16_t start = MEM_HU(ENTRY_START_BANK, note);
        const int used = MEM_HU(ENTRY_COMPANY_CODE, note) != 0 && MEM_W(ENTRY_GAME_CODE, note) != 0;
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
    for (int32_t i = 0; i < pak_word(pak, PAK_DIRECTORY_SIZE); ++i) {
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
    for (int32_t i = 0; i < pak_word(pak, PAK_DIRECTORY_SIZE); ++i) {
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
    MEM_W(PAK_FLAGS, pak.file) = removed != 0 ? flags | PAK_FLAG_NOTES_REMOVED : flags & ~PAK_FLAG_NOTES_REMOVED;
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
    LOOKUP_FUNC(AERO_ENTRY(aero_acquire_serial))(rdram, pak.ctx);
    pak.ctx->r4 = queue;
    pak.ctx->r5 = channel;
    LOOKUP_FUNC(AERO_ENTRY(aero_pak_status))(rdram, pak.ctx);
    const int32_t error = (int32_t)pak.ctx->r2;
    LOOKUP_FUNC(AERO_ENTRY(aero_release_serial))(rdram, pak.ctx);
    if (error != PAK_OK) return error;
    MEM_W(PAK_QUEUE, pak.file) = (int32_t)queue;
    MEM_W(PAK_CHANNEL, pak.file) = (int32_t)channel;
    MEM_W(PAK_FLAGS, pak.file) = 0;
    return PAK_OK;
}

static int32_t finish_opening(Pak pak) {
    uint8_t* rdram = pak.rdram;
    const int32_t error = repair_files(pak);
    MEM_W(PAK_FLAGS, pak.file) = pak_word(pak, PAK_FLAGS) | PAK_FLAG_READY;
    return error;
}

static int32_t open_pak(Pak pak, gpr queue, gpr channel) {
    const int32_t REPAIRED = (int32_t)AERO_BRANCH(0x18, 0x38);
    const int32_t ID = (int32_t)AERO_BRANCH(0x3C, 0x5C);
    const int32_t INVERTED_SUM = (int32_t)AERO_BRANCH(0x5C, 0x7C);
    const int32_t SUM = (int32_t)AERO_BRANCH(0x5E, 0x7E);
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
    uint8_t* rdram = pak.rdram;
    int32_t error = connect_pak(pak, queue, channel);
    if (error != PAK_OK) return error;
    MEM_B(PAK_ACTIVE_BANK, pak.file) = (int8_t)NO_BANK;
    error = reload_id(pak);
    return error != PAK_OK ? error : finish_opening(pak);
}

typedef struct {
    uint16_t company;
    int32_t game;
    gpr name, suffix, result;
} NoteQuery;

static int note_matches(uint8_t* rdram, gpr note, NoteQuery query) {
    if (MEM_HU(ENTRY_COMPANY_CODE, note) != query.company || MEM_W(ENTRY_GAME_CODE, note) != query.game) return 0;
    if (query.name != 0 && !blocks_match(rdram, query.name, ADD32(note, ENTRY_NAME), NOTE_NAME_LENGTH)) return 0;
    return query.suffix == 0 ||
           blocks_match(rdram, query.suffix, ADD32(note, ENTRY_SUFFIX), NOTE_SUFFIX_LENGTH);
}

static int32_t find_note(Pak pak, NoteQuery query) {
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x48, 0x78);
    const int32_t NOTE = (int32_t)AERO_BRANCH(0x20, 0x50);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr note = ADD32(pak.ctx->r29, NOTE);
    int32_t error = check_id(pak) == PAK_CHANGED ? PAK_CHANGED : PAK_OK;
    int32_t found = NO_NOTE;
    for (int32_t i = 0; error == PAK_OK && found == NO_NOTE && i < pak_word(pak, PAK_DIRECTORY_SIZE); ++i) {
        error = read_block(pak, note_block(pak, i), note);
        if (error == PAK_OK && note_matches(rdram, note, query)) found = i;
    }
    if (error == PAK_OK) {
        POINTEE_W(query.result) = found;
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
    const int32_t NOTE = (int32_t)AERO_BRANCH(0x20, 0x30);
    uint8_t* rdram = pak.rdram;
    const gpr note = ADD32(pak.ctx->r29, NOTE);
    int32_t count = 0;
    int32_t error = begin_operation(pak);
    if (error != PAK_OK) return error;
    for (int32_t i = 0; i < pak_word(pak, PAK_DIRECTORY_SIZE); ++i) {
        error = read_block(pak, note_block(pak, i), note);
        if (error != PAK_OK) return error;
        count += MEM_HU(ENTRY_COMPANY_CODE, note) != 0 && MEM_W(ENTRY_GAME_CODE, note) != 0;
    }
    POINTEE_W(used) = count;
    POINTEE_W(capacity) = pak_word(pak, PAK_DIRECTORY_SIZE);
    return PAK_OK;
}

static int32_t count_free_bytes(Pak pak, gpr result) {
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x130, 0x150);
    const int32_t INDEX = (int32_t)AERO_BRANCH(0x28, 0x48);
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
    if (error == PAK_OK) POINTEE_W(result) = pages * PAGE_BYTES;
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t measure_note(Pak pak, gpr note, gpr index, gpr last_link, int32_t* pages) {
    uint8_t* rdram = pak.rdram;
    uint8_t page = MEM_BU(ENTRY_START_PAGE, note);
    uint8_t bank = MEM_BU(ENTRY_START_BANK, note);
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
        POINTEE_H(last_link) = (int16_t)link;
        if (link == LINK_END) break;
    }
    return POINTEE_HU(last_link) == LINK_END ? PAK_OK : PAK_INCONSISTENT;
}

static int32_t describe_note(Pak pak, int32_t number, gpr description) {
    const int32_t LAST_LINK = (int32_t)AERO_BRANCH(0x24, 0x44);
    const int32_t NOTE = (int32_t)AERO_BRANCH(0x28, 0x48);
    const int32_t INDEX = (int32_t)AERO_BRANCH(0x48, 0x68);
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    const gpr note = ADD32(stack, NOTE);
    int32_t pages;
    if (number >= pak_word(pak, PAK_DIRECTORY_SIZE) || number < 0) return PAK_INVALID;
    int32_t error = begin_operation(pak);
    if (error == PAK_OK) error = read_block(pak, note_block(pak, number), note);
    if (error != PAK_OK) return error;
    if (MEM_HU(ENTRY_COMPANY_CODE, note) == 0 || MEM_W(ENTRY_GAME_CODE, note) == 0) return PAK_INVALID;
    if (!is_data_link(pak, MEM_HU(ENTRY_START_BANK, note))) return PAK_INCONSISTENT;
    error = measure_note(pak, note, ADD32(stack, INDEX), ADD32(stack, LAST_LINK), &pages);
    if (error != PAK_OK) return error;
    MEM_W(NOTE_BYTES, description) = pages * PAGE_BYTES;
    MEM_H(NOTE_COMPANY_CODE, description) = MEM_H(ENTRY_COMPANY_CODE, note);
    MEM_W(NOTE_GAME_CODE, description) = MEM_W(ENTRY_GAME_CODE, note);
    copy_bytes(rdram, ADD32(description, NOTE_NAME), ADD32(note, ENTRY_NAME), NOTE_NAME_LENGTH);
    copy_bytes(rdram, ADD32(description, NOTE_SUFFIX), ADD32(note, ENTRY_SUFFIX), NOTE_SUFFIX_LENGTH);
    return PAK_OK;
}

static int32_t sum_page(Pak pak, uint8_t page, gpr sum, uint8_t bank) {
    const int32_t FRAME = (int32_t)AERO_BRANCH(0x40, 0x60);
    const int32_t BUFFER = (int32_t)AERO_BRANCH(0x18, 0x38);
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const gpr buffer = ADD32(pak.ctx->r29, BUFFER);
    int32_t error = switch_bank(pak, bank);
    if (error == PAK_OK) {
        for (int32_t i = 0; error == PAK_OK && i < BLOCKS_PER_PAGE; ++i) {
            error = read_block(pak, page * BLOCKS_PER_PAGE + i, buffer);
            if (error == PAK_OK) POINTEE_H(sum) = (int16_t)(sum_bytes(rdram, buffer, BLOCK_SIZE) + POINTEE_HU(sum));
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
    POINTEE_H(chain.next) = (int16_t)link;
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
    POINTEE_H(chain.next) = (int16_t)link;
    return PAK_OK;
}

static int32_t release_chain(Pak pak, PageChain chain) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_BRANCH(0x28, 0x50));
    const int32_t error = release_pages(pak, chain);
    pak.ctx->r29 = caller_stack;
    return error;
}

static int32_t delete_note(Pak pak, NoteQuery query) {
    const int32_t NEXT = (int32_t)AERO_BRANCH(0x30, 0x50);
    const int32_t SUM = (int32_t)AERO_BRANCH(0x32, 0x52);
    const int32_t NOTE = (int32_t)AERO_BRANCH(0x34, 0x54);
    const int32_t INDEX = (int32_t)AERO_BRANCH(0x54, 0x74);
    const int32_t NUMBER = (int32_t)AERO_BRANCH(0x15C, 0x17C);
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
    PageChain chain = {index, ADD32(stack, SUM), ADD32(stack, NEXT), MEM_BU(ENTRY_START_PAGE, note),
                       MEM_BU(ENTRY_START_BANK, note), 1};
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
    MEM_W(ENTRY_GAME_CODE, note) = 0;
    MEM_H(ENTRY_COMPANY_CODE, note) = 0;
    MEM_H(ENTRY_START_BANK, note) = 0;
    MEM_H(ENTRY_DATA_SUM, note) = 0;
    for (int32_t i = 0; i < NOTE_NAME_LENGTH; ++i) MEM_B(ENTRY_NAME + i, note) = 0;
    for (int32_t i = 0; i < NOTE_SUFFIX_LENGTH; ++i) MEM_B(ENTRY_SUFFIX + i, note) = 0;
    MEM_B(ENTRY_STATUS, note) = 0;
    return write_block(pak, note_block(pak, MEM_W(NUMBER, stack)), note, ID_AREA_PROTECTED);
}

static int32_t follow_link(Pak pak, gpr loaded_bank, gpr index, gpr link) {
    enum { FRAME = 0x20 };
    uint8_t* rdram = pak.rdram;
    const gpr caller_stack = aero_guest_enter(pak.ctx, FRAME);
    const uint8_t loaded = POINTEE_BU(loaded_bank);
    const uint8_t bank = MEM_BU(LINK_BANK, link);
    int32_t error = PAK_OK;
    POINTEE_B(loaded_bank) = (int8_t)bank;
    if (loaded != bank) error = access_index(pak, index, INDEX_READ, POINTEE_BU(loaded_bank));
    if (error == PAK_OK) {
        set_link(rdram, link, 0, get_link(rdram, index, MEM_BU(LINK_PAGE, link)));
        const uint16_t next = POINTEE_HU(link);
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
    const int32_t LOADED_BANK = (int32_t)AERO_BRANCH(0x23, 0x43);
    const int32_t LINK = (int32_t)AERO_BRANCH(0x30, 0x50);
    const int32_t INDEX = (int32_t)AERO_BRANCH(0x34, 0x54);
    uint8_t* rdram = pak.rdram;
    const gpr stack = pak.ctx->r29;
    const gpr loaded_bank = ADD32(stack, LOADED_BANK);
    const gpr index = ADD32(stack, INDEX);
    const gpr link = ADD32(stack, LINK);
    gpr data = transfer.data;
    int32_t block = transfer.offset / BLOCK_SIZE;
    int32_t error;
    POINTEE_B(loaded_bank) = (int8_t)NO_BANK;
    POINTEE_H(link) = (int16_t)start;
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
        if (MEM_BU(PAK_ACTIVE_BANK, pak.file) != MEM_BU(LINK_BANK, link)) {
            error = switch_bank(pak, MEM_BU(LINK_BANK, link));
            if (error != PAK_OK) return error;
        }
        const uint32_t address = MEM_BU(LINK_PAGE, link) * BLOCKS_PER_PAGE + block;
        error = transfer.writing ? write_block(pak, address, data, ID_AREA_PROTECTED) : read_block(pak, address, data);
        if (error != PAK_OK) return error;
        data = ADD32(data, BLOCK_SIZE);
        ++block;
    }
    return PAK_OK;
}

static int32_t transfer_note(Pak pak, NoteTransfer transfer) {
    const int32_t NOTE = (int32_t)AERO_BRANCH(0x134, 0x154);
    uint8_t* rdram = pak.rdram;
    const gpr note = ADD32(pak.ctx->r29, NOTE);
    if (transfer.note >= pak_word(pak, PAK_DIRECTORY_SIZE) || transfer.note < 0) return PAK_INVALID;
    if (transfer.bytes <= 0 || transfer.bytes % BLOCK_SIZE != 0) return PAK_INVALID;
    if (transfer.offset < 0 || transfer.offset % BLOCK_SIZE != 0) return PAK_INVALID;
    int32_t error = begin_operation(pak);
    if (error == PAK_OK) error = read_block(pak, note_block(pak, transfer.note), note);
    if (error != PAK_OK) return error;
    if (!aero_japan && (MEM_HU(ENTRY_COMPANY_CODE, note) == 0 || MEM_W(ENTRY_GAME_CODE, note) == 0)) return PAK_INVALID;
    const uint16_t start = MEM_HU(ENTRY_START_BANK, note);
    if (!is_stored_page(pak, start)) return start == LINK_END ? PAK_INVALID : PAK_INCONSISTENT;
    if (!transfer.writing && (MEM_BU(ENTRY_STATUS, note) & ENTRY_STATUS_WRITTEN) == 0) return PAK_BAD_DATA;
    error = transfer_blocks(pak, transfer, start);
    if (error != PAK_OK) return error;
    const uint8_t status = MEM_BU(ENTRY_STATUS, note);
    if (transfer.writing != 1 || (status & ENTRY_STATUS_WRITTEN) != 0) return PAK_OK;
    MEM_B(ENTRY_STATUS, note) = (int8_t)(status | ENTRY_STATUS_WRITTEN);
    error = switch_bank(pak, 0);
    return error != PAK_OK ? error : write_block(pak, note_block(pak, transfer.note), note, ID_AREA_PROTECTED);
}

static int32_t clear_page(Pak pak, int32_t page, gpr zeros, uint8_t bank) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_BRANCH(0x28, 0x38));
    int32_t error = switch_bank(pak, bank);
    if (error == PAK_OK) {
        for (int32_t i = 0; i < BLOCKS_PER_PAGE; ++i) {
            if (write_block(pak, (uint32_t)page * BLOCKS_PER_PAGE + i, zeros, ID_AREA_PROTECTED) != PAK_OK) break;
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
    const int32_t ZEROS = (int32_t)AERO_BRANCH(0x24, 0x54);
    uint8_t* rdram = pak.rdram;
    const gpr zeros = ADD32(pak.ctx->r29, ZEROS);
    int32_t page = first_page(pak, request.bank);
    while (page < PAGES_PER_BANK && get_link(rdram, request.index, page) != LINK_FREE) ++page;
    if (page == PAGES_PER_BANK) {
        POINTEE_W(request.first) = NO_PAGE;
        return PAK_OK;
    }
    for (int32_t i = 0; i < BLOCK_SIZE; ++i) MEM_B(i, zeros) = 0;
    const int32_t first = page;
    int32_t previous = page++;
    POINTEE_W(request.reserved) = 1;
    for (; POINTEE_W(request.reserved) < request.pages && page < PAGES_PER_BANK; ++page) {
        if (get_link(rdram, request.index, page) != LINK_FREE) continue;
        set_link(rdram, request.index, previous, (uint16_t)(request.bank << 8 | page));
        const int32_t error = clear_page(pak, previous, zeros, request.bank);
        if (error != PAK_OK) return error;
        previous = page;
        POINTEE_W(request.reserved) = S32((uint32_t)POINTEE_W(request.reserved) + 1);
    }
    POINTEE_W(request.first) = first;
    if (page == PAGES_PER_BANK && POINTEE_W(request.reserved) < request.pages) {
        POINTEE_W(request.unfinished) = previous;
        return PAK_OK;
    }
    set_link(rdram, request.index, previous, LINK_END);
    const int32_t error = clear_page(pak, previous, zeros, request.bank);
    POINTEE_W(request.unfinished) = 0;
    return error;
}

static int32_t allocate_pages(Pak pak, PageRequest request) {
    const gpr caller_stack = aero_guest_enter(pak.ctx, AERO_BRANCH(0x50, 0x80));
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
        const int32_t first = POINTEE_W(request.first);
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
        unfinished = POINTEE_W(request.unfinished);
        keep_unfinished_page(pak, unfinished);
        linked_bank = request.bank;
        const int32_t reserved = POINTEE_W(request.reserved);
        request.pages = reserved < request.pages ? request.pages - reserved : 0;
        if (request.pages == 0) break;
    }
    const int32_t first = POINTEE_W(request.first);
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
    if (POINTEE_W(query.result) != NO_NOTE) return PAK_NOTE_EXISTS;
    count_free_bytes(pak, ADD32(stack, CREATE_FREE_BYTES));
    if (MEM_W(CREATE_FREE_BYTES, stack) < bytes) return PAK_DATA_FULL;
    if (pages == 0) return PAK_INVALID;
    error = find_note(pak, (NoteQuery){.result = query.result});
    if (error != PAK_OK && error != PAK_INVALID) return error;
    if (POINTEE_W(query.result) == NO_NOTE) return PAK_DIRECTORY_FULL;
    error = reserve_note_pages(pak, pages, &start);
    if (error != PAK_OK) return error;
    MEM_H(ENTRY_DATA_SUM, note) = 0;
    MEM_H(ENTRY_START_BANK, note) = (int16_t)start;
    MEM_H(ENTRY_COMPANY_CODE, note) = (int16_t)query.company;
    MEM_W(ENTRY_GAME_CODE, note) = query.game;
    copy_bytes(rdram, ADD32(note, ENTRY_NAME), query.name, NOTE_NAME_LENGTH);
    copy_bytes(rdram, ADD32(note, ENTRY_SUFFIX), query.suffix, NOTE_SUFFIX_LENGTH);
    return write_block(pak, note_block(pak, POINTEE_W(query.result)), note, ID_AREA_PROTECTED);
}

static Pak opened_pak(uint8_t* rdram, recomp_context* ctx) { return (Pak){rdram, ctx, ctx->r4}; }

static NoteQuery note_query(uint8_t* rdram, recomp_context* ctx, gpr result) {
    return (NoteQuery){(uint16_t)ctx->r5, (int32_t)ctx->r6, ctx->r7, MEM_W(STACK_ARGUMENT(4), ctx->r29), result};
}

void aero_open_pak(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = {rdram, ctx, ctx->r5};
    const gpr queue = ctx->r4;
    const gpr channel = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x68, 0x88));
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
    ctx->r2 = find_note(opened_pak(rdram, ctx), note_query(rdram, ctx, MEM_W(STACK_ARGUMENT(5), ctx->r29)));
}

void aero_count_pak_notes(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const gpr capacity = ctx->r5;
    const gpr used = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x48, 0x58));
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
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x150, 0x170));
    ctx->r2 = describe_note(pak, number, description);
    ctx->r29 = caller_stack;
}

void aero_refresh_pak_id(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = reload_id(opened_pak(rdram, ctx)); }
void aero_reload_pak_id(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = reload_id(opened_pak(rdram, ctx)); }

void aero_delete_pak_note(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const NoteQuery query = note_query(rdram, ctx, 0);
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x160, 0x180));
    ctx->r2 = delete_note(pak, query);
    ctx->r29 = caller_stack;
}

void aero_release_pak_pages(uint8_t* rdram, recomp_context* ctx) {
    const gpr stack = ctx->r29;
    const PageChain chain = {ctx->r5, ctx->r7, MEM_W(STACK_ARGUMENT(5), stack), (uint8_t)ctx->r6,
                             MEM_BU(STACK_ARGUMENT_BYTE(4), stack), MEM_W(STACK_ARGUMENT(6), stack) == 1};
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
    const NoteTransfer transfer = {(int32_t)ctx->r5, (int32_t)ctx->r7, MEM_W(STACK_ARGUMENT(4), ctx->r29),
                                   MEM_W(STACK_ARGUMENT(5), ctx->r29), (uint8_t)ctx->r6};
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x158, 0x178));
    ctx->r2 = transfer_note(pak, transfer);
    ctx->r29 = caller_stack;
}

void aero_create_pak_note(uint8_t* rdram, recomp_context* ctx) {
    const Pak pak = opened_pak(rdram, ctx);
    const NoteQuery query = note_query(rdram, ctx, MEM_W(STACK_ARGUMENT(6), ctx->r29));
    const int32_t bytes = MEM_W(STACK_ARGUMENT(5), ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, CREATE_FRAME);
    ctx->r2 = create_note(pak, query, bytes);
    ctx->r29 = caller_stack;
}

void aero_allocate_pak_pages(uint8_t* rdram, recomp_context* ctx) {
    const gpr stack = ctx->r29;
    const PageRequest request = {ctx->r5, ctx->r7, MEM_W(STACK_ARGUMENT(5), stack), MEM_W(STACK_ARGUMENT(6), stack),
                                 (int32_t)ctx->r6, MEM_BU(STACK_ARGUMENT_BYTE(4), stack)};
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
