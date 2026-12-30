#ifndef AERO_GHOST_SELECT_H
#define AERO_GHOST_SELECT_H

#include "aero_ghost_layout.h"
#include "aero_menu_picture.h"
#include "aero_pak_layout.h"

enum {
    NO_GHOST = 0,
    STAFF_GHOST = 1,
    SAVED_GHOST = 2,
    FIRST_PAK_GHOST = 3,
    SECOND_PAK_GHOST = 4,
    USE_GHOST = 5,
    PAK_GHOST = 6,

    PAK_SLOTS = 2,

    GHOST_ENTRY_SIZE = 12,
    ENTRY_COURSE = 0,
    ENTRY_CRAFT = 1,
    ENTRY_PAINT = 2,
    ENTRY_TIME = 4,
    ENTRY_GROUP = 8,
};

static inline gpr aero_ghost_entry(uint8_t ghost) {
    return ADD32(GHOST_ENTRIES, (ghost - STAFF_GHOST) * GHOST_ENTRY_SIZE);
}

static inline int aero_is_ghost_source(uint8_t choice) {
    return choice == STAFF_GHOST || choice == SAVED_GHOST || choice == PAK_GHOST;
}

void aero_draw_ghost_title(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_options(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_option_arrow(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_sources_frame(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_footer_note(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_sources(uint8_t* rdram, recomp_context* ctx);
void aero_draw_missing_ghosts(uint8_t* rdram, recomp_context* ctx);
void aero_shade_unselected_ghosts(uint8_t* rdram, recomp_context* ctx);
void aero_draw_pak_ghost_list(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_confirmation(uint8_t* rdram, recomp_context* ctx);
void aero_draw_tinted_picture(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_details(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_craft(uint8_t* rdram, recomp_context* ctx);

#endif
