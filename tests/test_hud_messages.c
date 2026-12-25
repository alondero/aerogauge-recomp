#undef NDEBUG
#include <assert.h>
#include "../src/aero_hud_widescreen.c"

static float test_aspect = 16.0f / 9.0f;
uint32_t aero_ws_get_hud_rect_aspect_bits(void) {
    uint32_t bits;
    memcpy(&bits, &test_aspect, sizeof(bits));
    return bits;
}

static uint8_t ram[8 * 1024 * 1024];

static void rect(gpr* cur, int x, int y, int width) {
    emit_at(ram, cur, 0xE4000000u | ((x + width) * 4u << 12) | ((y + 10) * 4u),
            (x * 4u << 12) | (y * 4u));
    emit_at(ram, cur, 0xB4000000u, 0);
    emit_at(ram, cur, 0xB3000000u, 0x04000400u);
}

static void check_origins(gpr start, gpr end, int message_rects) {
    uint8_t* rdram = ram;
    unsigned origin = G_EX_ORIGIN_NONE;
    int seen = 0;
    for (gpr p = start; p < end; p += 8) {
        uint32_t w0 = MEM_W(0, p), w1 = MEM_W(4, p);
        if (w0 == ((RT64_EXTENDED_OPCODE << 24) | G_EX_SETRECTALIGN_V1)) {
            origin = w1 & 0xFFFu;
            p += 8;
        } else if ((w0 >> 24) == 0xE4) {
            unsigned expected = seen == 0 ? G_EX_ORIGIN_RIGHT :
                seen <= message_rects ? G_EX_ORIGIN_NONE : G_EX_ORIGIN_LEFT;
            assert(origin == expected);
            assert((uint32_t)MEM_W(8, p) == 0xB4000000u);
            assert((uint32_t)MEM_W(16, p) == 0xB3000000u);
            assert((uint32_t)MEM_W(20, p) == 0x04000400u);
            seen++;
        }
    }
    assert(seen == message_rects + 2);
    assert(origin == G_EX_ORIGIN_NONE);
}

static void check_position_group(void) {
    uint8_t* rdram = ram;
    const gpr start = (gpr)(int32_t)0x80200000u;
    const float aspects[] = {4.0f / 3.0f, 16.0f / 10.0f, 16.0f / 9.0f,
                             21.0f / 9.0f, 32.0f / 9.0f};
    const int layout[][3] = {{24, 16, 30}, {66, 32, 18},
                             {54, 32, 12}, {55, 20, 52}};
    for (unsigned a = 0; a < sizeof(aspects) / sizeof(aspects[0]); ++a) {
        for (int mode = 0; mode < 3; ++mode) {
            float ext = mode == 0 ? 0.0f : mode == 1 ? 1.0f :
                aero_ws_hud_clamp_ext_percentage(aspects[a], 4.0f / 3.0f, 16.0f / 9.0f);
            test_aspect = aero_ws_hud_effective_rect_aspect(aspects[a], 4.0f / 3.0f, ext);
            gpr cur = start;
            MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
            MEM_W(0, (gpr)(int32_t)AERO_SCENE_CUR) = 5;
            MEM_W(0, (gpr)(int32_t)AERO_SCENE_PHASE) = 3;
            aero_ws_hud_scan_begin(ram);
            for (unsigned i = 0; i < 4; ++i) {
                rect(&cur, layout[i][0], layout[i][1], layout[i][2]);
            }
            MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
            aero_ws_hud_frame_end(ram);
            gpr end = MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER);
            int wide = test_aspect > 4.0f / 3.0f;
            assert(end == cur + (wide ? 80 : 0));
            unsigned origin = G_EX_ORIGIN_NONE;
            unsigned seen = 0;
            for (gpr p = start; p < end; p += 8) {
                uint32_t w0 = MEM_W(0, p), w1 = MEM_W(4, p);
                if (w0 == ((RT64_EXTENDED_OPCODE << 24) | G_EX_SETRECTALIGN_V1)) {
                    origin = w1 & 0xFFFu;
                    assert((w1 >> 12) == origin);
                    assert((uint32_t)MEM_W(8, p) == 0);
                    assert((uint32_t)MEM_W(12, p) == 0);
                    p += 8;
                } else if ((w0 >> 24) == 0xE4) {
                    assert(seen < 4);
                    assert(origin == (wide ? G_EX_ORIGIN_LEFT : G_EX_ORIGIN_NONE));
                    assert(((w1 >> 12) & 0xFFFu) == (unsigned)layout[seen][0] * 4u);
                    assert((w1 & 0xFFFu) == (unsigned)layout[seen][1] * 4u);
                    assert(((w0 >> 12) & 0xFFFu) ==
                           (unsigned)(layout[seen][0] + layout[seen][2]) * 4u);
                    ++seen;
                }
            }
            assert(seen == 4);
            assert(origin == G_EX_ORIGIN_NONE);
        }
    }
    test_aspect = 16.0f / 9.0f;
}

static void check_replay_banner(void) {
    enum { LETTERS = 6, LETTER_WIDTH = 14, BANNER_X = 32, BANNER_Y = 32, LAST_PHASE = 7 };
    uint8_t* rdram = ram;
    const gpr start = (gpr)(int32_t)0x80200000u;
    const gpr holder = (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER;
    const float aspects[] = {4.0f / 3.0f, 16.0f / 10.0f, 16.0f / 9.0f, 21.0f / 9.0f, 32.0f / 9.0f};
    MEM_W(0, (gpr)(int32_t)AERO_SCENE_CUR) = 5;
    for (unsigned a = 0; a < sizeof(aspects) / sizeof(aspects[0]); ++a) {
        test_aspect = aspects[a];
        const int wide = a != 0;
        for (int phase = 1; phase <= LAST_PHASE; ++phase) {
            for (int countdown = 0; countdown <= 3; ++countdown) {
                MEM_W(0, (gpr)(int32_t)AERO_SCENE_PHASE) = phase;
                MEM_W(0, (gpr)(int32_t)AERO_RACE_CDOWN_STEP) = countdown;
                MEM_W(0, holder) = (int32_t)start;
                aero_ws_hud_scan_begin(ram);
                const int pinned = aero_ws_pin_left_begin(ram, holder);
                assert(pinned == wide);
                gpr cur = MEM_W(0, holder);
                for (int i = 0; i < LETTERS; ++i) {
                    rect(&cur, BANNER_X + i * LETTER_WIDTH, BANNER_Y, LETTER_WIDTH);
                }
                MEM_W(0, holder) = (int32_t)cur;
                aero_ws_pin_left_end(ram, holder, pinned);
                aero_ws_hud_frame_end(ram);
                const gpr end = MEM_W(0, holder);
                assert(end == start + LETTERS * 24 + (wide ? 80 : 0));
                unsigned origin = G_EX_ORIGIN_NONE;
                int seen = 0;
                for (gpr p = start; p < end; p += 8) {
                    const uint32_t w0 = MEM_W(0, p);
                    if (w0 == ((RT64_EXTENDED_OPCODE << 24) | G_EX_SETRECTALIGN_V1)) {
                        origin = MEM_W(4, p) & 0xFFFu;
                        p += 8;
                    } else if ((w0 >> 24) == 0xE4) {
                        assert(origin == (wide ? G_EX_ORIGIN_LEFT : G_EX_ORIGIN_NONE));
                        ++seen;
                    }
                }
                assert(seen == LETTERS && origin == G_EX_ORIGIN_NONE);
            }
        }
    }
    MEM_W(0, (gpr)(int32_t)AERO_RACE_CDOWN_STEP) = 0;
    test_aspect = 16.0f / 9.0f;
}

int main(void) {
    check_position_group();
    check_replay_banner();
    uint8_t* rdram = ram;
    const gpr start = (gpr)(int32_t)0x80200000u;
    gpr cur = start;
    MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = (int32_t)start;
    aero_ws_hud_scan_begin(ram);
    aero_ws_message_begin(ram, cur);
    for (int i = 0; i < 9; i++) rect(&cur, 116 + 14 * i, 131, 14);
    aero_ws_message_end(ram, cur);
    MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
    aero_ws_retag_rects(ram, start, cur);
    gpr end = MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER);
    assert(end == cur);

    cur = start;
    MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
    aero_ws_hud_scan_begin(ram);
    rect(&cur, 247, 172, 53);
    int messages = 0;
    const int origins[] = {116, 106, 124, 132, 84};
    const int lengths[] = {9, 9, 9, 7, 13};
    for (unsigned m = 0; m < sizeof(origins) / sizeof(origins[0]); m++) {
        aero_ws_message_begin(ram, cur);
        for (int i = 0; i < lengths[m]; i++) {
            rect(&cur, origins[m] + 14 * i, 112, 14);
            messages++;
        }
        aero_ws_message_end(ram, cur);
    }
    aero_ws_message_begin(ram, cur);
    rect(&cur, 116, 131, 14);
    rect(&cur, 134, 134, 32);
    rect(&cur, 170, 134, 32);
    messages += 3;
    aero_ws_message_end(ram, cur);
    aero_ws_message_begin(ram, cur);
    rect(&cur, 89, 103, 10);
    rect(&cur, 200, 103, 20);
    messages += 2;
    aero_ws_message_end(ram, cur);
    rect(&cur, 20, 194, 44);
    MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
    MEM_W(0, (gpr)(int32_t)AERO_SCENE_CUR) = 5;
    MEM_W(0, (gpr)(int32_t)AERO_SCENE_PHASE) = 3;
    aero_ws_hud_frame_end(ram);
    end = MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER);
    assert(end == cur + 2 * 80);
    check_origins(start, end, messages);

    cur = start;
    MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
    aero_ws_hud_scan_begin(ram);
    aero_ws_message_end(ram, cur);
    rect(&cur, 200, 112, 14);
    MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
    aero_ws_hud_frame_end(ram);
    assert((gpr)MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) == cur + 80);
    assert(s_message_count == 0);

    for (int page = 0; page < 2; page++) {
        cur = start;
        MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
        MEM_W(0, (gpr)(int32_t)AERO_SCENE_PHASE) = 7;
        aero_ws_hud_scan_begin(ram);
        rect(&cur, 247, 172, 53);
        aero_ws_message_begin(ram, cur);
        emit_at(ram, &cur, 0xED040080u, 0x004BC33Cu);
        messages = 0;
        const int x = page ? 52 : 28;
        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 18; col++) {
                rect(&cur, x + 14 * col, 72 + row * 14, 14);
                messages++;
            }
        }
        aero_ws_message_end(ram, cur);
        rect(&cur, 20, 194, 44);
        MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
        aero_ws_hud_frame_end(ram);
        end = MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER);
        check_origins(start, end, messages);
        assert(end == cur + 2 * 80);
    }

    for (int overflow = 0; overflow < 2; overflow++) {
        cur = start;
        MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
        aero_ws_hud_scan_begin(ram);
        for (int i = 0; i < (overflow ? AERO_WS_MAX_MESSAGES + 1 : 1); i++) {
            aero_ws_message_begin(ram, cur);
            rect(&cur, 200, 112, 14);
            if (overflow) aero_ws_message_end(ram, cur);
        }
        MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
        aero_ws_hud_frame_end(ram);
        assert((gpr)MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) == cur);
    }
    const gpr matrix = (gpr)(int32_t)0x80210000u;
    for (int wide = 0; wide < 2; ++wide) {
        test_aspect = wide ? 16.0f / 9.0f : 4.0f / 3.0f;
        cur = start;
        MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
        MEM_H(24, matrix) = 0;
        MEM_HU(56, matrix) = 0;
        aero_ws_hud_scan_begin(ram);
        emit_at(ram, &cur, 0x01000040u, (uint32_t)matrix);
        emit_at(ram, &cur, 0x06000000u, AERO_NEEDLE_MESH_ADDR);
        rect(&cur, 247, 172, 53);
        MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER) = cur;
        uint8_t before[40];
        memcpy(before, ram + ((uint32_t)start & 0x1FFFFFFFu), sizeof(before));
        aero_ws_hud_frame_end(ram);
        end = MEM_W(0, (gpr)(int32_t)AERO_HUD_CURSOR_HOLDER);
        if (wide) {
            assert(end == cur + 80);
            assert(MEM_H(24, matrix) != 0 || MEM_HU(56, matrix) != 0);
        } else {
            assert(end == cur);
            assert(memcmp(before, ram + ((uint32_t)start & 0x1FFFFFFFu), sizeof(before)) == 0);
            assert(MEM_H(24, matrix) == 0 && MEM_HU(56, matrix) == 0);
        }
    }
    puts("HUD message retag and unchanged 4:3 assertions passed");
    return 0;
}
