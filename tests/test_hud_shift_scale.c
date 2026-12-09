
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "../src/aero_hud_widescreen.h"

static int approx(float a, float b) { return fabsf(a - b) < 1e-4f; }

#define SRC (4.0f / 3.0f)

static float end_to_end(float display, float ext_percentage) {
    return aero_ws_hud_shift_scale_for_aspect(
        aero_ws_hud_effective_rect_aspect(display, SRC, ext_percentage));
}

int main(void) {
    assert(approx(aero_ws_hud_shift_scale_for_aspect(SRC), 0.0f));
    assert(approx(aero_ws_hud_shift_scale_for_aspect(16.0f / 9.0f), 1.0f));
    assert(approx(aero_ws_hud_shift_scale_for_aspect(21.0f / 9.0f), 2.25f));
    assert(aero_ws_hud_shift_scale_for_aspect(1.0f) == 0.0f);

    assert(approx(aero_ws_hud_clamp_ext_percentage(16.0f / 9.0f, SRC, 16.0f / 9.0f), 1.0f));
    assert(approx(aero_ws_hud_clamp_ext_percentage(21.0f / 9.0f, SRC, 16.0f / 9.0f), 4.0f / 9.0f));
    assert(aero_ws_hud_clamp_ext_percentage(SRC, SRC, 16.0f / 9.0f) == 0.0f);

    assert(approx(end_to_end(21.0f / 9.0f, 4.0f / 9.0f), 1.0f));
    assert(approx(end_to_end(21.0f / 9.0f, 1.0f), 2.25f));
    assert(approx(end_to_end(21.0f / 9.0f, 0.0f), 0.0f));
    assert(approx(end_to_end(16.0f / 9.0f, 1.0f), 1.0f));

#define QP(px) ((px) * 4)
    assert(aero_ws_classify_rect_qp(QP(247), QP(300), QP(172)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(171), QP(227), QP(31)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(293), QP(301), QP(33)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(247), QP(267), QP(191)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(187), QP(207), QP(191)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(291), QP(297), QP(110)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(274), QP(300), QP(157)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(170), QP(190), QP(16)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(22), QP(51), QP(197)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(20), QP(64), QP(194)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(55), QP(107), QP(20)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(53), QP(109), QP(18)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(57), QP(109), QP(22)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(55), QP(107), QP(200)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(55), QP(107), QP(17)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(55), QP(107), QP(23)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(117), QP(229), QP(216)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(71), QP(247), QP(207)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(117), QP(117), QP(216)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(117), QP(140), QP(216)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(107), QP(169), QP(23)) == AERO_WS_PIN_RIGHT);
    assert(aero_ws_classify_rect_qp(QP(107), QP(169), QP(120)) == AERO_WS_PIN_NONE);
    assert(aero_ws_classify_rect_qp(QP(20), QP(100), QP(70)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(80), QP(88), QP(100)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(96), QP(104), QP(120)) == AERO_WS_PIN_LEFT);
    assert(aero_ws_classify_rect_qp(QP(96), QP(104), QP(200)) == AERO_WS_PIN_NONE);
#undef QP

    assert(!aero_ws_hud_gate(4, 3, 0));
    assert(!aero_ws_hud_gate(5, 6, 0));
    assert(!aero_ws_hud_gate(5, 1, 0));
    assert(!aero_ws_hud_gate(5, 2, 0));
    assert(!aero_ws_hud_gate(5, 2, 1));
    assert(aero_ws_hud_gate(5, 2, 2));
    assert(aero_ws_hud_gate(5, 3, 3));
    assert(aero_ws_hud_gate(5, 3, 0));
    assert(aero_ws_hud_gate(5, 7, 0));
    assert(!aero_ws_hud_gate(5, 5, 0));

    printf("all HUD shift-scale assertions passed\n");
    return 0;
}
