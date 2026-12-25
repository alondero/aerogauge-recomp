#define NODE_AREA (OBJECTS + 0x1000)
#define NODE_AT(index) FIXED(NODE_AREA + (index) * 0x100)
enum { NODE_TOTAL = 8 };

static gpr command_holder(void) { return GUEST(0x8016C508u, 0x80169508u); }

static void prepare_command_output(void) {
    MEM_W(0, command_holder()) = (int32_t)DISPLAY_LIST;
    watch(command_holder(), 0x10);
    watch(FIXED(DISPLAY_LIST), 0x800);
}

static void prepare_material(recomp_context* ctx) {
    prepare_command_output();
    ctx->r4 = FIXED(rnd());
}

static void prepare_colors(recomp_context* ctx) {
    ctx->r4 = FIXED(OBJECTS);
    ctx->r5 = FIXED(OBJECTS + 5);
    for (unsigned i = 0; i < 4; ++i) {
        MEM_B(i, ctx->r4) = MEM_B(i, ctx->r5) = (int8_t)rnd();
    }
    if (below(3) != 0) MEM_B(below(4), ctx->r5) ^= (int8_t)(1 << below(8));
}

static gpr prepare_hud_state(void) {
    const gpr state = GUEST(0x8019DDF0u, 0x8019ADF0u);
    randomize(state, 0x260, random_word);
    watch(state, 0x260);
    return state;
}

static void prepare_viewport(recomp_context* ctx) {
    prepare_hud_state();
    ctx->r4 = FIXED(OBJECTS);
    ctx->r5 = below(4);
    randomize(FIXED(OBJECTS), 0x100, random_word);
}

static void prepare_orientation(recomp_context* ctx) {
    canonical_nans = 1;
    ctx->r4 = FIXED(OBJECTS);
    randomize(ctx->r4, 0x40, random_float);
}

static uint32_t random_node_flags(void) { return rnd() & PICK(0xFFFF, 0xFEFF, 0xFEFF, 0xFECF); }
static uint32_t random_node_material(void) { return PICK(0x18D0, 0x18E1, 0x18E2); }
static uint32_t random_billboard(void) { return PICK(0, 0, 1, 2, 4, 5, 6); }
static uint32_t random_node_light(void) { return PICK(0, 1, 7, 19, 20, 0xFF, 0x7F); }
static uint32_t random_optional(void) { return below(2) ? 0 : rnd(); }
static uint32_t random_last_node(void) { return below(2) ? 0 : (uint32_t)NODE_AT(NODE_TOTAL - 1); }

static void prepare_nodes(recomp_context* ctx) {
    const gpr state = prepare_hud_state();
    const unsigned first = below(NODE_TOTAL);
    prepare_command_output();
    randomize(command_holder() + 4, 12, random_word);
    MEM_W(4, command_holder()) = (int32_t)(OBJECTS + 0x3000);
    MEM_W(8, command_holder()) = (int32_t)(OBJECTS + 0x4000);
    MEM_W(0xC, command_holder()) = (int32_t)(OBJECTS + 0x5000);
    randomize(FIXED(NODE_AREA), NODE_TOTAL * 0x100, random_word);
    randomize(FIXED(OBJECTS), 0x800, random_word);
    MEM_H(0x10, state) = (int16_t)random_node_material();
    MEM_B(0x16, state) = (int8_t)random_node_light();
    for (unsigned i = 0; i < 2; ++i) {
        const uint32_t near = PICK(0, 900, 990, rnd());
        MEM_W(0xFC + i * 12, state) = (int32_t)near;
        MEM_W(0x100 + i * 12, state) = (int32_t)(near + PICK(1, 10, 100, 128000, 0x80000000, 0xFFFFFFFF));
    }
    for (unsigned i = 0; i < NODE_TOTAL; ++i) {
        const gpr node = NODE_AT(i);
        MEM_H(4, node) = (int16_t)random_node_flags();
        MEM_H(6, node) = (int16_t)random_node_material();
        MEM_B(8, node) = (int8_t)random_billboard();
        MEM_B(9, node) = (int8_t)PICK(0, 1, 0xFF, 0x80);
        MEM_B(0xA, node) = (int8_t)random_node_light();
        MEM_W(0x9C, node) = (int32_t)random_optional();
        MEM_W(0xA0, node) = below(2) ? 0 : (int32_t)NODE_AT(below(NODE_TOTAL));
        MEM_W(0xA4, node) = i + 1 == NODE_TOTAL || below(4) == 0
            ? 0 : (int32_t)NODE_AT(i + 1 + below(NODE_TOTAL - i - 1));
        for (unsigned list = 0; list < 3; ++list) MEM_W(0xAC + list * 4, node) = (int32_t)random_optional();
    }
    ctx->r4 = NODE_AT(first);
    watch(FIXED(NODE_AREA), NODE_TOTAL * 0x100);
    mutate(NODE_AT(first) + 4, 2, random_node_flags);
    mutate(NODE_AT(first) + 6, 2, random_node_material);
    mutate(NODE_AT(first) + 8, 1, random_billboard);
    mutate(NODE_AT(first) + 0xA, 1, random_node_light);
    mutate(NODE_AT(first) + 0x9C, 4, random_optional);
    mutate(NODE_AT(first) + 0xB0, 4, random_optional);
    if (first + 1 < NODE_TOTAL) {
        mutate(NODE_AT(first) + 0xA0, 4, random_last_node);
        mutate(NODE_AT(first) + 0xA4, 4, random_last_node);
    }
    mutate(state + 0x10, 2, random_node_material);
    mutate(state + 0x16, 1, random_node_light);
}

static void prepare_matrices(recomp_context* ctx) {
    prepare_nodes(ctx);
    ctx->r5 = ctx->r4;
    ctx->r4 = FIXED(OBJECTS + 0x100);
}

static void prepare_billboard(recomp_context* ctx) {
    prepare_nodes(ctx);
    MEM_B(8, ctx->r4) = (int8_t)PICK(0, 1, 1, 4, 4, 5);
}

static void prepare_render_frame(recomp_context* ctx) {
    const gpr state = prepare_hud_state();
    const gpr cursors = command_holder();
    MEM_W(0xC, cursors) = (int32_t)(OBJECTS + 0x5000);
    watch(cursors, 0x10);
    randomize(FIXED(OBJECTS), 0x1000, random_word);
    ctx->r4 = FIXED(OBJECTS + 0x6000);
    const unsigned objects = below(4), roots = below(5);
    MEM_W(0x23C, state) = objects ? (int32_t)OBJECTS : 0;
    for (unsigned i = 0; i < objects; ++i) {
        MEM_W(i * 0x300 + 0x29C, FIXED(OBJECTS)) =
            i + 1 < objects ? (int32_t)(OBJECTS + (i + 1) * 0x300) : 0;
    }
    MEM_W(0x240, state) = roots ? (int32_t)NODE_AT(0) : 0;
    for (unsigned i = 0; i < roots; ++i) {
        MEM_W(0xA8, NODE_AT(i)) = i + 1 < roots ? (int32_t)NODE_AT(i + 1) : 0;
    }
    watch(FIXED(OBJECTS), 0x1000);
    mutate(state + 0x110 + below(75) * 4, 4, random_word);
}

static uint32_t random_fade(void) { return PICK(0xFF, 0x80, 0, 1, 2, 15, 29, 30, 31, 127, below(31)); }
static uint32_t random_layer_mode(void) { return PICK(4, 5, 5, 6, 6); }
static uint32_t random_demo_flags(void) { return PICK(0, 0x1000, 0x1000, 0xFFFF); }
static void overlay_seams(void) {
    enum { CURSOR = STACK_TOP - 4 };
    if (seam_count == 0) {
        for (unsigned i = 0; i < call_count; ++i) {
            REQUIRE(native_calls[i].address != AERO_ADDR(0x8001F790u, 0x80020048u));
        }
        return;
    }
    REQUIRE(seam_count == 2);
    expect_seam(0, SEAM_PIN_LEFT_BEGIN, 0, FIXED(CURSOR));
    expect_seam(1, SEAM_PIN_LEFT_END, AERO_BRANCH(3, 2), FIXED(CURSOR));
}

static void prepare_overlays(recomp_context* ctx) {
    const gpr state = prepare_hud_state();
    const gpr race = GUEST(0x8013FC88u, 0x8013CD08u);
    const gpr phase = GUEST(0x8013FF88u, 0x8013D008u);
    const gpr setup = GUEST(0x8013FF90u, 0x8013D010u);
    const gpr player = GUEST(0x8008B210u, 0x8008ADC0u);
    const unsigned layer = below(4);
    ctx->r4 = FIXED(OBJECTS);
    ctx->r5 = state + 0x18 + layer * 0x38;
    MEM_W(0, ctx->r4) = (int32_t)DISPLAY_LIST;
    watch(FIXED(DISPLAY_LIST), 0x800);
    MEM_W(0, phase) = (int32_t)PICK(3, 4, 4);
    MEM_H(0, player) = (int16_t)(below(3) ? layer : below(4));
    MEM_B(0, setup) = (int8_t)random_layer_mode();
    MEM_W(0, race) = (int32_t)PICK(0, 9, 10, 19, 20, 29, 30, 0xFFFFFFFF, rnd());
    MEM_H(4, race) = (int16_t)random_demo_flags();
    MEM_B(0x30, ctx->r5) = (int8_t)random_fade();
    MEM_B(0x31, ctx->r5) = (int8_t)random_fade();
    mutate(ctx->r5 + 0x30, 1, random_fade);
    mutate(ctx->r5 + 0x31, 1, random_fade);
    mutate(setup, 1, random_layer_mode);
    mutate(race + 4, 2, random_demo_flags);
}

#define NODE_CASES(X) \
    X(80018EA0, 80019930, aero_draw_layer_overlays, prepare_overlays, overlay_seams, 2000, 0) \
    X(80020EA8, 80021888, aero_colors_equal, prepare_colors, no_seams, 100, 1) \
    X(80021674, 80022064, aero_select_material, prepare_material, no_seams, 100, 0) \
    X(800216E0, 800220D8, aero_emit_geometry_mode, prepare_material, no_seams, 600, 0) \
    X(800222C0, 80022CE0, aero_prepare_render_frame, prepare_render_frame, no_seams, 200, 0) \
    X(800226AC, 800230F4, aero_build_node_matrices, prepare_matrices, no_seams, 1000, 0) \
    X(80022788, 800231DC, aero_build_layer_viewport, prepare_viewport, no_seams, 40, 0) \
    X(80022B40, 800235FC, aero_orient_billboards, prepare_orientation, no_seams, 400, 0) \
    X(80022C30, 80023700, aero_draw_node_tree, prepare_nodes, no_seams, 2000, 0) \
    X(80022FD0, 80023ADC, aero_emit_billboard_matrix, prepare_billboard, no_seams, 300, 0)
