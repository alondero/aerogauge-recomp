#ifndef AERO_DRAW_DISTANCE_H
#define AERO_DRAW_DISTANCE_H

#include <math.h>
#include <stdint.h>

static inline void aero_gu_perspective_f(float mf[4][4], uint16_t* persp_norm,
                                         float fovy_deg, float aspect,
                                         float near_plane, float far_plane,
                                         float scale, float far_scale) {
    int i, j;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            mf[i][j] = (i == j) ? 1.0f : 0.0f;
        }
    }

    int infinite = (far_scale == 0.0f);
    float far_ext = far_plane;
    if (!infinite && far_scale > 1.0f && far_plane > near_plane && near_plane > 0.0f) {
        far_ext = far_plane * far_scale;
    }

    float half = (float)((double)fovy_deg * (3.1415926 / 180.0)) / 2.0f;
    float cot = cosf(half) / sinf(half);

    mf[0][0] = cot / aspect;
    mf[1][1] = cot;
    if (infinite) {
        mf[2][2] = -1.0f;
        mf[3][2] = -2.0f * near_plane;
    } else {
        mf[2][2] = (near_plane + far_ext) / (near_plane - far_ext);
        mf[3][2] = 2.0f * near_plane * far_ext / (near_plane - far_ext);
    }
    mf[2][3] = -1.0f;
    mf[3][3] = 0.0f;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            mf[i][j] *= scale;
        }
    }

    if (persp_norm != 0) {
        if ((double)near_plane + (double)far_plane <= 2.0) {
            *persp_norm = (uint16_t)0xFFFF;
        } else {
            uint16_t pn = (uint16_t)((2.0 * 65536.0) / ((double)near_plane + (double)far_plane));
            *persp_norm = (pn == 0) ? (uint16_t)0x0001 : pn;
        }
    }
}

#endif