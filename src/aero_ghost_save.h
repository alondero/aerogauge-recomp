#ifndef AERO_GHOST_SAVE_H
#define AERO_GHOST_SAVE_H

#include "aero_menu_drawing.h"

#define AFTER_TRIAL_PAGE     AERO_GUEST(0x8008F1C0u, 0x8008D120u)
#define SAVE_CHOICE          AERO_GUEST(0x8019E990u, 0x8019B990u)
#define SAVE_SLOT            AERO_GUEST(0x8019E991u, 0x8019B991u)
#define SLOT_CRAFT           AERO_GUEST(0x8019E992u, 0x8019B992u)
#define SLOT_PAINT           AERO_GUEST(0x8019E993u, 0x8019B993u)
#define SLOT_TIME            AERO_GUEST(0x8019E998u, 0x8019B998u)
#define SLOT_COURSE_NAME     AERO_GUEST(0x8019E9B0u, 0x8019B9B0u)
#define SLOT_COURSE_SPRITE   AERO_GUEST(0x8019E9C8u, 0x8019B9C8u)
#define SLOT_CRAFT_SPRITE    AERO_GUEST(0x8019E9E0u, 0x8019B9E0u)
#define SLOT_PANEL_COLOR     AERO_GUEST(0x8008ED60u, 0x8008CCC0u)

typedef enum { PAGE_GHOST_SAVE = 0, PAGE_TRIAL_MENU = 1 } AeroAfterTrialPage;

enum {
    CHOICE_SKIP = 0,
    CHOICE_SAVE = 1,
    CHOICE_FIRST_SLOT = 2,
    CHOICE_SECOND_SLOT = 3,
};

static inline int aero_is_slot_choice(uint8_t choice) {
    return choice == CHOICE_FIRST_SLOT || choice == CHOICE_SECOND_SLOT;
}

void aero_run_trial_menu(uint8_t* rdram, recomp_context* ctx);
void aero_draw_save_choices(uint8_t* rdram, recomp_context* ctx);
void aero_shade_save_choice(uint8_t* rdram, recomp_context* ctx);
void aero_draw_save_slots(uint8_t* rdram, recomp_context* ctx);
void aero_draw_slot_panel(uint8_t* rdram, recomp_context* ctx);
void aero_draw_slot_details(uint8_t* rdram, recomp_context* ctx);
void aero_draw_empty_slot(uint8_t* rdram, recomp_context* ctx);
void aero_draw_slot_craft(uint8_t* rdram, recomp_context* ctx);

#endif
