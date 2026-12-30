#ifndef AERO_HUD_WIDESCREEN_H
#define AERO_HUD_WIDESCREEN_H

#include "aero_race_layout.h"

static inline float aero_ws_hud_shift_scale_for_aspect(float aspect) {
    float travel = aspect - (4.0f / 3.0f);
    return travel > 0.0f ? travel * 2.25f : 0.0f;
}

static inline float aero_ws_hud_clamp_ext_percentage(float display, float source,
                                                      float ext_target) {
    float reduced_ext = ext_target - source;
    float reduced_display = display - source;
    if (reduced_ext <= 0.0f || reduced_display <= 0.0f) {
        return 0.0f;
    }
    float p = reduced_ext / reduced_display;
    return p < 1.0f ? p : 1.0f;
}

static inline float aero_ws_hud_effective_rect_aspect(float display, float source,
                                                       float ext_percentage) {
    return source + (display - source) * ext_percentage;
}

enum aero_ws_pin {
    AERO_WS_PIN_NONE = 0,
    AERO_WS_PIN_LEFT = 1,
    AERO_WS_PIN_RIGHT = 2,
};

#define AERO_WS_LEFT_MAX_QP    (100 * 4)
#define AERO_WS_RIGHT_MIN_QP   (168 * 4)

#define AERO_WS_MAP_MIN_ULX_QP (16 * 4)
#define AERO_WS_MAP_MAX_LRX_QP (108 * 4)
#define AERO_WS_MAP_MIN_ULY_QP (66 * 4)
#define AERO_WS_MAP_MAX_ULY_QP (176 * 4)

#define AERO_WS_POSITION_LABEL_MIN_ULX_QP (53 * 4)
#define AERO_WS_POSITION_LABEL_MAX_LRX_QP (109 * 4)
#define AERO_WS_POSITION_LABEL_MIN_ULY_QP (18 * 4)
#define AERO_WS_POSITION_LABEL_MAX_ULY_QP (22 * 4)

#define AERO_WS_TIME_LABEL_MIN_ULX_QP (104 * 4)
#define AERO_WS_TIME_LABEL_MAX_LRX_QP (172 * 4)
#define AERO_WS_TIME_LABEL_MAX_ULY_QP (26 * 4)

static inline int aero_ws_hud_gate(unsigned scene, unsigned phase, unsigned countdown_step) {
    if (scene != SCENE_RACE) {
        return 0;
    }
    if (phase == PHASE_RACING || phase == PHASE_LEAVE) {
        return 1;
    }
    return phase == PHASE_COUNTDOWN && countdown_step >= COUNTDOWN_SET;
}

static inline int aero_ws_classify_rect_qp(int ulx_qp, int lrx_qp, int uly_qp) {
    if (lrx_qp <= AERO_WS_LEFT_MAX_QP) {
        return AERO_WS_PIN_LEFT;
    }
    if (ulx_qp >= AERO_WS_POSITION_LABEL_MIN_ULX_QP && lrx_qp <= AERO_WS_POSITION_LABEL_MAX_LRX_QP &&
        uly_qp >= AERO_WS_POSITION_LABEL_MIN_ULY_QP && uly_qp <= AERO_WS_POSITION_LABEL_MAX_ULY_QP) {
        return AERO_WS_PIN_LEFT;
    }
    if (ulx_qp >= AERO_WS_MAP_MIN_ULX_QP && lrx_qp <= AERO_WS_MAP_MAX_LRX_QP &&
        uly_qp >= AERO_WS_MAP_MIN_ULY_QP && uly_qp <= AERO_WS_MAP_MAX_ULY_QP) {
        return AERO_WS_PIN_LEFT;
    }
    if (ulx_qp >= AERO_WS_RIGHT_MIN_QP) {
        return AERO_WS_PIN_RIGHT;
    }
    if (ulx_qp >= AERO_WS_TIME_LABEL_MIN_ULX_QP && lrx_qp <= AERO_WS_TIME_LABEL_MAX_LRX_QP &&
        uly_qp <= AERO_WS_TIME_LABEL_MAX_ULY_QP) {
        return AERO_WS_PIN_RIGHT;
    }
    return AERO_WS_PIN_NONE;
}

#endif
