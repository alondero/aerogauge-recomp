#ifndef AERO_GHOST_SELECT_H
#define AERO_GHOST_SELECT_H

#include "aero_menu_picture.h"

#define GHOST_CHOICE         AERO_GUEST(0x8008ED00u, 0x8008CC60u)
#define COURSE_NAME_PICTURES AERO_GUEST(0x8008ED08u, 0x8008CC68u)
#define GHOST_ENTRIES        AERO_GUEST(0x8008ED20u, 0x8008CC80u)
#define GHOST_WHITE_COLOR    AERO_GUEST(0x8008ED60u, 0x8008CCC0u)
#define COURSE_NAME_SPRITE   AERO_GUEST(0x8019E2E8u, 0x8019B2E8u)
#define COURSE_SPRITE        AERO_GUEST(0x8019E300u, 0x8019B300u)
#define CRAFT_SPRITE         AERO_GUEST(0x8019E318u, 0x8019B318u)
#define GHOST_CONFIRMING     AERO_GUEST(0x8019E32Du, 0x8019B32Du)
#define STAFF_GHOST_FOUND    AERO_GUEST(0x8019E32Eu, 0x8019B32Eu)
#define SAVED_GHOST_FOUND    AERO_GUEST(0x8019E32Fu, 0x8019B32Fu)
#define PAK_GHOST_COUNT      AERO_GUEST(0x8019E330u, 0x8019B330u)
#define PAK_CHOICE           AERO_GUEST(0x8019E331u, 0x8019B331u)
#define PAK_LIST_OPEN        AERO_GUEST(0x8019E332u, 0x8019B332u)
#define PAK_SLOT             AERO_GUEST(0x8019E333u, 0x8019B333u)
#define PAK_GHOST_HEADER     AERO_GUEST(0x8019FFF0u, 0x8019CFF0u)

enum {
    NO_GHOST = 0,
    STAFF_GHOST = 1,
    SAVED_GHOST = 2,
    FIRST_PAK_GHOST = 3,
    SECOND_PAK_GHOST = 4,
    USE_GHOST = 5,
    PAK_GHOST = 6,

    PAK_SLOTS = 2,
    PAK_SLOT_CRAFT = 0x30,
    PAK_SLOT_PAINT = 0x32,
    PAK_SLOT_COURSE = 0x34,
    PAK_SLOT_TIME = 0x38,
    PAK_SLOT_PRESENT = 0x40,
    PAK_SLOT_GROUP = 0x42,

    GHOST_ENTRY_SIZE = 12,
    ENTRY_COURSE = 0,
    ENTRY_CRAFT = 1,
    ENTRY_PAINT = 2,
    ENTRY_TIME = 4,
    ENTRY_GROUP = 8,
};

static inline gpr aero_ghost_entry(uint8_t ghost) {
    return ADD32(GHOST_ENTRIES, (ghost - 1) * GHOST_ENTRY_SIZE);
}

static inline int aero_is_ghost_source(uint8_t choice) {
    return choice == STAFF_GHOST || choice == SAVED_GHOST || choice == PAK_GHOST;
}

void aero_draw_ghost_title(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_options(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_option_arrow(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_sources_frame(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_button_help(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_sources(uint8_t* rdram, recomp_context* ctx);
void aero_draw_missing_ghosts(uint8_t* rdram, recomp_context* ctx);
void aero_shade_unselected_ghosts(uint8_t* rdram, recomp_context* ctx);
void aero_draw_pak_ghost_list(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_confirmation(uint8_t* rdram, recomp_context* ctx);
void aero_draw_tinted_picture(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_details(uint8_t* rdram, recomp_context* ctx);
void aero_draw_ghost_craft(uint8_t* rdram, recomp_context* ctx);

#endif
