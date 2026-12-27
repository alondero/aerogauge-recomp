#include "../miyoo/hh/gfx/gfx_pc.c"

static int shown;
static void nothing(void) {}
static void show(void) { shown++; }
static struct GfxWindowManagerAPI window = { .handle_events = nothing, .swap_buffers_begin = show, .swap_buffers_end = nothing };

int main(void) {
    gfx_wapi = &window;
    gfx_start_frame();
    if (shown != 0) { printf("FAIL: a picture was shown with none waiting\n"); return 1; }
    gfx_held = 1;
    gfx_start_frame();
    if (shown != 1 || gfx_held) { printf("FAIL: the waiting picture was shown %d times\n", shown); return 1; }
    return 0;
}
