#ifndef AERO_COURSE_RECORDS_H
#define AERO_COURSE_RECORDS_H

#include "aero_course_record_layout.h"
#include "aero_menu_drawing.h"

enum {
    FOCUS_COURSE = 0,
    FOCUS_KIND = 1,
    FOCUS_EXIT = 2,

    SLIDE_FRAMES = 20,
    SLIDE_NONE = 0,
    SLIDE_COURSE_RIGHT = 1,
    SLIDE_COURSE_LEFT = -1,
    SLIDE_KIND_RIGHT = 2,
    SLIDE_KIND_LEFT = -2,
};

int aero_neighbor_course(uint8_t* rdram, int course, int step);

static inline gpr aero_course_record(int course, int kind, int place) {
    return ADD32(COURSE_RECORDS, course * COURSE_RECORD_SIZE + (kind == KIND_LAP ? LAP_RECORDS : RACE_RECORDS) +
                                        place * RECORD_TIME_SIZE);
}

static inline int aero_is_course_slide(int slide) {
    return slide == SLIDE_COURSE_LEFT || slide == SLIDE_COURSE_RIGHT;
}

static inline int aero_is_kind_slide(int slide) {
    return slide == SLIDE_KIND_LEFT || slide == SLIDE_KIND_RIGHT;
}

static inline int aero_is_slide_moving(uint8_t* rdram) {
    return GLOBAL_BU(RECORDS_SLIDE_TICK) < SLIDE_FRAMES;
}

void aero_draw_record_place_column(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_heading_bar(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_connectors(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_selectors(uint8_t* rdram, recomp_context* ctx);
void aero_shade_record_choices(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_kind(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_course_name(uint8_t* rdram, recomp_context* ctx);
void aero_draw_sliding_name(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_times_bar(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_ring(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_craft_plates(uint8_t* rdram, recomp_context* ctx);
void aero_draw_record_crafts(uint8_t* rdram, recomp_context* ctx);
void aero_draw_course_record_times(uint8_t* rdram, recomp_context* ctx);

#endif
