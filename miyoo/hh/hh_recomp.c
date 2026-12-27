/* hh_recomp.c: the recompiled game's runtime side -- the function lookup, the replaced libultra functions (hle_*:
 * arguments from the MIPS registers and stack, results back in v0/v1, into hh_os.c / hh_hw.c), the threads' MIPS
 * contexts, and what the recompiler leaves to a runtime (COP0, breaks, switch errors).
 *
 * N64 RAM: 8 MB at 0x80000000 (KSEG0) and the same pages at 0xA0000000 (KSEG1), in the recompiler's layout: every
 * 32-bit word in host order, so a halfword sits at addr ^ 2 and a byte at addr ^ 3. Game addresses are host pointers.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp.h"
#include "aero_hle.h"
#include "hh_xram.h"

/* ---- hh_os.c / hh_hw.c (libultra's types as plain pointers here: this file sees only recomp.h) ---------------- */
typedef void *P;
void osCreateMesgQueue(P mq, P msg, int32_t count);
int32_t osRecvMesg(P mq, P msg, int32_t flag);
int32_t osSendMesg(P mq, P msg, int32_t flag);
int32_t osJamMesg(P mq, P msg, int32_t flag);
void osSetEventMesg(uint32_t e, P mq, P msg);
void hh_os_create_thread(P t, int32_t id, uint32_t entry, uint32_t arg, uint32_t sp, int32_t pri);
void osStartThread(P t);
void osStopThread(P t);
void osDestroyThread(P t);
void osSetThreadPri(P t, int32_t pri);
int32_t osGetThreadPri(P t);
void osYieldThread(void);
uint64_t osGetTime(void);
void osSetTime(uint64_t t);
uint32_t osVirtualToPhysical(P addr);
int32_t osDpSetNextBuffer(P buf, uint64_t size);
void hh_os_post_event(uint32_t e);
uint32_t osGetCount(void);
int osSetTimer(P t, uint64_t countdown, uint64_t interval, P mq, P msg);
void osViSetMode(P mode);
void osViBlack(uint8_t on);
void osViSetSpecialFeatures(uint32_t f);
void osViSwapBuffer(P fb);
P osViGetCurrentFramebuffer(void);
P osViGetNextFramebuffer(void);
void osViSetEvent(P mq, P msg, uint32_t count);
void osSpTaskStartGo(P task);
void osSpTaskYield(void);
uint32_t osSpTaskYielded(P task);
uint32_t hh_ai_length_game(void);
int32_t osAiSetFrequency(uint32_t f);
int32_t osAiSetNextBuffer(P buf, uint32_t len);
int32_t hh_pi_dma(P mb, int32_t dir, uint32_t devAddr, uint32_t dram, uint32_t size, P mq);
void hh_cont_status_x(uint32_t status);
void hh_cont_read_x(uint32_t pad);
int32_t hh_eeprom_rw(int write, uint32_t block, uint32_t buf, int32_t n);
void hhSpinWait(void);
void hh_fatal(const char *fmt, ...) __attribute__((noreturn));

#define A0 ((uint32_t)ctx->r4)
#define A1 ((uint32_t)ctx->r5)
#define A2 ((uint32_t)ctx->r6)
#define A3 ((uint32_t)ctx->r7)
#define STK(o) ((uint32_t)hh_rd32((uint32_t)ctx->r29 + (o)))
#define PTR(x) ((P)(uintptr_t)(x))
#define RET(v) (ctx->r2 = (gpr)(int64_t)(int32_t)(v))

/* ---- the function table --------------------------------------------------------------------------------------- */
struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };
extern const struct hh_func_ent hh_func_table[];
extern const unsigned hh_func_count;

recomp_func_t *get_function(int32_t vram)
{
    uint32_t a = (uint32_t)vram;
    unsigned lo = 0, hi = hh_func_count;
    if (a >= 0xA0000000u && a < 0xC0000000u)
        a -= 0x20000000u;
    while (lo < hi) {
        unsigned m = (lo + hi) / 2;
        if (hh_func_table[m].vram < a) lo = m + 1;
        else hi = m;
    }
    if (lo < hh_func_count && hh_func_table[lo].vram == a)
        return hh_func_table[lo].fn;
    hh_fatal("call through a pointer to %08X: no function there", (unsigned)vram);
}

recomp_func_t *hh_lookup(uint32_t vram, recomp_context *ctx) { (void)ctx; return get_function((int32_t)vram); }

void hh_recomp_stub(uint32_t vram, recomp_context *ctx)
{
    hh_fatal("the game called %08X (a libultra internal the runtime does not provide), ra %08X", (unsigned)vram,
             (unsigned)ctx->r31);
}

void cop0_status_write(recomp_context *ctx, gpr value) { ctx->status_reg = (uint32_t)value; }
gpr cop0_status_read(recomp_context *ctx) { return (gpr)(int32_t)ctx->status_reg; }
void switch_error(const char *func, uint32_t vram, uint32_t jtbl)
{
    hh_fatal("switch out of its table in %s at %08X (table %08X)", func, (unsigned)vram, (unsigned)jtbl);
}
void do_break(uint32_t vram) { hh_fatal("break at %08X", (unsigned)vram); }
void recomp_syscall_handler(uint8_t *rdram, recomp_context *ctx, int32_t vram)
{
    (void)rdram; (void)ctx;
    hh_fatal("syscall at %08X", (unsigned)vram);
}
/* The boot idle thread ends in a branch to itself after it drops to priority 0: the kernel loop idles instead. */
void pause_self(uint8_t *rdram) { (void)rdram; for (;;) osStopThread(NULL); }
int32_t *section_addresses;

/* ---- threads -------------------------------------------------------------------------------------------------- */
/* A game thread's body (hh_os.c calls it on the thread's own host stack): a fresh MIPS context, the N64 stack, the
 * entry with its argument. Returning ends the thread as __osCleanupThread does. */
void hh_recomp_thread(uint32_t entry, uint32_t arg, uint32_t sp)
{
    static recomp_context zero;
    recomp_context c = zero;
    c.r4 = (gpr)(int64_t)(int32_t)arg;
    c.r29 = (gpr)(int64_t)(int32_t)sp;
    c.f_odd = &c.f0.u32h;
    c.mips3_float_mode = 0;
    c.status_reg = 0;
    get_function((int32_t)entry)((uint8_t *)(uintptr_t)HH_RDRAM, &c);
}

/* ---- the replaced libultra functions -------------------------------------------------------------------------
 * The addresses come from scripts/gen_syms_toml.py (LIBULTRA_NAMES); scripts/gen_miyoo_recomp.py names each one
 * hle_<libultra name>. The Controller Pak's three routines are in hh_aero.c. */
void hle_osCreateMesgQueue(uint8_t *rdram, recomp_context *ctx) { osCreateMesgQueue(PTR(A0), PTR(A1), (int32_t)A2); }
void hle_osRecvMesg(uint8_t *rdram, recomp_context *ctx) { RET(osRecvMesg(PTR(A0), PTR(A1), (int32_t)A2)); }
void hle_osSendMesg(uint8_t *rdram, recomp_context *ctx) { RET(osSendMesg(PTR(A0), PTR(A1), (int32_t)A2)); }
void hle_osJamMesg(uint8_t *rdram, recomp_context *ctx) { RET(osJamMesg(PTR(A0), PTR(A1), (int32_t)A2)); }
void hle_osSetEventMesg(uint8_t *rdram, recomp_context *ctx) { osSetEventMesg(A0, PTR(A1), PTR(A2)); }
void hle_osCreateThread(uint8_t *rdram, recomp_context *ctx)
{
    hh_os_create_thread(PTR(A0), (int32_t)A1, A2, A3, STK(16), (int32_t)STK(20));
}
void hle_osStartThread(uint8_t *rdram, recomp_context *ctx) { osStartThread(PTR(A0)); }
void hle_osSetThreadPri(uint8_t *rdram, recomp_context *ctx) { osSetThreadPri(PTR(A0), (int32_t)A1); }
void hle_osGetThreadPri(uint8_t *rdram, recomp_context *ctx) { RET(osGetThreadPri(PTR(A0))); }
void hle_osSetTimer(uint8_t *rdram, recomp_context *ctx)
{
    uint64_t countdown = ((uint64_t)A2 << 32) | A3, interval = ((uint64_t)STK(16) << 32) | STK(20);
    RET(osSetTimer(PTR(A0), countdown, interval, PTR(STK(24)), PTR(STK(28))));
}
void hle___osInitialize_common(uint8_t *rdram, recomp_context *ctx) {}
void hle_osGetCount(uint8_t *rdram, recomp_context *ctx) { RET(osGetCount()); }
void hle_osGetTime(uint8_t *rdram, recomp_context *ctx)
{
    const uint64_t t = osGetTime();
    RET(t >> 32);
    ctx->r3 = (gpr)(int64_t)(int32_t)t;
}
/* libultra's conversions to 64-bit integers (trunc.l, which N64Recomp does not translate); a negative number gives the
 * unsigned ones' largest value, as src/aero_runtime_library.c has it for the desktop */
static void ret_wide(recomp_context *ctx, int64_t v) { ctx->r2 = (gpr)(int32_t)(v >> 32); ctx->r3 = (gpr)(int32_t)v; }
void aero_double_to_s64(uint8_t *rdram, recomp_context *ctx) { ret_wide(ctx, (int64_t)ctx->f12.d); }
void aero_float_to_s64(uint8_t *rdram, recomp_context *ctx) { ret_wide(ctx, (int64_t)ctx->f12.fl); }
void aero_double_to_u64(uint8_t *rdram, recomp_context *ctx) { const int64_t v = (int64_t)ctx->f12.d; ret_wide(ctx, v < 0 ? -1 : v); }
void aero_float_to_u64(uint8_t *rdram, recomp_context *ctx) { const int64_t v = (int64_t)ctx->f12.fl; ret_wide(ctx, v < 0 ? -1 : v); }
void hle_osSetTime(uint8_t *rdram, recomp_context *ctx) { osSetTime((uint64_t)A0 << 32 | A1); }
void hle_osVirtualToPhysical(uint8_t *rdram, recomp_context *ctx) { RET(osVirtualToPhysical(PTR(A0))); }
void hle_osInvalDCache(uint8_t *rdram, recomp_context *ctx) {}
void hle_osWritebackDCache(uint8_t *rdram, recomp_context *ctx) {}

void hle_osViSetEvent(uint8_t *rdram, recomp_context *ctx) { osViSetEvent(PTR(A0), PTR(A1), A2); }

void hle_osCreateViManager(uint8_t *rdram, recomp_context *ctx) {}
void hle_osViSetMode(uint8_t *rdram, recomp_context *ctx) { osViSetMode(PTR(A0)); }
void hle_osViBlack(uint8_t *rdram, recomp_context *ctx) { osViBlack((uint8_t)A0); }
void hle_osViSetSpecialFeatures(uint8_t *rdram, recomp_context *ctx) { osViSetSpecialFeatures(A0); }
void hle_osViSwapBuffer(uint8_t *rdram, recomp_context *ctx) { osViSwapBuffer(PTR(A0)); }
void hle_osViGetCurrentFramebuffer(uint8_t *rdram, recomp_context *ctx) { RET((uintptr_t)osViGetCurrentFramebuffer()); }
void hle_osViGetNextFramebuffer(uint8_t *rdram, recomp_context *ctx) { RET((uintptr_t)osViGetNextFramebuffer()); }

void hle_osSpTaskLoad(uint8_t *rdram, recomp_context *ctx) {}
void hle_osSpTaskStartGo(uint8_t *rdram, recomp_context *ctx) { osSpTaskStartGo(PTR(A0)); }
void hle_osSpTaskYield(uint8_t *rdram, recomp_context *ctx) { osSpTaskYield(); }
void hle_osSpTaskYielded(uint8_t *rdram, recomp_context *ctx) { RET(osSpTaskYielded(PTR(A0))); }
void hle_osDpSetNextBuffer(uint8_t *rdram, recomp_context *ctx) { RET(osDpSetNextBuffer(PTR(A0), 0)); }

void hle_osAiGetLength(uint8_t *rdram, recomp_context *ctx) { RET(hh_ai_length_game()); }
void hle_osAiSetFrequency(uint8_t *rdram, recomp_context *ctx) { RET(osAiSetFrequency(A0)); }
void hle_osAiSetNextBuffer(uint8_t *rdram, recomp_context *ctx) { RET(osAiSetNextBuffer(PTR(A0), A1)); }

/* osPiStartDma(mb, pri, dir, devAddr, dram, size, mq) */
void hle_osPiStartDma(uint8_t *rdram, recomp_context *ctx)
{
    RET(hh_pi_dma(PTR(A0), (int32_t)A2, A3, STK(16), STK(20), PTR(STK(24))));
}
void hle_osCreatePiManager(uint8_t *rdram, recomp_context *ctx) {}

/* controllers: port 1 only */
void hle_osContInit(uint8_t *rdram, recomp_context *ctx) /* (mq, u8 *bitpattern, OSContStatus *) */
{
    hh_wr8(A1, 1);
    hh_cont_status_x(A2);
    RET(0);
}
void hle_osContStartReadData(uint8_t *rdram, recomp_context *ctx) { hh_os_post_event(5 /* OS_EVENT_SI */); RET(0); }
void hle_osContGetReadData(uint8_t *rdram, recomp_context *ctx) { hh_cont_read_x(A0); }

/* the 4 Kbit EEPROM: (mq, u8 block, u8 *buffer[, int nbytes]) */
void hle_osEepromProbe(uint8_t *rdram, recomp_context *ctx) { RET(1 /* EEPROM_TYPE_4K */); }
void hle_osEepromRead(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(0, A1 & 0xFF, A2, 8)); }
void hle_osEepromWrite(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(1, A1 & 0xFF, A2, 8)); }
void hle_osEepromLongRead(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(0, A1 & 0xFF, A2, (int32_t)A3)); }
void hle_osEepromLongWrite(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(1, A1 & 0xFF, A2, (int32_t)A3)); }

/* rumble: port 1 holds a Controller Pak and the Mini has no motor */
void hle_osMotorInit(uint8_t *rdram, recomp_context *ctx) { RET(11 /* PFS_ERR_DEVICE */); }
void hle_osMotorStart(uint8_t *rdram, recomp_context *ctx) { RET(5 /* PFS_ERR_INVALID */); }
void hle_osMotorStop(uint8_t *rdram, recomp_context *ctx) { RET(5 /* PFS_ERR_INVALID */); }

/* AERO_TRACE_FROM / AERO_TRACE_TO (VIs): the recompiled functions' entries (a0-a3) and returns (v0) in that window, for a
 * build whose code was generated with AERO_TRACE=1 */
void hh_trace_entry(const char *name, recomp_context *ctx)
{
    extern unsigned int hh_vicount;
    static long from = -2, to;
    if (from == -2) {
        from = getenv("AERO_TRACE_FROM") ? atol(getenv("AERO_TRACE_FROM")) : -1;
        to = getenv("AERO_TRACE_TO") ? atol(getenv("AERO_TRACE_TO")) : 0x7FFFFFFF;
    }
    if (from >= 0 && (long)hh_vicount >= from && (long)hh_vicount <= to)
        fprintf(stderr, "> %s %08X %08X %08X %08X\n", name, A0, A1, A2, A3);
}
void hh_trace_return(const char *name, recomp_context *ctx)
{
    extern unsigned int hh_vicount;
    static long from = -2, to;
    if (from == -2) {
        from = getenv("AERO_TRACE_FROM") ? atol(getenv("AERO_TRACE_FROM")) : -1;
        to = getenv("AERO_TRACE_TO") ? atol(getenv("AERO_TRACE_TO")) : 0x7FFFFFFF;
    }
    if (from >= 0 && (long)hh_vicount >= from && (long)hh_vicount <= to)
        fprintf(stderr, "< %s %08X\n", name, (unsigned)ctx->r2);
}
