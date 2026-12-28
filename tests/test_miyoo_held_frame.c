#include <sys/mman.h>
#include "../miyoo/hh/gfx/gfx_pc.c"

#define BUFFER 0x80200000u
#define OTHER_BUFFER 0x80240000u
#define BUFFER_BYTES (320 * 240 * 2)

static int shown, failures;
static void nothing(void) {}
static void show(void) { shown++; }
static struct GfxWindowManagerAPI window = { .handle_events = nothing, .swap_buffers_begin = show, .swap_buffers_end = nothing };

static void hold(void) {
    shown = 0;
    gfx_held = 1;
    gfx_cpu_draw_sum = gfx_cimg_sum(BUFFER);
}

static void check(const char *name, int want_shown, int want_waiting) {
    if (shown == want_shown && (gfx_held != 0) == want_waiting) return;
    printf("FAIL %s: shown %d times, waiting %d\n", name, shown, gfx_held);
    failures++;
}

int main(void) {
    uint32_t *picture = mmap((void *)(uintptr_t)BUFFER, BUFFER_BYTES, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (picture != (void *)(uintptr_t)BUFFER) { perror("mmap"); return 2; }
    gfx_wapi = &window;
    hh_cimg_addr = BUFFER;
    hh_cimg_w = 320;

    gfx_start_frame();
    check("new frame with none waiting", 0, 0);
    hold();
    gfx_start_frame();
    check("new frame", 1, 0);

    hold();
    gfx_vi_cpu_draw(BUFFER & 0x1FFFFFFFu);
    check("its own retrace, by physical address", 1, 0);
    gfx_vi_cpu_draw(BUFFER);
    check("a second retrace of the same picture", 1, 0);

    hold();
    picture[1000] ^= 0x00FF00FFu;
    gfx_vi_cpu_draw(BUFFER);
    check("the CPU drew on it", 1, 0);
    gfx_vi_cpu_draw(BUFFER);
    check("the CPU's change shown once", 1, 0);

    hold();
    gfx_vi_cpu_draw(OTHER_BUFFER);
    gfx_vi_cpu_draw(OTHER_BUFFER);
    check("two retraces of another buffer", 0, 1);
    gfx_vi_cpu_draw(OTHER_BUFFER);
    check("three retraces of another buffer", 1, 0);

    hold();
    gfx_in_frame = true;
    for (int i = 0; i < 5; i++) gfx_vi_cpu_draw(OTHER_BUFFER);
    check("retraces while a frame is drawn", 0, 1);
    return failures != 0;
}
