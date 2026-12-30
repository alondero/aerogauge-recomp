#include "aero_ghost_save.h"

enum {
    PICTURE_ADDRESS_SIZE = 4,

    PROGRESS_FIRST_FRAME = 2,
    PROGRESS_LAST_FRAME = 59,
};

typedef enum { LEAVE_PAGE = 0, STAY_ON_PAGE = 1 } PageResult;
typedef enum { REPAIR_ASKING = 0, REPAIR_CONFIRMING = 1 } RepairStep;

static void reset_ghost_save(uint8_t* rdram) {
    GLOBAL_B(SAVE_CHOICE) = CHOICE_SKIP;
    GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
    GLOBAL_H(GHOST_PAK_ERROR) = 0;
    aero_set_black_fade(rdram);
}

void aero_reset_ghost_save(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    reset_ghost_save(rdram);
}

static void load_picture_address(uint8_t* rdram, gpr record, int32_t field, gpr table, int index) {
    MEM_W(field, record) = POINTEE_W(ADD32(table, index * PICTURE_ADDRESS_SIZE));
}

static void show_slot(uint8_t* rdram, int slot) {
    static const AeroSprite k_course_name = {104, 10, 101, 10, 72, 129, {0, 0}, {0, 0}};
    static const AeroSprite k_course = {40, 25, 38, 25, 34, 127, {0, 0}, {0, 0}};
    static const AeroSprite k_craft = {40, 25, 38, 25, 133, 151, {0, 0}, {0, 0}};
    const gpr header = ADD32(PAK_GHOST_HEADER, slot);
    const int craft = MEM_B(HEADER_CRAFT, header);
    const int course = MEM_B(HEADER_COURSE, header);
    GLOBAL_B(SLOT_CRAFT) = (int8_t)craft;
    GLOBAL_B(SLOT_PAINT) = MEM_B(HEADER_PAINT, header);
    GLOBAL_W(SLOT_TIME) = MEM_W(HEADER_TIME, ADD32(PAK_GHOST_HEADER, slot * HEADER_TIME_SIZE));
    aero_store_sprite(rdram, SLOT_COURSE_NAME, &k_course_name);
    load_picture_address(rdram, SLOT_COURSE_NAME, SPRITE_PIXELS, COURSE_NAME_PICTURES, course);
    aero_store_sprite(rdram, SLOT_COURSE_SPRITE, &k_course);
    load_picture_address(rdram, SLOT_COURSE_SPRITE, SPRITE_PIXELS, COURSE_PIXELS, course);
    load_picture_address(rdram, SLOT_COURSE_SPRITE, SPRITE_PALETTE, COURSE_PALETTES, course);
    aero_store_sprite(rdram, SLOT_CRAFT_SPRITE, &k_craft);
    load_picture_address(rdram, SLOT_CRAFT_SPRITE, SPRITE_PIXELS, CRAFT_PIXELS, craft);
    load_picture_address(rdram, SLOT_CRAFT_SPRITE, SPRITE_PALETTE, CRAFT_PALETTES, craft);
}

static void select_slot(uint8_t* rdram, uint8_t choice) {
    const uint8_t slot = choice - CHOICE_FIRST_SLOT;
    GLOBAL_B(SAVE_CHOICE) = (int8_t)choice;
    GLOBAL_B(SAVE_SLOT) = (int8_t)slot;
    show_slot(rdram, slot);
}

static int is_slot_filled(uint8_t* rdram) {
    return MEM_BU(HEADER_PRESENT, ADD32(PAK_GHOST_HEADER, GLOBAL_BU(SAVE_SLOT))) != 0;
}

static int is_waiting_for_repair(uint8_t* rdram) {
    return GLOBAL_BU(GHOST_SAVE_PAK_OPEN_FAILED) != 0 && GLOBAL_HU(GHOST_PAK_ERROR) == PAK_DAMAGED;
}

static int is_new_direction(uint8_t* rdram, int first, int second) {
    const int direction = GLOBAL_B(MENU_DIRECTION);
    return GLOBAL_B(MENU_LAST_DIRECTION) != direction && (direction == first || direction == second);
}

static PageResult leave_with_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_play_menu_sound(rdram, ctx, sound);
    return LEAVE_PAGE;
}

static PageResult read_save_choice(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    if (is_new_direction(rdram, DIRECTION_UP, DIRECTION_DOWN)) {
        GLOBAL_B(SAVE_CHOICE) = choice == CHOICE_SKIP ? CHOICE_SAVE : CHOICE_SKIP;
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    }
    if (aero_is_accept_pressed(rdram)) {
        if (choice == CHOICE_SKIP) return leave_with_sound(rdram, ctx, SOUND_ACCEPT);
        select_slot(rdram, GLOBAL_BU(LAST_SLOT_CHOICE));
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_OPEN;
        aero_play_menu_sound(rdram, ctx, GLOBAL_HU(GHOST_PAK_ERROR) != 0 ? SOUND_DENIED : SOUND_ACCEPT);
        return STAY_ON_PAGE;
    }
    return aero_is_cancel_pressed(rdram) ? leave_with_sound(rdram, ctx, SOUND_CANCEL) : STAY_ON_PAGE;
}

static void cancel_slot_choice(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    const uint16_t error = GLOBAL_HU(GHOST_PAK_ERROR);
    if (error == ERROR_ASK_OVERWRITE) {
        GLOBAL_H(GHOST_PAK_ERROR) = 0;
    } else {
        if (is_waiting_for_repair(rdram)) return;
        if (error != 0) {
            GLOBAL_H(GHOST_PAK_ERROR) = 0;
            GLOBAL_B(PAK_HEADERS_READ) = 0;
        }
        GLOBAL_B(SAVE_CHOICE) = CHOICE_SAVE;
        GLOBAL_B(LAST_SLOT_CHOICE) = (int8_t)choice;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
}

static PageResult read_slot_choice(uint8_t* rdram, recomp_context* ctx, uint8_t choice) {
    if (GLOBAL_HU(GHOST_PAK_ERROR) == 0 && is_new_direction(rdram, DIRECTION_RIGHT, DIRECTION_LEFT)) {
        select_slot(rdram, choice == CHOICE_FIRST_SLOT ? CHOICE_SECOND_SLOT : CHOICE_FIRST_SLOT);
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    }
    if (aero_is_accept_pressed(rdram)) {
        const uint16_t error = GLOBAL_HU(GHOST_PAK_ERROR);
        if (error == 0 || error == ERROR_ASK_OVERWRITE) return leave_with_sound(rdram, ctx, SOUND_ACCEPT);
        return is_waiting_for_repair(rdram) ? STAY_ON_PAGE : leave_with_sound(rdram, ctx, SOUND_DENIED);
    }
    if (aero_is_cancel_pressed(rdram)) cancel_slot_choice(rdram, ctx, choice);
    return STAY_ON_PAGE;
}

static PageResult read_ghost_save_input(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t choice = GLOBAL_BU(SAVE_CHOICE);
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
    const uint8_t choice = GLOBAL_BU(SAVE_CHOICE);
    if (choice == CHOICE_SKIP || choice == CHOICE_SAVE) {
        GLOBAL_B(GHOST_SAVE_PAGE_ACTIVE) = 0;
        return;
    }
    if (!aero_is_slot_choice(choice)) return;
    if (GLOBAL_HU(GHOST_PAK_ERROR) == ERROR_ASK_OVERWRITE) {
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_SAVE_GHOST;
        GLOBAL_H(GHOST_PAK_ERROR) = 0;
    }
    if (GLOBAL_BU(GHOST_PAK_STATE) != PAK_STATE_IDLE || GLOBAL_HU(GHOST_PAK_ERROR) != 0) return;
    if (is_slot_filled(rdram)) {
        GLOBAL_H(GHOST_PAK_ERROR) = ERROR_ASK_OVERWRITE;
        return;
    }
    GLOBAL_B(GHOST_PAK_STATE) = GLOBAL_BU(PAK_HEADERS_READ) != 0 ? PAK_STATE_SAVE_GHOST : PAK_STATE_OPEN;
    GLOBAL_B(PAK_STEP) = 0;
}

static int is_creating_note(uint8_t state) {
    return state == PAK_STATE_CREATE_NOTE || (!aero_japan && state == PAK_STATE_NOTE_CREATED);
}

static void read_pak_headers(uint8_t* rdram, recomp_context* ctx, uint8_t state) {
    if (GLOBAL_BU(PAK_HEADERS_READ) != 0) {
        GLOBAL_B(PAK_STEP) = 0;
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
        return;
    }
    if (GLOBAL_BU(PAK_STEP) == 0) {
        const uint8_t frames = GLOBAL_BU(PAK_WAIT_FRAMES) + 1;
        GLOBAL_B(PAK_WAIT_FRAMES) = (int8_t)frames;
        if (!is_creating_note(state)) {
            GLOBAL_B(PAK_STEP) = 1;
        } else if (frames == AERO_BRANCH(30, 60)) {
            GLOBAL_B(PAK_STEP) = 1;
            GLOBAL_B(PAK_WAIT_FRAMES) = 0;
        }
        return;
    }
    GLOBAL_B(PAK_STEP) =
        (int8_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_step_ghost_pak), 0, GHOST_SAVE_PAK_OPEN_FAILED, ctx->r6);
    if (GLOBAL_BU(PAK_HEADERS_READ) != 0) show_slot(rdram, GLOBAL_BU(SAVE_SLOT));
    else if (is_waiting_for_repair(rdram)) GLOBAL_H(MENU_PRESSED) = 0;
}

static void save_pak_ghost(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(PAK_STEP) == 0) {
        GLOBAL_B(PAK_STEP) = 1;
        return;
    }
    if (GLOBAL_HU(GHOST_PAK_ERROR) != 0) return;
    const uint8_t slot_choice = GLOBAL_BU(SAVE_CHOICE);
    const uint16_t error = (uint16_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_save_ghost), 0, slot_choice, ctx->r6);
    GLOBAL_H(GHOST_PAK_ERROR) = (int16_t)error;
    if (error == 0) GLOBAL_B(GHOST_SAVE_PAGE_ACTIVE) = 0;
    GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
}

static void update_pak_access(uint8_t* rdram, recomp_context* ctx) {
    if (!aero_is_slot_choice(GLOBAL_BU(SAVE_CHOICE))) return;
    const uint8_t state = GLOBAL_BU(GHOST_PAK_STATE);
    if (state == PAK_STATE_OPEN || state == PAK_STATE_READ_HEADERS || is_creating_note(state)) {
        read_pak_headers(rdram, ctx, state);
    } else if (state == PAK_STATE_SAVE_GHOST) {
        save_pak_ghost(rdram, ctx);
    }
}

static int is_page_ready(uint8_t* rdram) {
    return GLOBAL_BU(GHOST_SAVE_PAGE_FADED_IN) != 0 && GLOBAL_BU(GHOST_SAVE_PAGE_ACTIVE) != 0;
}

static void draw_slot(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame) {
    const gpr holder = frame->holders[SCENE_DISPLAY];
    aero_draw_menu_part(rdram, ctx, aero_draw_slot_panel, holder);
    if (!is_slot_filled(rdram)) {
        aero_draw_menu_part(rdram, ctx, aero_draw_empty_slot, holder);
        return;
    }
    if (!is_page_ready(rdram)) return;
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_tinted_picture), holder, SLOT_COURSE_NAME);
    aero_draw_menu_part(rdram, ctx, aero_draw_slot_details, holder);
    ctx->r5 = frame->holders[SCENE_MATRICES];
    ctx->r6 = frame->holders[SCENE_LIGHTS];
    aero_draw_menu_part(rdram, ctx, aero_draw_slot_craft, holder);
}

static void draw_save_page(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame) {
    const gpr holder = frame->holders[SCENE_DISPLAY];
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_menu_footer), holder, ctx->r5);
    aero_draw_menu_part(rdram, ctx, aero_draw_mode_heading, holder);
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_ghost_title), holder, ctx->r5);
    aero_draw_menu_part(rdram, ctx, aero_draw_save_choices, holder);
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_ghost_footer_note), holder, ctx->r5);
    ctx->r5 = GLOBAL_BU(GHOST_SAVE_PAGE_ACTIVE);
    aero_draw_menu_part(rdram, ctx, aero_draw_save_slots, holder);
    aero_draw_menu_part(rdram, ctx, aero_shade_save_choice, holder);
    if (aero_is_slot_choice(GLOBAL_BU(SAVE_CHOICE)) && GLOBAL_BU(PAK_HEADERS_READ) != 0) {
        draw_slot(rdram, ctx, frame);
    }
}

static void restart_after_repair(uint8_t* rdram, uint8_t choice) {
    GLOBAL_B(PAK_HEADERS_READ) = 0;
    GLOBAL_H(GHOST_PAK_ERROR) = 0;
    GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_IDLE;
    GLOBAL_B(SAVE_CHOICE) = (int8_t)choice;
    GLOBAL_B(PAK_STEP) = 0;
    GLOBAL_B(GHOST_SAVE_PAK_REPAIR_STEP) = REPAIR_ASKING;
}

static void repair_pak(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_repair_save_pak), ctx->r4, ctx->r5, ctx->r6);
    restart_after_repair(rdram, CHOICE_SAVE);
}

static void run_pak_repair_usa(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_BRANCH(AERO_ENTRY_US(aero_draw_pak_prompt), AERO_ENTRY_JP(aero_draw_pak_error)),
                   holder, GLOBAL_BU(GHOST_SAVE_PAK_REPAIR_STEP), ctx->r6);
    const uint8_t step = GLOBAL_BU(GHOST_SAVE_PAK_REPAIR_STEP);
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (step > REPAIR_CONFIRMING || (pressed & (MENU_BUTTON_A | MENU_BUTTON_B)) == 0) return;
    const int is_first_button = (pressed & MENU_BUTTON_A) != 0;
    if (step == REPAIR_ASKING && !is_first_button) GLOBAL_B(GHOST_SAVE_PAK_REPAIR_STEP) = REPAIR_CONFIRMING;
    else if (step == REPAIR_CONFIRMING && is_first_button) repair_pak(rdram, ctx);
    else restart_after_repair(rdram, CHOICE_SKIP);
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
}

static void run_pak_repair_japan(uint8_t* rdram, recomp_context* ctx, gpr holder, uint16_t error) {
    enum { REPAIR_REFUSED = 1 };
    const uint8_t step = GLOBAL_BU(GHOST_SAVE_PAK_REPAIR_STEP);
    if (step == REPAIR_REFUSED) restart_after_repair(rdram, CHOICE_SAVE);
    if (step != REPAIR_ASKING) return;
    aero_menu_call(rdram, ctx, AERO_BRANCH(AERO_ENTRY_US(aero_draw_pak_prompt), AERO_ENTRY_JP(aero_draw_pak_error)),
                   holder, error & 0xFF, 1);
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if ((pressed & (MENU_BUTTON_A | MENU_BUTTON_B)) == 0) return;
    if ((pressed & MENU_BUTTON_A) != 0) GLOBAL_B(GHOST_SAVE_PAK_REPAIR_STEP) = REPAIR_REFUSED;
    else repair_pak(rdram, ctx);
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
}

static void draw_pak_status(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const uint16_t error = GLOBAL_HU(GHOST_PAK_ERROR);
    if (error != 0) {
        if (!is_waiting_for_repair(rdram))
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_pak_error), holder, error & 0xFF, 0);
        else if (aero_japan) run_pak_repair_japan(rdram, ctx, holder, error);
        else run_pak_repair_usa(rdram, ctx, holder);
        return;
    }
    const uint8_t state = GLOBAL_BU(GHOST_PAK_STATE);
    const uint8_t frames = GLOBAL_BU(PAK_WAIT_FRAMES);
    const int shows_creating = is_creating_note(state) && frames >= PROGRESS_FIRST_FRAME &&
                              frames <= PROGRESS_LAST_FRAME;
    if (shows_creating || state == PAK_STATE_SAVE_GHOST)
        aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_pak_notice), holder, state);
}

static void shade_saving_slot(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    enum { AREA = 0x28, COLOR = 0x30 };
    aero_store_color(rdram, ADD32(locals, COLOR), 0x000000B4u);
    aero_store_rect(rdram, ADD32(locals, AREA), (AeroRect){32, 126, 174, 176});
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, ADD32(locals, COLOR), ADD32(locals, AREA));
}

static void update_page_fade(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals) {
    if (GLOBAL_BU(GHOST_SAVE_PAGE_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, GHOST_SAVE_PAGE_FADED_IN, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
    if (GLOBAL_BU(GHOST_SAVE_PAGE_ACTIVE) != 0) return;
    if (GLOBAL_BU(GHOST_PAK_STATE) == PAK_STATE_SAVE_GHOST) shade_saving_slot(rdram, ctx, holder, locals);
    if (aero_fade_menu(rdram, ctx, GHOST_SAVE_PAGE_ACTIVE, SECONDS_FIFTH, 0)) {
        GLOBAL_B(GHOST_SAVE_SETUP_PENDING) = 1;
        GLOBAL_B(PAK_STEP) = 0;
        GLOBAL_B(GHOST_SAVE_PAGE_FADED_IN) = 0;
        if (GLOBAL_BU(PAK_HEADERS_READ) == 0) GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_OPEN;
        GLOBAL_B(GHOST_SAVE_PAGE_PENDING) = PAGE_TRIAL_MENU;
        GLOBAL_B(GHOST_SAVE_PAK_OPEN_FAILED) = 0;
    }
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_cover_craft_select), holder, ctx->r5);
}

void aero_run_ghost_save(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40 };
    AeroSceneFrame frame = {.targets = {ctx->r4, ctx->r5, ctx->r6}};
    frame.caller_stack = aero_guest_enter(ctx, FRAME);
    if (GLOBAL_BU(GHOST_SAVE_SETUP_PENDING) != 0) {
        reset_ghost_save(rdram);
        GLOBAL_B(GHOST_SAVE_SETUP_PENDING) = 0;
    }
    for (int i = 0; i < SCENE_LISTS; ++i) {
        frame.holders[i] = ADD32(frame.caller_stack, LIST_HOLDER - i * LIST_HOLDER_SIZE);
        POINTEE_W(frame.holders[i]) = POINTEE_W(frame.targets[i]);
    }
    if (is_page_ready(rdram)) {
        if (read_ghost_save_input(rdram, ctx) == LEAVE_PAGE) accept_save_choice(rdram);
        update_pak_access(rdram, ctx);
    }
    draw_save_page(rdram, ctx, &frame);
    draw_pak_status(rdram, ctx, frame.holders[SCENE_DISPLAY]);
    update_page_fade(rdram, ctx, frame.holders[SCENE_DISPLAY], ctx->r29);
    aero_close_scene(rdram, ctx, &frame);
}

void aero_run_after_trial_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr lists[] = {ctx->r4, ctx->r5, ctx->r6};
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_read_menu_pads), ctx->r4, ctx->r5, ctx->r6, ctx->r7);
    const uint8_t page = GLOBAL_BU(GHOST_SAVE_PAGE_PENDING);
    ctx->r4 = lists[0];
    ctx->r5 = lists[1];
    ctx->r6 = lists[2];
    if (page == PAGE_GHOST_SAVE) aero_run_ghost_save(rdram, ctx);
    else if (page == PAGE_TRIAL_MENU) aero_run_trial_menu(rdram, ctx);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_keep_menu_direction), ctx->r4, ctx->r5, ctx->r6, ctx->r7);
    ctx->r29 = caller_stack;
}
