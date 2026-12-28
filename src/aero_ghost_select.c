#include "aero_ghost_select.h"

#define PAK_ERROR_IS_FATAL   AERO_GUEST(0x8008ED04u, 0x8008CC64u)
#define SETUP_PENDING        AERO_GUEST(0x8008ED64u, 0x8008CCC4u)
#define PAGE_FADED_IN        AERO_GUEST(0x8008ED68u, 0x8008CCC8u)
#define PAGE_ACTIVE          AERO_GUEST(0x8008ED6Cu, 0x8008CCCCu)
#define PAK_LOAD_STEP        AERO_GUEST(0x8008ED70u, 0x8008CCD0u)
#define PAK_REPAIR_STEP      AERO_GUEST(0x8008ED74u, 0x8008CCD4u)
#define PAK_REPAIR_FRAMES    AERO_GUEST(0x8008ED78u, 0x8008CCD8u)
#define CRAFT_PIXELS         AERO_GUEST(0x8008EEB0u, 0x8008CE10u)
#define CRAFT_PALETTES       AERO_GUEST(0x8008EED8u, 0x8008CE38u)
#define PAK_STATE            AERO_GUEST(0x8008F090u, 0x8008CFF0u)
#define PAK_ERROR            AERO_GUEST(0x8008F098u, 0x8008CFF8u)
#define COURSE_PIXELS        AERO_GUEST(0x8008F09Cu, 0x8008CFFCu)
#define COURSE_PALETTES      AERO_GUEST(0x8008F0B4u, 0x8008D014u)
#define PAK_HEADERS_READ     AERO_GUEST(0x80092DB0u, 0x80090D10u)
#define STAFF_GHOST_RANGES   AERO_GUEST(0x8008B260u, 0x8008AE10u)
#define STAFF_GHOST_ENTRIES  AERO_GUEST(0x80096B50u, 0x80094430u)
#define STAFF_GHOST_NUMBERS  AERO_GUEST(0x800974F0u, 0x80094D60u)
#define SELECT_PAGE_VISIBLE  AERO_GUEST(0x8019E2E0u, 0x8019B2E0u)
#define LEAVING_BACK         AERO_GUEST(0x8019E32Cu, 0x8019B32Cu)
#define LOADED_GHOST         AERO_GUEST(0x801B5A30u, 0x801B29D0u)

#define DRAW_PAGE_FADE       AERO_ADDR(0x800419D0u, 0x8004290Cu)
#define DRAW_PAK_MENU        AERO_ADDR(0x80055DE8u, 0x80056900u)
#define DRAW_PAK_ERROR       AERO_ADDR(0x800564B0u, 0x80056C2Cu)
#define DRAW_REPAIR_PROMPT   AERO_ADDR(0x800569BCu, 0x80056C2Cu)
#define REPAIR_PAK           AERO_ADDR(0x80063D64u, 0x800646C0u)
#define READ_PAK_GHOSTS      AERO_ADDR(0x80063990u, 0x80064310u)
#define LOAD_PAK_GHOST       AERO_ADDR(0x800643E4u, 0x80064D34u)
#define READ_CARTRIDGE_RANGE AERO_ADDR(0x80065704u, 0x800661C4u)

enum {
    COURSES_PER_GROUP = 6,
    CARTRIDGE_RANGE_SIZE = 8,

    PAK_IDLE = 0,
    PAK_READING = 1,
    PAK_READING_LAST = 3,
    PAK_LOADING = 5,
    PAK_ERROR_DAMAGED = 10,
    PAK_ERROR_DECLINED = 2,
    PAK_LOAD_FRAME = 2,

    SETUP_PAGE_NEXT = 2,
    SETUP_PAGE_BACK = 4,
    SECONDS_THREE_FIFTHS = 0x3F19999A,
};

typedef enum { REPAIR_ASKING, REPAIR_CONFIRMING, REPAIR_DECLINED, REPAIR_ACCEPTED } RepairStep;

static int is_ghost_for_race(uint8_t* rdram, int32_t course, int32_t group) {
    return MEM_B(SETUP_COURSE, RACE_SETUP) == course && MEM_B(SETUP_GROUP, RACE_SETUP) == group;
}

static int is_pak_slot_for_race(uint8_t* rdram, int slot) {
    const gpr header = ADD32(PAK_GHOST_HEADER, slot);
    return MEM_BU(PAK_SLOT_PRESENT, header) != 0 &&
           is_ghost_for_race(rdram, MEM_B(PAK_SLOT_COURSE, header), MEM_B(PAK_SLOT_GROUP, header));
}

static void find_pak_ghosts(uint8_t* rdram) {
    for (int slot = 0; slot < PAK_SLOTS; ++slot) {
        if (!is_pak_slot_for_race(rdram, slot)) continue;
        const gpr entry = aero_ghost_entry(FIRST_PAK_GHOST + slot);
        aero_add_to_byte(rdram, PAK_GHOST_COUNT, 0, 1);
        MEM_B(ENTRY_CRAFT, entry) = MEM_B(PAK_SLOT_CRAFT + slot, PAK_GHOST_HEADER);
        MEM_B(ENTRY_PAINT, entry) = MEM_B(PAK_SLOT_PAINT + slot, PAK_GHOST_HEADER);
        MEM_W(ENTRY_TIME, entry) = MEM_W(PAK_SLOT_TIME + slot * 4, PAK_GHOST_HEADER);
    }
    if (MEM_BU(0, PAK_GHOST_COUNT) != 1) return;
    for (int slot = PAK_SLOTS - 1; slot >= 0; --slot) {
        if (!is_pak_slot_for_race(rdram, slot)) continue;
        MEM_B(0, PAK_CHOICE) = FIRST_PAK_GHOST + slot;
        MEM_B(0, PAK_SLOT) = slot;
        return;
    }
}

void aero_find_pak_ghosts(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    find_pak_ghosts(rdram);
}

static void load_race_staff_ghost(uint8_t* rdram, recomp_context* ctx) {
    const int32_t race = MEM_B(SETUP_GROUP, RACE_SETUP) * COURSES_PER_GROUP + MEM_B(SETUP_COURSE, RACE_SETUP);
    const int32_t number = MEM_B(0, ADD32(STAFF_GHOST_NUMBERS, race));
    if (number == 0) return;
    const gpr source = ADD32(STAFF_GHOST_ENTRIES, (number - 1) * GHOST_ENTRY_SIZE);
    const gpr entry = aero_ghost_entry(STAFF_GHOST);
    for (int32_t i = 0; i < GHOST_ENTRY_SIZE; i += 4) MEM_W(i, entry) = MEM_W(i, source);
    aero_menu_call(rdram, ctx, READ_CARTRIDGE_RANGE, LOADED_GHOST,
                   ADD32(STAFF_GHOST_RANGES, (number - 1) * CARTRIDGE_RANGE_SIZE), ctx->r6);
    MEM_B(0, STAFF_GHOST_FOUND) = 1;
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
        MEM_B(0, SAVED_GHOST_FOUND) = 1;
    }
    find_pak_ghosts(rdram);
    ctx->r29 = caller_stack;
}

void aero_check_ghost_sources(uint8_t* rdram, recomp_context* ctx) {
    find_ghosts(rdram, ctx);
}

static void layout_ghost_details(uint8_t* rdram) {
    int32_t course, craft;
    const uint8_t choice = MEM_BU(0, GHOST_CHOICE);
    if (choice == PAK_GHOST) {
        const gpr header = ADD32(PAK_GHOST_HEADER, MEM_BU(0, PAK_SLOT));
        course = MEM_B(PAK_SLOT_COURSE, header);
        craft = MEM_B(PAK_SLOT_CRAFT, header);
    } else {
        craft = MEM_BU(ENTRY_CRAFT, aero_ghost_entry(choice));
        course = MEM_B(SETUP_COURSE, RACE_SETUP);
    }
    static const AeroSprite k_course_name = {104, 10, 101, 10, 43, 121, {0, 0}, {0, 0}};
    static const AeroSprite k_course = {40, 25, 38, 25, 39, 95, {0, 0}, {0, 0}};
    static const AeroSprite k_craft = {40, 25, 38, 25, 122, 152, {0, 0}, {0, 0}};
    aero_store_sprite(rdram, COURSE_NAME_SPRITE, &k_course_name);
    MEM_W(SPRITE_PIXELS, COURSE_NAME_SPRITE) = MEM_W(0, ADD32(COURSE_NAME_PICTURES, course * 4));
    aero_store_sprite(rdram, COURSE_SPRITE, &k_course);
    MEM_W(SPRITE_PIXELS, COURSE_SPRITE) = MEM_W(0, ADD32(COURSE_PIXELS, course * 4));
    MEM_W(SPRITE_PALETTE, COURSE_SPRITE) = MEM_W(0, ADD32(COURSE_PALETTES, course * 4));
    aero_store_sprite(rdram, CRAFT_SPRITE, &k_craft);
    MEM_W(SPRITE_PIXELS, CRAFT_SPRITE) = MEM_W(0, ADD32(CRAFT_PIXELS, craft * 4));
    MEM_W(SPRITE_PALETTE, CRAFT_SPRITE) = MEM_W(0, ADD32(CRAFT_PALETTES, craft * 4));
}

void aero_layout_ghost_details(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    layout_ghost_details(rdram);
}

typedef enum { STAY_ON_PAGE = 1, LEAVE_PAGE = 0 } PageResult;

static PageResult go_back(uint8_t* rdram, recomp_context* ctx) {
    MEM_B(0, LEAVING_BACK) = 1;
    MEM_B(0, SELECT_PAGE_VISIBLE) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    return LEAVE_PAGE;
}

static PageResult set_and_stay(uint8_t* rdram, recomp_context* ctx, gpr flag, uint8_t value, uint32_t sound) {
    MEM_B(0, flag) = (int8_t)value;
    aero_play_menu_sound(rdram, ctx, sound);
    return STAY_ON_PAGE;
}

static PageResult start_with_ghost(uint8_t* rdram, recomp_context* ctx, uint8_t ghost) {
    const gpr entry = aero_ghost_entry(ghost);
    MEM_B(0, SELECT_PAGE_VISIBLE) = 0;
    MEM_B(SETUP_GHOST_CRAFT, RACE_SETUP) = MEM_BU(ENTRY_CRAFT, entry);
    MEM_B(SETUP_GHOST_PAINT, RACE_SETUP) = MEM_BU(ENTRY_PAINT, entry);
    MEM_B(SETUP_GHOST_SOURCE, RACE_SETUP) = (int8_t)ghost;
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    return LEAVE_PAGE;
}

static int is_choice_available(uint8_t* rdram, uint8_t choice) {
    if (choice == STAFF_GHOST) return MEM_BU(0, STAFF_GHOST_FOUND) != 0;
    if (choice == SAVED_GHOST) return MEM_BU(0, SAVED_GHOST_FOUND) != 0;
    return MEM_BU(0, PAK_GHOST_COUNT) != 0;
}

static PageResult move_between_sources(uint8_t* rdram, recomp_context* ctx, uint8_t choice, int32_t direction) {
    static const uint8_t k_order[] = {STAFF_GHOST, SAVED_GHOST, PAK_GHOST};
    enum { SOURCES = 3 };
    if (direction != DIRECTION_LEFT && direction != DIRECTION_RIGHT) return STAY_ON_PAGE;
    int position = choice == STAFF_GHOST ? 0 : choice == SAVED_GHOST ? 1 : 2;
    for (int i = 1; i < SOURCES; ++i) {
        position = (position + (direction == DIRECTION_LEFT ? 1 : SOURCES - 1)) % SOURCES;
        if (is_choice_available(rdram, k_order[position])) {
            return set_and_stay(rdram, ctx, GHOST_CHOICE, k_order[position], SOUND_MOVE);
        }
    }
    return STAY_ON_PAGE;
}

static PageResult read_option_input(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) != direction) {
        if (direction != DIRECTION_UP && direction != DIRECTION_DOWN) return STAY_ON_PAGE;
        return set_and_stay(rdram, ctx, GHOST_CHOICE, choice == NO_GHOST ? USE_GHOST : NO_GHOST, SOUND_MOVE);
    }
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) {
        if (choice == NO_GHOST) {
            MEM_B(0, SELECT_PAGE_VISIBLE) = 0;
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
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) return start_with_ghost(rdram, ctx, ghost);
    if ((pressed & MENU_BUTTON_B) != 0) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 0, SOUND_CANCEL);
    return STAY_ON_PAGE;
}

static PageResult read_source_input(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    if (MEM_BU(0, GHOST_CONFIRMING) != 0) return read_confirmation_input(rdram, ctx, choice);
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) != direction) return move_between_sources(rdram, ctx, choice, direction);
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 1, SOUND_ACCEPT);
    if ((pressed & MENU_BUTTON_B) != 0) return set_and_stay(rdram, ctx, GHOST_CHOICE, USE_GHOST, SOUND_CANCEL);
    return STAY_ON_PAGE;
}

static PageResult read_pak_list_input(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) != direction) {
        if (direction == 0) return STAY_ON_PAGE;
        const uint8_t choice = MEM_BU(0, PAK_CHOICE);
        if (choice == FIRST_PAK_GHOST || choice == SECOND_PAK_GHOST) {
            MEM_B(0, PAK_CHOICE) = choice == FIRST_PAK_GHOST ? SECOND_PAK_GHOST : FIRST_PAK_GHOST;
            MEM_B(0, PAK_SLOT) = choice == FIRST_PAK_GHOST;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
        return STAY_ON_PAGE;
    }
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 1, SOUND_ACCEPT);
    if ((pressed & MENU_BUTTON_B) != 0) return set_and_stay(rdram, ctx, PAK_LIST_OPEN, 0, SOUND_CANCEL);
    return STAY_ON_PAGE;
}

static PageResult read_pak_input(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, GHOST_CONFIRMING) != 0) return read_confirmation_input(rdram, ctx, MEM_BU(0, PAK_CHOICE));
    const uint8_t count = MEM_BU(0, PAK_GHOST_COUNT);
    if (count == PAK_SLOTS && MEM_BU(0, PAK_LIST_OPEN) != 0) return read_pak_list_input(rdram, ctx);
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) != direction) return move_between_sources(rdram, ctx, PAK_GHOST, direction);
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) {
        if (count == PAK_SLOTS) return set_and_stay(rdram, ctx, PAK_LIST_OPEN, 1, SOUND_ACCEPT);
        if (count == 1) return set_and_stay(rdram, ctx, GHOST_CONFIRMING, 1, SOUND_ACCEPT);
        return STAY_ON_PAGE;
    }
    if ((pressed & MENU_BUTTON_B) == 0) return STAY_ON_PAGE;
    if (MEM_BU(0, PAK_LIST_OPEN) != 0) return set_and_stay(rdram, ctx, PAK_LIST_OPEN, 0, SOUND_CANCEL);
    return set_and_stay(rdram, ctx, GHOST_CHOICE, USE_GHOST, SOUND_CANCEL);
}

static PageResult read_ghost_input(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t choice = MEM_BU(0, GHOST_CHOICE);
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
    MEM_B(0, PAK_LIST_OPEN) = 0;
    MEM_B(0, PAK_GHOST_COUNT) = 0;
    MEM_B(0, SAVED_GHOST_FOUND) = 0;
    MEM_B(0, STAFF_GHOST_FOUND) = 0;
    MEM_B(0, GHOST_CONFIRMING) = 0;
    MEM_B(0, LEAVING_BACK) = 0;
    MEM_B(0, PAK_CHOICE) = FIRST_PAK_GHOST;
    MEM_B(0, PAK_SLOT) = 0;
}

static void restart_ghost_choice(uint8_t* rdram, uint16_t error, uint8_t pak_state) {
    MEM_H(0, PAK_ERROR) = (int16_t)error;
    MEM_B(0, PAK_HEADERS_READ) = 0;
    forget_found_ghosts(rdram);
    MEM_B(0, PAK_STATE) = (int8_t)pak_state;
    MEM_B(0, GHOST_CHOICE) = USE_GHOST;
    MEM_B(0, PAK_LOAD_STEP) = 0;
}

static void prepare_ghost_page(uint8_t* rdram, recomp_context* ctx) {
    if (aero_is_ghost_source(MEM_BU(0, GHOST_CHOICE))) MEM_B(0, GHOST_CHOICE) = USE_GHOST;
    forget_found_ghosts(rdram);
    MEM_B(0, PAK_STATE) = PAK_IDLE;
    find_ghosts(rdram, ctx);
    MEM_B(0, SETUP_PENDING) = 0;
}

static int is_pak_damaged(uint8_t* rdram) {
    return MEM_BU(0, PAK_ERROR_IS_FATAL) != 0 && MEM_HU(0, PAK_ERROR) == PAK_ERROR_DAMAGED;
}

static void accept_ghost_choice(uint8_t* rdram) {
    const uint8_t choice = MEM_BU(0, GHOST_CHOICE);
    if (choice == NO_GHOST || choice == USE_GHOST || choice == STAFF_GHOST || choice == SAVED_GHOST) {
        MEM_B(0, PAGE_ACTIVE) = 0;
    } else if (choice == PAK_GHOST) {
        MEM_B(0, PAK_STATE) = MEM_BU(0, PAK_HEADERS_READ) != 0 ? PAK_LOADING : PAK_READING;
    }
}

static void update_ghost_input(uint8_t* rdram, recomp_context* ctx) {
    if (!is_pak_damaged(rdram) && read_ghost_input(rdram, ctx) == LEAVE_PAGE) accept_ghost_choice(rdram);
    if (MEM_BU(0, GHOST_CHOICE) != PAK_GHOST || is_pak_damaged(rdram)) return;
    if ((MEM_HU(0, MENU_PRESSED) & (MENU_BUTTON_A | MENU_BUTTON_B)) == 0) return;
    if (MEM_HU(0, PAK_ERROR) != 0) restart_ghost_choice(rdram, 0, PAK_READING);
}

static int is_pak_reading(uint8_t state) {
    return state >= PAK_READING && state <= PAK_READING_LAST;
}

static void read_pak_headers(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, PAK_HEADERS_READ) != 0) {
        MEM_B(0, PAK_LOAD_STEP) = 0;
        MEM_B(0, PAK_STATE) = PAK_LOADING;
        return;
    }
    if (MEM_BU(0, PAK_LOAD_STEP) == 0) {
        MEM_B(0, PAK_LOAD_STEP) = 1;
        return;
    }
    MEM_B(0, PAK_LOAD_STEP) =
        (int8_t)aero_menu_query(rdram, ctx, READ_PAK_GHOSTS, 0, PAK_ERROR_IS_FATAL, ctx->r6);
    if (MEM_HU(0, PAK_ERROR) != 0 || MEM_BU(0, PAK_STATE) != PAK_IDLE) return;
    find_pak_ghosts(rdram);
    MEM_B(0, PAK_LOAD_STEP) = 0;
}

static void load_pak_ghost(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t step = MEM_BU(0, PAK_LOAD_STEP);
    if (step < PAK_LOAD_FRAME) {
        MEM_B(0, PAK_LOAD_STEP) = step + 1;
        return;
    }
    if (step != PAK_LOAD_FRAME) return;
    MEM_H(0, PAK_ERROR) =
        (int16_t)aero_menu_query(rdram, ctx, LOAD_PAK_GHOST, 0, MEM_BU(0, PAK_CHOICE), LOADED_GHOST);
    MEM_B(0, MEM_HU(0, PAK_ERROR) == 0 ? PAGE_ACTIVE : PAK_HEADERS_READ) = 0;
    MEM_B(0, PAK_STATE) = PAK_IDLE;
    MEM_B(0, PAK_LOAD_STEP) = 0;
}

static void draw_ghost_page(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame) {
    const gpr holder = frame->holders[SCENE_DISPLAY];
    layout_ghost_details(rdram);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_title, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_options, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_option_arrow, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_sources_frame, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_button_help, holder);
    if (MEM_BU(0, GHOST_CONFIRMING) == 0) {
        aero_draw_menu_part(rdram, ctx, aero_draw_ghost_sources, holder);
        aero_draw_menu_part(rdram, ctx, aero_draw_missing_ghosts, holder);
        if (MEM_BU(0, PAK_LIST_OPEN) != 0) aero_draw_menu_part(rdram, ctx, aero_draw_pak_ghost_list, holder);
    }
    aero_draw_menu_part(rdram, ctx, aero_shade_unselected_ghosts, holder);
    if (!aero_is_ghost_source(MEM_BU(0, GHOST_CHOICE)) || MEM_BU(0, GHOST_CONFIRMING) == 0) return;
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_confirmation, holder);
    ctx->r5 = COURSE_NAME_SPRITE;
    aero_draw_menu_part(rdram, ctx, aero_draw_tinted_picture, holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_ghost_details, holder);
    aero_draw_scene_part(rdram, ctx, aero_draw_ghost_craft, frame);
}

static void set_repair_step(uint8_t* rdram, recomp_context* ctx, RepairStep step, int repairs) {
    if (repairs) aero_menu_call(rdram, ctx, REPAIR_PAK, ctx->r4, ctx->r5, ctx->r6);
    set_and_stay(rdram, ctx, PAK_REPAIR_STEP, (uint8_t)step, SOUND_ACCEPT);
}

static void finish_repair(uint8_t* rdram, uint8_t frames, uint16_t error, uint8_t pak_state) {
    if (!aero_step_counter(rdram, PAK_REPAIR_FRAMES, frames)) return;
    restart_ghost_choice(rdram, error, pak_state);
    MEM_B(0, PAK_REPAIR_STEP) = REPAIR_ASKING;
}

static void run_pak_repair_usa(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, DRAW_REPAIR_PROMPT, holder, MEM_BU(0, PAK_REPAIR_STEP), ctx->r6);
    const uint8_t step = MEM_BU(0, PAK_REPAIR_STEP);
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (step == REPAIR_ASKING) {
        if ((pressed & MENU_BUTTON_A) != 0) set_repair_step(rdram, ctx, REPAIR_DECLINED, 0);
        else if ((pressed & MENU_BUTTON_B) != 0) set_repair_step(rdram, ctx, REPAIR_CONFIRMING, 0);
    } else if (step == REPAIR_CONFIRMING) {
        if ((pressed & MENU_BUTTON_A) != 0) set_repair_step(rdram, ctx, REPAIR_ACCEPTED, 1);
        else if ((pressed & MENU_BUTTON_B) != 0) set_repair_step(rdram, ctx, REPAIR_DECLINED, 1);
    } else if (step == REPAIR_ACCEPTED) {
        finish_repair(rdram, 30, 0, PAK_READING);
    } else if (step == REPAIR_DECLINED) {
        finish_repair(rdram, 30, PAK_ERROR_DECLINED, PAK_IDLE);
    }
}

static void run_pak_repair_japan(uint8_t* rdram, recomp_context* ctx, gpr holder, uint16_t error) {
    enum { JAPAN_ASKING, JAPAN_DECLINED, JAPAN_REPAIRED };
    const uint8_t step = MEM_BU(0, PAK_REPAIR_STEP);
    if (step == JAPAN_ASKING) {
        aero_menu_call(rdram, ctx, DRAW_REPAIR_PROMPT, holder, error & 0xFF, 1);
        const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
        if ((pressed & MENU_BUTTON_A) != 0) {
            set_and_stay(rdram, ctx, PAK_REPAIR_STEP, JAPAN_DECLINED, SOUND_ACCEPT);
        } else if ((pressed & MENU_BUTTON_B) != 0) {
            aero_menu_call(rdram, ctx, REPAIR_PAK, ctx->r4, ctx->r5, ctx->r6);
            set_and_stay(rdram, ctx, PAK_REPAIR_STEP, JAPAN_REPAIRED, SOUND_ACCEPT);
        }
    } else if (step == JAPAN_DECLINED) {
        finish_repair(rdram, 15, 0, PAK_READING);
    } else if (step == JAPAN_REPAIRED) {
        finish_repair(rdram, 30, 0, PAK_READING);
    }
}

static void draw_pak_status(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const uint16_t error = MEM_HU(0, PAK_ERROR);
    if (error != 0 && MEM_BU(0, PAGE_ACTIVE) != 0 && MEM_BU(0, PAK_ERROR_IS_FATAL) != 0 &&
        error == PAK_ERROR_DAMAGED) {
        if (aero_japan) run_pak_repair_japan(rdram, ctx, holder, error);
        else run_pak_repair_usa(rdram, ctx, holder);
        return;
    }
    if (MEM_BU(0, GHOST_CHOICE) != PAK_GHOST) return;
    const uint8_t state = MEM_BU(0, PAK_STATE);
    if (error != 0) {
        aero_menu_call(rdram, ctx, DRAW_PAK_ERROR, holder, error & 0xFF, 0);
    } else if (state == PAK_LOADING || is_pak_reading(state)) {
        aero_menu_call(rdram, ctx, DRAW_PAK_MENU, holder, PAK_LOADING, ctx->r6);
    }
}

static int fade_page(uint8_t* rdram, recomp_context* ctx, gpr flag, uint32_t seconds, int fade_in) {
    const uint8_t faded = (uint8_t)aero_menu_fade(rdram, ctx, seconds, fade_in);
    MEM_B(0, flag) = (int8_t)faded;
    return faded != 0;
}

static void leave_ghost_page(uint8_t* rdram, int32_t next_page) {
    MEM_B(0, SETUP_PENDING) = 1;
    MEM_B(0, PAK_LOAD_STEP) = 0;
    MEM_B(0, PAGE_FADED_IN) = 0;
    MEM_W(0, SETUP_PAGE) = next_page;
}

static void fade_ghost_page_out(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, LEAVING_BACK) != 0) {
        if (!fade_page(rdram, ctx, PAGE_ACTIVE, SECONDS_FIFTH, 0)) return;
        MEM_B(0, LEAVING_BACK) = 0;
        leave_ghost_page(rdram, SETUP_PAGE_NEXT);
        if (MEM_HU(0, PAK_ERROR) == 0) return;
        MEM_B(0, PAK_STATE) = PAK_READING;
        MEM_H(0, PAK_ERROR) = 0;
        MEM_B(0, PAK_HEADERS_READ) = 0;
    } else {
        if (!fade_page(rdram, ctx, PAGE_ACTIVE, SECONDS_THREE_FIFTHS, 0)) return;
        leave_ghost_page(rdram, SETUP_PAGE_BACK);
        if (MEM_BU(0, GHOST_CHOICE) == PAK_GHOST) MEM_B(0, PAK_STATE) = PAK_READING;
    }
    MEM_B(0, PAK_ERROR_IS_FATAL) = 0;
}

static void update_page_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, PAGE_FADED_IN) == 0) {
        if (fade_page(rdram, ctx, PAGE_FADED_IN, SECONDS_FIFTH, 1)) MEM_B(0, SELECT_PAGE_VISIBLE) = 1;
        aero_menu_call(rdram, ctx, DRAW_PAGE_FADE, holder, ctx->r5, ctx->r6);
    }
    if (MEM_BU(0, PAGE_ACTIVE) == 0) {
        fade_ghost_page_out(rdram, ctx);
        aero_menu_call(rdram, ctx, DRAW_PAGE_FADE, holder, ctx->r5, ctx->r6);
    }
}

static void update_ghost_page(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    if (MEM_BU(0, SETUP_PENDING) != 0) prepare_ghost_page(rdram, ctx);
    if (MEM_BU(0, PAGE_FADED_IN) != 0 && MEM_BU(0, PAGE_ACTIVE) != 0) update_ghost_input(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_run_ghost_select(uint8_t* rdram, recomp_context* ctx) {
    const gpr targets[SCENE_LISTS] = {ctx->r4, ctx->r5, ctx->r6};
    update_ghost_page(rdram, ctx);
    ctx->r4 = targets[SCENE_DISPLAY];
    ctx->r5 = targets[SCENE_MATRICES];
    ctx->r6 = targets[SCENE_LIGHTS];
    const AeroSceneFrame frame = aero_open_scene(rdram, ctx, 0x30);
    const uint8_t pak_state = MEM_BU(0, PAK_STATE);
    if (is_pak_reading(pak_state)) read_pak_headers(rdram, ctx);
    else if (pak_state == PAK_LOADING) load_pak_ghost(rdram, ctx);
    draw_ghost_page(rdram, ctx, &frame);
    draw_pak_status(rdram, ctx, frame.holders[SCENE_DISPLAY]);
    update_page_fade(rdram, ctx, frame.holders[SCENE_DISPLAY]);
    aero_close_scene(rdram, ctx, &frame);
}
