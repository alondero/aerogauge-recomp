#ifndef AERO_GFX_COMMANDS_H
#define AERO_GFX_COMMANDS_H

#include <stdint.h>

#define GFX_SET_VIEWPORT             0x03800010u
#define GFX_LOAD_PROJECTION_MATRIX   0x01030040u
#define GFX_SET_PERSPECTIVE_SCALE    0xBC00000Eu
#define GFX_SET_RENDER_MODE          0xB900031Du
#define GFX_SET_CYCLE_TYPE           0xBA001402u
#define GFX_SET_TEXTURE_PERSPECTIVE  0xBA001301u
#define GFX_SET_TEXTURE_LOD          0xBA001001u
#define GFX_SET_TEXTURE_FILTER       0xBA000C02u
#define GFX_SET_TEXTURE_CONVERSION   0xBA000903u
#define GFX_SET_TEXTURE_PALETTE_MODE 0xBA000E02u
#define GFX_SET_PRIMITIVE_COLOR      0xFA000000u
#define GFX_SET_ENVIRONMENT_COLOR    0xFB000000u
#define GFX_SET_COMBINE              0xFC000000u
#define GFX_SET_TEXTURE_IMAGE        0xFD000000u
#define GFX_SET_PALETTE_IMAGE        0xFD100000u
#define GFX_SET_PALETTE_TILE         0xF5000100u
#define GFX_SET_TILE                 0xF5000000u
#define GFX_SET_TILE_SIZE            0xF2000000u
#define GFX_LOAD_TILE                0xF4000000u
#define GFX_LOAD_PALETTE             0xF0000000u
#define GFX_SET_SCISSOR              0xED000000u
#define GFX_TEXTURE_RECTANGLE        0xE4000000u
#define GFX_TEXTURE_ORIGIN           0xB4000000u
#define GFX_TEXTURE_STEP             0xB3000000u
#define GFX_LOAD_SYNC                0xE6000000u
#define GFX_PIPE_SYNC                0xE7000000u
#define GFX_TILE_SYNC                0xE8000000u
#define CYCLE_TYPE_ONE               0u
#define TEXTURE_PERSPECTIVE_ON       0x00080000u
#define TEXTURE_FILTER_BILINEAR      0x00002000u
#define TEXTURE_CONVERSION_FILTER    0x00000C00u
#define PALETTE_MODE_RGBA16          0x00008000u
#define RENDER_SOLID                 0x0F0A4000u
#define RENDER_BLENDED               0x00504240u
#define STEP_ONE_TEXEL               0x04000400u
#define STEP_MIRRORED                0xFC000400u
#define GFX_MATRIX                   (0x01000000u | 0x40u)
#define GFX_LOAD_MATRIX              0x01020040u
#define MATRIX_FLAGS(flags)          ((flags) << 16)
#define MATRIX_FLAG_LOAD             2u
#define MATRIX_FLAG_PUSH             4u
#define GFX_SET_FIRST_LIGHT          0x03860010u
#define GFX_SET_SECOND_LIGHT         0x03880010u
#define GFX_SET_AMBIENT_LIGHT        0x038A0010u
#define GFX_CALL_LIST                0x06000000u
#define GFX_CLEAR_GEOMETRY_MODE      0xB6000000u
#define GFX_SET_GEOMETRY_MODE        0xB7000000u
#define GFX_END_LIST                 0xB8000000u
#define GFX_SET_ALPHA_COMPARE        0xB9000002u
#define GFX_SET_ALPHA_DITHER         0xBA000402u
#define GFX_SET_PIPELINE_MODE        0xBA001701u
#define GFX_SET_TEXTURE_SCALE        0xBB000001u
#define GFX_SET_LIGHT_COUNT          0xBC000002u
#define GFX_SET_SEGMENT              0xBC000006u
#define GFX_SET_FOG_RANGE            0xBC000008u
#define GFX_SET_CLIP_LEFT            0xBC000404u
#define GFX_SET_CLIP_TOP             0xBC000C04u
#define GFX_SET_CLIP_RIGHT           0xBC001404u
#define GFX_SET_CLIP_BOTTOM          0xBC001C04u
#define GFX_POP_MATRIX               0xBD000000u
#define GFX_FULL_SYNC                0xE9000000u
#define GFX_FILL_RECTANGLE           0xF6000000u
#define GFX_SET_FILL_COLOR           0xF7000000u
#define GFX_SET_FOG_COLOR            0xF8000000u
#define GFX_SET_BLEND_COLOR          0xF9000000u
#define GFX_SET_DEPTH_IMAGE          0xFE000000u
#define GFX_SET_COLOR_IMAGE          0xFF000000u
#define GEOMETRY_DEPTH_TEST          0x00000001u
#define GEOMETRY_SHADE               0x00000004u
#define GEOMETRY_SMOOTH              0x00000200u
#define GEOMETRY_CULL_FRONT          0x00001000u
#define GEOMETRY_CULL_BACK           0x00002000u
#define GEOMETRY_FOG                 0x00010000u
#define GEOMETRY_LIGHTING            0x00020000u
#define GEOMETRY_ALL_FLAGS           0x001F3205u
#define CYCLE_TYPE_TWO               0x00100000u
#define CYCLE_TYPE_FILL              0x00300000u
#define ALPHA_DITHER_NOISE           0x00000020u
#define ALPHA_DITHER_OFF             0x00000030u
#define ALPHA_COMPARE_OFF            0u
#define ALPHA_COMPARE_THRESHOLD      1u
#define ALPHA_COMPARE_NOISE          3u
#define TEXTURE_CLAMP_BOTH           0x00080200u
#define TEXTURE_SCALE_ONE_SIXTEENTH  0x08000800u
#define PALETTE_MODE_OFF             0u
#define PALETTE_MODE_IA16            0x0000C000u
#define TWO_DIRECTIONAL_LIGHTS       (1u << 31 | (2u + 1u) * 32u)
#define COMBINE_WITHOUT_MULTIPLY     0x00FFFFFFu
#define COMBINE_PRIMITIVE_COLOR      0xFFFDF6FBu
#define COMBINE_TEXTURE_COLOR        0xFFFCF67Bu
#define WHITE_WITHOUT_ALPHA          0xFFFFFF00u
#define IMAGE_RGBA16                 0x00100000u
#define PALETTE_TILE                 0x07000000u
#define PALETTE_LOAD_ADDRESS         0x00000100u
#define IMAGE_WIDTH(width)           ((width) - 1u)
#define TILE_INDEX(tile)             ((uint32_t)(tile) << 24)
#define PALETTE_LAST_COLOR(index)    ((uint32_t)(index) << 14)
#define SEGMENT_SLOT(segment)        ((uint32_t)(segment) << 10)
#define RENDER_CLOUD                 0x00504340u
#define RENDER_BLENDED_FIRST_CYCLE   0x00404240u
#define RENDER_DEPTH_BLENDED         0x00504A70u
#define RENDER_DEPTH_OPAQUE          0x00552078u
#define RENDER_DEPTH_CLOUD           0x00504B50u
#define RENDER_FIRST_CYCLE_FOG       0xC8000000u
#define RENDER_FIRST_CYCLE_PASS      0x0C080000u
#define RENDER_NOISE_FIRST           0x0C084203u
#define RENDER_NOISE_SECOND          0x03024203u
#define RENDER_CLOUD_FIRST           0x00404340u
#define RENDER_CLOUD_SECOND          0x00104340u
#define RENDER_DEPTH_CLOUD_FIRST     0x00404B50u
#define RENDER_DEPTH_CLOUD_SECOND    0x00104B50u
#define RENDER_DEPTH_BLENDED_FIRST   0x00404A70u
#define RENDER_DEPTH_BLENDED_SECOND  0x00104A70u
#define GFX_TEXELS_PALETTE4          0x00400000u
#define GFX_TEXELS_PALETTE8          0x00480000u
#define GFX_LOADING_TILE             0x07000000u
#define TEXTURE_PERSPECTIVE_OFF      0u
#define TEXTURE_LOD_OFF              0u
#define GFX_SET_COLOR_DITHER         0xBA000602u
#define COLOR_DITHER_BAYER           0x00000040u
#define COLOR_DITHER_OFF             0x000000C0u
#define COMBINE_TEXTURE_BY_PRIMITIVE_COLORS (GFX_SET_COMBINE | 0x00119623u)
#define COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS 0xFF2FFFFFu
#define TEXTURE_ACROSS(texels)       ((uint32_t)(texels) << 21)
#define TEXTURE_DOWN(texels)         ((uint32_t)(texels) << 5)

#define GFX_SET_LOOK_AT_X            0x03840010u
#define GFX_SET_LOOK_AT_Y            0x03820010u
#define GFX_LOAD_VERTICES(count)     (0x04000000u | (uint32_t)(count) << 10 | ((uint32_t)(count) * 0x10u - 1u))
#define GFX_TWO_TRIANGLES            0xB1000000u
#define GFX_TRIANGLE                 0xBF000000u
#define GFX_TEXTURE_TILE_ON(tile)    (0xBB000001u | (uint32_t)(tile) << 8)
#define GFX_TEXTURE_OFF              0xBB000000u
#define TRIANGLE_CORNERS_WORD(a, b, c) ((uint32_t)(a) << 17 | (uint32_t)(b) << 9 | (uint32_t)(c) << 1)
#define TEXTURE_SCALE_FULL           0xFFFFFFFFu
#define GEOMETRY_TEXTURE_COORDINATES_FROM_NORMALS 0x00040000u
#define IMAGE_GREY_ALPHA_16          0x00700000u
#define TILE_LINE(words)             ((uint32_t)(words) << 9)
#define TILE_MEMORY(words)           ((uint32_t)(words))
#define LOAD_TILE_INDEX              0x07000000u
#define RENDER_DEPTH_TRANSLUCENT     0x00504A50u
#define RENDER_DEPTH_TRANSLUCENT_DECAL 0x00504E50u

static inline uint32_t aero_rgba(uint32_t red, uint32_t green, uint32_t blue, uint32_t alpha) {
    return red << 24 | green << 16 | blue << 8 | alpha;
}

#endif
