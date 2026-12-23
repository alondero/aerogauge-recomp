#ifndef AERO_PAK_ACCESS_H
#define AERO_PAK_ACCESS_H

#include "aero_scheduler.h"

#define SERIAL_QUEUE       AERO_GUEST(0x8019FB78u, 0x8019CB78u)
#define SAVE_PAK_READY     AERO_GUEST(0x8019F000u, 0x8019C000u)
#define SAVE_PAK           AERO_GUEST(0x8019F008u, 0x8019C008u)

#define OPEN_PAK           AERO_ADDR(0x8006B440u, 0x8006C310u)
#define FIND_PAK_NOTE      AERO_ADDR(0x8006CDE0u, 0x8006F060u)
#define COUNT_PAK_NOTES    AERO_ADDR(0x8006CFA0u, 0x8006DF70u)
#define COUNT_FREE_BYTES   AERO_ADDR(0x8006D0F0u, 0x8006E0A0u)
#define DESCRIBE_PAK_NOTE  AERO_ADDR(0x8006D2D0u, 0x8006E250u)
#define REPAIR_PAK_ID      AERO_ADDR(0x8006D5C0u, 0x8006BF90u)
#define DELETE_PAK_NOTE    AERO_ADDR(0x8006D820u, 0x8006E500u)
#define TRANSFER_PAK_NOTE  AERO_ADDR(0x8006EC1Cu, 0x8006F2E0u)
#define CREATE_PAK_NOTE    AERO_ADDR(0x8006F040u, 0x8006F650u)
#define PAD_PRESSED        AERO_ADDR(0x80009460u, 0x800099E0u)

enum {
    PAK_NOTE_COUNT = 16,
    PAK_NOTES = 0x68,
    PAK_BLANK_NOTE = 0x268,
    PAK_NOTE_ERRORS = 0x288,
    PAK_ERROR_CODE = 0x2C8,
    PAK_NOTE_CAPACITY = 0x2CC,
    PAK_NOTES_USED = 0x2D0,
    PAK_FREE_BYTES = 0x2D4,
    PAK_NOTE_NUMBER = 0x2D8,

    NOTE_SIZE = 0x20,
    NOTE_BYTES = 0x00,
    NOTE_GAME_CODE = 0x04,
    NOTE_COMPANY_CODE = 0x08,
    NOTE_SUFFIX = 0x0A,
    NOTE_NAME = 0x0E,
    NOTE_SUFFIX_LENGTH = 4,
    NOTE_NAME_LENGTH = 16,

    PAK_OK = 0,
    PAK_MISSING = 1,
    PAK_CHANGED = 2,
    PAK_NOT_RESPONDING = 4,
    PAK_NOTE_NOT_FOUND = 5,
    PAK_DATA_FULL = 7,
    PAK_DIRECTORY_FULL = 8,
    PAK_NOTE_EXISTS = 9,
    PAK_DAMAGED = 10,
    PAK_WRONG_DEVICE = 11,
};

recomp_func_t aero_begin_pak_access;
recomp_func_t aero_end_pak_access;

void aero_list_notes(uint8_t* rdram, recomp_context* ctx, gpr pak);
void aero_open_pak_and_list(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr pak, int channel);
int32_t aero_open_pak_channel(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr pak, int channel, gpr message);

static inline gpr aero_pak_note(gpr pak, int32_t index) {
    return ADD32(pak, PAK_NOTES + (uint32_t)index * NOTE_SIZE);
}

static inline void aero_begin_menu_pak_access(uint8_t* rdram, recomp_context* ctx) {
    aero_suspend_frames(rdram, ctx);
    aero_begin_pak_access(rdram, ctx);
}

static inline void aero_end_menu_pak_access(uint8_t* rdram, recomp_context* ctx) {
    aero_end_pak_access(rdram, ctx);
    aero_resume_frames(rdram, ctx);
}

#endif
