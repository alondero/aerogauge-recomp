#ifndef AERO_COURSE_RECORDS_H
#define AERO_COURSE_RECORDS_H

#include "aero_menu_drawing.h"

#define COURSE_BEST_TIMES       AERO_GUEST(0x8008B4B0u, 0x8008B060u)
#define RECORDS_SLIDE_TICK      AERO_GUEST(0x8008F13Cu, 0x8008D09Cu)
#define RECORDS_BLINK_COLOR     AERO_GUEST(0x8008F140u, 0x8008D0A0u)
#define RECORDS_FOCUS           AERO_GUEST(0x8019E95Cu, 0x8019B95Cu)
#define RECORDS_STICK_X         AERO_GUEST(0x8019E960u, 0x8019B960u)
#define RECORDS_STICK_Y         AERO_GUEST(0x8019E964u, 0x8019B964u)
#define ENTERING_TIMES_COLUMN   AERO_GUEST(0x8019E968u, 0x8019B968u)
#define LEAVING_TIMES_COLUMN    AERO_GUEST(0x8019E96Cu, 0x8019B96Cu)
#define ENTERING_NAME_X         AERO_GUEST(0x8019E970u, 0x8019B970u)
#define LEAVING_NAME_X          AERO_GUEST(0x8019E972u, 0x8019B972u)
#define ENTERING_KIND_X         AERO_GUEST(0x8019E974u, 0x8019B974u)
#define LEAVING_KIND_X          AERO_GUEST(0x8019E976u, 0x8019B976u)
#define RECORDS_ACROSS          AERO_GUEST(0x8019E978u, 0x8019B978u)
#define RECORDS_ALONG           AERO_GUEST(0x8019E979u, 0x8019B979u)
#define RECORDS_SLIDE           AERO_GUEST(0x8019E97Au, 0x8019B97Au)
#define RECORDS_COURSE          AERO_GUEST(0x8019E97Bu, 0x8019B97Bu)
#define RECORDS_KIND            AERO_GUEST(0x8019E97Cu, 0x8019B97Cu)

enum {
    COURSE_CANYON_RUSH = 0,
    COURSE_BIKINI_ISLAND = 1,
    COURSE_CHINATOWN = 2,
    COURSE_NEO_ARENA = 3,
    COURSE_CHINATOWN_JAM = 4,
    COURSE_NEO_SPEED_WAY = 5,
    COURSE_COUNT = 6,

    RECORD_PLACES = 5,
    COURSE_RECORD_SIZE = 0x60,
    RECORD_KIND_SIZE = 0x30,
    RECORD_CRAFT = 0x14,
    RECORD_NAME = 0x19,

    KIND_LAP = 0,
    KIND_TIME = 1,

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
    return ADD32(COURSE_BEST_TIMES, course * COURSE_RECORD_SIZE + (kind == KIND_LAP ? 0 : RECORD_KIND_SIZE) +
                                        place * 4);
}

static inline int aero_is_course_slide(int slide) {
    return slide == SLIDE_COURSE_LEFT || slide == SLIDE_COURSE_RIGHT;
}

static inline int aero_is_kind_slide(int slide) {
    return slide == SLIDE_KIND_LEFT || slide == SLIDE_KIND_RIGHT;
}

static inline int aero_is_slide_moving(uint8_t* rdram) {
    return MEM_BU(0, RECORDS_SLIDE_TICK) < SLIDE_FRAMES;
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
