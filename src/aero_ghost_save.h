#ifndef AERO_GHOST_SAVE_H
#define AERO_GHOST_SAVE_H

#include "aero_ghost_layout.h"
#include "aero_menu_picture.h"
#include "aero_pak_layout.h"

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
