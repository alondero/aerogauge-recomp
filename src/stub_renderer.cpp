
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <memory>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <vector>

#include "aero_craft_light_math.h"
#include "ultramodern/renderer_context.hpp"

#include "aero_rt64.h"
#include "aero_config.h"
#include "aero_log.h"

uint8_t* g_aero_rdram = nullptr;


static int aero_state_unmapped()      { return -1; }
static int aero_menu_screen_unmapped(){ return 0;  }

namespace headless {

namespace dlinspect {

enum : uint8_t {
    G_SPNOOP    = 0x00,
    G_MTX       = 0x01,
    G_MOVEMEM   = 0x03,
    G_VTX       = 0x04,
    G_DL        = 0x06,
    G_SPRITE2D  = 0x09,
    G_TRI2      = 0xB1,
    G_RDPHALF_2 = 0xB3,
    G_RDPHALF_1 = 0xB4,
    G_QUAD      = 0xB5,
    G_CLRGEOMETRYMODE = 0xB6,
    G_SETGEOMETRYMODE = 0xB7,
    G_ENDDL     = 0xB8,
    G_SETOTHERMODE_L = 0xB9,
    G_SETOTHERMODE_H = 0xBA,
    G_TEXTURE   = 0xBB,
    G_MOVEWORD  = 0xBC,
    G_POPMTX    = 0xBD,
    G_CULLDL    = 0xBE,
    G_TRI1      = 0xBF,
    G_TEXRECT   = 0xE4,
    G_SETTIMG   = 0xFD,
    G_SETTILE   = 0xF5,
    G_LOADTLUT  = 0xF0,
    G_LOADBLOCK = 0xF3,
    G_LOADTILE  = 0xF4,
    G_SETTILESIZE = 0xF2,
    G_FILLRECT  = 0xF6,
    G_SETFILLCOLOR = 0xF7,
    G_SETCIMG   = 0xFF,
    G_SETZIMG   = 0xFE,
    G_SETCOMBINE = 0xFC,
    G_SETPRIMCOLOR = 0xFA,
    G_SETENVCOLOR  = 0xFB,
};

static constexpr uint8_t G_MW_SEGMENT = 0x06;

struct Stats {
    uint32_t cmds = 0;
    uint32_t vtx_loads = 0, vtx_total = 0;
    uint32_t tris = 0;
    uint32_t mtx = 0, popmtx = 0, moveword = 0, movemem = 0, texture = 0, geommode = 0;
    uint32_t settimg = 0, settile = 0, loadblock = 0, loadtile = 0, settilesize = 0;
    uint32_t texrect = 0, fillrect = 0, dl_calls = 0, enddl = 0, unknown = 0;
    uint32_t first_timg = 0;
    uint32_t max_depth = 0;
    static constexpr int kMaxTex = 48;
    uint32_t tex_addr[kMaxTex] = {0};
    uint8_t  tex_fmt[kMaxTex] = {0};
    uint8_t  tex_siz[kMaxTex] = {0};
    int      tex_count = 0;
    void note_texture(uint32_t addr, uint8_t fmt, uint8_t siz) {
        for (int i = 0; i < tex_count; ++i)
            if (tex_addr[i] == addr) return;
        if (tex_count < kMaxTex) {
            tex_addr[tex_count] = addr; tex_fmt[tex_count] = fmt; tex_siz[tex_count] = siz;
            ++tex_count;
        }
    }
};

static const char* fmt_name(uint8_t f) {
    switch (f) { case 0: return "RGBA"; case 1: return "YUV"; case 2: return "CI";
                 case 3: return "IA"; case 4: return "I"; default: return "?"; }
}
static const char* siz_name(uint8_t s) {
    switch (s) { case 0: return "4b"; case 1: return "8b"; case 2: return "16b";
                 case 3: return "32b"; default: return "?"; }
}

static bool resolve(uint32_t addr, const uint32_t seg[16], uint32_t* out_off) {
    uint32_t hi = (addr >> 24) & 0xFF;
    uint32_t phys;
    if (hi >= 0x80 && hi <= 0x9F) {
        phys = addr & 0x1FFFFFFF;
    } else if (hi < 0x10) {
        uint32_t base = seg[hi] & 0x1FFFFFFF;
        phys = base + (addr & 0x00FFFFFF);
    } else {
        return false;
    }
    if (phys >= 0x00800000) return false;
    *out_off = phys;
    return true;
}

static void walk(const uint8_t* rdram, uint32_t start_addr, uint32_t seg[16],
                 Stats& st, int depth) {
    if (depth > 12) return;
    if ((uint32_t)depth > st.max_depth) st.max_depth = depth;
    uint32_t off;
    if (!resolve(start_addr, seg, &off)) return;
    for (uint32_t i = 0; i < 200000; ++i) {
        if (off + 8 > 0x00800000) return;
        uint32_t w0 = *(const uint32_t*)(rdram + off);
        uint32_t w1 = *(const uint32_t*)(rdram + off + 4);
        uint8_t  op = (w0 >> 24) & 0xFF;
        ++st.cmds;
        switch (op) {
            case G_VTX: {
                uint32_t numv = (w0 >> 10) & 0x3F;
                ++st.vtx_loads; st.vtx_total += numv;
                break;
            }
            case G_TRI1: ++st.tris; break;
            case G_TRI2: st.tris += 2; break;
            case G_QUAD: st.tris += 2; break;
            case G_MTX: ++st.mtx; break;
            case G_POPMTX: ++st.popmtx; break;
            case G_MOVEWORD: {
                ++st.moveword;
                uint8_t index = w0 & 0xFF;
                if (index == G_MW_SEGMENT) {
                    uint32_t segnum = (((w0 >> 8) & 0xFFFF) >> 2) & 0xF;
                    seg[segnum] = w1;
                }
                break;
            }
            case G_MOVEMEM: ++st.movemem; break;
            case G_TEXTURE: ++st.texture; break;
            case G_SETGEOMETRYMODE:
            case G_CLRGEOMETRYMODE: ++st.geommode; break;
            case G_SETTIMG: {
                ++st.settimg;
                if (st.first_timg == 0) st.first_timg = w1;
                uint8_t fmt = (w0 >> 21) & 0x7;
                uint8_t siz = (w0 >> 19) & 0x3;
                st.note_texture(w1, fmt, siz);
                break;
            }
            case G_SETTILE: ++st.settile; break;
            case G_LOADBLOCK: ++st.loadblock; break;
            case G_LOADTILE: ++st.loadtile; break;
            case G_SETTILESIZE: ++st.settilesize; break;
            case G_TEXRECT: ++st.texrect; break;
            case G_FILLRECT: ++st.fillrect; break;
            case G_DL: {
                ++st.dl_calls;
                bool branch = (((w0 >> 16) & 0xFF) != 0);
                if (branch) { start_addr = w1; if (!resolve(w1, seg, &off)) return; continue; }
                walk(rdram, w1, seg, st, depth + 1);
                break;
            }
            case G_ENDDL: ++st.enddl; return;
            case G_SPNOOP: break;
            default:
                if (op != G_SETCIMG && op != G_SETZIMG && op != G_SETFILLCOLOR &&
                    op != G_SETCOMBINE && op != G_SETOTHERMODE_L && op != G_SETOTHERMODE_H &&
                    op != G_RDPHALF_1 && op != G_RDPHALF_2)
                    ++st.unknown;
                break;
        }
        off += 8;
    }
}

static const char* opname(uint8_t op) {
    switch (op) {
        case G_SPNOOP: return "SPNOOP"; case G_MTX: return "MTX"; case G_MOVEMEM: return "MOVEMEM";
        case G_VTX: return "VTX"; case G_DL: return "DL"; case G_SPRITE2D: return "SPRITE2D";
        case G_TRI1: return "TRI1"; case G_TRI2: return "TRI2"; case G_QUAD: return "QUAD";
        case G_CULLDL: return "CULLDL"; case G_POPMTX: return "POPMTX"; case G_MOVEWORD: return "MOVEWORD";
        case G_TEXTURE: return "TEXTURE"; case G_ENDDL: return "ENDDL";
        case G_SETGEOMETRYMODE: return "SETGEOMMODE"; case G_CLRGEOMETRYMODE: return "CLRGEOMMODE";
        case G_SETOTHERMODE_H: return "SETOTHERMODE_H"; case G_SETOTHERMODE_L: return "SETOTHERMODE_L";
        case G_RDPHALF_1: return "RDPHALF_1"; case G_RDPHALF_2: return "RDPHALF_2";
        case G_SETTIMG: return "SETTIMG"; case G_SETTILE: return "SETTILE"; case G_LOADBLOCK: return "LOADBLOCK";
        case G_LOADTILE: return "LOADTILE"; case G_SETTILESIZE: return "SETTILESIZE"; case G_TEXRECT: return "TEXRECT";
        case G_FILLRECT: return "FILLRECT"; case G_SETCIMG: return "SETCIMG"; case G_SETZIMG: return "SETZIMG";
        case G_SETFILLCOLOR: return "SETFILLCOLOR"; case G_SETCOMBINE: return "SETCOMBINE";
        case 0xE7: return "PIPESYNC"; case 0xE6: return "LOADSYNC"; case 0xE8: return "TILESYNC";
        case 0xE9: return "FULLSYNC"; case 0xFB: return "SETENVCOLOR"; case 0xFA: return "SETPRIMCOLOR";
        case 0xF9: return "SETBLENDCOLOR"; case 0xF8: return "SETFOGCOLOR"; case 0xEF: return "RDPSETOTHERMODE";
        default: return "?";
    }
}

static void dump_raw(const uint8_t* rdram, uint32_t dl_addr, uint32_t byte_len, int max_cmds) {
    uint32_t off;
    uint32_t noseg[16] = {0};
    if (!resolve(dl_addr, noseg, &off)) { AERO_LOG_DEBUG("dl-inspect", "(unresolvable)\n"); return; }
    uint32_t end = off + byte_len;
    int n = 0;
    for (uint32_t o = off; o + 8 <= end && o + 8 <= 0x00800000 && n < max_cmds; o += 8, ++n) {
        uint32_t w0 = *(const uint32_t*)(rdram + o);
        uint32_t w1 = *(const uint32_t*)(rdram + o + 4);
        AERO_LOG_DEBUG("dl-inspect", "%3d  %08X %08X  %s\n", n, w0, w1, opname((w0 >> 24) & 0xFF));
    }
}

static void dump_summary(const uint8_t* rdram, const OSTask* t) {
    uint32_t seg[16] = {0};
    Stats st;
    uint32_t dl_addr = (uint32_t)(int32_t)t->t.data_ptr;
    AERO_LOG_DEBUG("dl-inspect", "--- raw first commands (bounded by data_size) ---\n");
    dump_raw(rdram, dl_addr, (uint32_t)t->t.data_size, 64);
    AERO_LOG_DEBUG("dl-inspect", "--- unbounded walk aggregate (may overrun if no in-buffer ENDDL) ---\n");
    walk(rdram, dl_addr, seg, st, 0);
    AERO_LOG_DEBUG("dl-inspect", "state-gated one-shot DL @ 0x%08X (size=%u)\n"
        "  cmds=%u  vtx_loads=%u vtx_total=%u  tris=%u\n"
        "  mtx=%u popmtx=%u moveword=%u movemem=%u texture=%u geommode=%u\n"
        "  settimg=%u settile=%u loadblock=%u loadtile=%u settilesize=%u  texrect=%u fillrect=%u\n"
        "  dl_calls=%u enddl=%u unknown=%u  max_depth=%u  first_texture_img=0x%08X\n",
        dl_addr, (unsigned)t->t.data_size,
        st.cmds, st.vtx_loads, st.vtx_total, st.tris,
        st.mtx, st.popmtx, st.moveword, st.movemem, st.texture, st.geommode,
        st.settimg, st.settile, st.loadblock, st.loadtile, st.settilesize, st.texrect, st.fillrect,
        st.dl_calls, st.enddl, st.unknown, st.max_depth, st.first_timg);
    AERO_LOG_DEBUG("dl-inspect", "texture working-set: %d distinct (first %d shown)\n",
                 st.tex_count, st.tex_count);
    for (int i = 0; i < st.tex_count; ++i)
        AERO_LOG_DEBUG("dl-inspect", "tex[%2d] addr=0x%08X  fmt=%s siz=%s\n",
                     i, st.tex_addr[i], fmt_name(st.tex_fmt[i]), siz_name(st.tex_siz[i]));
}

struct SpriteScan {
    uint32_t count = 0;
    uint32_t texrects = 0;
    uint32_t cmds = 0;
    int      printed = 0;
    bool     verbose = false;
};

static void sprite_scan(const uint8_t* rdram, uint32_t start_addr, uint32_t seg[16],
                        SpriteScan& sc, int depth) {
    if (depth > 12) return;
    uint32_t off;
    if (!resolve(start_addr, seg, &off)) return;
    for (uint32_t i = 0; i < 200000; ++i) {
        if (off + 8 > 0x00800000) return;
        uint32_t w0 = *(const uint32_t*)(rdram + off);
        uint32_t w1 = *(const uint32_t*)(rdram + off + 4);
        uint8_t  op = (w0 >> 24) & 0xFF;
        ++sc.cmds;
        if (op == G_TEXRECT) {
            ++sc.texrects;
        }
        if (op == G_MOVEWORD && (w0 & 0xFF) == G_MW_SEGMENT) {
            uint32_t segnum = (((w0 >> 8) & 0xFFFF) >> 2) & 0xF;
            seg[segnum] = w1;
        } else if (op == G_DL) {
            if (((w0 >> 16) & 0xFF) != 0) { if (!resolve(w1, seg, &off)) return; continue; }
            sprite_scan(rdram, w1, seg, sc, depth + 1);
        } else if (op == G_ENDDL) {
            return;
        } else if (op == G_SPRITE2D) {
            ++sc.count;
            if (sc.verbose && sc.printed < 8) {
                ++sc.printed;
                uint32_t n0w0 = 0, n0w1 = 0, n1w0 = 0, n1w1 = 0;
                if (off + 24 <= 0x00800000) {
                    n0w0 = *(const uint32_t*)(rdram + off + 8);
                    n0w1 = *(const uint32_t*)(rdram + off + 12);
                    n1w0 = *(const uint32_t*)(rdram + off + 16);
                    n1w1 = *(const uint32_t*)(rdram + off + 20);
                }
                AERO_LOG_DEBUG("menudl", "#%u @off=0x%06X  base=%08X %08X  next=%08X %08X | %08X %08X\n",
                    sc.count, off, w0, w1, n0w0, n0w1, n1w0, n1w1);
                uint32_t soff;
                if (resolve(w1, seg, &soff) && soff + 24 <= 0x00800000) {
                    const uint8_t* s = rdram + soff;
                    auto rd32 = [&](int o) { return *(const uint32_t*)(s + o); };
                    auto rd16 = [&](int o) { return (int16_t)((s[o] << 8) | s[o + 1]); };
                    auto rd16x = [&](int o) { int a = o ^ 2; return (int16_t)((s[a + 1] << 8) | s[a]); };
                    auto rd8x  = [&](int o) { return s[o ^ 3]; };
                    (void)rd16;
                    AERO_LOG_DEBUG("menudl", "uSprite@%08X img=%08X tlut=%08X stride=%d w=%d h=%d "
                        "fmt=%u siz=%u offS=%d offT=%d\n",
                        w1, rd32(0), rd32(4), rd16x(8), rd16x(10), rd16x(12),
                        rd8x(14), rd8x(15), rd16x(16), rd16x(18));
                }
            }
        }
        off += 8;
    }
}

static void dump_walk(const uint8_t* rdram, uint32_t start_addr, uint32_t seg[16],
                      std::FILE* f, int depth) {
    if (depth > 12) return;
    uint32_t off;
    if (!resolve(start_addr, seg, &off)) return;
    for (uint32_t i = 0; i < 200000; ++i) {
        if (off + 8 > 0x00800000) return;
        uint32_t w0 = *(const uint32_t*)(rdram + off);
        uint32_t w1 = *(const uint32_t*)(rdram + off + 4);
        uint8_t  op = (w0 >> 24) & 0xFF;
        std::fprintf(f, "%d 0x%06X %08X %08X %s\n", depth, off, w0, w1, opname(op));
        if (op == G_MOVEWORD && (w0 & 0xFF) == G_MW_SEGMENT) {
            uint32_t segnum = (((w0 >> 8) & 0xFFFF) >> 2) & 0xF;
            seg[segnum] = w1;
        } else if (op == G_DL) {
            if (((w0 >> 16) & 0xFF) != 0) { if (!resolve(w1, seg, &off)) return; continue; }
            dump_walk(rdram, w1, seg, f, depth + 1);
        } else if (op == G_ENDDL) {
            return;
        }
        off += 8;
    }
}

struct GeomSet {
    static constexpr int MAX_DL = 2048;
    static constexpr int MAX_PG = 2048;
    uint32_t dls[MAX_DL];   int ndl = 0;
    uint32_t pages[MAX_PG]; int npg = 0;
    uint32_t tris = 0, culls = 0, vtx = 0;
    void add_dl(uint32_t a) {
        for (int i = 0; i < ndl; ++i) if (dls[i] == a) return;
        if (ndl < MAX_DL) dls[ndl++] = a;
    }
    void add_page(uint32_t p) {
        for (int i = 0; i < npg; ++i) if (pages[i] == p) return;
        if (npg < MAX_PG) pages[npg++] = p;
    }
};

static void geom_walk(const uint8_t* rdram, uint32_t start_addr, uint32_t seg[16],
                      GeomSet& gs, int depth) {
    if (depth > 12) return;
    uint32_t off;
    if (!resolve(start_addr, seg, &off)) return;
    for (uint32_t i = 0; i < 200000; ++i) {
        if (off + 8 > 0x00800000) return;
        uint32_t w0 = *(const uint32_t*)(rdram + off);
        uint32_t w1 = *(const uint32_t*)(rdram + off + 4);
        uint8_t  op = (w0 >> 24) & 0xFF;
        switch (op) {
            case G_VTX: {
                gs.vtx += (w0 >> 10) & 0x3F;
                uint32_t voff;
                if (resolve(w1, seg, &voff)) gs.add_page(voff >> 12);
                break;
            }
            case G_TRI1: ++gs.tris; break;
            case G_TRI2:
            case G_QUAD: gs.tris += 2; break;
            case G_CULLDL: ++gs.culls; break;
            case G_MOVEWORD:
                if ((w0 & 0xFF) == G_MW_SEGMENT)
                    seg[(((w0 >> 8) & 0xFFFF) >> 2) & 0xF] = w1;
                break;
            case G_DL: {
                uint32_t doff;
                if (resolve(w1, seg, &doff)) gs.add_dl(doff);
                if (((w0 >> 16) & 0xFF) != 0) { if (!resolve(w1, seg, &off)) return; continue; }
                geom_walk(rdram, w1, seg, gs, depth + 1);
                break;
            }
            case G_ENDDL: return;
            default: break;
        }
        off += 8;
    }
}

}

namespace swrender {

using namespace dlinspect;

static inline int16_t  rd_s16(const uint8_t* r, uint32_t off) { return *(const int16_t*)(r + (off ^ 2)); }
static inline uint16_t rd_u16(const uint8_t* r, uint32_t off) { return *(const uint16_t*)(r + (off ^ 2)); }
static inline uint8_t  rd_u8 (const uint8_t* r, uint32_t off) { return *(const uint8_t*)(r + (off ^ 3)); }

struct Mat { float m[16]; };
static void mat_identity(Mat& o) {
    for (int i = 0; i < 16; ++i) o.m[i] = 0.0f;
    o.m[0] = o.m[5] = o.m[10] = o.m[15] = 1.0f;
}
static void mat_mul(Mat& o, const Mat& a, const Mat& b) {
    Mat t;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += a.m[i * 4 + k] * b.m[k * 4 + j];
            t.m[i * 4 + j] = s;
        }
    o = t;
}
static void decode_n64_matrix(const uint8_t* rdram, uint32_t phys, Mat& o) {
    for (int i = 0; i < 16; ++i) {
        int16_t  ihi = rd_s16(rdram, phys + i * 2);
        uint16_t frc = rd_u16(rdram, phys + 32 + i * 2);
        o.m[i] = (float)ihi + (float)frc / 65536.0f;
    }
}

struct SVtx {
    float cx, cy, cz, cw;
    float s, t;
    uint8_t r, g, b, a;
    bool loaded;
};

struct Framebuffer {
    int W, H;
    std::unique_ptr<uint8_t[]> rgb;
    std::unique_ptr<float[]>   depth;
    void init(int w, int h) {
        W = w; H = h;
        rgb = std::make_unique<uint8_t[]>((size_t)W * H * 3);
        depth = std::make_unique<float[]>((size_t)W * H);
        clear();
    }
    void clear() {
        for (int i = 0; i < W * H; ++i) {
            rgb[i * 3 + 0] = 12; rgb[i * 3 + 1] = 12; rgb[i * 3 + 2] = 24;
            depth[i] = 1e30f;
        }
    }
};

struct RState {
    const uint8_t* rdram;
    uint32_t seg[16] = {0};
    Mat proj;
    Mat mv_stack[10];
    int mv_top = 0;
    float vp_sx, vp_sy, vp_tx, vp_ty;
    bool vp_set = false;
    uint32_t geom_mode = 0;
    SVtx vtx[128];
    Framebuffer* fb;
    uint32_t timg_addr = 0;
    uint32_t tlut_addr = 0;
    uint32_t tlut_count = 0;
    uint8_t  rt_fmt = 0, rt_siz = 0;
    uint32_t rt_w = 0, rt_h = 0;
    uint8_t  rt_cmS = 0, rt_cmT = 0;
    bool     tex_on = false;
    uint32_t cc_w0 = 0xFFFFFFFF;
    uint32_t cc_w1 = 0xFFFCF83C;
    uint8_t  prim_r = 255, prim_g = 255, prim_b = 255, prim_a = 255;
    uint8_t  env_r  = 255, env_g  = 255, env_b  = 255, env_a  = 255;
    int16_t  fog_mul = 0, fog_off = 0;
    uint8_t  fog_r = 0, fog_g = 0, fog_b = 0;
    uint32_t othermode_lo = 0;
    struct Light { float dx, dy, dz; float r, g, b; };
    Light   lights[8] = {};
    int     num_lights = 0;
    bool    lights_loaded = false;
    uint32_t tris_in = 0, tris_drawn = 0, tris_clipped = 0, pixels = 0, verts_loaded = 0;
    uint32_t tex_pixels = 0;
    uint32_t fog_pixels = 0;
};

static void set_viewport_default(RState& s) {
    s.vp_sx = s.fb->W * 0.5f;  s.vp_tx = s.fb->W * 0.5f;
    s.vp_sy = -s.fb->H * 0.5f; s.vp_ty = s.fb->H * 0.5f;
}

static void load_viewport(RState& s, uint32_t phys) {
    float scale_x = (float)rd_s16(s.rdram, phys + 0) / 4.0f;
    float scale_y = (float)rd_s16(s.rdram, phys + 2) / 4.0f;
    float trans_x = (float)rd_s16(s.rdram, phys + 8) / 4.0f;
    float trans_y = (float)rd_s16(s.rdram, phys + 10) / 4.0f;
    s.vp_sx = scale_x;  s.vp_tx = trans_x;
    s.vp_sy = -scale_y; s.vp_ty = trans_y;
    s.vp_set = true;
}

static constexpr uint32_t G_LIGHTING = 0x00020000;
static constexpr uint32_t G_CULL_FRONT = 0x00001000;
static constexpr uint32_t G_CULL_BACK  = 0x00002000;
static constexpr uint32_t G_FOG = 0x00010000;
static constexpr uint8_t G_SETFOGCOLOR    = 0xF8;
static constexpr uint8_t G_RDPSETOTHERMODE = 0xEF;

static void xform_vertex(RState& s, uint32_t phys, SVtx& out, bool lighting) {
    float x = (float)rd_s16(s.rdram, phys + 0);
    float y = (float)rd_s16(s.rdram, phys + 2);
    float z = (float)rd_s16(s.rdram, phys + 4);
    const Mat& mv = s.mv_stack[s.mv_top];
    const Mat& pr = s.proj;
    float eye[4], clip[4];
    for (int r = 0; r < 4; ++r)
        eye[r] = mv.m[0 * 4 + r] * x + mv.m[1 * 4 + r] * y + mv.m[2 * 4 + r] * z + mv.m[3 * 4 + r];
    for (int r = 0; r < 4; ++r)
        clip[r] = pr.m[0 * 4 + r] * eye[0] + pr.m[1 * 4 + r] * eye[1] +
                  pr.m[2 * 4 + r] * eye[2] + pr.m[3 * 4 + r] * eye[3];
    out.cx = clip[0]; out.cy = clip[1]; out.cz = clip[2]; out.cw = clip[3];
    out.s = (float)rd_s16(s.rdram, phys + 8)  / 32.0f;
    out.t = (float)rd_s16(s.rdram, phys + 10) / 32.0f;
    uint8_t cr = rd_u8(s.rdram, phys + 12);
    uint8_t cg = rd_u8(s.rdram, phys + 13);
    uint8_t cb = rd_u8(s.rdram, phys + 14);
    if (lighting && s.lights_loaded) {
        float nx = (float)(int8_t)cr, ny = (float)(int8_t)cg, nz = (float)(int8_t)cb;
        float ex = nx * mv.m[0] + ny * mv.m[4] + nz * mv.m[8];
        float ey = nx * mv.m[1] + ny * mv.m[5] + nz * mv.m[9];
        float ez = nx * mv.m[2] + ny * mv.m[6] + nz * mv.m[10];
        float len = std::sqrt(ex * ex + ey * ey + ez * ez);
        if (len > 1e-4f) { ex /= len; ey /= len; ez /= len; }
        const RState::Light& amb = s.lights[s.num_lights];
        float rr = amb.r, gg = amb.g, bb = amb.b;
        for (int li = 0; li < s.num_lights; ++li) {
            const RState::Light& L = s.lights[li];
            float d = ex * L.dx + ey * L.dy + ez * L.dz;
            if (d < 0.0f) d = 0.0f;
            rr += L.r * d; gg += L.g * d; bb += L.b * d;
        }
        auto c8 = [](float v) { v *= 255.0f; return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f); };
        out.r = c8(rr); out.g = c8(gg); out.b = c8(bb);
    } else if (lighting) {
        float nx = (float)(int8_t)cr, ny = (float)(int8_t)cg, nz = (float)(int8_t)cb;
        float ex = nx * mv.m[0] + ny * mv.m[4] + nz * mv.m[8];
        float ey = nx * mv.m[1] + ny * mv.m[5] + nz * mv.m[9];
        float ez = nx * mv.m[2] + ny * mv.m[6] + nz * mv.m[10];
        float len = std::sqrt(ex * ex + ey * ey + ez * ez);
        float d = (len > 1e-4f) ? std::fabs(ez) / len : 0.0f;
        float intensity = 0.35f + 0.65f * d;
        uint8_t v = (uint8_t)(230.0f * intensity);
        out.r = out.g = out.b = v;
    } else {
        out.r = cr; out.g = cg; out.b = cb;
    }
    if (s.geom_mode & G_FOG) {
        float w = clip[3];
        float ndc_z = (std::fabs(w) > 1e-6f) ? std::max(clip[2], 0.0f) / w : 1.0f;
        float fog = ndc_z * (float)s.fog_mul + (float)s.fog_off;
        if (fog < 0.0f) fog = 0.0f; else if (fog > 255.0f) fog = 255.0f;
        out.a = (uint8_t)(fog + 0.5f);
    } else {
        out.a = rd_u8(s.rdram, phys + 15);
    }
    out.loaded = true;
}

static inline float edge(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static inline void decode_rgba5551(uint16_t px, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
    r = (uint8_t)(((px >> 11) & 0x1F) << 3);
    g = (uint8_t)(((px >> 6)  & 0x1F) << 3);
    b = (uint8_t)(((px >> 1)  & 0x1F) << 3);
    a = (px & 1) ? 255 : 0;
}

static inline int wrap_axis(int i, int size, uint8_t cm) {
    if (size <= 0) return 0;
    if (cm & 0x2) {
        return i < 0 ? 0 : (i >= size ? size - 1 : i);
    }
    if (cm & 0x1) {
        int period = 2 * size;
        int m = i % period; if (m < 0) m += period;
        return (m < size) ? m : (period - 1 - m);
    }
    int m = i % size; if (m < 0) m += size;
    return m;
}

static bool sample_tex(const RState& s, float fs, float ft,
                       uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
    if (!s.tex_on || s.rt_w == 0 || s.rt_h == 0) return false;
    uint32_t tphys;
    if (!resolve(s.timg_addr, s.seg, &tphys)) return false;
    int tw = (int)s.rt_w, th = (int)s.rt_h;
    int tx = wrap_axis((int)std::floor(fs), tw, s.rt_cmS);
    int ty = wrap_axis((int)std::floor(ft), th, s.rt_cmT);
    uint32_t px = (uint32_t)(ty * tw + tx);
    if (s.rt_fmt == 0) {
        if (s.rt_siz == 2) {
            uint32_t o = tphys + px * 2;
            if (o + 2 > 0x00800000) return false;
            decode_rgba5551(rd_u16(s.rdram, o), r, g, b, a);
            return true;
        }
        if (s.rt_siz == 3) {
            uint32_t o = tphys + px * 4;
            if (o + 4 > 0x00800000) return false;
            r = rd_u8(s.rdram, o + 0); g = rd_u8(s.rdram, o + 1);
            b = rd_u8(s.rdram, o + 2); a = rd_u8(s.rdram, o + 3);
            return true;
        }
        return false;
    }
    if (s.rt_fmt == 2) {
        uint8_t idx;
        if (s.rt_siz == 0) {
            uint32_t o = tphys + (px >> 1);
            if (o + 1 > 0x00800000) return false;
            uint8_t byte = rd_u8(s.rdram, o);
            idx = (px & 1) ? (byte & 0xF) : (byte >> 4);
        } else if (s.rt_siz == 1) {
            uint32_t o = tphys + px;
            if (o + 1 > 0x00800000) return false;
            idx = rd_u8(s.rdram, o);
        } else {
            return false;
        }
        uint32_t pphys;
        if (!resolve(s.tlut_addr, s.seg, &pphys)) return false;
        uint32_t po = pphys + (uint32_t)idx * 2;
        if (po + 2 > 0x00800000) return false;
        decode_rgba5551(rd_u16(s.rdram, po), r, g, b, a);
        return true;
    }
    return false;
}

struct ClipV { float x, y, z, w, s, t, r, g, b, a; };

struct ScreenV { float sx, sy, z, w, s, t, r, g, b, a; };

static inline ClipV clip_lerp(const ClipV& A, const ClipV& B, float u) {
    return ClipV{
        A.x + (B.x - A.x) * u, A.y + (B.y - A.y) * u, A.z + (B.z - A.z) * u,
        A.w + (B.w - A.w) * u, A.s + (B.s - A.s) * u, A.t + (B.t - A.t) * u,
        A.r + (B.r - A.r) * u, A.g + (B.g - A.g) * u, A.b + (B.b - A.b) * u,
        A.a + (B.a - A.a) * u};
}

static int clip_near_plane(const ClipV* in, int n, ClipV* out) {
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const ClipV& A = in[i];
        const ClipV& B = in[(i + 1) % n];
        float da = A.z + A.w, db = B.z + B.w;
        bool ina = da >= 0.0f, inb = db >= 0.0f;
        if (ina) out[m++] = A;
        if (ina != inb) out[m++] = clip_lerp(A, B, da / (da - db));
    }
    return m;
}

static int clip_far_plane(const ClipV* in, int n, ClipV* out) {
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const ClipV& A = in[i];
        const ClipV& B = in[(i + 1) % n];
        float da = A.w - A.z, db = B.w - B.z;
        bool ina = da >= 0.0f, inb = db >= 0.0f;
        if (ina) out[m++] = A;
        if (ina != inb) out[m++] = clip_lerp(A, B, da / (da - db));
    }
    return m;
}

static inline void project(const RState& s, const ClipV& c, ScreenV& o) {
    float inv = 1.0f / c.w;
    o.sx = c.x * inv * s.vp_sx + s.vp_tx;
    o.sy = c.y * inv * s.vp_sy + s.vp_ty;
    o.z  = c.z * inv;
    o.w  = c.w;
    o.s = c.s; o.t = c.t; o.r = c.r; o.g = c.g; o.b = c.b; o.a = c.a;
}

struct RGBA { float r, g, b, a; };
static inline float cc_chan(const RGBA& x, int ch) { return ch == 0 ? x.r : ch == 1 ? x.g : x.b; }
static inline float cc_pick_abd(int idx, int ch, bool isA,
        const RGBA& t0, const RGBA& sh, const RGBA& pr, const RGBA& en, const RGBA& cb) {
    switch (idx) {
        case 0: return cc_chan(cb, ch);
        case 1: case 2: return cc_chan(t0, ch);
        case 3: return cc_chan(pr, ch);
        case 4: return cc_chan(sh, ch);
        case 5: return cc_chan(en, ch);
        case 6: return isA ? 1.0f : 0.0f;
        default: return 0.0f;
    }
}
static inline float cc_pick_c(int idx, int ch,
        const RGBA& t0, const RGBA& sh, const RGBA& pr, const RGBA& en, const RGBA& cb) {
    switch (idx) {
        case 0: return cc_chan(cb, ch);
        case 1: case 2: return cc_chan(t0, ch);
        case 3: return cc_chan(pr, ch);
        case 4: return cc_chan(sh, ch);
        case 5: return cc_chan(en, ch);
        case 6: return 1.0f;
        case 7: return cb.a;
        case 8: case 9: return t0.a;
        case 10: case 14: return pr.a;
        case 11: return sh.a;
        case 12: return en.a;
        case 13: case 15: return 1.0f;
        default: return 0.0f;
    }
}
static inline float cc_pick_alpha(int idx, const RGBA& t0, const RGBA& sh,
        const RGBA& pr, const RGBA& en, const RGBA& cb) {
    switch (idx) {
        case 0: return cb.a;
        case 1: case 2: return t0.a;
        case 3: return pr.a;
        case 4: return sh.a;
        case 5: return en.a;
        case 6: return 1.0f;
        default: return 0.0f;
    }
}
static inline RGBA combine(uint32_t w0, uint32_t w1,
        const RGBA& t0, const RGBA& sh, const RGBA& pr, const RGBA& en) {
    int a0 = (w0 >> 20) & 0xF, c0 = (w0 >> 15) & 0x1F, a1 = (w0 >> 5) & 0xF, c1 = w0 & 0x1F;
    int b0 = (w1 >> 28) & 0xF, b1 = (w1 >> 24) & 0xF, d0 = (w1 >> 15) & 0x7, d1 = (w1 >> 6) & 0x7;
    int Aa0 = (w0 >> 12) & 7, Ac0 = (w0 >> 9) & 7, Aa1 = (w1 >> 21) & 7, Ac1 = (w1 >> 18) & 7;
    int Ab0 = (w1 >> 12) & 7, Ad0 = (w1 >> 9) & 7, Ab1 = (w1 >> 3) & 7, Ad1 = w1 & 7;
    RGBA cb = {0, 0, 0, 0};
    for (int pass = 0; pass < 2; ++pass) {
        int A = pass ? a1 : a0, B = pass ? b1 : b0, C = pass ? c1 : c0, D = pass ? d1 : d0;
        RGBA o;
        for (int ch = 0; ch < 3; ++ch) {
            float va = cc_pick_abd(A, ch, true,  t0, sh, pr, en, cb);
            float vb = cc_pick_abd(B, ch, false, t0, sh, pr, en, cb);
            float vc = cc_pick_c  (C, ch,        t0, sh, pr, en, cb);
            float vd = cc_pick_abd(D, ch, true,  t0, sh, pr, en, cb);
            float v = (va - vb) * vc + vd;
            (ch == 0 ? o.r : ch == 1 ? o.g : o.b) = v;
        }
        int Aa = pass ? Aa1 : Aa0, Ab = pass ? Ab1 : Ab0, Ac = pass ? Ac1 : Ac0, Ad = pass ? Ad1 : Ad0;
        float aa = cc_pick_alpha(Aa, t0, sh, pr, en, cb), ab = cc_pick_alpha(Ab, t0, sh, pr, en, cb);
        float ac = cc_pick_alpha(Ac, t0, sh, pr, en, cb), ad = cc_pick_alpha(Ad, t0, sh, pr, en, cb);
        o.a = (aa - ab) * ac + ad;
        cb = o;
    }
    return cb;
}
static inline bool cc_uses_tex(uint32_t w0, uint32_t w1) {
    int a0 = (w0 >> 20) & 0xF, c0 = (w0 >> 15) & 0x1F, a1 = (w0 >> 5) & 0xF, c1 = w0 & 0x1F;
    int b0 = (w1 >> 28) & 0xF, b1 = (w1 >> 24) & 0xF, d0 = (w1 >> 15) & 0x7, d1 = (w1 >> 6) & 0x7;
    auto isT = [](int i) { return i == 1 || i == 2; };
    auto isTc = [](int i) { return i == 1 || i == 2 || i == 8 || i == 9; };
    return isT(a0) || isT(b0) || isTc(c0) || isT(d0) ||
           isT(a1) || isT(b1) || isTc(c1) || isT(d1);
}

static bool raster_screen_tri(RState& s, const ScreenV& a, const ScreenV& b, const ScreenV& c) {
    Framebuffer& fb = *s.fb;
    float minx = std::min(a.sx, std::min(b.sx, c.sx));
    float maxx = std::max(a.sx, std::max(b.sx, c.sx));
    float miny = std::min(a.sy, std::min(b.sy, c.sy));
    float maxy = std::max(a.sy, std::max(b.sy, c.sy));
    int x0 = std::max(0, (int)std::floor(minx)), x1 = std::min(fb.W - 1, (int)std::ceil(maxx));
    int y0 = std::max(0, (int)std::floor(miny)), y1 = std::min(fb.H - 1, (int)std::ceil(maxy));
    if (x0 > x1 || y0 > y1) return false;
    float area = edge(a.sx, a.sy, b.sx, b.sy, c.sx, c.sy);
    if (area == 0.0f) return false;
    if ((s.geom_mode & G_CULL_BACK) && area < 0.0f) return false;
    if ((s.geom_mode & G_CULL_FRONT) && area > 0.0f) return false;
    float inv_area = 1.0f / area;
    bool tex_avail = s.tex_on && s.rt_w != 0 && s.rt_h != 0 &&
                     (s.rt_fmt == 0 || s.rt_fmt == 2);
    bool want_tex = cc_uses_tex(s.cc_w0, s.cc_w1);
    bool textured = tex_avail && want_tex;
    RGBA prim = {s.prim_r / 255.0f, s.prim_g / 255.0f, s.prim_b / 255.0f, s.prim_a / 255.0f};
    RGBA env  = {s.env_r  / 255.0f, s.env_g  / 255.0f, s.env_b  / 255.0f, s.env_a  / 255.0f};
    static const bool s_no_fog = []{ const char* e = std::getenv("AERO_SWRENDER_NO_FOG"); return e && e[0] == '1'; }();
    bool fog_surface = !s_no_fog && ((s.othermode_lo >> 30) & 3) == 3;
    RGBA fogc = {s.fog_r / 255.0f, s.fog_g / 255.0f, s.fog_b / 255.0f, 1.0f};
    bool xlu_surface = ((s.othermode_lo >> 20) & 3) == 1 && ((s.othermode_lo >> 16) & 3) == 0;
    float a_iw = 1.0f / a.w, b_iw = 1.0f / b.w, c_iw = 1.0f / c.w;
    float a_sw = a.s * a_iw, b_sw = b.s * b_iw, c_sw = c.s * c_iw;
    float a_tw = a.t * a_iw, b_tw = b.t * b_iw, c_tw = c.t * c_iw;
    auto clamp8 = [](float v) -> uint8_t {
        v *= 255.0f; if (v < 0) v = 0; if (v > 255) v = 255; return (uint8_t)(v + 0.5f);
    };
    bool drew = false;
    for (int y = y0; y <= y1; ++y) {
        float py = y + 0.5f;
        for (int x = x0; x <= x1; ++x) {
            float px = x + 0.5f;
            float w0 = edge(b.sx, b.sy, c.sx, c.sy, px, py) * inv_area;
            float w1 = edge(c.sx, c.sy, a.sx, a.sy, px, py) * inv_area;
            float w2 = edge(a.sx, a.sy, b.sx, b.sy, px, py) * inv_area;
            bool inside = (w0 >= 0 && w1 >= 0 && w2 >= 0) || (w0 <= 0 && w1 <= 0 && w2 <= 0);
            if (!inside) continue;
            float zz = w0 * a.z + w1 * b.z + w2 * c.z;
            int idx = y * fb.W + x;
            if (zz >= fb.depth[idx]) continue;
            RGBA shade = {(w0 * a.r + w1 * b.r + w2 * c.r) / 255.0f,
                          (w0 * a.g + w1 * b.g + w2 * c.g) / 255.0f,
                          (w0 * a.b + w1 * b.b + w2 * c.b) / 255.0f,
                          (w0 * a.a + w1 * b.a + w2 * c.a) / 255.0f};
            RGBA tex0 = {1, 1, 1, 1};
            if (textured) {
                float iw = w0 * a_iw + w1 * b_iw + w2 * c_iw;
                if (iw != 0.0f) {
                    float inv = 1.0f / iw;
                    float sc = (w0 * a_sw + w1 * b_sw + w2 * c_sw) * inv;
                    float tc = (w0 * a_tw + w1 * b_tw + w2 * c_tw) * inv;
                    uint8_t tr, tg, tb, ta;
                    if (sample_tex(s, sc, tc, tr, tg, tb, ta)) {
                        if (ta == 0) continue;
                        tex0 = {tr / 255.0f, tg / 255.0f, tb / 255.0f, ta / 255.0f};
                        ++s.tex_pixels;
                    }
                }
            }
            RGBA o = combine(s.cc_w0, s.cc_w1, tex0, shade, prim, env);
            if (fog_surface) {
                float f = shade.a; if (f < 0.0f) f = 0.0f; else if (f > 1.0f) f = 1.0f;
                o.r = o.r * (1.0f - f) + fogc.r * f;
                o.g = o.g * (1.0f - f) + fogc.g * f;
                o.b = o.b * (1.0f - f) + fogc.b * f;
                if (f > 0.004f) ++s.fog_pixels;
            }
            if (xlu_surface) {
                float av = o.a; if (av < 0.0f) av = 0.0f; else if (av > 1.0f) av = 1.0f;
                o.r = o.r * av + (fb.rgb[idx * 3 + 0] / 255.0f) * (1.0f - av);
                o.g = o.g * av + (fb.rgb[idx * 3 + 1] / 255.0f) * (1.0f - av);
                o.b = o.b * av + (fb.rgb[idx * 3 + 2] / 255.0f) * (1.0f - av);
            }
            fb.rgb[idx * 3 + 0] = clamp8(o.r);
            fb.rgb[idx * 3 + 1] = clamp8(o.g);
            fb.rgb[idx * 3 + 2] = clamp8(o.b);
            if (!xlu_surface) fb.depth[idx] = zz;
            ++s.pixels;
            drew = true;
        }
    }
    return drew;
}

static void raster_tri(RState& s, const SVtx& a, const SVtx& b, const SVtx& c) {
    ++s.tris_in;
    if (!a.loaded || !b.loaded || !c.loaded) return;
    ClipV poly[3] = {
        {a.cx, a.cy, a.cz, a.cw, a.s, a.t, (float)a.r, (float)a.g, (float)a.b, (float)a.a},
        {b.cx, b.cy, b.cz, b.cw, b.s, b.t, (float)b.r, (float)b.g, (float)b.b, (float)b.a},
        {c.cx, c.cy, c.cz, c.cw, c.s, c.t, (float)c.r, (float)c.g, (float)c.b, (float)c.a},
    };
    ClipV near_clipped[4];
    int mn = clip_near_plane(poly, 3, near_clipped);
    if (mn < 3) { ++s.tris_clipped; return; }
    ClipV clipped[5];
    int m = clip_far_plane(near_clipped, mn, clipped);
    if (m < 3) { ++s.tris_clipped; return; }
    ScreenV sv[5];
    for (int i = 0; i < m; ++i) project(s, clipped[i], sv[i]);
    bool drew = false;
    for (int i = 1; i + 1 < m; ++i)
        if (raster_screen_tri(s, sv[0], sv[i], sv[i + 1])) drew = true;
    if (drew) ++s.tris_drawn;
}

static void walk(RState& s, uint32_t start_addr, int depth) {
    if (depth > 12) return;
    uint32_t off;
    if (!resolve(start_addr, s.seg, &off)) return;
    for (uint32_t i = 0; i < 200000; ++i) {
        if (off + 8 > 0x00800000) return;
        uint32_t w0 = *(const uint32_t*)(s.rdram + off);
        uint32_t w1 = *(const uint32_t*)(s.rdram + off + 4);
        uint8_t  op = (w0 >> 24) & 0xFF;
        switch (op) {
            case G_MTX: {
                uint32_t maddr = w1 & 0xFFFFFFF8;
                uint32_t mphys;
                if (resolve(maddr, s.seg, &mphys)) {
                    Mat m; decode_n64_matrix(s.rdram, mphys, m);
                    uint8_t flags = (w0 >> 16) & 0xFF;
                    bool proj = (flags & 0x01) != 0;
                    bool load = (flags & 0x02) != 0;
                    bool push = (flags & 0x04) != 0;
                    if (proj) {
                        static const bool s_proj_probe = (std::getenv("AERO_PROJ_PROBE") != nullptr);
                        static int s_proj_probe_left = 24;
                        if (s_proj_probe && s_proj_probe_left > 0) {
                            --s_proj_probe_left;
                            AERO_LOG_DEBUG("projprobe", "G_MTX proj load=%d push=%d addr=0x%08X\n"
                                "  [%9.4f %9.4f %9.4f %9.4f]\n  [%9.4f %9.4f %9.4f %9.4f]\n"
                                "  [%9.4f %9.4f %9.4f %9.4f]\n  [%9.4f %9.4f %9.4f %9.4f]\n",
                                (int)load, (int)push, maddr,
                                m.m[0],  m.m[1],  m.m[2],  m.m[3],
                                m.m[4],  m.m[5],  m.m[6],  m.m[7],
                                m.m[8],  m.m[9],  m.m[10], m.m[11],
                                m.m[12], m.m[13], m.m[14], m.m[15]);
                        }
                        const float depth_scale = std::hypot(m.m[3], m.m[7], m.m[11]);
                        if (s_proj_probe && depth_scale > 0.0f) {
                            static int s_last_fov = -1, s_other_fov = -1;
                            const float height_scale = std::hypot(m.m[1], m.m[5], m.m[9]) / depth_scale;
                            const int fov = (int)std::lround(std::atan(1.0f / height_scale) * 360.0f / 3.14159265f);
                            if (fov != s_last_fov && fov != s_other_fov)
                                AERO_LOG_INFO("projprobe", "field of view %d degrees\n", fov);
                            if (fov != s_last_fov) s_other_fov = s_last_fov;
                            s_last_fov = fov;
                        }
                        if (load) s.proj = m; else mat_mul(s.proj, m, s.proj);
                    } else {
                        if (push && s.mv_top < 9) { s.mv_stack[s.mv_top + 1] = s.mv_stack[s.mv_top]; ++s.mv_top; }
                        if (load) s.mv_stack[s.mv_top] = m;
                        else { Mat r; mat_mul(r, m, s.mv_stack[s.mv_top]); s.mv_stack[s.mv_top] = r; }
                    }
                }
                break;
            }
            case G_POPMTX: {
                uint32_t n = w1 / 64; if (n == 0) n = 1;
                while (n-- && s.mv_top > 0) --s.mv_top;
                break;
            }
            case G_MOVEWORD: {
                uint8_t index = w0 & 0xFF;
                if (index == G_MW_SEGMENT) {
                    uint32_t segnum = (((w0 >> 8) & 0xFFFF) >> 2) & 0xF;
                    s.seg[segnum] = w1;
                } else if (index == 0x08) {
                    s.fog_mul = (int16_t)(w1 >> 16);
                    s.fog_off = (int16_t)(w1 & 0xFFFF);
                } else if (index == 0x02) {
                    s.num_lights = (int)((w1 & 0xFFFF) / 32) - 1;
                    if (s.num_lights < 0) s.num_lights = 0;
                    if (s.num_lights > 7) s.num_lights = 7;
                }
                break;
            }
            case G_MOVEMEM: {
                uint8_t mem_idx = (w0 >> 16) & 0xFF;
                if (mem_idx == 0x80) {
                    uint32_t vphys;
                    if (resolve(w1, s.seg, &vphys)) load_viewport(s, vphys);
                } else if (mem_idx >= 0x86 && mem_idx <= 0x94 && (mem_idx & 1) == 0) {
                    int slot = (mem_idx - 0x86) / 2;
                    uint32_t lphys;
                    if (slot < 8 && resolve(w1, s.seg, &lphys)) {
                        RState::Light& L = s.lights[slot];
                        L.r = rd_u8(s.rdram, lphys + 0) / 255.0f;
                        L.g = rd_u8(s.rdram, lphys + 1) / 255.0f;
                        L.b = rd_u8(s.rdram, lphys + 2) / 255.0f;
                        float dx = (float)(int8_t)rd_u8(s.rdram, lphys + 8);
                        float dy = (float)(int8_t)rd_u8(s.rdram, lphys + 9);
                        float dz = (float)(int8_t)rd_u8(s.rdram, lphys + 10);
                        float dl = std::sqrt(dx * dx + dy * dy + dz * dz);
                        if (dl > 1e-4f) { dx /= dl; dy /= dl; dz /= dl; }
                        L.dx = dx; L.dy = dy; L.dz = dz;
                        s.lights_loaded = true;
                    }
                }
                break;
            }
            case G_VTX: {
                uint32_t num = (w0 >> 10) & 0x3F;
                int v0 = (int)(((w0 >> 16) & 0xFF) >> 1);
                if (v0 < 0) v0 = 0;
                uint32_t vphys;
                if (resolve(w1, s.seg, &vphys)) {
                    bool lighting = (s.geom_mode & G_LIGHTING) != 0;
                    for (uint32_t k = 0; k < num; ++k) {
                        int slot = v0 + (int)k;
                        if (slot < 0 || slot >= 128) continue;
                        xform_vertex(s, vphys + k * 16, s.vtx[slot], lighting);
                        ++s.verts_loaded;
                    }
                }
                break;
            }
            case G_SETGEOMETRYMODE: s.geom_mode |= w1; break;
            case G_CLRGEOMETRYMODE: s.geom_mode &= ~w1; break;
            case G_TRI1: {
                int i0 = ((w1 >> 16) & 0xFF) / 2;
                int i1 = ((w1 >> 8) & 0xFF) / 2;
                int i2 = (w1 & 0xFF) / 2;
                if (i0 < 128 && i1 < 128 && i2 < 128)
                    raster_tri(s, s.vtx[i0], s.vtx[i1], s.vtx[i2]);
                break;
            }
            case G_TRI2: {
                int i0 = ((w0 >> 16) & 0xFF) / 2, i1 = ((w0 >> 8) & 0xFF) / 2, i2 = (w0 & 0xFF) / 2;
                int i3 = ((w1 >> 16) & 0xFF) / 2, i4 = ((w1 >> 8) & 0xFF) / 2, i5 = (w1 & 0xFF) / 2;
                if (i0 < 128 && i1 < 128 && i2 < 128) raster_tri(s, s.vtx[i0], s.vtx[i1], s.vtx[i2]);
                if (i3 < 128 && i4 < 128 && i5 < 128) raster_tri(s, s.vtx[i3], s.vtx[i4], s.vtx[i5]);
                break;
            }
            case G_QUAD: {
                int i0 = ((w0 >> 16) & 0xFF) / 2, i1 = ((w0 >> 8) & 0xFF) / 2, i2 = (w0 & 0xFF) / 2;
                int i3 = ((w1 >> 16) & 0xFF) / 2, i4 = ((w1 >> 8) & 0xFF) / 2, i5 = (w1 & 0xFF) / 2;
                if (i0 < 128 && i1 < 128 && i2 < 128) raster_tri(s, s.vtx[i0], s.vtx[i1], s.vtx[i2]);
                if (i3 < 128 && i4 < 128 && i5 < 128) raster_tri(s, s.vtx[i3], s.vtx[i4], s.vtx[i5]);
                break;
            }
            case G_SETTIMG: {
                s.timg_addr = w1;
                break;
            }
            case G_LOADTLUT: {
                s.tlut_addr = s.timg_addr;
                s.tlut_count = ((w1 >> 14) & 0x3FF) + 1;
                break;
            }
            case G_SETTILE: {
                uint8_t tile = (w1 >> 24) & 0x7;
                if (tile == 0) {
                    s.rt_fmt = (w0 >> 21) & 0x7;
                    s.rt_siz = (w0 >> 19) & 0x3;
                    s.rt_cmS = (w1 >> 8)  & 0x3;
                    s.rt_cmT = (w1 >> 18) & 0x3;
                }
                break;
            }
            case G_SETTILESIZE: {
                uint8_t tile = (w1 >> 24) & 0x7;
                if (tile == 0) {
                    uint32_t uls = (w0 >> 12) & 0xFFF, ult = w0 & 0xFFF;
                    uint32_t lrs = (w1 >> 12) & 0xFFF, lrt = w1 & 0xFFF;
                    s.rt_w = (lrs >= uls) ? ((lrs - uls) / 4 + 1) : 0;
                    s.rt_h = (lrt >= ult) ? ((lrt - ult) / 4 + 1) : 0;
                }
                break;
            }
            case G_TEXTURE: {
                s.tex_on = ((w0 & 0xFF) != 0);
                break;
            }
            case G_SETCOMBINE: {
                s.cc_w0 = w0; s.cc_w1 = w1;
                break;
            }
            case G_SETPRIMCOLOR: {
                s.prim_r = (w1 >> 24) & 0xFF; s.prim_g = (w1 >> 16) & 0xFF;
                s.prim_b = (w1 >> 8)  & 0xFF; s.prim_a = w1 & 0xFF;
                break;
            }
            case G_SETENVCOLOR: {
                s.env_r = (w1 >> 24) & 0xFF; s.env_g = (w1 >> 16) & 0xFF;
                s.env_b = (w1 >> 8)  & 0xFF; s.env_a = w1 & 0xFF;
                break;
            }
            case G_SETFOGCOLOR: {
                s.fog_r = (w1 >> 24) & 0xFF; s.fog_g = (w1 >> 16) & 0xFF;
                s.fog_b = (w1 >> 8)  & 0xFF;
                break;
            }
            case G_SETOTHERMODE_L: {
                uint32_t shift = (w0 >> 8) & 0xFF;
                uint32_t len   = (w0 & 0xFF);
                uint32_t mask;
                if (shift >= 32)                 mask = 0;
                else if (len == 0 || shift + len >= 32) mask = 0xFFFFFFFFu << shift;
                else                             mask = ((1u << len) - 1u) << shift;
                s.othermode_lo = (s.othermode_lo & ~mask) | (w1 & mask);
                break;
            }
            case G_RDPSETOTHERMODE: {
                s.othermode_lo = w1;
                break;
            }
            case G_DL: {
                bool branch = (((w0 >> 16) & 0xFF) != 0);
                if (branch) { start_addr = w1; if (!resolve(w1, s.seg, &off)) return; continue; }
                walk(s, w1, depth + 1);
                break;
            }
            case G_ENDDL: return;
            default: break;
        }
        off += 8;
    }
}

static bool write_bmp(const char* path, const Framebuffer& fb) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    int row_bytes = fb.W * 3;
    int pad = (4 - (row_bytes % 4)) % 4;
    uint32_t img_size = (uint32_t)((row_bytes + pad) * fb.H);
    uint32_t file_size = 54 + img_size;
    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    *(uint32_t*)(hdr + 2) = file_size;
    *(uint32_t*)(hdr + 10) = 54;
    *(uint32_t*)(hdr + 14) = 40;
    *(int32_t*)(hdr + 18) = fb.W;
    *(int32_t*)(hdr + 22) = fb.H;
    *(uint16_t*)(hdr + 26) = 1;
    *(uint16_t*)(hdr + 28) = 24;
    *(uint32_t*)(hdr + 34) = img_size;
    std::fwrite(hdr, 1, 54, f);
    std::unique_ptr<uint8_t[]> row = std::make_unique<uint8_t[]>(row_bytes + pad);
    for (int i = 0; i < pad; ++i) row[row_bytes + i] = 0;
    for (int y = fb.H - 1; y >= 0; --y) {
        for (int x = 0; x < fb.W; ++x) {
            int idx = y * fb.W + x;
            row[x * 3 + 0] = fb.rgb[idx * 3 + 2];
            row[x * 3 + 1] = fb.rgb[idx * 3 + 1];
            row[x * 3 + 2] = fb.rgb[idx * 3 + 0];
        }
        std::fwrite(row.get(), 1, row_bytes + pad, f);
    }
    std::fclose(f);
    return true;
}

struct RenderStats {
    uint32_t verts_loaded, tris_in, tris_drawn, tris_clipped, pixels, tex_pixels;
    uint32_t fog_pixels;
    int16_t  fog_mul, fog_off;
    uint8_t  fog_r, fog_g, fog_b;
    bool vp_from_dl;
};

static RenderStats render_into(Framebuffer& fb, const uint8_t* rdram, const OSTask* t) {
    fb.clear();
    RState s;
    s.rdram = rdram;
    s.fb = &fb;
    mat_identity(s.proj);
    for (int i = 0; i < 10; ++i) mat_identity(s.mv_stack[i]);
    for (int i = 0; i < 128; ++i) s.vtx[i].loaded = false;
    set_viewport_default(s);
    uint32_t dl_addr = (uint32_t)(int32_t)t->t.data_ptr;
    walk(s, dl_addr, 0);
    return { s.verts_loaded, s.tris_in, s.tris_drawn, s.tris_clipped, s.pixels, s.tex_pixels,
             s.fog_pixels, s.fog_mul, s.fog_off, s.fog_r, s.fog_g, s.fog_b, s.vp_set };
}

}

class HeadlessRendererContext : public ultramodern::renderer::RendererContext {
public:
    HeadlessRendererContext() {
        setup_result = ultramodern::renderer::SetupResult::Success;
        chosen_api = ultramodern::renderer::GraphicsApi::Auto;
    }

    bool valid() override { return true; }
    bool update_config(const ultramodern::renderer::GraphicsConfig&,
                       const ultramodern::renderer::GraphicsConfig&) override { return true; }
    void enable_instant_present() override {}
    void send_dummy_workload(uint32_t) override {}
    void send_dl(const OSTask* t) override {
        static int count = 0;
        ++count;
        if (t && g_aero_rdram) {
        }
        if (count == 1) {
            AERO_LOG_INFO("gfx", "first OSTask submitted to renderer (send_dl); task type=%u\n",
                         t ? (unsigned)t->t.type : 0u);
        }
        static const bool s_inspect = (std::getenv("AERO_DL_INSPECT") != nullptr);
        if (s_inspect && t && g_aero_rdram) {
            static bool s_done = false;
            if (!s_done) {
                const char* se = std::getenv("AERO_DL_INSPECT_STATE");
                int target = se ? std::atoi(se) : 8;
                int state = aero_state_unmapped();
                if (state >= target) {
                    AERO_LOG_DEBUG("dl-inspect", "state=%d (>= target %d), send_dl #%d\n",
                                 state, target, count);
                    dlinspect::dump_summary(g_aero_rdram, t);
                    s_done = true;
                }
            }
        }
        static const char* s_race_dump = std::getenv("AERO_RACE_DL_DUMP");
        if (s_race_dump && t && g_aero_rdram) {
            static bool s_done = false;
            static int s_settle = 0;
            int state = aero_state_unmapped();
            static const char* s_dump_at = std::getenv("AERO_DL_DUMP_AT");
            if (s_dump_at != nullptr && !s_done && count >= std::atoi(s_dump_at)) {
                s_settle = 1000000; state = 8;
            }
            if (!s_done && state >= 8 && ++s_settle >= 400) {
                char path[512];
                std::snprintf(path, sizeof(path), "%s.txt", s_race_dump);
                uint32_t dl_addr = (uint32_t)(int32_t)t->t.data_ptr;
                if (std::FILE* f = std::fopen(path, "w")) {
                    std::fprintf(f, "# race DL dump send_dl=%d dl_addr=0x%08X state=%d\n",
                                 count, dl_addr, state);
                    uint32_t seg[16] = {0};
                    dlinspect::dump_walk(g_aero_rdram, dl_addr, seg, f, 0);
                    std::fclose(f);
                    std::snprintf(path, sizeof(path), "%s.bin", s_race_dump);
                    if (std::FILE* rf = std::fopen(path, "wb")) {
                        std::fwrite(g_aero_rdram, 1, 0x800000, rf);
                        std::fclose(rf);
                    }
                    AERO_LOG_DEBUG("racedl", "dumped DL @0x%08X + RDRAM to %s.{txt,bin}\n",
                                 dl_addr, s_race_dump);
                    s_done = true;
                }
            }
        }
        static const char* s_geomset = std::getenv("AERO_DL_GEOMSET");
        if (s_geomset && t && g_aero_rdram) {
            int stride = std::atoi(s_geomset);
            if (stride < 1) stride = 1;
            if (count % stride == 0) {
                uint32_t seg[16] = {0};
                dlinspect::GeomSet gs;
                dlinspect::geom_walk(g_aero_rdram, (uint32_t)(int32_t)t->t.data_ptr, seg, gs, 0);
                std::ostringstream line;
                line << "f=" << count << " tris=" << gs.tris << " vtx=" << gs.vtx
                     << " culls=" << gs.culls << " ndl=" << gs.ndl << " dls=";
                for (int i = 0; i < gs.ndl; ++i)
                    line << std::hex << std::setw(6) << std::setfill('0') << gs.dls[i]
                         << ",";
                line << " pgs=";
                for (int i = 0; i < gs.npg; ++i)
                    line << std::hex << std::setw(3) << std::setfill('0') << gs.pages[i]
                         << ",";
                line << "\n";
                AERO_LOG_DEBUG("geomset", "%s", line.str().c_str());
            }
        }
        static const bool s_sprite_trace = (std::getenv("AERO_MENU_DL_TRACE") != nullptr);
        if (s_sprite_trace && t && g_aero_rdram) {
            uint32_t seg[16] = {0};
            dlinspect::SpriteScan sc;
            uint32_t dl_addr = (uint32_t)(int32_t)t->t.data_ptr;
            dlinspect::sprite_scan(g_aero_rdram, dl_addr, seg, sc, 0);
            int scr = aero_menu_screen_unmapped();
            static int s_scr = -9999; static uint32_t s_count = 0xFFFFFFFF;
            static uint32_t s_cmds = 0;
            if (scr != s_scr || sc.count != s_count || sc.cmds != s_cmds) {
                s_cmds = sc.cmds;
                AERO_LOG_DEBUG("menudl", "send_dl #%d screen=%d sprite2d_count=%u cmds=%u texrects=%u (was scr=%d n=%u)\n",
                             count, scr, sc.count, sc.cmds, sc.texrects, s_scr, s_count);
                if (sc.count > 0) {
                    uint32_t seg2[16] = {0};
                    dlinspect::SpriteScan sv; sv.verbose = true;
                    dlinspect::sprite_scan(g_aero_rdram, dl_addr, seg2, sv, 0);
                }
                s_scr = scr; s_count = sc.count;
            }
            static const char* s_dump_env = std::getenv("AERO_MENU_DL_DUMP");
            static bool s_dumped = false;
            static int s_settle = 0;
            if (s_dump_env && !s_dumped && scr == std::atoi(s_dump_env) && ++s_settle >= 40) {
                char path[128];
                std::snprintf(path, sizeof(path), "dl_screen%d.txt", scr);
                if (std::FILE* f = std::fopen(path, "w")) {
                    std::fprintf(f, "# port DL dump screen=%d send_dl=%d dl_addr=0x%08X\n",
                                 scr, count, dl_addr);
                    uint32_t seg3[16] = {0};
                    dlinspect::dump_walk(g_aero_rdram, dl_addr, seg3, f, 0);
                    std::fclose(f);
                    AERO_LOG_DEBUG("menudl", "dumped DL @0x%08X to %s\n", dl_addr, path);
                    char rpath[128];
                    std::snprintf(rpath, sizeof(rpath), "rdram_screen%d.bin", scr);
                    if (std::FILE* rf = std::fopen(rpath, "wb")) {
                        std::fwrite(g_aero_rdram, 1, 0x800000, rf);
                        std::fclose(rf);
                        AERO_LOG_DEBUG("menudl", "dumped RDRAM to %s\n", rpath);
                    }
                    s_dumped = true;
                }
            }
        }
        if (t && g_aero_rdram) {
            if (!m_fb_ready) { m_fb.init(320, 240); m_fb_ready = true; }
            swrender::RenderStats rs = swrender::render_into(m_fb, g_aero_rdram, t);
            static const char* s_every_env = std::getenv("AERO_DL_RENDER_EVERY");
            static const int s_every = s_every_env ? std::atoi(s_every_env) : 0;
            if (!m_frame_captured || (s_every > 0 && count >= m_next_capture)) {
                const char* se = std::getenv("AERO_DL_RENDER_STATE");
                int target = se ? std::atoi(se) : 8;
                int state = aero_state_unmapped();
                if (state >= target) {
                    const char* out = std::getenv("AERO_DL_RENDER_OUT");
                    const char* base = out ? out : "dl_render_state8.bmp";
                    char pathbuf[512];
                    const char* path = base;
                    if (m_frame_captured && s_every > 0) {
                        std::snprintf(pathbuf, sizeof(pathbuf), "%s.%d.bmp", base, count);
                        path = pathbuf;
                    }
                    if (s_every > 0) m_next_capture = count + s_every;
                    bool ok = swrender::write_bmp(path, m_fb);
                    AERO_LOG_DEBUG("dl-render", "captured state=%d frame (send_dl #%d) -> %s (%s)\n"
                        "[dl-render]   verts_loaded=%u tris_in=%u drawn=%u clipped=%u pixels=%u tex_pixels=%u  viewport=%s\n"
                        "[dl-render]   fog: pixels=%u mul=%d off=%d color=(%u,%u,%u)\n",
                        state, count, path, ok ? "written" : "WRITE FAILED",
                        rs.verts_loaded, rs.tris_in, rs.tris_drawn, rs.tris_clipped, rs.pixels, rs.tex_pixels,
                        rs.vp_from_dl ? "from-DL" : "default",
                        rs.fog_pixels, (int)rs.fog_mul, (int)rs.fog_off, rs.fog_r, rs.fog_g, rs.fog_b);
                    m_frame_captured = true;
                }
            }
        }
        if (aero::config::harness_log() && count % 30 == 0) {
            AERO_LOG_DEBUG("gfx", "send_dl count=%d (pipeline sustained)\n", count);
        }
    }
    void update_screen() override {}
    void shutdown() override {}
    uint32_t get_display_framerate() const override { return 60; }
    float get_resolution_scale() const override { return 1.0f; }

private:
    swrender::Framebuffer m_fb;
    bool m_fb_ready = false;
    bool m_frame_captured = false;
    int  m_next_capture = 0;
};

std::unique_ptr<ultramodern::renderer::RendererContext>
create_render_context(uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle,
                      bool developer_mode) {
    g_aero_rdram = rdram;
    if (aero_rt64::enabled()) {
        auto rt64_ctx = aero_rt64::create_render_context(rdram, window_handle, developer_mode);
        if (rt64_ctx) {
            AERO_LOG_INFO("rt64", "RT64 renderer ACTIVE (default presenter)\n");
            return rt64_ctx;
        }
        AERO_LOG_ERROR("rt64", "RT64 setup failed -- falling back to headless swrender\n");
    }
    (void)window_handle;
    (void)developer_mode;
    return std::make_unique<HeadlessRendererContext>();
}

namespace selftest {

struct FakeMem {
    std::vector<uint8_t> buf;
    FakeMem() : buf(0x10000, 0) {}
    void w32(uint32_t off, uint32_t v) { *(uint32_t*)(buf.data() + off) = v; }
    void w16(uint32_t off, uint16_t v) { *(uint16_t*)(buf.data() + (off ^ 2)) = v; }
    void w8 (uint32_t off, uint8_t  v) { buf[off ^ 3] = v; }
};

struct TLight { uint8_t r, g, b; int8_t dx, dy, dz; };
static const TLight kL0  = {241, 254, 153, -11,  55, -101};
static const TLight kL1  = { 68,  68, 135,  11,  45,  101};
static const TLight kAmb = {  2,   2,   2,   0,   0,    0};

static void write_light(FakeMem& m, uint32_t off, const TLight& L) {
    m.w8(off + 0, L.r); m.w8(off + 1, L.g); m.w8(off + 2, L.b);
    m.w8(off + 4, L.r); m.w8(off + 5, L.g); m.w8(off + 6, L.b);
    m.w8(off + 8, (uint8_t)L.dx); m.w8(off + 9, (uint8_t)L.dy); m.w8(off + 10, (uint8_t)L.dz);
}

struct Lights { TLight first, second, ambient; };
struct Shade { int red, green, blue; };

static Shade run_case(const char* name, bool lit, bool rot_z90,
                      int8_t n0, int8_t n1, int8_t n2, const Lights& lights = {kL0, kL1, kAmb}) {
    FakeMem m;
    write_light(m, 0x2000, lights.first);
    write_light(m, 0x2010, lights.second);
    write_light(m, 0x2020, lights.ambient);
    static const int16_t kRotZ90[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (int i = 0; i < 16; ++i) {
        m.w16(0x2800 + i * 2, (uint16_t)kRotZ90[i]);
        m.w16(0x2800 + 32 + i * 2, 0);
    }
    static const int16_t kV[3][3] = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
    for (int v = 0; v < 3; ++v) {
        uint32_t off = 0x3000 + v * 16;
        m.w16(off + 0, (uint16_t)kV[v][0]); m.w16(off + 2, (uint16_t)kV[v][1]);
        m.w16(off + 4, (uint16_t)kV[v][2]); m.w16(off + 6, 0);
        m.w16(off + 8, 0); m.w16(off + 10, 0);
        m.w8(off + 12, (uint8_t)n0); m.w8(off + 13, (uint8_t)n1); m.w8(off + 14, (uint8_t)n2);
        m.w8(off + 15, 255);
    }
    const uint32_t cc_w0 = 0xFC000000u | (15u << 20) | (31u << 15) | (7u << 12) |
                           (7u << 9) | (15u << 5) | 31u;
    const uint32_t cc_w1 = (15u << 28) | (15u << 24) | (7u << 21) | (7u << 18) |
                           (4u << 15) | (7u << 12) | (4u << 9) | (4u << 6) | (7u << 3) | 4u;
    uint32_t p = 0x1000;
    auto cmd = [&](uint32_t w0, uint32_t w1) { m.w32(p, w0); m.w32(p + 4, w1); p += 8; };
    cmd(0xBC000002u, 0x80000060u);
    cmd(0x03860010u, 0x80002000u);
    cmd(0x03880010u, 0x80002010u);
    cmd(0x038A0010u, 0x80002020u);
    cmd(cc_w0, cc_w1);
    if (rot_z90) cmd(0x01020040u, 0x80002800u);
    if (lit) cmd(0xB7000000u, 0x00020000u);
    cmd(0x04000C2Fu, 0x80003000u);
    cmd(0xBF000000u, 0x00000204u);
    cmd(0xB8000000u, 0x00000000u);

    swrender::Framebuffer fb;
    fb.init(320, 240);
    OSTask task{};
    task.t.type = 1;
    task.t.data_ptr = (int32_t)0x80001000u;
    swrender::RenderStats rs = swrender::render_into(fb, m.buf.data(), &task);
    int idx = (120 * fb.W + 160) * 3;
    std::printf("[light-selftest] case=%s rgb=(%u,%u,%u) tris_drawn=%u pixels=%u\n",
                name, fb.rgb[idx + 0], fb.rgb[idx + 1], fb.rgb[idx + 2],
                rs.tris_drawn, rs.pixels);
    return {fb.rgb[idx + 0], fb.rgb[idx + 1], fb.rgb[idx + 2]};
}

static Lights lights_from(const aero::craft_light::Settings& s) {
    return {{s.color[0], s.color[1], s.color[2], s.direction[0], s.direction[1], s.direction[2]},
            {s.second_color[0], s.second_color[1], s.second_color[2],
             s.second_direction[0], s.second_direction[1], s.second_direction[2]},
            {s.ambient[0], s.ambient[1], s.ambient[2], 0, 0, 0}};
}

struct Look { int contrast, hue_shift; };

static Look measure_look(const char* name, const Lights& lights) {
    static const int8_t kNormals[][3] = {{40, 110, 45}, {-90, 0, -90}, {0, -127, 0}, {-127, 0, 0}, {0, 0, -127}};
    int darkest = 255 * 3, brightest = 0, hue = 0;
    for (const auto& n : kNormals) {
        const Shade shade = run_case(name, true, false, n[0], n[1], n[2], lights);
        const int light = shade.red + shade.green + shade.blue;
        darkest = std::min(darkest, light);
        brightest = std::max(brightest, light);
        hue = std::max(hue, std::abs(shade.red - shade.blue));
    }
    return {brightest - darkest, hue};
}

static bool check_craft_lighting() {
    using namespace aero::craft_light;
    const Settings base{{80, 80, 80}, {190, 190, 190}, {40, 110, 45}, {0, 0, 0}, {0, 0, 0}};
    CraftState state;
    state.course_color = base.color;
    const Look off = measure_look("craft_off", lights_from(base));
    const Look lit = measure_look("craft_reflective", lights_from(CraftLight().apply(base, state)));
    const bool pass = lit.contrast > off.contrast && lit.hue_shift > off.hue_shift + 20;
    std::printf("[light-selftest] craft lighting: contrast %d to %d, hue shift %d to %d: %s\n",
                off.contrast, lit.contrast, off.hue_shift, lit.hue_shift, pass ? "PASS" : "FAIL");
    return pass;
}

}

int run_lighting_selftest() {
    selftest::run_case("unlit_passthrough", false, false, (int8_t)(uint8_t)200,
                       (int8_t)(uint8_t)100, (int8_t)50);
    selftest::run_case("n_along_L0",  true, false, -11, 55, -101);
    selftest::run_case("n_along_L1",  true, false,  11, 45,  101);
    selftest::run_case("n_back_both", true, false,   0, -128,  0);
    selftest::run_case("rotz90_n_plus_x", true, true, 127, 0, 0);
    const bool pass = selftest::check_craft_lighting();
    std::printf("[light-selftest] done\n");
    return pass ? 0 : 1;
}

}
