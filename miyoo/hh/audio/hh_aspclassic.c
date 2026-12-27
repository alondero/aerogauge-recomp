/* hh_aspclassic.c: the classic audio microcode (aspMain, libultra abi.h without N_MICRO) in C, for the libultra al*
 * synthesizer. N64 RAM is the static recompiler's layout (each 32-bit word in host order: a halfword at a ^ 2, a byte
 * at a ^ 3); DMEM holds host s16 (the ADPCM stream's bytes at k ^ 1). LOADBUFF/SAVEBUFF/LOADADPCM/SETLOOP move
 * halfwords between the two, so the buffers the game sees are in N64 order. Commands keep the buffer state the microcode keeps (SETBUFF's in/out/count and its aux
 * outputs, SETVOL's volumes and ramps, the ADPCM book and loop). DMEM is a 4 KB byte array; samples in it are host
 * s16, and so are the state blocks in N64 RAM (only this file reads them). The audio heap's addresses come as K0 or
 * physical addresses, both reached through the RAM mapped at 0x80000000. Host side. */
#include <stdint.h>
#include <string.h>
#include <stdio.h>

typedef int16_t s16_t;
static uint8_t dmem[0x1000 + 64];
static struct {
    uint16_t in, out, count, dry_right, wet_left, wet_right;
    int16_t vol[2], target[2];
    int32_t rate[2];
    int16_t dry, wet;
    int16_t book[16][8 * 2];
    uint32_t loop;
} st;

/* The microcode's resample filter (64 phases x 4 taps) is part of the game's audio microcode data in the main segment:
 * found there at the first audio task by its hash (the table itself is not in this program), hh_resample_find. */
static int16_t resample_table[64][4];
static int resample_ready;
#define RS_HASH4 0x6e34b40a6b800cc8ULL
#define RS_HASH 0xa827e29ae0c602e3ULL

static inline void *ram(uint32_t a)
{
    if (a < 0x20000000u) a |= 0x80000000u;
    return (void *)(uintptr_t)a;
}
static inline int16_t rd16(uint32_t a) { return *(int16_t *)ram(a ^ 2); }
static inline void wr16(uint32_t a, int16_t v) { *(int16_t *)ram(a ^ 2) = v; }
static void load16(int16_t *d, uint32_t a, int n) { int i; for (i = 0; i < n; i++) d[i] = rd16(a + 2 * i); }
static void save16(uint32_t a, const int16_t *s, int n) { int i; for (i = 0; i < n; i++) wr16(a + 2 * i, s[i]); }
#if defined(__arm__) && defined(__ARM_FEATURE_SAT)
/* the ARM's saturating instruction (gcc 8 made two compares and branches of the C below): the same values */
static inline int16_t clamp16(int32_t v) { int32_t r; __asm__("ssat %0, #16, %1" : "=r"(r) : "r"(v)); return (int16_t)r; }
#else
static inline int16_t clamp16(int32_t v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : (int16_t)v; }
#endif
static inline int16_t *S(uint32_t a) { return (int16_t *)(dmem + (a & 0xFFE)); }

/* ADPCMDEC: the output starts with the 16 samples of the frame before (the state, or the loop's state), then the
 * decoded frames: libultra's alAdpcmPull steps over that frame (*outp += lastsam or ADPCMFSIZE samples) and resumes
 * mid-frame from it. Before TEST3 (and pw64 ALPHA11) the frames went at the output address itself, so every pull of every voice read
 * its sound 16 samples early and ended on up to 16 stale DMEM samples: a click per voice per audio frame (60+ a
 * second), heard as a buzzing, "distorted" low end. A header scale over 12 saturates there (the microcode's shift). */
static void adpcm(uint32_t flags, uint32_t state)
{
    int16_t *hist = ram(state), last[16];
    uint32_t in = st.in, out = st.out;
    int n = (st.count + 31) / 32, i, j, k;
    int16_t *o = S(out);
    if (flags & 1) memset(last, 0, sizeof last);
    else if (flags & 2) load16(last, st.loop, 16);
    else memcpy(last, hist, sizeof last);
    for (k = 0; k < 16; k++) S(out + 2 * k)[0] = last[k];
    o = S(out + 32);
    int16_t p2 = last[14], p1 = last[15];
    for (i = 0; i < n; i++) {
        uint8_t hdr = dmem[(in++ & 0xFFF) ^ 1];
        int scale = 1 << ((hdr >> 4) > 12 ? 12 : (hdr >> 4));
        const int16_t *bk = st.book[hdr & 0xF];
        for (j = 0; j < 2; j++) {
            int32_t ins[8], acc;
            for (k = 0; k < 8; k += 2) {
                uint8_t b = dmem[(in++ & 0xFFF) ^ 1];
                int a0 = (b >> 4) & 0xF, a1 = b & 0xF;
                if (a0 >= 8) a0 -= 16;
                if (a1 >= 8) a1 -= 16;
                ins[k] = a0 * scale;
                ins[k + 1] = a1 * scale;
            }
            for (k = 0; k < 8; k++) {
                int l;
                acc = bk[k] * p2 + bk[8 + k] * p1 + (ins[k] << 11);
                for (l = 0; l < k; l++) acc += bk[8 + k - 1 - l] * ins[l];
                o[k] = clamp16(acc >> 11);
            }
            p2 = o[6];
            p1 = o[7];
            for (k = 0; k < 8; k++) last[8 * j + k] = o[k];
            out += 16;
            o = S(out + 32);
        }
    }
    memcpy(hist, last, 32);
}

static void resample(uint32_t flags, uint32_t pitch, uint32_t state)
{
    int16_t *sv = ram(state);
    uint32_t ipos = (st.in >> 1) - 4, opos = st.out >> 1, accu = 0;
    int n = ((st.count + 15) & ~15) >> 1, i, k;
    int16_t *d = (int16_t *)dmem;
    pitch <<= 1;
    if (flags & 1) {
        for (k = 0; k < 4; k++) d[(ipos + k) & 0x7FF] = 0;
    } else {
        for (k = 0; k < 4; k++) d[(ipos + k) & 0x7FF] = sv[k];
        accu = (uint16_t)sv[5];
    }
    for (i = 0; i < n; i++) {
        const int16_t *lut = resample_table[(accu >> 10) & 0x3F];
        int32_t v = 0;
        for (k = 0; k < 4; k++) v += (d[(ipos + k) & 0x7FF] * lut[k] + 0x4000) >> 15; /* vmulf: each tap rounds */
        d[(opos++) & 0x7FF] = clamp16(v);
        accu += pitch;
        ipos += accu >> 16;
        accu &= 0xFFFF;
    }
    for (k = 0; k < 4; k++) sv[k] = d[(ipos + k) & 0x7FF];
    sv[5] = (int16_t)accu;
}

/* One sample into a bus, as the microcode's vmulf by 0x7FFF then vmacf: rounded; it stays inside 32 bits. */
static inline int16_t mix1(int32_t bus, int32_t s, int32_t gain)
{
    return clamp16((bus * 0x7FFF + s * gain + 0x4000) >> 15);
}

/* ENVMIXER. The volume is eight 16.16 lanes, one per sample of a group of eight: at A_INIT they lie on a line from the
 * start volume to volume * rate; after that every lane is multiplied by the rate for each further group, and the
 * integer part (not the fraction) stops at the target. The state is what the microcode keeps, 80 bytes: the left
 * lanes' integer and fraction halves, the right's, then the targets, rates and dry/wet gains. */
typedef struct {
    int16_t hi[8];
    uint16_t lo[8];
} EnvLanes;
typedef struct {
    EnvLanes v[2];
    int32_t rate[2]; /* 16.16 */
    int16_t target[2], dry, wet;
} EnvState;
typedef char env_state_size[sizeof(EnvState) <= 80 ? 1 : -1];

static inline void env_limit(EnvLanes *v, int32_t rate, int16_t target)
{
    int i;
    if ((rate >> 16) > 0) { /* vcl: the unsigned minimum */
        for (i = 0; i < 8; i++) if ((uint16_t)v->hi[i] >= (uint16_t)target) v->hi[i] = target;
    } else {                /* vge: the signed maximum */
        for (i = 0; i < 8; i++) if (v->hi[i] < target) v->hi[i] = target;
    }
}

static inline void env_set(EnvLanes *v, int i, int64_t acc) /* the halves of an accumulator, saturated */
{
    const int64_t top = acc >> 16;
    v->hi[i] = top > 32767 ? 32767 : top < -32768 ? -32768 : (int16_t)top;
    v->lo[i] = top > 32767 ? 0xFFFF : top < -32768 ? 0 : (uint16_t)acc;
}

static void envmixer(uint32_t flags, uint32_t state)
{
    EnvState *sv = ram(state), e;
    const int n = ((st.count >> 1) + 7) & ~7;
    int16_t *in = S(st.in);
    int16_t *bus[2][2] = { { S(st.out), S(st.dry_right) }, { S(st.wet_left), S(st.wet_right) } };
    int i, k, c;
    if (flags & 1) {
        e.dry = st.dry;
        e.wet = st.wet;
        for (c = 0; c < 2; c++) {
            const int32_t vol = st.vol[c];
            const int64_t d = (int64_t)vol * st.rate[c] - ((int64_t)vol << 16);
            e.rate[c] = st.rate[c];
            e.target[c] = st.target[c];
            for (k = 0; k < 8; k++) {
                const int32_t frac = k == 7 ? 0xFFFF : (k + 1) * 0x2000;
                env_set(&e.v[c], k, ((int64_t)vol << 16) + (((d & 0xFFFF) * frac) >> 16) + (d >> 16) * frac);
            }
        }
    } else {
        memcpy(&e, sv, sizeof e);
    }
    for (i = 0; i < n; i += 8) {
        for (c = 0; c < 2; c++) {
            EnvLanes *v = &e.v[c];
            if (i != 0 || !(flags & 1)) {
                const int32_t rh = e.rate[c] >> 16;
                const uint32_t rl = (uint16_t)e.rate[c];
                for (k = 0; k < 8; k++)
                    env_set(v, k, (int64_t)(((uint32_t)v->lo[k] * rl) >> 16) + (int64_t)v->hi[k] * rl
                                  + (int64_t)v->lo[k] * rh + (int64_t)((int32_t)v->hi[k] * rh) * 65536);
            }
            env_limit(v, e.rate[c], e.target[c]);
            for (k = 0; k < 8; k++) {
                const int32_t s = in[i + k];
                bus[0][c][i + k] = mix1(bus[0][c][i + k], s, clamp16((v->hi[k] * e.dry + 0x4000) >> 15));
                if (flags & 8)
                    bus[1][c][i + k] = mix1(bus[1][c][i + k], s, clamp16((v->hi[k] * e.wet + 0x4000) >> 15));
            }
        }
    }
    memcpy(sv, &e, sizeof e);
}

/* the pole filter (libultra reverb's low-pass sections): a 2-pole IIR over 8-sample frames with the table loaded by
 * LOADADPCM (h1 = first 8 coefficients, h2 = next 8); the last samples are kept at the state address */
static void polef(uint32_t flags, int16_t gain, uint32_t state)
{
    const int16_t *h1 = st.book[0];
    int16_t h2[8], h2g[8], *sv = ram(state);
    int16_t *src = S(st.in), *dst = S(st.out);
    int n = ((st.count + 15) & ~15) / 16, i, k;
    int16_t l1 = 0, l2 = 0;
    for (i = 0; i < 8; i++) { h2[i] = st.book[0][8 + i]; h2g[i] = (int16_t)(((int32_t)h2[i] * gain) >> 14); }
    if (!(flags & 1)) { l1 = sv[2]; l2 = sv[3]; }
    while (n-- > 0) {
        int16_t frame[8];
        memcpy(frame, src, sizeof frame);
        for (i = 0; i < 8; i++) {
            int32_t acc = frame[i] * gain + h1[i] * l1 + h2[i] * l2;
            for (k = 0; k < i; k++) acc += h2g[k] * frame[i - 1 - k];
            dst[i] = clamp16(acc >> 14);
        }
        l1 = dst[6];
        l2 = dst[7];
        src += 8;
        dst += 8;
    }
    memcpy(sv, dst - 4, 8);
}

static uint64_t rs_fnv(uint32_t a, int n)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    int i;
    for (i = 0; i < n; i++) { h ^= (uint16_t)rd16(a + 2 * i); h *= 0x100000001b3ULL; }
    return h;
}
static void hh_resample_find(void)
{
    uint32_t a;
    resample_ready = -1;
    for (a = 0x80000400u; a + 512 <= 0x80400000u; a += 8)
        if (rs_fnv(a, 4) == RS_HASH4 && rs_fnv(a, 256) == RS_HASH) {
            int i;
            for (i = 0; i < 256; i++) resample_table[i >> 2][i & 3] = rd16(a + 2 * i);
            resample_ready = 1;
            fprintf(stderr, "[audio] resample filter found at %08x\n", (unsigned)a);
            return;
        }
    fprintf(stderr, "[audio] resample filter not found in N64 RAM\n");
}

void hh_aspclassic_run(const uint32_t *cmd, int count)
{
    if (resample_ready == 0) hh_resample_find();
    int k, i;
    for (k = 0; k < count; k++, cmd += 2) {
        const uint32_t w0 = cmd[0], w1 = cmd[1];
        const uint32_t flags = (w0 >> 16) & 0xFF;
        switch (w0 >> 24) {
        case 1: adpcm(flags, w1); break;
        case 2: memset(dmem + (w0 & 0xFFF), 0, ((w1 & 0xFFFF) + 15) & ~15); break;
        case 3: envmixer(flags, w1); break;
        case 4: load16(S(st.in), w1, ((st.count + 7) & ~7) / 2); break;
        case 5: resample(flags, w0 & 0xFFFF, w1); break;
        case 6: save16(w1, S(st.out), ((st.count + 7) & ~7) / 2); break;
        case 8:
            if (flags & 8) { st.dry_right = w0 & 0xFFFF; st.wet_left = w1 >> 16; st.wet_right = w1 & 0xFFFF; }
            else { st.in = w0 & 0xFFFF; st.out = w1 >> 16; st.count = w1 & 0xFFFF; }
            break;
        case 9: {
            int c = (flags & 2) ? 0 : 1; /* A_LEFT */
            if (flags & 8) { st.dry = (int16_t)w0; st.wet = (int16_t)w1; }
            else if (flags & 4) st.vol[c] = (int16_t)w0;
            else { st.target[c] = (int16_t)w0; st.rate[c] = (int32_t)w1; }
            break;
        }
        case 10: memmove(dmem + ((w1 >> 16) & 0xFFF), dmem + (w0 & 0xFFF), (((w1 & 0xFFFF) + 15) & ~15)); break;
        case 11: load16(&st.book[0][0], w1, ((w0 & 0xFFFF) > sizeof st.book ? sizeof st.book : (w0 & 0xFFFF)) / 2); break;
        case 12: {
            int16_t g = (int16_t)w0, *in = S(w1 >> 16), *out = S(w1 & 0xFFFF);
            for (i = 0; i < st.count / 2; i++) out[i] = mix1(out[i], in[i], g);
            break;
        }
        case 13: {
            int16_t *l = S(w1 >> 16), *r = S(w1 & 0xFFFF), tmp[0x800];
            int n = st.count / 2;
            for (i = 0; i < n && 2 * i + 1 < 0x800; i++) { tmp[2 * i] = l[i]; tmp[2 * i + 1] = r[i]; }
            memcpy(S(st.out), tmp, (size_t)n * 4);
            break;
        }
        case 15: st.loop = w1; break;
        case 14: polef(flags, (int16_t)w0, w1); break;
        default: break; /* SPNOOP, SEGMENT */
        }
    }
}
