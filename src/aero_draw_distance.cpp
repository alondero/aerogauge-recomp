#include "aero_draw_distance.h"

#include <cstring>

#include "aero_atmosphere.h"
#include "aero_config.h"
#include "aero_guest.h"

namespace {

float bits_to_float(uint32_t bits) {
    float f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

uint32_t float_to_bits(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, sizeof(bits));
    return bits;
}

}

extern "C" void guPerspectiveF(uint8_t* rdram, recomp_context* ctx) {
    gpr mf_addr = ctx->r4;
    gpr persp_norm_addr = ctx->r5;
    float fovy_deg = bits_to_float((uint32_t)ctx->r6);
    float aspect = bits_to_float((uint32_t)ctx->r7);
    float near_plane = bits_to_float((uint32_t)MEM_W(STACK_ARGUMENT(4), ctx->r29));
    float far_plane = bits_to_float((uint32_t)MEM_W(STACK_ARGUMENT(5), ctx->r29));
    float scale = bits_to_float((uint32_t)MEM_W(STACK_ARGUMENT(6), ctx->r29));

    float mf[4][4];
    uint16_t persp_norm = 0;
    const float far_scale = aero::config::draw_distance_scale();
    aero_haze_set_draw_distance(far_scale);
    aero_gu_perspective_f(mf, &persp_norm, fovy_deg, aspect, near_plane, far_plane,
                          scale, far_scale);

    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            ELEMENT_W(mf_addr, i * 4 + j) = (int32_t)float_to_bits(mf[i][j]);
        }
    }
    if (persp_norm_addr != 0) {
        POINTEE_HU(persp_norm_addr) = persp_norm;
    }
}
