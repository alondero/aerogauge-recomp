#include "aero_menu_sprite.h"
#include "aero_pak_access.h"
#include "aero_pak_text.h"

#define NOTE_PALETTES       AERO_GUEST(0x80092C30u, 0x80090B90u)
#define MENU_LABELS         AERO_GUEST(0x80092CE8u, 0x80090C48u)
#define MENU_IS_OPEN        AERO_GUEST(0x80092D0Cu, 0x80090C6Cu)
#define MESSAGE_FRAMES      AERO_GUEST(0x80092D10u, 0x80090C70u)
#define REPAIR_STAGE        AERO_GUEST(0x80092D14u, 0x80090C74u)
#define PALETTE_CHOICES     AERO_GUEST(0x80092D18u, 0x80090C78u)
#define DELETE_ACCEPTED     AERO_GUEST(0x80092D24u, 0x80090C84u)
#define DELETE_SHOWN        AERO_GUEST(0x80092D28u, 0x80090C88u)
#define DELETE_ERROR_FRAMES AERO_GUEST(0x80092D2Cu, 0x80090C8Cu)
#define NAME_SPACINGS       AERO_GUEST(0x80092D30u, 0x80090C90u)
#define OPENED_SPACING      AERO_GUEST(0x80092D32u, 0x80090C92u)
#define NOTE_MENU_STEP      AERO_GUEST(0x80092D34u, 0x80090C94u)
#define PAK_IS_LISTED       AERO_GUEST(0x8019FBE4u, 0x8019CBE4u)
#define BLINK_LEVEL         AERO_GUEST(0x8019FBE8u, 0x8019CBE8u)
#define BLINK_FADING        AERO_GUEST(0x8019FBECu, 0x8019CBECu)
#define LIST_SCROLL         AERO_GUEST(0x8019FBF0u, 0x8019CBF0u)
#define STICK_IS_HELD       AERO_GUEST(0x8019FBF4u, 0x8019CBF4u)
#define STICK_HELD_FRAMES   AERO_GUEST(0x8019FBF8u, 0x8019CBF8u)
#define LIST_ROW            AERO_GUEST(0x8019FBFCu, 0x8019CBFCu)
#define LIST_FIELD_FC00     AERO_GUEST(0x8019FC00u, 0x8019CC00u)
#define NOTE_IS_OPEN        AERO_GUEST(0x8019FC04u, 0x8019CC04u)
#define DELETE_CHOICE       AERO_GUEST(0x8019FC08u, 0x8019CC08u)
#define DELETE_ERROR        AERO_GUEST(0x8019FC0Cu, 0x8019CC0Cu)
#define SCENE_REQUESTED     AERO_GUEST(0x8013FF84u, 0x8013D004u)

#define PAD_STICK_X         AERO_ADDR(0x800093E8u, 0x8000995Cu)
#define PAD_STICK_Y         AERO_ADDR(0x80009410u, 0x80009988u)
#define DRAW_PAK_PROGRESS   AERO_ADDR(0x80055DE8u, 0x80056900u)
#define DRAW_PAK_ERROR      AERO_ADDR(0x800564B0u, 0x80056C2Cu)
#define DRAW_REPAIR_PROMPT  AERO_ADDR(0x800569BCu, 0x80056C2Cu)

enum {
    SECONDS_ONE = 0x3F800000,
    SOUND_CANCEL = 0x26,
    STICK_THRESHOLD = 30,
    STICK_REPEAT_FRAMES = 16,
    STICK_REPEAT_RESTART = 12,

    BLINK_STEP = 16,
    BLINK_MAXIMUM = 255,
    PALETTE_SIZE = 0x20,
    PALETTE_INK = 2,
    COLOR_WHITE = 0xFFFF,
    COLOR_RED = 0xF801,
    COLOR_YELLOW = 0xFFC1,

    MESSAGE_FIRST_FRAME = 30,
    MESSAGE_LAST_FRAME = 104,
    MESSAGE_TOTAL_FRAMES = 120,
    REPAIR_FRAMES = 30,
    DELETE_ERROR_TOTAL_FRAMES = 45,
    PROGRESS_DELETING = 6,

    PAGE_BYTES_SHIFT = 8,
    LETTER_SPACING = 10,
    ROW_COUNT = 8,
    LAST_ROW = 7,
    ROW_HEIGHT = 14,
    FIRST_ROW_Y = 60,
    SCROLL_UP_ROW = 2,
    SCROLL_DOWN_ROW = 5,
    LAST_SCROLL = 8,
    DIMMED_ALPHA = 110,
    GLYPH_COLON = 0x3E,

    DELETE_YES = 0,
    DELETE_NO = 1,
};

typedef enum {
    STEP_SETUP = 0,
    STEP_BROWSE = 1,
    STEP_SQUEEZE_NAME = 2,
    STEP_SPREAD_OPENED_NAME = 3,
    STEP_SQUEEZE_OPENED_NAME = 4,
    STEP_SPREAD_NAME = 5,
    STEP_CHOOSE_DELETE = 6,
    STEP_SHOW_ERROR = 7,
    STEP_FADE_IN = 10,
    STEP_FADE_OUT = 11,
} NoteMenuStep;

typedef enum {
    LABEL_GAME_NOTE = 0,
    LABEL_PAGE = 1,
    LABEL_FREE = 2,
    LABEL_DELETE = 4,
    LABEL_YES = 5,
    LABEL_NO = 6,
} MenuLabel;

typedef enum { REPAIR_ASKING = 0, REPAIR_CONFIRMING = 1, REPAIR_DECLINED = 2, REPAIR_FINISHED = 3 } RepairStage;
typedef enum { REPAIR_ASKING_JP = 0, REPAIR_DECLINED_JP = 1, REPAIR_FINISHED_JP = 2 } JapaneseRepairStage;

static int32_t read_pad(uint8_t* rdram, recomp_context* ctx, uint32_t reader, uint8_t pad) {
    return (int32_t)aero_guest_result(rdram, ctx, reader, pad, 0, 0, 0);
}

static int is_pressed(uint8_t* rdram, recomp_context* ctx, uint8_t pad, int32_t buttons) {
    return (read_pad(rdram, ctx, PAD_PRESSED, pad) & buttons) != 0;
}

static uint8_t count_frame(uint8_t* rdram, gpr counter) {
    const uint8_t frames = (uint8_t)(MEM_BU(0, counter) + 1);
    MEM_B(0, counter) = (int8_t)frames;
    return frames;
}

static void set_step(uint8_t* rdram, NoteMenuStep step) {
    MEM_W(0, NOTE_MENU_STEP) = step;
}

static void set_step_with_sound(uint8_t* rdram, recomp_context* ctx, NoteMenuStep step, uint32_t sound) {
    set_step(rdram, step);
    aero_play_menu_sound(rdram, ctx, sound);
}

static int32_t selected_note(uint8_t* rdram) {
    return (int32_t)((uint32_t)MEM_W(0, LIST_SCROLL) + (uint32_t)MEM_W(0, LIST_ROW));
}

static void set_up_note_menu(uint8_t* rdram) {
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    MEM_H(PALETTE_INK, NOTE_PALETTES) = (int16_t)COLOR_WHITE;
    MEM_H(PALETTE_SIZE + PALETTE_INK, NOTE_PALETTES) = (int16_t)COLOR_WHITE;
    MEM_H(PALETTE_SIZE * 2 + PALETTE_INK, NOTE_PALETTES) = (int16_t)COLOR_RED;
    MEM_W(0, STICK_HELD_FRAMES) = 0;
    MEM_W(0, STICK_IS_HELD) = 0;
    MEM_W(0, LIST_SCROLL) = 0;
    MEM_W(0, LIST_ROW) = 0;
    MEM_W(0, NOTE_IS_OPEN) = 0;
    MEM_W(0, LIST_FIELD_FC00) = 0;
    MEM_W(0, BLINK_FADING) = 1;
    MEM_W(0, BLINK_LEVEL) = BLINK_MAXIMUM;
    set_step(rdram, STEP_FADE_IN);
}

static void finish_selection_move(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, BLINK_FADING) = 1;
    MEM_W(0, STICK_IS_HELD) = 1;
    MEM_W(0, BLINK_LEVEL) = BLINK_MAXIMUM;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void move_selection_up(uint8_t* rdram, recomp_context* ctx) {
    const int32_t row = MEM_W(0, LIST_ROW);
    const int32_t scroll = MEM_W(0, LIST_SCROLL);
    if (row <= 0) return;
    if (row == SCROLL_UP_ROW && scroll > 0) MEM_W(0, LIST_SCROLL) = scroll - 1;
    else MEM_W(0, LIST_ROW) = row - 1;
    finish_selection_move(rdram, ctx);
}

static void move_selection_down(uint8_t* rdram, recomp_context* ctx) {
    const int32_t row = MEM_W(0, LIST_ROW);
    const int32_t scroll = MEM_W(0, LIST_SCROLL);
    if (row >= LAST_ROW) return;
    if (row == SCROLL_DOWN_ROW && scroll < LAST_SCROLL) MEM_W(0, LIST_SCROLL) = scroll + 1;
    else MEM_W(0, LIST_ROW) = row + 1;
    finish_selection_move(rdram, ctx);
}

static void repeat_held_stick(uint8_t* rdram, recomp_context* ctx, uint8_t pad) {
    MEM_W(0, STICK_HELD_FRAMES) = (int32_t)((uint32_t)MEM_W(0, STICK_HELD_FRAMES) + 1);
    if (read_pad(rdram, ctx, PAD_STICK_Y, pad) >= -STICK_THRESHOLD &&
        read_pad(rdram, ctx, PAD_STICK_Y, pad) <= STICK_THRESHOLD) {
        MEM_W(0, STICK_HELD_FRAMES) = 0;
        MEM_W(0, STICK_IS_HELD) = 0;
    }
    if (MEM_W(0, STICK_HELD_FRAMES) >= STICK_REPEAT_FRAMES) {
        MEM_W(0, STICK_IS_HELD) = 0;
        MEM_W(0, STICK_HELD_FRAMES) = STICK_REPEAT_RESTART;
    }
}

static void browse_notes(uint8_t* rdram, recomp_context* ctx, gpr pak, uint8_t pad) {
    if (MEM_W(0, STICK_IS_HELD) == 0) {
        if (read_pad(rdram, ctx, PAD_STICK_Y, pad) > STICK_THRESHOLD) move_selection_up(rdram, ctx);
        if (read_pad(rdram, ctx, PAD_STICK_Y, pad) < -STICK_THRESHOLD) move_selection_down(rdram, ctx);
    } else {
        repeat_held_stick(rdram, ctx, pad);
    }
    const gpr errors = ADD32(pak, PAK_NOTE_ERRORS);
    if (MEM_W(0, ADD32(errors, (uint32_t)selected_note(rdram) * 4)) == PAK_OK &&
        is_pressed(rdram, ctx, pad, MENU_BUTTON_A)) {
        set_step_with_sound(rdram, ctx, STEP_SQUEEZE_NAME, SOUND_ACCEPT);
    }
    if (is_pressed(rdram, ctx, pad, MENU_BUTTON_START) || is_pressed(rdram, ctx, pad, MENU_BUTTON_B)) {
        set_step_with_sound(rdram, ctx, STEP_FADE_OUT, SOUND_CANCEL);
    }
}

static void squeeze_name(uint8_t* rdram, NoteMenuStep next) {
    const uint16_t spacing = MEM_HU(0, OPENED_SPACING);
    if (spacing == 0) set_step(rdram, next);
    else MEM_H(0, OPENED_SPACING) = (int16_t)(spacing - 1);
}

static void spread_name(uint8_t* rdram, NoteMenuStep next) {
    const uint16_t spacing = MEM_HU(0, OPENED_SPACING);
    if (spacing == LETTER_SPACING) set_step(rdram, next);
    else MEM_H(0, OPENED_SPACING) = (int16_t)(spacing + 1);
}

static void delete_selected_note(uint8_t* rdram, recomp_context* ctx, gpr pak) {
    enum { FRAME = 0x18, SUFFIX = 0x10 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_begin_pak_access(rdram, ctx);
    const gpr note = aero_pak_note(pak, selected_note(rdram));
    MEM_W(SUFFIX, ctx->r29) = (int32_t)ADD32(note, NOTE_SUFFIX);
    const int32_t error = (int32_t)aero_guest_result(rdram, ctx, DELETE_PAK_NOTE, pak, MEM_HU(NOTE_COMPANY_CODE, note),
                                                     MEM_W(NOTE_GAME_CODE, note), ADD32(note, NOTE_NAME));
    MEM_W(0, DELETE_ERROR) = error;
    if (error == PAK_OK) {
        const gpr deleted = aero_pak_note(pak, selected_note(rdram));
        for (int i = 0; i < NOTE_SIZE; i += 4) MEM_W(i, deleted) = MEM_W(PAK_BLANK_NOTE + i, pak);
        aero_list_notes(rdram, ctx, pak);
        set_step(rdram, STEP_SQUEEZE_OPENED_NAME);
    } else {
        set_step(rdram, STEP_SHOW_ERROR);
    }
    aero_end_pak_access(rdram, ctx);
    MEM_B(0, DELETE_SHOWN) = 0;
    MEM_B(0, DELETE_ACCEPTED) = 0;
    ctx->r29 = caller_stack;
}

static void choose_delete_answer(uint8_t* rdram, recomp_context* ctx, int32_t answer) {
    if (MEM_W(0, DELETE_CHOICE) != answer) aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    MEM_W(0, DELETE_CHOICE) = answer;
}

static void confirm_delete(uint8_t* rdram, recomp_context* ctx, gpr pak, uint8_t pad) {
    if (is_pressed(rdram, ctx, pad, MENU_BUTTON_A)) {
        if (MEM_W(0, DELETE_CHOICE) == DELETE_YES) {
            MEM_B(0, DELETE_ACCEPTED) = 1;
            aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
        } else {
            set_step_with_sound(rdram, ctx, STEP_SQUEEZE_OPENED_NAME, SOUND_CANCEL);
        }
        return;
    }
    if (is_pressed(rdram, ctx, pad, MENU_BUTTON_B)) {
        set_step_with_sound(rdram, ctx, STEP_SQUEEZE_OPENED_NAME, SOUND_CANCEL);
    }
    if (MEM_BU(0, DELETE_ACCEPTED) != 0) {
        if (MEM_BU(0, DELETE_SHOWN) == 0) MEM_B(0, DELETE_SHOWN) = 1;
        else delete_selected_note(rdram, ctx, pak);
    }
    if (read_pad(rdram, ctx, PAD_STICK_X, pad) < -STICK_THRESHOLD) choose_delete_answer(rdram, ctx, DELETE_YES);
    if (read_pad(rdram, ctx, PAD_STICK_X, pad) > STICK_THRESHOLD) choose_delete_answer(rdram, ctx, DELETE_NO);
}

static void wait_for_delete_error(uint8_t* rdram) {
    if (count_frame(rdram, DELETE_ERROR_FRAMES) != DELETE_ERROR_TOTAL_FRAMES) return;
    set_step(rdram, STEP_SQUEEZE_OPENED_NAME);
    MEM_W(0, DELETE_ERROR) = PAK_OK;
    MEM_B(0, DELETE_ERROR_FRAMES) = 0;
}

static int fade_note_menu(uint8_t* rdram, recomp_context* ctx, int fade_in) {
    MEM_W(0, BLINK_LEVEL) = BLINK_MAXIMUM;
    return aero_guest_result(rdram, ctx, FADE_COLOR, MENU_FADE_COLOR, SECONDS_ONE, fade_in, 0) == 1;
}

static int run_note_menu_step(uint8_t* rdram, recomp_context* ctx, gpr pak, uint8_t pad) {
    switch ((uint32_t)MEM_W(0, NOTE_MENU_STEP)) {
        case STEP_SETUP: set_up_note_menu(rdram); break;
        case STEP_BROWSE: browse_notes(rdram, ctx, pak, pad); break;
        case STEP_SQUEEZE_NAME: squeeze_name(rdram, STEP_SPREAD_OPENED_NAME); break;
        case STEP_SPREAD_OPENED_NAME:
            spread_name(rdram, STEP_CHOOSE_DELETE);
            MEM_W(0, DELETE_CHOICE) = DELETE_NO;
            MEM_W(0, NOTE_IS_OPEN) = 1;
            break;
        case STEP_SQUEEZE_OPENED_NAME: squeeze_name(rdram, STEP_SPREAD_NAME); break;
        case STEP_SPREAD_NAME:
            spread_name(rdram, STEP_BROWSE);
            MEM_W(0, NOTE_IS_OPEN) = 0;
            break;
        case STEP_CHOOSE_DELETE: confirm_delete(rdram, ctx, pak, pad); break;
        case STEP_SHOW_ERROR: wait_for_delete_error(rdram); break;
        case STEP_FADE_IN:
            if (fade_note_menu(rdram, ctx, 1)) set_step(rdram, STEP_BROWSE);
            break;
        case STEP_FADE_OUT:
            if (!fade_note_menu(rdram, ctx, 0)) break;
            set_step(rdram, STEP_SETUP);
            return 1;
        default: break;
    }
    return 0;
}

static void blink_selection(uint8_t* rdram) {
    const int is_fading = MEM_W(0, BLINK_FADING) != 0;
    int32_t level = (int32_t)((uint32_t)MEM_W(0, BLINK_LEVEL) + (uint32_t)(is_fading ? -BLINK_STEP : BLINK_STEP));
    if (is_fading && level < 0) {
        level = 0;
        MEM_W(0, BLINK_FADING) = 0;
    } else if (!is_fading && level > BLINK_MAXIMUM) {
        level = BLINK_MAXIMUM;
        MEM_W(0, BLINK_FADING) = 1;
    }
    MEM_H(PALETTE_SIZE + PALETTE_INK, NOTE_PALETTES) = (int16_t)(level >> 2 | COLOR_YELLOW);
    MEM_W(0, BLINK_LEVEL) = level;
}

static void draw_label(AeroDisplayList* list, MenuLabel label, uint16_t x, uint16_t y, gpr palette) {
    uint8_t* rdram = list->rdram;
    aero_gfx_pak_text(list, (PakTextStyle){x, y, LETTER_SPACING, palette}, MEM_W(label * 4, MENU_LABELS));
}

static void draw_page_count(AeroDisplayList* list, uint16_t y, gpr palette, uint32_t pages) {
    aero_gfx_pak_number(list, (PakTextStyle){252, y, LETTER_SPACING, palette}, 3, (uint16_t)pages);
}

static uint32_t note_pages(uint8_t* rdram, gpr note) {
    return (uint32_t)MEM_W(NOTE_BYTES, note) >> PAGE_BYTES_SHIFT;
}

static void draw_heading(AeroDisplayList* list, gpr pak) {
    uint8_t* rdram = list->rdram;
    draw_label(list, LABEL_GAME_NOTE, 32, 32, PAK_TEXT_PALETTE);
    draw_label(list, LABEL_PAGE, 242, 32, PAK_TEXT_PALETTE);
    draw_label(list, LABEL_FREE, 242, 186, PAK_TEXT_PALETTE);
    aero_gfx_pak_text_alpha(list, 255);
    uint32_t pages = (uint32_t)(MEM_W(PAK_FREE_BYTES, pak) >> PAGE_BYTES_SHIFT);
    if (MEM_W(0, NOTE_IS_OPEN) != 0) pages += note_pages(rdram, aero_pak_note(pak, selected_note(rdram)));
    draw_page_count(list, 200, NOTE_PALETTES, pages);
}

static gpr choose_palette(uint8_t* rdram, gpr palettes, int32_t choice) {
    return MEM_W(0, ADD32(palettes, (uint32_t)choice * 4));
}

static void draw_delete_question(AeroDisplayList* list, gpr palettes) {
    uint8_t* rdram = list->rdram;
    const int32_t choice = MEM_W(0, DELETE_CHOICE);
    draw_label(list, LABEL_YES, 132, 200, choose_palette(rdram, palettes, choice ^ 1));
    draw_label(list, LABEL_NO, 182, 200, choose_palette(rdram, palettes, choice));
    aero_gfx_pak_text_alpha(list, (uint32_t)MEM_W(0, BLINK_LEVEL));
    draw_label(list, LABEL_DELETE, 42, 200, PAK_TEXT_PALETTE);
}

static int is_note_opening(uint8_t* rdram) {
    const int32_t step = MEM_W(0, NOTE_MENU_STEP);
    return MEM_W(0, NOTE_IS_OPEN) != 0 || (step >= STEP_SQUEEZE_NAME && step < STEP_CHOOSE_DELETE);
}

static void draw_note_row(AeroDisplayList* list, gpr pak, int32_t index, gpr palettes) {
    uint8_t* rdram = list->rdram;
    const gpr note = aero_pak_note(pak, index);
    const int32_t row = (int32_t)((uint32_t)index - (uint32_t)MEM_W(0, LIST_SCROLL));
    const uint16_t y = (uint16_t)(row * ROW_HEIGHT + FIRST_ROW_Y);
    const int is_selected = MEM_W(0, LIST_ROW) == row;
    const int is_moved_down = is_selected && MEM_W(0, NOTE_IS_OPEN) != 0;
    const gpr palette = choose_palette(rdram, palettes, is_selected ? 1 + is_note_opening(rdram) : 0);
    const uint16_t spacing = MEM_HU(is_selected * 2, NAME_SPACINGS);

    aero_gfx_pak_text_alpha(list, is_selected ? 255 : DIMMED_ALPHA);
    aero_gfx_pak_number(list, (PakTextStyle){32, y, LETTER_SPACING, palette}, 2, (uint16_t)(index + 1));
    aero_gfx_pak_glyph(list, 52, y, GLYPH_COLON, palette);
    aero_gfx_pak_note_name(list, (PakTextStyle){is_moved_down ? 42 : 62, is_moved_down ? 186 : y, spacing, palette},
                           aero_pak_note(pak, (uint8_t)index));
    draw_page_count(list, y, palette, is_moved_down ? 0 : note_pages(rdram, note));
}

static void draw_delete_progress(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, DELETE_ACCEPTED) != 0 && MEM_W(0, DELETE_ERROR) == PAK_OK) {
        aero_menu_call(rdram, ctx, DRAW_PAK_PROGRESS, holder, PROGRESS_DELETING, 0);
    }
    if (MEM_W(0, DELETE_ERROR) != PAK_OK) {
        aero_menu_call(rdram, ctx, DRAW_PAK_ERROR, holder, MEM_BU(3, DELETE_ERROR), 0);
    }
}

static int run_note_menu(uint8_t* rdram, recomp_context* ctx, gpr target, gpr pak, uint8_t pad) {
    enum { FRAME = 0x70, PALETTES = 0x50, PALETTE_COUNT = 3, HOLDER = 0x6C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr palettes = ADD32(ctx->r29, PALETTES);
    const gpr holder = ADD32(ctx->r29, HOLDER);
    for (int i = 0; i < PALETTE_COUNT; ++i) MEM_W(i * 4, palettes) = MEM_W(i * 4, PALETTE_CHOICES);
    AeroDisplayList list = {rdram, MEM_W(0, target)};
    const int is_finished = run_note_menu_step(rdram, ctx, pak, pad);
    blink_selection(rdram);

    aero_gfx_begin_pak_text(&list);
    draw_heading(&list, pak);
    if (MEM_W(0, NOTE_MENU_STEP) == STEP_CHOOSE_DELETE) draw_delete_question(&list, palettes);
    const int32_t first = MEM_W(0, LIST_SCROLL);
    for (int32_t i = first; i < (int32_t)((uint32_t)first + ROW_COUNT); ++i) draw_note_row(&list, pak, i, palettes);
    MEM_W(0, holder) = (int32_t)list.cursor;
    draw_delete_progress(rdram, ctx, holder);
    aero_fill_menu_screen(rdram, ctx, holder);
    MEM_W(0, target) = MEM_W(0, holder);
    ctx->r29 = caller_stack;
    return is_finished;
}

void aero_run_note_menu(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = run_note_menu(rdram, ctx, ctx->r4, ctx->r5, (uint8_t)ctx->r6);
}

static uint16_t open_start_pak(uint8_t* rdram, recomp_context* ctx, gpr pak, uint8_t channel) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_begin_pak_access(rdram, ctx);
    aero_open_pak_and_list(rdram, ctx, SERIAL_QUEUE, pak, channel);
    if (MEM_HU(PAK_ERROR_CODE, pak) == PAK_CHANGED) aero_open_pak_and_list(rdram, ctx, SERIAL_QUEUE, pak, channel);
    MEM_H(0, SAVE_PAK_READY) = MEM_HU(PAK_ERROR_CODE, pak) == PAK_OK;
    aero_end_pak_access(rdram, ctx);
    ctx->r29 = caller_stack;
    return MEM_HU(0, SAVE_PAK_READY);
}

void aero_open_start_pak(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = open_start_pak(rdram, ctx, ctx->r4, (uint8_t)ctx->r5);
}

static void leave_menu(uint8_t* rdram) {
    MEM_W(0, SCENE_REQUESTED) = 0;
    MEM_B(0, MENU_IS_OPEN) = 0;
}

static void reopen_pak(uint8_t* rdram) {
    MEM_B(0, MENU_IS_OPEN) = 0;
    MEM_B(0, REPAIR_STAGE) = REPAIR_ASKING;
    MEM_B(0, MESSAGE_FRAMES) = 0;
}

static void set_repair_stage(uint8_t* rdram, recomp_context* ctx, uint8_t stage) {
    MEM_B(0, REPAIR_STAGE) = (int8_t)stage;
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
}

static void repair_pak(uint8_t* rdram, recomp_context* ctx, gpr pak) {
    aero_begin_pak_access(rdram, ctx);
    aero_guest_call(rdram, ctx, REPAIR_PAK_ID, pak, 0, 0, 0);
    aero_end_pak_access(rdram, ctx);
}

static void run_repair_usa(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr pak, uint8_t pad) {
    if (MEM_BU(0, REPAIR_STAGE) <= REPAIR_CONFIRMING) {
        aero_menu_call(rdram, ctx, DRAW_REPAIR_PROMPT, holder, MEM_BU(0, REPAIR_STAGE), pad);
    }
    switch (MEM_BU(0, REPAIR_STAGE)) {
        case REPAIR_CONFIRMING:
            if (is_pressed(rdram, ctx, pad, MENU_BUTTON_A)) {
                repair_pak(rdram, ctx, pak);
                set_repair_stage(rdram, ctx, REPAIR_FINISHED);
            } else if (is_pressed(rdram, ctx, pad, MENU_BUTTON_B)) {
                set_repair_stage(rdram, ctx, REPAIR_DECLINED);
            }
            break;
        case REPAIR_DECLINED:
            if (count_frame(rdram, MESSAGE_FRAMES) < REPAIR_FRAMES) break;
            leave_menu(rdram);
            MEM_B(0, MESSAGE_FRAMES) = 0;
            break;
        case REPAIR_FINISHED:
            if (count_frame(rdram, MESSAGE_FRAMES) >= REPAIR_FRAMES) reopen_pak(rdram);
            break;
        default:
            if (is_pressed(rdram, ctx, pad, MENU_BUTTON_A)) set_repair_stage(rdram, ctx, REPAIR_DECLINED);
            else if (is_pressed(rdram, ctx, pad, MENU_BUTTON_B)) set_repair_stage(rdram, ctx, REPAIR_CONFIRMING);
            break;
    }
}

static void run_repair_japan(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr pak, uint8_t pad) {
    const uint8_t stage = MEM_BU(0, REPAIR_STAGE);
    if (stage == REPAIR_ASKING_JP) {
        aero_menu_call(rdram, ctx, DRAW_REPAIR_PROMPT, holder, PAK_DAMAGED, 1);
        if (is_pressed(rdram, ctx, pad, MENU_BUTTON_A)) {
            set_repair_stage(rdram, ctx, REPAIR_DECLINED_JP);
        } else if (is_pressed(rdram, ctx, pad, MENU_BUTTON_B)) {
            repair_pak(rdram, ctx, pak);
            set_repair_stage(rdram, ctx, REPAIR_FINISHED_JP);
        }
    } else if (stage <= REPAIR_FINISHED_JP) {
        const int total = stage == REPAIR_DECLINED_JP ? REPAIR_FRAMES / 2 : REPAIR_FRAMES;
        if (count_frame(rdram, MESSAGE_FRAMES) == total) reopen_pak(rdram);
    }
}

static void show_pak_error(uint8_t* rdram, recomp_context* ctx, gpr holder, uint8_t error) {
    const uint8_t frames = MEM_BU(0, MESSAGE_FRAMES);
    if (frames >= MESSAGE_FIRST_FRAME && frames <= MESSAGE_LAST_FRAME) {
        aero_menu_call(rdram, ctx, DRAW_PAK_ERROR, holder, error, 0);
    }
    if (count_frame(rdram, MESSAGE_FRAMES) != MESSAGE_TOTAL_FRAMES) return;
    leave_menu(rdram);
    MEM_B(0, MESSAGE_FRAMES) = 0;
}

static void run_open_menu(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr pak, uint8_t pad) {
    if (MEM_HU(0, PAK_IS_LISTED) != 0) {
        if (run_note_menu(rdram, ctx, holder, pak, pad)) leave_menu(rdram);
        return;
    }
    const uint16_t error = MEM_HU(PAK_ERROR_CODE, pak);
    if (error != PAK_DAMAGED) {
        show_pak_error(rdram, ctx, holder, (uint8_t)error);
    } else if (aero_japan) {
        run_repair_japan(rdram, ctx, holder, pak, pad);
    } else {
        run_repair_usa(rdram, ctx, holder, pak, pad);
    }
}

void aero_run_pak_menu(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    const gpr pak = ctx->r5;
    const uint8_t pad = (uint8_t)ctx->r6;
    const uint8_t open = MEM_BU(0, MENU_IS_OPEN);
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    if (open == 0) {
        const uint16_t listed = open_start_pak(rdram, ctx, pak, pad);
        MEM_H(0, PAK_IS_LISTED) = (int16_t)listed;
        if (listed == 0 && MEM_HU(PAK_ERROR_CODE, pak) == PAK_MISSING) MEM_W(0, SCENE_REQUESTED) = 0;
        else MEM_B(0, MENU_IS_OPEN) = 1;
    } else if (open == 1) {
        run_open_menu(rdram, ctx, holder, pak, pad);
    }
    ctx->r29 = caller_stack;
}
