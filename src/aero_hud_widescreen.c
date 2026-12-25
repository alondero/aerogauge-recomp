
#include "recomp.h"
#include "aero_region.h"
#include "rt64_extended_gbi.h"
#include "aero_hud_widescreen.h"
#include "aero_port_seams.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aero_log.h"

#define SCREEN_WIDTH_QP (320 * 4)

#define AERO_HUD_CURSOR_HOLDER AERO_ADDR(0x8016C508u, 0x80169508u)
#define AERO_SCENE_CUR         AERO_ADDR(0x8013FF80u, 0x8013D000u)
#define AERO_SCENE_RACE        5u
#define AERO_SCENE_PHASE       AERO_ADDR(0x8013FF88u, 0x8013D008u)
#define AERO_RACE_CDOWN_STEP   AERO_ADDR(0x8013FF38u, 0x8013CFB8u)

static void emit_at(uint8_t* rdram, gpr* cur, uint32_t w0, uint32_t w1) {
    MEM_W(0, *cur) = (int32_t)w0;
    MEM_W(4, *cur) = (int32_t)w1;
    *cur += 8;
}

static void emit_rect_align_at(uint8_t* rdram, gpr* cur, uint32_t origin, int32_t xoff) {
    emit_at(rdram, cur,
            PARAM(RT64_HOOK_OPCODE, 8, 24) | PARAM(RT64_HOOK_MAGIC_NUMBER, 24, 0),
            PARAM(RT64_HOOK_OP_ENABLE, 4, 28) | PARAM(RT64_EXTENDED_OPCODE, 8, 0));
    emit_at(rdram, cur,
            PARAM(RT64_EXTENDED_OPCODE, 8, 24) | PARAM(G_EX_SETRECTALIGN_V1, 24, 0),
            PARAM(origin, 12, 0) | PARAM(origin, 12, 12));
    emit_at(rdram, cur,
            PARAM(xoff, 16, 16) | PARAM(0, 16, 0),
            PARAM(xoff, 16, 16) | PARAM(0, 16, 0));
}

static void push_wide_scissor_at(uint8_t* rdram, gpr* cur) {
    emit_at(rdram, cur,
            PARAM(RT64_EXTENDED_OPCODE, 8, 24) | PARAM(G_EX_PUSHSCISSOR_V1, 24, 0),
            0);
    emit_at(rdram, cur,
            PARAM(RT64_EXTENDED_OPCODE, 8, 24) | PARAM(G_EX_SETSCISSOR_V1, 24, 0),
            PARAM(0, 2, 0) | PARAM(G_EX_ORIGIN_LEFT, 12, 2) | PARAM(G_EX_ORIGIN_RIGHT, 12, 14));
    emit_at(rdram, cur,
            PARAM(0, 16, 16) | PARAM(0, 16, 0),
            PARAM(0, 16, 16) | PARAM(240 * 4, 16, 0));
}

#define AERO_WS_BRACKET_OPEN_CMDS  6
#define AERO_WS_BRACKET_CLOSE_CMDS 4

static void bracket_open_at(uint8_t* rdram, gpr* cur, int anchor) {
    if (anchor == AERO_WS_PIN_RIGHT) {
        emit_rect_align_at(rdram, cur, G_EX_ORIGIN_RIGHT, -SCREEN_WIDTH_QP);
    } else {
        emit_rect_align_at(rdram, cur, G_EX_ORIGIN_LEFT, 0);
    }
    push_wide_scissor_at(rdram, cur);
}

static void bracket_close_at(uint8_t* rdram, gpr* cur) {
    emit_at(rdram, cur,
            PARAM(RT64_EXTENDED_OPCODE, 8, 24) | PARAM(G_EX_POPSCISSOR_V1, 24, 0),
            0);
    emit_rect_align_at(rdram, cur, G_EX_ORIGIN_NONE, 0);
}


#define AERO_NEEDLE_MESH_ADDR AERO_ADDR(0x800995C0u, 0x80096E30u)

#define AERO_WS_NEEDLE_DX 53.333f

extern uint32_t aero_ws_get_hud_rect_aspect_bits(void);

static float aero_ws_needle_shift_scale(void) {
    uint32_t bits = aero_ws_get_hud_rect_aspect_bits();
    float aspect;
    memcpy(&aspect, &bits, sizeof(aspect));
    return aero_ws_hud_shift_scale_for_aspect(aspect);
}

static int aero_ws_retag_enabled(void) {
    static int s_cached = -1;
    if (s_cached < 0) {
        const char* env = getenv("AERO_WS_RETAG");
        s_cached = (env == NULL || atoi(env) != 0) ? 1 : 0;
    }
    return s_cached;
}

int aero_ws_pin_left_begin(uint8_t* rdram, gpr holder) {
    if (!aero_ws_retag_enabled() || !(aero_ws_needle_shift_scale() > 0.0f)) return 0;
    gpr cursor = MEM_W(0, holder);
    bracket_open_at(rdram, &cursor, AERO_WS_PIN_LEFT);
    MEM_W(0, holder) = (int32_t)cursor;
    return 1;
}

void aero_ws_pin_left_end(uint8_t* rdram, gpr holder, int opened) {
    if (!opened) return;
    gpr cursor = MEM_W(0, holder);
    bracket_close_at(rdram, &cursor);
    MEM_W(0, holder) = (int32_t)cursor;
}

static int aero_ws_pinnable_hud(uint8_t* rdram) {
    return aero_ws_hud_gate((uint32_t)MEM_W(0, (gpr)(int32_t)AERO_SCENE_CUR),
                            (uint32_t)MEM_W(0, (gpr)(int32_t)AERO_SCENE_PHASE),
                            (uint32_t)MEM_W(0, (gpr)(int32_t)AERO_RACE_CDOWN_STEP));
}

static void aero_ws_needle_shift(uint8_t* rdram, gpr start, gpr end, float scale) {
    float dx = AERO_WS_NEEDLE_DX;
    const char* env = getenv("AERO_WS_NEEDLE_DX");
    if (env != NULL) {
        dx = (float)atof(env);
    }
    dx *= scale;

    gpr last_mtx = 0;
    for (gpr p = start; p + 8 <= end; p += 8) {
        uint32_t w0 = (uint32_t)MEM_W(0, p);
        uint32_t w1 = (uint32_t)MEM_W(4, p);
        if ((w0 & 0xFF0000FFu) == 0x01000040u) {
            last_mtx = (gpr)(int32_t)w1;
            continue;
        }
        if ((w0 >> 24) == 0x06u && w1 == AERO_NEEDLE_MESH_ADDR && last_mtx != 0) {
            gpr mtx = last_mtx;
            int32_t ip = (int16_t)MEM_H(24, mtx);
            uint32_t fp = (uint16_t)MEM_HU(24 + 0x20, mtx);
            int32_t fixed = (int32_t)(((uint32_t)ip << 16) | fp);
            fixed += (int32_t)(dx * 65536.0f);
            MEM_H(24, mtx) = (int16_t)(fixed >> 16);
            MEM_HU(24 + 0x20, mtx) = (uint16_t)(fixed & 0xFFFF);
            return;
        }
    }
}


#define AERO_RETAG_MAX_CMDS   4096
#define AERO_RETAG_MAX_GROWTH 2048

static uint32_t s_retag_w0[AERO_RETAG_MAX_CMDS];
static uint32_t s_retag_w1[AERO_RETAG_MAX_CMDS];

#define AERO_WS_MAX_MESSAGES 16
static struct { gpr start, end; } s_messages[AERO_WS_MAX_MESSAGES];
static unsigned s_message_count;
static gpr s_message_start;
static int s_message_open, s_message_overflow;
static gpr s_hud_scan_start;
static int s_hud_scan_open;

void aero_ws_message_begin(uint8_t* rdram, gpr cursor) {
    (void)rdram;
    if (!s_hud_scan_open) return;
    s_message_start = cursor;
    s_message_open = 1;
}

void aero_ws_message_end(uint8_t* rdram, gpr cursor) {
    (void)rdram;
    if (!s_hud_scan_open || !s_message_open) return;
    s_message_open = 0;
    if (cursor <= s_message_start) return;
    if (s_message_count == AERO_WS_MAX_MESSAGES) {
        s_message_overflow = 1;
        return;
    }
    s_messages[s_message_count].start = s_message_start;
    s_messages[s_message_count++].end = cursor;
}

static int aero_ws_is_message(gpr address) {
    for (unsigned i = 0; i < s_message_count; i++) {
        if (address >= s_messages[i].start && address < s_messages[i].end) return 1;
    }
    return 0;
}

static int aero_ws_is_geometry_op(uint32_t op) {
    return op == 0x01u  || op == 0x04u  ||
           op == 0x06u  || op == 0xBFu ;
}

static int aero_ws_retag_step(uint32_t w0, uint32_t w1, int* ext_aligned, gpr address) {
    uint32_t op = w0 >> 24;
    if (op == RT64_EXTENDED_OPCODE && (w0 & 0xFFFFFFu) == G_EX_SETRECTALIGN_V1) {
        *ext_aligned = (w1 & 0xFFFu) != G_EX_ORIGIN_NONE;
    }
    if (op == 0xE4u || op == 0xE5u) {
        return (*ext_aligned || aero_ws_is_message(address)) ? AERO_WS_PIN_NONE
                            : aero_ws_classify_rect_qp((int)((w1 >> 12) & 0xFFFu),
                                                       (int)((w0 >> 12) & 0xFFFu),
                                                       (int)(w1 & 0xFFFu));
    }
    if (op == 0xEDu || aero_ws_is_geometry_op(op)) {
        return AERO_WS_PIN_NONE;
    }
    return -1;
}

static void aero_ws_retag_rects(uint8_t* rdram, gpr start, gpr end) {
    if (!aero_ws_retag_enabled() || s_message_overflow || s_message_open) {
        return;
    }
    size_t n = (size_t)(end - start) / 8;
    if (n == 0 || n > AERO_RETAG_MAX_CMDS) {
        return;
    }

    uint32_t phys_start = (uint32_t)start & 0x1FFFFFFFu;
    uint32_t phys_end = (uint32_t)end & 0x1FFFFFFFu;
    int opens = 0;
    int open_anchor = AERO_WS_PIN_NONE;
    int ext_aligned = 0;
    for (size_t i = 0; i < n; i++) {
        gpr p = start + (gpr)(i * 8);
        uint32_t w0 = s_retag_w0[i] = (uint32_t)MEM_W(0, p);
        uint32_t w1 = s_retag_w1[i] = (uint32_t)MEM_W(4, p);
        uint32_t op = w0 >> 24;
        if (op == 0x06u) {
            uint32_t tgt = w1 & 0x1FFFFFFFu;
            if (tgt >= phys_start && tgt < phys_end) {
                return;
            }
        }
        int anchor = aero_ws_retag_step(w0, w1, &ext_aligned, p);
        if (anchor >= 0 && anchor != open_anchor) {
            if (anchor != AERO_WS_PIN_NONE) {
                opens++;
            }
            open_anchor = anchor;
        }
    }
    if (opens == 0) {
        return;
    }
    if ((size_t)opens * (AERO_WS_BRACKET_OPEN_CMDS + AERO_WS_BRACKET_CLOSE_CMDS) * 8 >
        AERO_RETAG_MAX_GROWTH) {
        return;
    }

    gpr cur = start;
    open_anchor = AERO_WS_PIN_NONE;
    ext_aligned = 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t w0 = s_retag_w0[i];
        uint32_t w1 = s_retag_w1[i];
        int anchor = aero_ws_retag_step(w0, w1, &ext_aligned, start + (gpr)(i * 8));
        if (anchor >= 0 && anchor != open_anchor) {
            if (open_anchor != AERO_WS_PIN_NONE) {
                bracket_close_at(rdram, &cur);
            }
            if (anchor != AERO_WS_PIN_NONE) {
                bracket_open_at(rdram, &cur, anchor);
            }
            open_anchor = anchor;
        }
        emit_at(rdram, &cur, w0, w1);
    }
    if (open_anchor != AERO_WS_PIN_NONE) {
        bracket_close_at(rdram, &cur);
    }
    MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = (int32_t)cur;
}


void aero_ws_hud_scan_begin(uint8_t* rdram) {
    s_message_count = 0;
    s_message_open = 0;
    s_message_overflow = 0;
    s_hud_scan_start = MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER);
    s_hud_scan_open = 1;
}

static void aero_ws_trace(uint8_t* rdram, gpr start, gpr end) {
    static int s_on = -1;
    if (s_on < 0) {
        const char* env = getenv("AERO_WS_TRACE");
        s_on = (env != NULL) ? atoi(env) : 0;
    }
    if (!s_on) {
        return;
    }
    uint32_t scene = (uint32_t)MEM_W(0, (gpr)(int32_t)AERO_SCENE_CUR);
    if (scene != AERO_SCENE_RACE) {
        return;
    }
    uint32_t phase = (uint32_t)MEM_W(0, (gpr)(int32_t)AERO_SCENE_PHASE);
    uint32_t frame = (uint32_t)MEM_W(0, (gpr)(int32_t)AERO_ADDR(0x8013FC88u, 0x8013CD08u));
    uint32_t cdown = (uint32_t)MEM_W(0, (gpr)(int32_t)AERO_ADDR(0x8013FF38u, 0x8013CFB8u));
    int8_t w244 = (int8_t)MEM_B(0, (gpr)(int32_t)AERO_ADDR(0x8019E034u, 0x8019B034u));
    int8_t w245 = (int8_t)MEM_B(0, (gpr)(int32_t)AERO_ADDR(0x8019E035u, 0x8019B035u));
    int rects = 0, left = 0, right = 0, minulx = 4096, maxlrx = -1;
    int ext_aligned = 0;
    for (gpr p = start; p + 8 <= end; p += 8) {
        uint32_t w0 = (uint32_t)MEM_W(0, p);
        uint32_t w1 = (uint32_t)MEM_W(4, p);
        uint32_t op = w0 >> 24;
        if (op == 0xE4u || op == 0xE5u) {
            int ulx = (int)((w1 >> 12) & 0xFFFu), lrx = (int)((w0 >> 12) & 0xFFFu);
            int uly = (int)(w1 & 0xFFFu), lry = (int)(w0 & 0xFFFu);
            int cls = aero_ws_retag_step(w0, w1, &ext_aligned, p);
            rects++;
            if (cls == AERO_WS_PIN_LEFT) left++;
            if (cls == AERO_WS_PIN_RIGHT) right++;
            if (ulx < minulx) minulx = ulx;
            if (lrx > maxlrx) maxlrx = lrx;
            if (s_on >= 2 && (frame % 25) == 0) {
                AERO_LOG_DEBUG("wsrect", "frame=%u (%d,%d)-(%d,%d) cls=%d\n",
                        frame, ulx / 4, uly / 4, lrx / 4, lry / 4, cls);
            }
        }
    }
    AERO_LOG_DEBUG("wstrace", "frame=%u phase=%u cdown=%u wipe=%d/%d gate=%d rects=%d L=%d R=%d ulx_min=%d lrx_max=%d\n",
            frame, phase, cdown, (int)w244, (int)w245,
            aero_ws_hud_gate(scene, phase, cdown), rects, left, right,
            minulx == 4096 ? -1 : minulx / 4, maxlrx < 0 ? -1 : maxlrx / 4);
}

void aero_ws_hud_frame_end(uint8_t* rdram) {
    if (!s_hud_scan_open) {
        return;
    }
    s_hud_scan_open = 0;
    aero_ws_trace(rdram, s_hud_scan_start, MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER));
    if (!aero_ws_pinnable_hud(rdram) || s_message_overflow || s_message_open) {
        return;
    }
    gpr start = s_hud_scan_start;
    gpr end = MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER);
    float scale = aero_ws_needle_shift_scale();
    if (scale <= 0.0f) return;
    aero_ws_needle_shift(rdram, start, end, scale);
    aero_ws_retag_rects(rdram, start, end);
}
