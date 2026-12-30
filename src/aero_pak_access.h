#ifndef AERO_PAK_ACCESS_H
#define AERO_PAK_ACCESS_H

#include "aero_pak_layout.h"
#include "aero_scheduler.h"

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
    PAK_NOTE_ERROR_SIZE = 4,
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
