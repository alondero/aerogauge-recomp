#include "aero_ghost_save.h"

#define PAK_STATE            AERO_GUEST(0x8008F090u, 0x8008CFF0u)
#define PAK_ERROR            AERO_GUEST(0x8008F098u, 0x8008CFF8u)
#define PAK_IS_DAMAGED       AERO_GUEST(0x8008F1C4u, 0x8008D124u)
#define SETUP_PENDING        AERO_GUEST(0x8008F1CCu, 0x8008D12Cu)
#define PAGE_FADED_IN        AERO_GUEST(0x8008F1D0u, 0x8008D130u)
#define PAGE_ACTIVE          AERO_GUEST(0x8008F1D4u, 0x8008D134u)
#define PAK_STEP             AERO_GUEST(0x8008F1D8u, 0x8008D138u)
#define PAK_WAIT_FRAMES      AERO_GUEST(0x8008F1DCu, 0x8008D13Cu)
#define PAK_REPAIR_STEP      AERO_GUEST(0x8008F1E0u, 0x8008D140u)
#define LAST_SLOT_CHOICE     AERO_GUEST(0x8008F220u, 0x8008D180u)
#define PAK_HEADERS_READ     AERO_GUEST(0x80092DB0u, 0x80090D10u)
#define PAK_GHOST_HEADER     AERO_GUEST(0x8019FFF0u, 0x8019CFF0u)
#define COURSE_NAME_PICTURES AERO_GUEST(0x8008ED08u, 0x8008CC68u)
#define CRAFT_PIXELS         AERO_GUEST(0x8008EEB0u, 0x8008CE10u)
#define CRAFT_PALETTES       AERO_GUEST(0x8008EED8u, 0x8008CE38u)
#define COURSE_PIXELS        AERO_GUEST(0x8008F09Cu, 0x8008CFFCu)
#define COURSE_PALETTES      AERO_GUEST(0x8008F0B4u, 0x8008D014u)

#define DRAW_MODE_HEADER     AERO_ADDR(0x80049BA0u, 0x8004AC40u)
#define DRAW_GHOST_TITLE     AERO_ADDR(0x800335ACu, 0x800340A4u)
#define DRAW_BUTTON_HELP     AERO_ADDR(0x80034100u, 0x80034C54u)
#define DRAW_TINTED_PICTURE  AERO_ADDR(0x80035844u, 0x80036418u)
#define DRAW_PAGE_FADE       AERO_ADDR(0x800419D0u, 0x8004290Cu)
#define DRAW_PAK_PROGRESS    AERO_ADDR(0x80055DE8u, 0x80056900u)
#define DRAW_PAK_ERROR       AERO_ADDR(0x800564B0u, 0x80056C2Cu)
#define DRAW_REPAIR_PROMPT   AERO_ADDR(0x800569BCu, 0x80056C2Cu)
#define REPAIR_PAK           AERO_ADDR(0x80063D64u, 0x800646C0u)
#define READ_PAK_GHOSTS      AERO_ADDR(0x80063990u, 0x80064310u)
#define SAVE_PAK_GHOST       AERO_ADDR(0x8006410Cu, 0x80064A64u)

enum {
    HEADER_CRAFT = 0x30,
    HEADER_PAINT = 0x32,
    HEADER_COURSE = 0x34,
    HEADER_TIME = 0x38,
    HEADER_PRESENT = 0x40,

    PAK_IDLE = 0,
    PAK_READING = 1,
    PAK_READING_AGAIN = 2,
    PAK_READING_SLOWLY = 3,
    PAK_SAVING = 4,
    PAK_READING_AFTER_REPAIR = 8,

    PAK_ERROR_DAMAGED = 10,
    PAK_ERROR_OVERWRITE = 25,

    PROGRESS_FIRST_FRAME = 2,
    PROGRESS_LAST_FRAME = 59,
};

typedef enum { LEAVE_PAGE = 0, STAY_ON_PAGE = 1 } PageResult;
typedef enum { REPAIR_ASKING = 0, REPAIR_CONFIRMING = 1 } RepairStep;

static void reset_ghost_save(uint8_t* rdram) {
    MEM_B(0, SAVE_CHOICE) = CHOICE_SKIP;
    MEM_B(0, PAK_STATE) = PAK_IDLE;
    MEM_H(0, PAK_ERROR) = 0;
    aero_set_black_fade(rdram);
}

void aero_reset_ghost_save(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    reset_ghost_save(rdram);
}

static void load_table_word(uint8_t* rdram, gpr record, int32_t field, gpr table, int index) {
    MEM_W(field, record) = MEM_W(0, ADD32(table, index * 4));
}

static void show_slot(uint8_t* rdram, int slot) {
    static const AeroSprite k_course_name = {104, 10, 101, 10, 72, 129, {0, 0}, {0, 0}};
    static const AeroSprite k_course = {40, 25, 38, 25, 34, 127, {0, 0}, {0, 0}};
    static const AeroSprite k_craft = {40, 25, 38, 25, 133, 151, {0, 0}, {0, 0}};
    const gpr header = ADD32(PAK_GHOST_HEADER, slot);
    const int craft = MEM_B(HEADER_CRAFT, header);
    const int course = MEM_B(HEADER_COURSE, header);
    MEM_B(0, SLOT_CRAFT) = (int8_t)craft;
    MEM_B(0, SLOT_PAINT) = MEM_B(HEADER_PAINT, header);
    MEM_W(0, SLOT_TIME) = MEM_W(HEADER_TIME, ADD32(PAK_GHOST_HEADER, slot * 4));
    aero_store_sprite(rdram, SLOT_COURSE_NAME, &k_course_name);
    load_table_word(rdram, SLOT_COURSE_NAME, SPRITE_PIXELS, COURSE_NAME_PICTURES, course);
    aero_store_sprite(rdram, SLOT_COURSE_SPRITE, &k_course);
    load_table_word(rdram, SLOT_COURSE_SPRITE, SPRITE_PIXELS, COURSE_PIXELS, course);
    load_table_word(rdram, SLOT_COURSE_SPRITE, SPRITE_PALETTE, COURSE_PALETTES, course);
    aero_store_sprite(rdram, SLOT_CRAFT_SPRITE, &k_craft);
    load_table_word(rdram, SLOT_CRAFT_SPRITE, SPRITE_PIXELS, CRAFT_PIXELS, craft);
    load_table_word(rdram, SLOT_CRAFT_SPRITE, SPRITE_PALETTE, CRAFT_PALETTES, craft);
}

static void select_slot(uint8_t* rdram, uint8_t choice) {
    const uint8_t slot = choice - CHOICE_FIRST_SLOT;
    MEM_B(0, SAVE_CHOICE) = (int8_t)choice;
    MEM_B(0, SAVE_SLOT) = (int8_t)slot;
    show_slot(rdram, slot);
}

static int is_slot_filled(uint8_t* rdram) {
    return MEM_BU(HEADER_PRESENT, ADD32(PAK_GHOST_HEADER, MEM_BU(0, SAVE_SLOT))) != 0;
}

static int is_waiting_for_repair(uint8_t* rdram) {
    return MEM_BU(0, PAK_IS_DAMAGED) != 0 && MEM_HU(0, PAK_ERROR) == PAK_ERROR_DAMAGED;
}

static int is_new_direction(uint8_t* rdram, int first, int second) {
    const int direction = MEM_B(0, MENU_DIRECTION);
    return MEM_B(0, MENU_LAST_DIRECTION) != direction && (direction == first || direction == second);
}

static PageResult leave_with_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_play_menu_sound(rdram, ctx, sound);
    return LEAVE_PAGE;
}

static PageResult read_save_choice(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    if (is_new_direction(rdram, DIRECTION_UP, DIRECTION_DOWN)) {
        MEM_B(0, SAVE_CHOICE) = choice == CHOICE_SKIP ? CHOICE_SAVE : CHOICE_SKIP;
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    }
    if (aero_is_accept_pressed(rdram)) {
        if (choice == CHOICE_SKIP) return leave_with_sound(rdram, ctx, SOUND_ACCEPT);
        select_slot(rdram, MEM_BU(0, LAST_SLOT_CHOICE));
        MEM_B(0, PAK_STATE) = PAK_READING;
        aero_play_menu_sound(rdram, ctx, MEM_HU(0, PAK_ERROR) != 0 ? SOUND_DENIED : SOUND_ACCEPT);
        return STAY_ON_PAGE;
    }
    return aero_is_cancel_pressed(rdram) ? leave_with_sound(rdram, ctx, SOUND_CANCEL) : STAY_ON_PAGE;
}

static void cancel_slot_choice(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    const uint16_t error = MEM_HU(0, PAK_ERROR);
    if (error == PAK_ERROR_OVERWRITE) {
        MEM_H(0, PAK_ERROR) = 0;
    } else {
        if (is_waiting_for_repair(rdram)) return;
        if (error != 0) {
            MEM_H(0, PAK_ERROR) = 0;
            MEM_B(0, PAK_HEADERS_READ) = 0;
        }
        MEM_B(0, SAVE_CHOICE) = CHOICE_SAVE;
        MEM_B(0, LAST_SLOT_CHOICE) = (int8_t)choice;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
}

static PageResult read_slot_choice(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    if (MEM_HU(0, PAK_ERROR) == 0 && is_new_direction(rdram, DIRECTION_LEFT, DIRECTION_RIGHT)) {
        select_slot(rdram, choice == CHOICE_FIRST_SLOT ? CHOICE_SECOND_SLOT : CHOICE_FIRST_SLOT);
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    }
    if (aero_is_accept_pressed(rdram)) {
        const uint16_t error = MEM_HU(0, PAK_ERROR);
        if (error == 0 || error == PAK_ERROR_OVERWRITE) return leave_with_sound(rdram, ctx, SOUND_ACCEPT);
        return is_waiting_for_repair(rdram) ? STAY_ON_PAGE : leave_with_sound(rdram, ctx, SOUND_DENIED);
    }
    if (aero_is_cancel_pressed(rdram)) cancel_slot_choice(rdram, ctx, choice);
    return STAY_ON_PAGE;
}

static PageResult read_ghost_save_input(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t choice = MEM_BU(0, SAVE_CHOICE);
    if (choice == CHOICE_SKIP || choice == CHOICE_SAVE) return read_save_choice(rdram, ctx, choice);
    return aero_is_slot_choice(choice) ? read_slot_choice(rdram, ctx, choice) : STAY_ON_PAGE;
}

void aero_read_ghost_save_input(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const PageResult result = read_ghost_save_input(rdram, ctx);
    ctx->r2 = result;
    ctx->r29 = caller_stack;
}

static void accept_save_choice(uint8_t* rdram) {
    const uint8_t choice = MEM_BU(0, SAVE_CHOICE);
    if (choice == CHOICE_SKIP || choice == CHOICE_SAVE) {
        MEM_B(0, PAGE_ACTIVE) = 0;
        return;
    }
    if (!aero_is_slot_choice(choice)) return;
    if (MEM_HU(0, PAK_ERROR) == PAK_ERROR_OVERWRITE) {
        MEM_B(0, PAK_STATE) = PAK_SAVING;
        MEM_H(0, PAK_ERROR) = 0;
    }
    if (MEM_BU(0, PAK_STATE) != PAK_IDLE || MEM_HU(0, PAK_ERROR) != 0) return;
    if (is_slot_filled(rdram)) {
        MEM_H(0, PAK_ERROR) = PAK_ERROR_OVERWRITE;
        return;
    }
    MEM_B(0, PAK_STATE) = MEM_BU(0, PAK_HEADERS_READ) != 0 ? PAK_SAVING : PAK_READING;
    MEM_B(0, PAK_STEP) = 0;
}

static int is_slow_pak_read(uint8_t state) {
    return state == PAK_READING_SLOWLY || (!aero_japan && state == PAK_READING_AFTER_REPAIR);
}

static void read_pak_headers(uint8_t* rdram, recomp_context* ctx, uint8_t state) {
    if (MEM_BU(0, PAK_HEADERS_READ) != 0) {
        MEM_B(0, PAK_STEP) = 0;
        MEM_B(0, PAK_STATE) = PAK_IDLE;
        return;
    }
    if (MEM_BU(0, PAK_STEP) == 0) {
        const uint8_t frames = MEM_BU(0, PAK_WAIT_FRAMES) + 1;
        MEM_B(0, PAK_WAIT_FRAMES) = (int8_t)frames;
        if (!is_slow_pak_read(state)) {
            MEM_B(0, PAK_STEP) = 1;
        } else if (frames == AERO_BRANCH(30, 60)) {
            MEM_B(0, PAK_STEP) = 1;
            MEM_B(0, PAK_WAIT_FRAMES) = 0;
        }
        return;
    }
    MEM_B(0, PAK_STEP) = (int8_t)aero_menu_query(rdram, ctx, READ_PAK_GHOSTS, 0, PAK_IS_DAMAGED, ctx->r6);
    if (MEM_BU(0, PAK_HEADERS_READ) != 0) show_slot(rdram, MEM_BU(0, SAVE_SLOT));
    else if (is_waiting_for_repair(rdram)) MEM_H(0, MENU_PRESSED) = 0;
}

static void save_pak_ghost(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, PAK_STEP) == 0) {
        MEM_B(0, PAK_STEP) = 1;
        return;
    }
    if (MEM_HU(0, PAK_ERROR) != 0) return;
    const uint8_t slot_choice = MEM_BU(0, SAVE_CHOICE);
    const uint16_t error = (uint16_t)aero_menu_query(rdram, ctx, SAVE_PAK_GHOST, 0, slot_choice, ctx->r6);
    MEM_H(0, PAK_ERROR) = (int16_t)error;
    if (error == 0) MEM_B(0, PAGE_ACTIVE) = 0;
    MEM_B(0, PAK_STATE) = PAK_IDLE;
}

static void update_pak_access(uint8_t* rdram, recomp_context* ctx) {
    if (!aero_is_slot_choice(MEM_BU(0, SAVE_CHOICE))) return;
    const uint8_t state = MEM_BU(0, PAK_STATE);
    if (state == PAK_READING || state == PAK_READING_AGAIN || is_slow_pak_read(state)) {
        read_pak_headers(rdram, ctx, state);
    } else if (state == PAK_SAVING) {
        save_pak_ghost(rdram, ctx);
    }
}

static int is_page_ready(uint8_t* rdram) {
    return MEM_BU(0, PAGE_FADED_IN) != 0 && MEM_BU(0, PAGE_ACTIVE) != 0;
}

typedef struct { gpr caller_stack, targets[3], holders[3]; } SaveFrame;

static void draw_slot(uint8_t* rdram, recomp_context* ctx, const SaveFrame* frame) {
    const gpr holder = frame->holders[0];
    aero_draw_menu_part(rdram, ctx, aero_draw_slot_panel, holder);
    if (!is_slot_filled(rdram)) {
        aero_draw_menu_part(rdram, ctx, aero_draw_empty_slot, holder);
        return;
    }
    if (!is_page_ready(rdram)) return;
    aero_draw_record(rdram, ctx, DRAW_TINTED_PICTURE, holder, SLOT_COURSE_NAME);
    aero_draw_menu_part(rdram, ctx, aero_draw_slot_details, holder);
    ctx->r5 = frame->holders[1];
    ctx->r6 = frame->holders[2];
    aero_draw_menu_part(rdram, ctx, aero_draw_slot_craft, holder);
}

static void draw_save_page(uint8_t* rdram, recomp_context* ctx, const SaveFrame* frame) {
    const gpr holder = frame->holders[0];
    aero_draw_record(rdram, ctx, DRAW_MODE_HEADER, holder, ctx->r5);
    aero_draw_menu_part(rdram, ctx, aero_draw_menu_borders, holder);
    aero_draw_record(rdram, ctx, DRAW_GHOST_TITLE, holder, ctx->r5);
    aero_draw_menu_part(rdram, ctx, aero_draw_save_choices, holder);
    aero_draw_record(rdram, ctx, DRAW_BUTTON_HELP, holder, ctx->r5);
    ctx->r5 = MEM_BU(0, PAGE_ACTIVE);
    aero_draw_menu_part(rdram, ctx, aero_draw_save_slots, holder);
    aero_draw_menu_part(rdram, ctx, aero_shade_save_choice, holder);
    if (aero_is_slot_choice(MEM_BU(0, SAVE_CHOICE)) && MEM_BU(0, PAK_HEADERS_READ) != 0) {
        draw_slot(rdram, ctx, frame);
    }
}

static void restart_after_repair(uint8_t* rdram, uint8_t choice) {
    MEM_B(0, PAK_HEADERS_READ) = 0;
    MEM_H(0, PAK_ERROR) = 0;
    MEM_B(0, PAK_STATE) = PAK_IDLE;
    MEM_B(0, SAVE_CHOICE) = (int8_t)choice;
    MEM_B(0, PAK_STEP) = 0;
    MEM_B(0, PAK_REPAIR_STEP) = REPAIR_ASKING;
}

static void repair_pak(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, REPAIR_PAK, ctx->r4, ctx->r5, ctx->r6);
    restart_after_repair(rdram, CHOICE_SAVE);
}

static void run_pak_repair_usa(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, DRAW_REPAIR_PROMPT, holder, MEM_BU(0, PAK_REPAIR_STEP), ctx->r6);
    const uint8_t step = MEM_BU(0, PAK_REPAIR_STEP);
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (step > REPAIR_CONFIRMING || (pressed & (MENU_BUTTON_A | MENU_BUTTON_B)) == 0) return;
    const int is_first_button = (pressed & MENU_BUTTON_A) != 0;
    if (step == REPAIR_ASKING && !is_first_button) MEM_B(0, PAK_REPAIR_STEP) = REPAIR_CONFIRMING;
    else if (step == REPAIR_CONFIRMING && is_first_button) repair_pak(rdram, ctx);
    else restart_after_repair(rdram, CHOICE_SKIP);
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
}

static void run_pak_repair_japan(uint8_t* rdram, recomp_context* ctx, gpr holder, uint16_t error) {
    enum { REPAIR_REFUSED = 1 };
    const uint8_t step = MEM_BU(0, PAK_REPAIR_STEP);
    if (step == REPAIR_REFUSED) restart_after_repair(rdram, CHOICE_SAVE);
    if (step != REPAIR_ASKING) return;
    aero_menu_call(rdram, ctx, DRAW_REPAIR_PROMPT, holder, error & 0xFF, 1);
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if ((pressed & (MENU_BUTTON_A | MENU_BUTTON_B)) == 0) return;
    if ((pressed & MENU_BUTTON_A) != 0) MEM_B(0, PAK_REPAIR_STEP) = REPAIR_REFUSED;
    else repair_pak(rdram, ctx);
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
}

static void draw_pak_status(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const uint16_t error = MEM_HU(0, PAK_ERROR);
    if (error != 0) {
        if (!is_waiting_for_repair(rdram)) aero_menu_call(rdram, ctx, DRAW_PAK_ERROR, holder, error & 0xFF, 0);
        else if (aero_japan) run_pak_repair_japan(rdram, ctx, holder, error);
        else run_pak_repair_usa(rdram, ctx, holder);
        return;
    }
    const uint8_t state = MEM_BU(0, PAK_STATE);
    const uint8_t frames = MEM_BU(0, PAK_WAIT_FRAMES);
    const int shows_reading = is_slow_pak_read(state) && frames >= PROGRESS_FIRST_FRAME &&
                              frames <= PROGRESS_LAST_FRAME;
    if (shows_reading || state == PAK_SAVING) aero_draw_record(rdram, ctx, DRAW_PAK_PROGRESS, holder, state);
}

static void shade_saving_slot(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    enum { AREA = 0x28, COLOR = 0x30 };
    aero_store_color(rdram, ADD32(locals, COLOR), 0x000000B4u);
    aero_store_rect(rdram, ADD32(locals, AREA), (AeroRect){32, 126, 174, 176});
    aero_menu_call(rdram, ctx, FILL_RECT, holder, ADD32(locals, COLOR), ADD32(locals, AREA));
}

static void update_page_fade(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    if (MEM_BU(0, PAGE_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, PAGE_FADED_IN, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
    if (MEM_BU(0, PAGE_ACTIVE) != 0) return;
    if (MEM_BU(0, PAK_STATE) == PAK_SAVING) shade_saving_slot(rdram, ctx, holder, locals);
    if (aero_fade_menu(rdram, ctx, PAGE_ACTIVE, SECONDS_FIFTH, 0)) {
        MEM_B(0, SETUP_PENDING) = 1;
        MEM_B(0, PAK_STEP) = 0;
        MEM_B(0, PAGE_FADED_IN) = 0;
        if (MEM_BU(0, PAK_HEADERS_READ) == 0) MEM_B(0, PAK_STATE) = PAK_READING;
        MEM_B(0, AFTER_TRIAL_PAGE) = PAGE_TRIAL_MENU;
        MEM_B(0, PAK_IS_DAMAGED) = 0;
    }
    aero_draw_record(rdram, ctx, DRAW_PAGE_FADE, holder, ctx->r5);
}

void aero_run_ghost_save(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, LISTS = 3 };
    SaveFrame frame = {.targets = {ctx->r4, ctx->r5, ctx->r6}};
    frame.caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_BU(0, SETUP_PENDING) != 0) {
        reset_ghost_save(rdram);
        MEM_B(0, SETUP_PENDING) = 0;
    }
    for (int i = 0; i < LISTS; ++i) {
        frame.holders[i] = ADD32(frame.caller_stack, -4 * (i + 1));
        MEM_W(0, frame.holders[i]) = MEM_W(0, frame.targets[i]);
    }
    if (is_page_ready(rdram)) {
        if (read_ghost_save_input(rdram, ctx) == LEAVE_PAGE) accept_save_choice(rdram);
        update_pak_access(rdram, ctx);
    }
    draw_save_page(rdram, ctx, &frame);
    draw_pak_status(rdram, ctx, frame.holders[0]);
    update_page_fade(rdram, ctx, frame.holders[0], ctx->r29);
    for (int i = 0; i < LISTS; ++i) MEM_W(0, frame.targets[i]) = MEM_W(0, frame.holders[i]);
    ctx->r29 = frame.caller_stack;
}

void aero_run_after_trial_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr lists[] = {ctx->r4, ctx->r5, ctx->r6};
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, READ_MENU_PADS, ctx->r4, ctx->r5, ctx->r6, ctx->r7);
    const uint8_t page = MEM_BU(0, AFTER_TRIAL_PAGE);
    ctx->r4 = lists[0];
    ctx->r5 = lists[1];
    ctx->r6 = lists[2];
    if (page == PAGE_GHOST_SAVE) aero_run_ghost_save(rdram, ctx);
    else if (page == PAGE_TRIAL_MENU) aero_run_trial_menu(rdram, ctx);
    aero_guest_call(rdram, ctx, KEEP_MENU_DIRECTION, ctx->r4, ctx->r5, ctx->r6, ctx->r7);
    ctx->r29 = caller_stack;
}
