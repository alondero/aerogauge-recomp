static gpr render_state(void) { return GUEST(0x8008B840u, 0x8008B3E0u); }
static gpr game_frame(unsigned index) { return GUEST(0x8016C518u, 0x80169518u) + index * 0x18BE0; }
static uint32_t random_in_flight(void) { return PICK(0, 0, 1, 1, 2, 3, 0xFFFFFFFF); }
static uint32_t random_framebuffer(void) { return below(3); }
static uint32_t random_scene_id(void) { return PICK(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 10, 0xFFFFFFFF); }

static void prepare_frames(recomp_context* ctx) {
    const gpr state = render_state();
    randomize(state, 0x74, random_word);
    MEM_W(0xC, state) = (int32_t)PICK(0, 1, 1, 1, 2);
    MEM_W(0x10, state) = (int32_t)random_in_flight();
    MEM_W(0x14, state) = (int32_t)below(2);
    MEM_W(0x18, state) = (int32_t)PICK(0, 1);
    MEM_W(0x1C, state) = (int32_t)random_framebuffer();
    MEM_W(0x70, state) = (int32_t)random_flag_word();
    for (unsigned i = 0; i < 2; ++i) {
        randomize(game_frame(i), 0x60, random_word);
        randomize(game_frame(i) + 0x18BB8, 0x28, random_word);
        watch(game_frame(i), 0x60);
        watch(game_frame(i) + 0x18BB8, 0x28);
    }
    watch(state, 0x74);
    ctx->r4 = game_frame(below(2));
    if (below(2)) return;
    mutate(state + 0x10, 4, random_in_flight);
    mutate(state + 0x1C, 4, random_framebuffer);
    mutate(state + 4, 4, random_word);
    mutate(ctx->r4 + 0x18BD8, 4, random_word);
}

static void prepare_frame_list(recomp_context* ctx) {
    const gpr scene = GUEST(0x8013FF80u, 0x8013D000u);
    prepare_frames(ctx);
    randomize(command_holder(), 0x10, random_word);
    MEM_W(0, scene) = (int32_t)random_scene_id();
    MEM_W(4, scene) = (int32_t)rnd();
    MEM_B(0, GUEST(0x80092D40u, 0x80090CA0u)) = (int8_t)PICK(0, 0, 1);
    watch(command_holder(), 0x10);
    watch(scene, 8);
    mutate(scene, 4, random_scene_id);
}

static void prepare_task(recomp_context* ctx) {
    prepare_frames(ctx);
    ctx->r5 = FIXED(rnd() & 0xFFFF);
    ctx->r6 = PICK(5, 6, 7, 8);
    MEM_W(0, GUEST(0x801AAAF0u, 0x801A7B10u)) = (int32_t)rnd();
}

static void prepare_clear(recomp_context* ctx) {
    prepare_frames(ctx);
    ctx->r5 = FIXED(OBJECTS);
    ctx->r6 = FIXED(rnd());
    MEM_W(0, ctx->r5) = (int32_t)DISPLAY_LIST;
    watch(FIXED(DISPLAY_LIST), 0x200);
}

static void prepare_list(recomp_context* ctx) {
    prepare_clear(ctx);
    ctx->r4 = ctx->r5;
    ctx->r5 = PICK(0, 1, 2, 3, 6, 7, 0xFF);
}

static void prepare_segment(recomp_context* ctx) {
    prepare_frames(ctx);
    ctx->r4 = FIXED(below(4) ? below(18) : PICK(0, 15, 16, 0xFFFFFFFF, 0x80000000));
    ctx->r5 = FIXED(rnd());
}

#define FRAME_CASES(X) \
    X(8001E4E0, 8001ED60, aero_init_render_frames, prepare_frames, no_seams, 40, 0) \
    X(8001E540, 8001EDC0, aero_render_game_frame, prepare_frames, no_seams, 800, 0) \
    X(8001E8D8, 8001F178, aero_build_frame_display_list, prepare_frame_list, no_seams, 800, 1) \
    X(8001EB1C, 8001F3C8, aero_submit_graphics_task, prepare_task, no_seams, 200, 0) \
    X(8001EC78, 8001F524, aero_clear_frame_buffers, prepare_clear, no_seams, 100, 0) \
    X(8001F150, 8001F9F0, aero_set_segment, prepare_segment, no_seams, 300, 0) \
    X(8001F174, 8001FA14, aero_begin_display_list, prepare_list, no_seams, 200, 0) \
    X(8001F2BC, 8001FB5C, aero_end_display_list, prepare_list, no_seams, 40, 0) \
    X(8001F2E8, 8001FB88, aero_emit_clip_ratio, prepare_list, no_seams, 200, 0)
