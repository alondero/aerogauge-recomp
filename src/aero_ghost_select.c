#include "aero_ghost_select.h"
#include "aero_race_layout.h"

enum {
    COURSES_PER_GROUP = 6,
    CARTRIDGE_RANGE_SIZE = 8,

    PICTURE_ADDRESS_SIZE = 4,
    PAK_LOAD_FRAME = 2,
    REPAIR_FRAMES = 30,
    JAPAN_DECLINED_FRAMES = 15,

    SECONDS_THREE_FIFTHS = 0x3F19999A,
};

typedef enum { REPAIR_ASKING, REPAIR_CONFIRMING, REPAIR_DECLINED, REPAIR_ACCEPTED } RepairStep;

static int is_ghost_for_race(uint8_t* rdram, int32_t course, int32_t group) {
    return MEM_B(SETUP_COURSE, RACE_SETUP) == course && MEM_B(SETUP_DIFFICULTY, RACE_SETUP) == group;
}

static int is_pak_slot_for_race(uint8_t* rdram, int slot) {
    const gpr header = ADD32(PAK_GHOST_HEADER, slot);
    return MEM_BU(HEADER_PRESENT, header) != 0 &&
           is_ghost_for_race(rdram, MEM_B(HEADER_COURSE, header), MEM_B(HEADER_DIFFICULTY, header));
}

static void find_pak_ghosts(uint8_t* rdram) {
    for (int slot = 0; slot < PAK_SLOTS; ++slot) {
        if (!is_pak_slot_for_race(rdram, slot)) continue;
        const gpr entry = aero_ghost_entry(FIRST_PAK_GHOST + slot);
        aero_add_to_byte(rdram, PAK_GHOST_COUNT, 0, 1);
        MEM_B(ENTRY_CRAFT, entry) = MEM_B(HEADER_CRAFT + slot, PAK_GHOST_HEADER);
        MEM_B(ENTRY_PAINT, entry) = MEM_B(HEADER_PAINT + slot, PAK_GHOST_HEADER);
        MEM_W(ENTRY_TIME, entry) = MEM_W(HEADER_TIME + slot * HEADER_TIME_SIZE, PAK_GHOST_HEADER);
    }
    if (GLOBAL_BU(PAK_GHOST_COUNT) != 1) return;
    for (int slot = PAK_SLOTS - 1; slot >= 0; --slot) {
        if (!is_pak_slot_for_race(rdram, slot)) continue;
        GLOBAL_B(PAK_CHOICE) = FIRST_PAK_GHOST + slot;
        GLOBAL_B(PAK_SLOT) = slot;
        return;
    }
}

void aero_find_pak_ghosts(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    find_pak_ghosts(rdram);
}

static void load_race_staff_ghost(uint8_t* rdram, recomp_context* ctx) {
    const int32_t race = MEM_B(SETUP_DIFFICULTY, RACE_SETUP) * COURSES_PER_GROUP + MEM_B(SETUP_COURSE, RACE_SETUP);
    const int32_t number = POINTEE_B(ADD32(STAFF_GHOST_NUMBERS, race));
    if (number == 0) return;
    const int32_t index = number - 1;
    const gpr source = ADD32(STAFF_GHOST_ENTRIES, index * GHOST_ENTRY_SIZE);
    const gpr entry = aero_ghost_entry(STAFF_GHOST);
    for (int32_t i = 0; i < GHOST_ENTRY_SIZE; i += WORD_SIZE) MEM_W(i, entry) = MEM_W(i, source);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_read_cartridge_range), LOADED_GHOST,
                   ADD32(STAFF_GHOST_RANGES, index * CARTRIDGE_RANGE_SIZE), ctx->r6);
    GLOBAL_B(STAFF_GHOST_FOUND) = 1;
}

static void load_staff_ghost(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    load_race_staff_ghost(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_load_staff_ghost(uint8_t* rdram, recomp_context* ctx) {
    load_staff_ghost(rdram, ctx);
}

static void find_ghosts(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr saved = aero_ghost_entry(SAVED_GHOST);
    load_staff_ghost(rdram, ctx);
    if (MEM_W(ENTRY_TIME, saved) != 0 &&
        is_ghost_for_race(rdram, MEM_BU(ENTRY_COURSE, saved), MEM_B(ENTRY_GROUP, saved))) {
        GLOBAL_B(SAVED_GHOST_FOUND) = 1;
    }
    find_pak_ghosts(rdram);
    ctx->r29 = caller_stack;
}

void aero_check_ghost_sources(uint8_t* rdram, recomp_context* ctx) {
    find_ghosts(rdram, ctx);
}

static int32_t picture_address(uint8_t* rdram, gpr table, int32_t index) {
    return POINTEE_W(ADD32(table, index * PICTURE_ADDRESS_SIZE));
}

static void layout_ghost_details(uint8_t* rdram) {
    int32_t course, craft;
    const uint8_t choice = GLOBAL_BU(GHOST_CHOICE);
    if (choice == PAK_GHOST) {
        const gpr header = ADD32(PAK_GHOST_HEADER, GLOBAL_BU(PAK_SLOT));
        course = MEM_B(HEADER_COURSE, header);
        craft = MEM_B(HEADER_CRAFT, header);
    } else {
        craft = MEM_BU(ENTRY_CRAFT, aero_ghost_entry(choice));
        course = MEM_B(SETUP_COURSE, RACE_SETUP);
    }
    static const AeroSprite k_course_name = {104, 10, 101, 10, 43, 121, {0, 0}, {0, 0}};
    static const AeroSprite k_course = {40, 25, 38, 25, 39, 95, {0, 0}, {0, 0}};
    static const AeroSprite k_craft = {40, 25, 38, 25, 122, 152, {0, 0}, {0, 0}};
    aero_store_sprite(rdram, COURSE_NAME_SPRITE, &k_course_name);
    MEM_W(SPRITE_PIXELS, COURSE_NAME_SPRITE) = picture_address(rdram, COURSE_NAME_PICTURES, course);
    aero_store_sprite(rdram, COURSE_SPRITE, &k_course);
    MEM_W(SPRITE_PIXELS, COURSE_SPRITE) = picture_address(rdram, COURSE_PIXELS, course);
    MEM_W(SPRITE_PALETTE, COURSE_SPRITE) = picture_address(rdram, COURSE_PALETTES, course);
    aero_store_sprite(rdram, CRAFT_SPRITE, &k_craft);
    MEM_W(SPRITE_PIXELS, CRAFT_SPRITE) = picture_address(rdram, CRAFT_PIXELS, craft);
    MEM_W(SPRITE_PALETTE, CRAFT_SPRITE) = picture_address(rdram, CRAFT_PALETTES, craft);
}

void aero_layout_ghost_details(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    layout_ghost_details(rdram);
}

typedef enum { STAY_ON_PAGE = 1, LEAVE_PAGE = 0 } PageResult;

static PageResult go_back(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_B(LEAVING_BACK) = 1;
    GLOBAL_B(PAK_RECORDS_SHOWN) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    return LEAVE_PAGE;
}

static PageResult set_and_stay(uint8_t* rdram, recomp_context* ctx, gpr flag, uint8_t value, uint32_t sound) {
    POINTEE_B(flag) = (int8_t)value;
    aero_play_menu_sound(rdram, ctx, sound);
    return STAY_ON_PAGE;
}

static PageResult start_with_ghost(uint8_t* rdram, recomp_context* ctx, uint8_t ghost) {
    const gpr entry = aero_ghost_entry(ghost);
    GLOBAL_B(PAK_RECORDS_SHOWN) = 0;
    MEM_B(SETUP_SECOND_CRAFT, RACE_SETUP) = MEM_BU(ENTRY_CRAFT, entry);
    MEM_B(SETUP_SECOND_PAINT, RACE_SETUP) = MEM_BU(ENTRY_PAINT, entry);
    MEM_B(SETUP_GHOST_SOURCE, RACE_SETUP) = (int8_t)ghost;
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    return LEAVE_PAGE;
}

static int is_choice_available(uint8_t* rdram, uint8_t choice) {
    if (choice == STAFF_GHOST) return GLOBAL_BU(STAFF_GHOST_FOUND) != 0;
    if (choice == SAVED_GHOST) return GLOBAL_BU(SAVED_GHOST_FOUND) != 0;
    return GLOBAL_BU(PAK_GHOST_COUNT) != 0;
}

static PageResult move_between_sources(uint8_t* rdram, recomp_context* ctx, uint8_t choice, int32_t direction) {
    static const uint8_t k_order[] = {STAFF_GHOST, SAVED_GHOST, PAK_GHOST};
    enum { SOURCES = 3 };
    if (direction != DIRECTION_RIGHT && direction != DIRECTION_LEFT) return STAY_ON_PAGE;
    int position = choice == STAFF_GHOST ? 0 : choice == SAVED_GHOST ? 1 : 2;
    for (int i = 1; i < SOURCES; ++i) {
        position = (position + (direction == DIRECTION_RIGHT ? 1 : SOURCES - 1)) % SOURCES;
        if (is_choice_available(rdram, k_order[position])) {
            return set_and_stay(rdram, ctx, GHOST_CHOICE, k_order[position], SOUND_MOVE);
        }
    }
    return STAY_ON_PAGE;
}

static PageResult read_option_input(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) != direction) {
        if (direction != DIRECTION_UP && direction != DIRECTION_DOWN) return STAY_ON_PAGE;
        return set_and_stay(rdram, ctx, GHOST_CHOICE, choice == NO_GHOST ? USE_GHOST : NO_GHOST, SOUND_MOVE);
    }
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) {
        if (choice == NO_GHOST) {
            GLOBAL_B(PAK_RECORDS_SHOWN) = 0;
            MEM_B(SETUP_GHOST_SOURCE, RACE_SETUP) = NO_GHOST;
            aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
            return LEAVE_PAGE;
        }
        static const uint8_t k_sources[] = {STAFF_GHOST, SAVED_GHOST, PAK_GHOST};
        for (int i = 0; i < 3; ++i) {
            if (is_choice_available(rdram, k_sources[i])) {
                return set_and_stay(rdram, ctx, GHOST_CHOICE, k_sources[i], SOUND_ACCEPT);
            }
        }
        aero_play_menu_sound(rdram, ctx, SOUND_DENIED);
        return STAY_ON_PAGE;
    }
    return (pressed & MENU_BUTTON_B) != 0 ? go_back(rdram, ctx) : STAY_ON_PAGE;
}

static PageResult read_confirmation_input(uint8_t* rdram, recomp_context* ctx, uint8_t ghost) {
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) return start_with_ghost(rdram, ctx, ghost);
    if ((pressed & MENU_BUTTON_B) != 0) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 0, SOUND_CANCEL);
    return STAY_ON_PAGE;
}

static PageResult read_source_input(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    if (GLOBAL_BU(GHOST_CONFIRMING) != 0) return read_confirmation_input(rdram, ctx, choice);
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) != direction) return move_between_sources(rdram, ctx, choice, direction);
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 1, SOUND_ACCEPT);
    if ((pressed & MENU_BUTTON_B) != 0) return set_and_stay(rdram, ctx, GHOST_CHOICE, USE_GHOST, SOUND_CANCEL);
    return STAY_ON_PAGE;
}

static PageResult read_pak_list_input(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) != direction) {
        if (direction == 0) return STAY_ON_PAGE;
        const uint8_t choice = GLOBAL_BU(PAK_CHOICE);
        if (choice == FIRST_PAK_GHOST || choice == SECOND_PAK_GHOST) {
            GLOBAL_B(PAK_CHOICE) = choice == FIRST_PAK_GHOST ? SECOND_PAK_GHOST : FIRST_PAK_GHOST;
            GLOBAL_B(PAK_SLOT) = choice == FIRST_PAK_GHOST;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
        return STAY_ON_PAGE;
    }
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 1, SOUND_ACCEPT);
    if ((pressed & MENU_BUTTON_B) != 0) return set_and_stay(rdram, ctx, PAK_LIST_OPEN, 0, SOUND_CANCEL);
    return STAY_ON_PAGE;
}

static PageResult read_pak_input(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(GHOST_CONFIRMING) != 0) return read_confirmation_input(rdram, ctx, GLOBAL_BU(PAK_CHOICE));
    const uint8_t count = GLOBAL_BU(PAK_GHOST_COUNT);
    if (count == PAK_SLOTS && GLOBAL_BU(PAK_LIST_OPEN) != 0) return read_pak_list_input(rdram, ctx);
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) != direction) return move_between_sources(rdram, ctx, PAK_GHOST, direction);
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) {
        if (count == PAK_SLOTS) return set_and_stay(rdram, ctx, PAK_LIST_OPEN, 1, SOUND_ACCEPT);
        if (count == 1) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 1, SOUND_ACCEPT);
        return STAY_ON_PAGE;
    }
    if ((pressed & MENU_BUTTON_B) == 0) return STAY_ON_PAGE;
    if (GLOBAL_BU(PAK_LIST_OPEN) != 0) return set_and_stay(rdram, ctx, PAK_LIST_OPEN, 0, SOUND_CANCEL);
    return set_and_stay(rdram, ctx, GHOST_CHOICE, USE_GHOST, SOUND_CANCEL);
}

static PageResult read_ghost_input(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t choice = GLOBAL_BU(GHOST_CHOICE);
    if (choice == NO_GHOST || choice == USE_GHOST) return read_option_input(rdram, ctx, choice);
    if (choice == STAFF_GHOST || choice == SAVED_GHOST) return read_source_input(rdram, ctx, choice);
    return choice == PAK_GHOST ? read_pak_input(rdram, ctx) : STAY_ON_PAGE;
}

void aero_read_ghost_input(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const PageResult result = read_ghost_input(rdram, ctx);
    ctx->r2 = result;
    ctx->r29 = caller_stack;
}

static void forget_found_ghosts(uint8_t* rdram) {
    GLOBAL_B(PAK_LIST_OPEN) = 0;
    GLOBAL_B(PAK_GHOST_COUNT) = 0;
    GLOBAL_B(SAVED_GHOST_FOUND) = 0;
    GLOBAL_B(STAFF_GHOST_FOUND) = 0;
    GLOBAL_B(GHOST_CONFIRMING) = 0;
    GLOBAL_B(LEAVING_BACK) = 0;
    GLOBAL_B(PAK_CHOICE) = FIRST_PAK_GHOST;
    GLOBAL_B(PAK_SLOT) = 0;
}

static void restart_ghost_choice(uint8_t* rdram, uint16_t error, uint8_t pak_state) {
    GLOBAL_H(GHOST_PAK_ERROR) = (int16_t)error;
    GLOBAL_B(PAK_HEADERS_READ) = 0;
    forget_found_ghosts(rdram);
    GLOBAL_B(GHOST_PAK_STATE) = (int8_t)pak_state;
    GLOBAL_B(GHOST_CHOICE) = USE_GHOST;
    GLOBAL_B(PAK_LOAD_STEP) = 0;
}

static void prepare_ghost_page(uint8_t* rdram, recomp_context* ctx) {
    if (aero_is_ghost_source(GLOBAL_BU(GHOST_CHOICE))) GLOBAL_B(GHOST_CHOICE) = USE_GHOST;
    forget_found_ghosts(rdram);
    GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
    find_ghosts(rdram, ctx);
    GLOBAL_B(GHOST_SELECT_SETUP_PENDING) = 0;
}

static int is_pak_damaged(uint8_t* rdram) {
    return GLOBAL_BU(GHOST_SELECT_PAK_OPEN_FAILED) != 0 && GLOBAL_HU(GHOST_PAK_ERROR) == PAK_DAMAGED;
}

static void accept_ghost_choice(uint8_t* rdram) {
    const uint8_t choice = GLOBAL_BU(GHOST_CHOICE);
    if (choice == NO_GHOST || choice == USE_GHOST || choice == STAFF_GHOST || choice == SAVED_GHOST) {
        GLOBAL_B(GHOST_SELECT_PAGE_ACTIVE) = 0;
    } else if (choice == PAK_GHOST) {
        GLOBAL_B(GHOST_PAK_STATE) = GLOBAL_BU(PAK_HEADERS_READ) != 0 ? PAK_STATE_LOAD_GHOST : PAK_STATE_OPEN;
    }
}

static void update_ghost_input(uint8_t* rdram, recomp_context* ctx) {
    if (!is_pak_damaged(rdram) && read_ghost_input(rdram, ctx) == LEAVE_PAGE) accept_ghost_choice(rdram);
    if (GLOBAL_BU(GHOST_CHOICE) != PAK_GHOST || is_pak_damaged(rdram)) return;
    if ((GLOBAL_HU(MENU_PRESSED) & (MENU_BUTTON_A | MENU_BUTTON_B)) == 0) return;
    if (GLOBAL_HU(GHOST_PAK_ERROR) != 0) restart_ghost_choice(rdram, 0, PAK_STATE_OPEN);
}

static int is_pak_reading(uint8_t state) {
    return state >= PAK_STATE_OPEN && state <= PAK_STATE_CREATE_NOTE;
}

static void read_pak_headers(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(PAK_HEADERS_READ) != 0) {
        GLOBAL_B(PAK_LOAD_STEP) = 0;
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_LOAD_GHOST;
        return;
    }
    if (GLOBAL_BU(PAK_LOAD_STEP) == 0) {
        GLOBAL_B(PAK_LOAD_STEP) = 1;
        return;
    }
    GLOBAL_B(PAK_LOAD_STEP) =
        (int8_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_step_ghost_pak), 0, GHOST_SELECT_PAK_OPEN_FAILED, ctx->r6);
    if (GLOBAL_HU(GHOST_PAK_ERROR) != 0 || GLOBAL_BU(GHOST_PAK_STATE) != PAK_STATE_IDLE) return;
    find_pak_ghosts(rdram);
    GLOBAL_B(PAK_LOAD_STEP) = 0;
}

static void load_pak_ghost(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t step = GLOBAL_BU(PAK_LOAD_STEP);
    if (step < PAK_LOAD_FRAME) {
        GLOBAL_B(PAK_LOAD_STEP) = step + 1;
        return;
    }
    if (step != PAK_LOAD_FRAME) return;
    GLOBAL_H(GHOST_PAK_ERROR) =
        (int16_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_load_ghost), 0, GLOBAL_BU(PAK_CHOICE), LOADED_GHOST);
    POINTEE_B(GLOBAL_HU(GHOST_PAK_ERROR) == 0 ? GHOST_SELECT_PAGE_ACTIVE : PAK_HEADERS_READ) = 0;
    GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
    GLOBAL_B(PAK_LOAD_STEP) = 0;
}

static void draw_ghost_page(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame) {
    const gpr holder = frame->holders[SCENE_DISPLAY];
    layout_ghost_details(rdram);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_title, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_options, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_option_arrow, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_sources_frame, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_footer_note, holder);
    if (GLOBAL_BU(GHOST_CONFIRMING) == 0) {
        aero_draw_menu_part(rdram, ctx, aero_draw_ghost_sources, holder);
        aero_draw_menu_part(rdram, ctx, aero_draw_missing_ghosts, holder);
        if (GLOBAL_BU(PAK_LIST_OPEN) != 0) aero_draw_menu_part(rdram, ctx, aero_draw_pak_ghost_list, holder);
    }
    aero_draw_menu_part(rdram, ctx, aero_shade_unselected_ghosts, holder);
    if (!aero_is_ghost_source(GLOBAL_BU(GHOST_CHOICE)) || GLOBAL_BU(GHOST_CONFIRMING) == 0) return;
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_confirmation, holder);
    ctx->r5 = COURSE_NAME_SPRITE;
    aero_draw_menu_part(rdram, ctx, aero_draw_tinted_picture, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_details, holder);
    aero_draw_scene_part(rdram, ctx, aero_draw_ghost_craft, frame);
}

static void set_repair_step(uint8_t* rdram, recomp_context* ctx, RepairStep step, int repairs) {
    if (repairs) aero_menu_call(rdram, ctx, AERO_ENTRY(aero_repair_save_pak), ctx->r4, ctx->r5, ctx->r6);
    set_and_stay(rdram, ctx, GHOST_SELECT_PAK_REPAIR_STEP, (uint8_t)step, SOUND_ACCEPT);
}

static void finish_repair(uint8_t* rdram, uint8_t frames, uint16_t error, uint8_t pak_state) {
    if (!aero_step_counter(rdram, PAK_REPAIR_FRAMES, frames)) return;
    restart_ghost_choice(rdram, error, pak_state);
    GLOBAL_B(GHOST_SELECT_PAK_REPAIR_STEP) = REPAIR_ASKING;
}

static void run_pak_repair_usa(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_BRANCH(AERO_ENTRY_US(aero_draw_pak_prompt), AERO_ENTRY_JP(aero_draw_pak_error)),
                   holder, GLOBAL_BU(GHOST_SELECT_PAK_REPAIR_STEP), ctx->r6);
    const uint8_t step = GLOBAL_BU(GHOST_SELECT_PAK_REPAIR_STEP);
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (step == REPAIR_ASKING) {
        if ((pressed & MENU_BUTTON_A) != 0) set_repair_step(rdram, ctx, REPAIR_DECLINED, 0);
        else if ((pressed & MENU_BUTTON_B) != 0) set_repair_step(rdram, ctx, REPAIR_CONFIRMING, 0);
    } else if (step == REPAIR_CONFIRMING) {
        if ((pressed & MENU_BUTTON_A) != 0) set_repair_step(rdram, ctx, REPAIR_ACCEPTED, 1);
        else if ((pressed & MENU_BUTTON_B) != 0) set_repair_step(rdram, ctx, REPAIR_DECLINED, 1);
    } else if (step == REPAIR_ACCEPTED) {
        finish_repair(rdram, REPAIR_FRAMES, 0, PAK_STATE_OPEN);
    } else if (step == REPAIR_DECLINED) {
        finish_repair(rdram, REPAIR_FRAMES, PAK_CHANGED, PAK_STATE_IDLE);
    }
}

static void run_pak_repair_japan(uint8_t* rdram, recomp_context* ctx, gpr holder, uint16_t error) {
    enum { JAPAN_ASKING, JAPAN_DECLINED, JAPAN_REPAIRED };
    const uint8_t step = GLOBAL_BU(GHOST_SELECT_PAK_REPAIR_STEP);
    if (step == JAPAN_ASKING) {
        aero_menu_call(rdram, ctx, AERO_BRANCH(AERO_ENTRY_US(aero_draw_pak_prompt), AERO_ENTRY_JP(aero_draw_pak_error)),
                       holder, error & 0xFF, 1);
        const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
        if ((pressed & MENU_BUTTON_A) != 0) {
            set_and_stay(rdram, ctx, GHOST_SELECT_PAK_REPAIR_STEP, JAPAN_DECLINED, SOUND_ACCEPT);
        } else if ((pressed & MENU_BUTTON_B) != 0) {
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_repair_save_pak), ctx->r4, ctx->r5, ctx->r6);
            set_and_stay(rdram, ctx, GHOST_SELECT_PAK_REPAIR_STEP, JAPAN_REPAIRED, SOUND_ACCEPT);
        }
    } else if (step == JAPAN_DECLINED) {
        finish_repair(rdram, JAPAN_DECLINED_FRAMES, 0, PAK_STATE_OPEN);
    } else if (step == JAPAN_REPAIRED) {
        finish_repair(rdram, REPAIR_FRAMES, 0, PAK_STATE_OPEN);
    }
}

static void draw_pak_status(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const uint16_t error = GLOBAL_HU(GHOST_PAK_ERROR);
    if (error != 0 && GLOBAL_BU(GHOST_SELECT_PAGE_ACTIVE) != 0 && GLOBAL_BU(GHOST_SELECT_PAK_OPEN_FAILED) != 0 &&
        error == PAK_DAMAGED) {
        if (aero_japan) run_pak_repair_japan(rdram, ctx, holder, error);
        else run_pak_repair_usa(rdram, ctx, holder);
        return;
    }
    if (GLOBAL_BU(GHOST_CHOICE) != PAK_GHOST) return;
    const uint8_t state = GLOBAL_BU(GHOST_PAK_STATE);
    if (error != 0) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_pak_error), holder, error & 0xFF, 0);
    } else if (state == PAK_STATE_LOAD_GHOST || is_pak_reading(state)) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_pak_notice), holder, PAK_STATE_LOAD_GHOST, ctx->r6);
    }
}

static int fade_page(uint8_t* rdram, recomp_context* ctx, gpr flag, uint32_t seconds, int fade_in) {
    const uint8_t faded = (uint8_t)aero_menu_fade(rdram, ctx, seconds, fade_in);
    POINTEE_B(flag) = (int8_t)faded;
    return faded != 0;
}

static void leave_ghost_page(uint8_t* rdram, int32_t next_phase) {
    GLOBAL_B(GHOST_SELECT_SETUP_PENDING) = 1;
    GLOBAL_B(PAK_LOAD_STEP) = 0;
    GLOBAL_B(GHOST_SELECT_PAGE_FADED_IN) = 0;
    GLOBAL_W(MENU_PHASE) = next_phase;
}

static void fade_ghost_page_out(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(LEAVING_BACK) != 0) {
        if (!fade_page(rdram, ctx, GHOST_SELECT_PAGE_ACTIVE, SECONDS_FIFTH, 0)) return;
        GLOBAL_B(LEAVING_BACK) = 0;
        leave_ghost_page(rdram, MENU_PHASE_TRIAL_CHOICE);
        if (GLOBAL_HU(GHOST_PAK_ERROR) == 0) return;
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_OPEN;
        GLOBAL_H(GHOST_PAK_ERROR) = 0;
        GLOBAL_B(PAK_HEADERS_READ) = 0;
    } else {
        if (!fade_page(rdram, ctx, GHOST_SELECT_PAGE_ACTIVE, SECONDS_THREE_FIFTHS, 0)) return;
        leave_ghost_page(rdram, MENU_PHASE_LAUNCH);
        if (GLOBAL_BU(GHOST_CHOICE) == PAK_GHOST) GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_OPEN;
    }
    GLOBAL_B(GHOST_SELECT_PAK_OPEN_FAILED) = 0;
}

static void update_page_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(GHOST_SELECT_PAGE_FADED_IN) == 0) {
        if (fade_page(rdram, ctx, GHOST_SELECT_PAGE_FADED_IN, SECONDS_FIFTH, 1)) GLOBAL_B(PAK_RECORDS_SHOWN) = 1;
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_cover_craft_select), holder, ctx->r5, ctx->r6);
    }
    if (GLOBAL_BU(GHOST_SELECT_PAGE_ACTIVE) == 0) {
        fade_ghost_page_out(rdram, ctx);
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_cover_craft_select), holder, ctx->r5, ctx->r6);
    }
}

static void update_ghost_page(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    if (GLOBAL_BU(GHOST_SELECT_SETUP_PENDING) != 0) prepare_ghost_page(rdram, ctx);
    if (GLOBAL_BU(GHOST_SELECT_PAGE_FADED_IN) != 0 && GLOBAL_BU(GHOST_SELECT_PAGE_ACTIVE) != 0)
        update_ghost_input(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_run_ghost_select(uint8_t* rdram, recomp_context* ctx) {
    const gpr targets[SCENE_LISTS] = {ctx->r4, ctx->r5, ctx->r6};
    update_ghost_page(rdram, ctx);
    ctx->r4 = targets[SCENE_DISPLAY];
    ctx->r5 = targets[SCENE_MATRICES];
    ctx->r6 = targets[SCENE_LIGHTS];
    const AeroSceneFrame frame = aero_open_scene(rdram, ctx, 0x30);
    const uint8_t pak_state = GLOBAL_BU(GHOST_PAK_STATE);
    if (is_pak_reading(pak_state)) read_pak_headers(rdram, ctx);
    else if (pak_state == PAK_STATE_LOAD_GHOST) load_pak_ghost(rdram, ctx);
    draw_ghost_page(rdram, ctx, &frame);
    draw_pak_status(rdram, ctx, frame.holders[SCENE_DISPLAY]);
    update_page_fade(rdram, ctx, frame.holders[SCENE_DISPLAY]);
    aero_close_scene(rdram, ctx, &frame);
}
