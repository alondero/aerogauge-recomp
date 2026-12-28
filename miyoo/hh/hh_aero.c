/* hh_aero.c: what the shared runtime asks of the game: no static texture region (every texture is in N64 RAM), the
 * stage number for the log lines, test switches. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* gfx_pc.c's static-texel test: empty ranges (no texture lives in the executable) */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];

/* the "stage" in PERF/STALL/HITCH lines (the BK port's map): none yet */
int32_t hh_bk_map(void) { return 0; }
void hh_heap_check(void) {}

/* a test switch read once per name (cached by the literal's address) */
int hh_dbg_env(const char *name)
{
    static const char *names[16];
    static signed char vals[16];
    int i;
    for (i = 0; i < 16 && names[i]; i++)
        if (names[i] == name) return vals[i];
    {
        const char *e = getenv(name);
        int v = e && e[0] && e[0] != '0';
        if (i < 16) { names[i] = name; vals[i] = (signed char)v; }
        return v;
    }
}

/* AeroGauge's own devices. The game's Controller Pak file system is recompiled; its three routines that talk to the pak
 * (status, one 32-byte block read, one written) are answered here from an image file. The desktop port replaces the same
 * three in src/aero_pak.cpp. */
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "recomp.h"
#include "aero_hle.h"
#include "hh_xram.h"
#include "savestate.h"

const char *hh_plat_save_dir(void);

#define RET(v) (ctx->r2 = (gpr)(int64_t)(int32_t)(v))

/* ---- Controller Pak: a 32 KB image in <save dir>/mempak.mpk ---------------------------------------------------- */
#define PAK_SIZE 0x8000u
#define PAK_BLOCK 32u
static uint8_t sPak[PAK_SIZE] SAVESTATE_EXCLUDE; /* the player's saves: a state load never rolls them back */
static int sPakLoaded SAVESTATE_EXCLUDE, sPakDirty SAVESTATE_EXCLUDE;
static unsigned sPakDirtyVi SAVESTATE_EXCLUDE;
extern unsigned int hh_vicount;

/* A fresh pak as the game's file system code expects it (the image src/aero_pak.cpp makes): ID areas on pages 1, 3, 4 and 6 with their checksums, and two
 * inode tables whose checksum covers the low bytes of slots 5 to 127. The game does not format a blank pak itself. */
static void pak_format(void)
{
    static const uint8_t id_areas[4] = { 1, 3, 4, 6 };
    static const uint8_t serial[8] = { 0x00, 0x05, 0xA1, 0xB0, 0x05, 0x07, 0xC3, 0x39 };
    int a, h, page, slot;
    memset(sPak, 0, sizeof(sPak));
    for (a = 0; a < 4; a++) {
        uint8_t *p = sPak + id_areas[a] * 0x20u;
        uint16_t sum = 0, inv = 0;
        p[0x01] = 0x2A;
        memcpy(p + 0x04, serial, sizeof(serial));
        p[0x19] = 0x01; /* device id */
        p[0x1A] = 0x01; /* one bank */
        for (h = 0; h < 14; h++) {
            const uint16_t d = (uint16_t)(p[h * 2] << 8 | p[h * 2 + 1]);
            sum = (uint16_t)(sum + d);
            inv = (uint16_t)(inv + (uint16_t)~d);
        }
        p[0x1C] = (uint8_t)(sum >> 8); p[0x1D] = (uint8_t)sum;
        p[0x1E] = (uint8_t)(inv >> 8); p[0x1F] = (uint8_t)inv;
    }
    for (page = 1; page <= 2; page++) {
        uint32_t sum = 0;
        for (slot = 0; slot < 128; slot++)
            sPak[0x100 * page + slot * 2 + 1] = 0x03;
        for (slot = 5; slot < 128; slot++)
            sum += sPak[0x100 * page + slot * 2 + 1];
        sPak[0x100 * page + 1] = (uint8_t)sum;
    }
}

static void pak_path(char *out, size_t n, const char *suffix)
{
    snprintf(out, n, "%s/mempak.mpk%s", hh_plat_save_dir(), suffix);
}

static int pak_read(const char *path)
{
    FILE *f = fopen(path, "rb");
    size_t n;
    if (f == NULL)
        return 0;
    n = fread(sPak, 1, sizeof(sPak), f);
    fclose(f);
    return n == sizeof(sPak);
}

static void pak_load(void)
{
    char path[640], tmp[640];
    if (sPakLoaded)
        return;
    sPakLoaded = 1;
    pak_path(path, sizeof(path), "");
    pak_path(tmp, sizeof(tmp), ".tmp");
    if (pak_read(path))
        return;
    if (pak_read(tmp)) { /* a power cut between the two steps of a rename on vfat */
        rename(tmp, path);
        return;
    }
    pak_format();
}

/* The whole image to a temporary file, synced, then renamed over the old one and the folder synced: a power cut
 * leaves the old save or the new one, never a torn file. */
static void pak_flush(void)
{
    char path[640], tmp[640], dir[640], *slash;
    int fd, ok;
    pak_path(path, sizeof(path), "");
    pak_path(tmp, sizeof(tmp), ".tmp");
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "[pak] cannot write %s: %s\n", tmp, strerror(errno));
        return;
    }
    ok = write(fd, sPak, sizeof(sPak)) == (ssize_t)sizeof(sPak) && fsync(fd) == 0;
    if (ok)
        ok = rename(tmp, path) == 0 && fsync(fd) == 0;
    close(fd);
    if (!ok) {
        fprintf(stderr, "[pak] saving %s failed: %s\n", path, strerror(errno));
        return;
    }
    snprintf(dir, sizeof(dir), "%s", path);
    if ((slash = strrchr(dir, '/')) != NULL) {
        *slash = 0;
        if ((fd = open(dir, O_RDONLY)) >= 0) {
            fsync(fd);
            close(fd);
        }
    }
    sPakDirty = 0;
}

/* A save is a burst of 32-byte block writes: the file is written once the burst has been quiet for half a second. */
#define PAK_QUIET_VI 30
static void pak_tick(void)
{
    if (sPakDirty && hh_vicount - sPakDirtyVi >= PAK_QUIET_VI)
        pak_flush();
}
void hh_aero_pak_exit(void)
{
    if (sPakDirty)
        pak_flush();
}

/* (mq, channel, u16 block, buffer): port 1 holds the pak, the other ports are empty */
enum { PAK_OK = 0, PAK_NONE = 1 /* PFS_ERR_NOPACK */, PAK_FAIL = 4 /* PFS_ERR_CONTRFAIL */ };
#define PAK_LABEL_BLOCKS 7u /* blocks 1 to 6: written only when the caller asks for it (its fifth argument) */
#define PAK_BANK_SELECT 0x400u /* block 0x400 (pak address 0x8000): the bank register, not storage */

static int in_ram(uint32_t a, uint32_t size) { return a >= HH_RDRAM && a <= HH_RDRAM + HH_RDRAM_SIZE - size; }

void aero_pak_status(uint8_t *rdram, recomp_context *ctx) { RET((uint32_t)ctx->r5 == 0 ? PAK_OK : PAK_NONE); }

void aero_pak_read(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t block = (uint16_t)ctx->r6, buf = (uint32_t)ctx->r7;
    if ((uint32_t)ctx->r5 != 0) { RET(PAK_NONE); return; }
    if (block >= PAK_SIZE / PAK_BLOCK || !in_ram(buf, PAK_BLOCK)) { RET(PAK_FAIL); return; }
    pak_load();
    hh_xram_put(buf, sPak + block * PAK_BLOCK, PAK_BLOCK);
    RET(PAK_OK);
}

void aero_pak_write(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t block = (uint16_t)ctx->r6, buf = (uint32_t)ctx->r7, sp = (uint32_t)ctx->r29;
    if ((uint32_t)ctx->r5 != 0) { RET(PAK_NONE); return; }
    if (!in_ram(buf, PAK_BLOCK)) { RET(PAK_FAIL); return; }
    if (block > 0 && block < PAK_LABEL_BLOCKS) {
        if (!in_ram(sp, 0x14)) { RET(PAK_FAIL); return; }
        if (hh_rd32(sp + 0x10) != 1) { RET(PAK_OK); return; }
    }
    if (block == PAK_BANK_SELECT) { RET(hh_rd8(buf) == 0 ? PAK_OK : PAK_FAIL); return; }
    if (block >= PAK_SIZE / PAK_BLOCK) { RET(PAK_FAIL); return; }
    pak_load();
    hh_xram_get(sPak + block * PAK_BLOCK, buf, PAK_BLOCK);
    sPakDirty = 1;
    sPakDirtyVi = hh_vicount;
    RET(PAK_OK);
}

/* ---- the scheduler's audio backlog ------------------------------------------------------------------------------ */
/* The entry of the game's __scSchedule (0x80065240, a0 the OSSched), hooked by scripts/gen_miyoo_recomp.py. Retraces
 * delivered in a burst let the audio thread queue more tasks than the scheduler starts, and the stock one start per
 * append never drains them. Same rule as src/aero_audio_sched.c (docs/reference/audio.md, "Scheduler audio backlog"). */
#define SC_AUDIO_LIST_HEAD 0x264u
#define SC_DO_AUDIO 0x280u
void hh_aero_sched_entry(recomp_context *ctx)
{
    const uint32_t sc = (uint32_t)ctx->r4;
    if (!in_ram(sc, SC_DO_AUDIO + 4) || (sc & 3) != 0)
        return;
    if (hh_rd32(sc + SC_AUDIO_LIST_HEAD) != 0 && hh_rd32(sc + SC_DO_AUDIO) == 0)
        hh_wr32(sc + SC_DO_AUDIO, 1);
}

/* ---- the sound players' lost frame event ------------------------------------------------------------------------- */
/* The entry of the game's alEvtqNextEvent (0x8006A3A0, a0 the queue), hooked by scripts/gen_miyoo_recomp.py. Each player
 * keeps one frame event going: it queues the next as it takes one, and then takes events until one lies in the future.
 * A full queue drops what is queued, that event too, and an empty one answers "now" for ever: the audio thread never
 * comes back and the game stops. Events pile up when the sound falls behind the game (docs/reference/audio.md). So a
 * player that finds its queue empty gets its frame event back. */
#define EVQ_FREE 0x0u
#define EVQ_PENDING 0x8u
#define EV_NEXT 0x0u
#define EV_PREV 0x4u
#define EV_DELTA 0x8u
#define EV_TYPE 0xCu
#define PLAYER_HANDLER 0x8u
static const struct { uint32_t handler, queue, frame_time; uint16_t frame_event; } kPlayers[] = {
    { 0x80066F9Cu, 0x14u, 0x48u, 5 }, /* the sound effects' */
    { 0x8006983Cu, 0x48u, 0x5Cu, 9 }, /* the music's */
};
static unsigned sPostDrops;
void hh_aero_post_event_entry(recomp_context *ctx)
{
    const uint32_t q = (uint32_t)ctx->r4;
    if (hh_rd32(q + EVQ_FREE) == 0 && (sPostDrops++ & sPostDrops) == 0)
        fprintf(stderr, "[audio] vi %u: event for queue %08X dropped, %u so far\n", hh_vicount, (unsigned)q, sPostDrops);
}
void hh_aero_take_event_entry(recomp_context *ctx)
{
    static unsigned lost SAVESTATE_EXCLUDE;
    const uint32_t q = (uint32_t)ctx->r4;
    unsigned i;
    if (!in_ram(q, 0x10) || (q & 3) != 0 || hh_rd32(q + EVQ_PENDING) != 0)
        return;
    for (i = 0; i < sizeof(kPlayers) / sizeof(kPlayers[0]); i++) {
        const uint32_t player = q - kPlayers[i].queue, ev = hh_rd32(q + EVQ_FREE);
        uint32_t next;
        if (!in_ram(player, 0x60) || hh_rd32(player + PLAYER_HANDLER) != kPlayers[i].handler || ev == 0)
            continue;
        next = hh_rd32(ev + EV_NEXT);
        hh_wr32(q + EVQ_FREE, next);
        if (next != 0)
            hh_wr32(next + EV_PREV, q + EVQ_FREE);
        hh_wr32(ev + EV_NEXT, 0);
        hh_wr32(ev + EV_PREV, q + EVQ_PENDING);
        hh_wr32(ev + EV_DELTA, hh_rd32(player + kPlayers[i].frame_time));
        hh_wr32(ev + EV_TYPE, (uint32_t)kPlayers[i].frame_event << 16);
        hh_wr32(q + EVQ_PENDING, ev);
        if ((lost++ & lost) == 0) /* the 1st, 2nd, 4th ... */
            fprintf(stderr, "[audio] vi %u: a sound player's queue ran empty, restarted (%u so far)\n", hh_vicount, lost);
        return;
    }
}

/* ---- each retrace ------------------------------------------------------------------------------------------------ */
void hh_aero_vi_retrace(void)
{
    /* AERO_WATCH=<hex address> (tests): log each retrace at which that word of N64 RAM changed */
    static uint32_t addr = 1, last;
    pak_tick();
    if (addr == 1) { const char *e = getenv("AERO_WATCH"); addr = e ? (uint32_t)strtoul(e, NULL, 16) : 0; }
    if (addr != 0 && hh_rd32(addr) != last) {
        last = hh_rd32(addr);
        fprintf(stderr, "[watch] vi %u: %08X = %08X %08X\n", hh_vicount, (unsigned)addr, (unsigned)last, (unsigned)hh_rd32(addr + 4));
    }
}
