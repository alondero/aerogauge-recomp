#define ZONE_DATA (OBJECTS + 0x1000)
enum { ZONE_TOTAL = 8 };

static uint32_t section_group(unsigned zone) { return ZONE_DATA + 0x400 + zone * 0x80; }
static uint32_t object_group(unsigned zone) { return ZONE_DATA + 0x1000 + zone * 0x400; }
static uint32_t random_section_group(void) { return section_group(below(ZONE_TOTAL)); }
static uint32_t random_object_group(void) { return below(4) == 0 ? 0 : object_group(below(ZONE_TOTAL)); }
static uint32_t random_entry_flags(void) {
    return PICK(0, 0, 1, 1, 2, 3, 4, 8, 9, 15) | (rnd() & 0xFFF0);
}
static uint32_t random_view(void) { return VIEW + below(2) * 0x20; }

static void prepare_view(recomp_context* ctx) {
    const gpr camera = FIXED(OBJECTS);
    ctx->r4 = camera;
    randomize(camera, 0x20, random_word);
    randomize(FIXED(VIEW), 0x40, random_word);
    MEM_W(8, camera) = (int32_t)VIEW;
    MEM_H(4, FIXED(VIEW)) = (int16_t)below(64);
    MEM_H(0x24, FIXED(VIEW)) = (int16_t)below(64);
    watch(camera, 0x20);
    watch(FIXED(VIEW), 0x40);
}

static void prepare_zones(recomp_context* ctx) {
    const unsigned track = below(8);
    const gpr row = GUEST(0x8008B290u, 0x8008AE40u) + track * 0x14;
    const gpr map = FIXED(ZONE_DATA);
    const gpr visible = FIXED(ZONE_DATA + 0x100);
    const gpr sections = FIXED(ZONE_DATA + 0x200);
    const gpr objects = FIXED(ZONE_DATA + 0x300);
    prepare_view(ctx);
    MEM_B(0, GUEST(0x8013FF9Bu, 0x8013D01Bu)) = (int8_t)track;
    MEM_W(0, row) = (int32_t)map;
    MEM_W(4, row) = (int32_t)visible;
    MEM_W(8, row) = (int32_t)objects;
    MEM_W(0x10, row) = (int32_t)sections;
    MEM_W(0, GUEST(0x8013FF44u, 0x8013CFC4u)) = below(20) == 0 ? 0 : (int32_t)objects;
    randomize(FIXED(ZONE_DATA), 0x4000, random_word);
    for (unsigned i = 0; i < 64; ++i) MEM_B(i, map) = (int8_t)below(ZONE_TOTAL);
    for (unsigned i = 0; i < ZONE_TOTAL * 3; ++i) MEM_B(i, visible) = (int8_t)below(ZONE_TOTAL);
    for (unsigned zone = 0; zone < ZONE_TOTAL; ++zone) {
        const gpr section_list = FIXED(section_group(zone));
        const gpr object_list = FIXED(object_group(zone));
        MEM_W(zone * 4, sections) = (int32_t)section_list;
        MEM_W(zone * 4, objects) = (int32_t)random_object_group();
        const unsigned kind = below(4);
        const unsigned section_count = below(6), object_count = below(6);
        for (unsigned i = 0; i < 16; ++i) {
            MEM_W(i * 8, section_list) = i < section_count ? (int32_t)(rnd() | 4) : 0;
            MEM_H(i * 8 + 4, section_list) = (int16_t)(kind < 2 ? kind : random_entry_flags());
        }
        for (unsigned i = 0; i < 16; ++i) {
            MEM_W(i * 0x28, object_list) = i < object_count ? (int32_t)(rnd() | 4) : 0;
            MEM_H(i * 0x28 + 4, object_list) = (int16_t)random_entry_flags();
        }
    }
    watch(FIXED(ZONE_DATA), 0x400);
    mutate(ctx->r4 + 8, 4, random_view);
    mutate(sections + below(ZONE_TOTAL) * 4, 4, random_section_group);
    mutate(objects + below(ZONE_TOTAL) * 4, 4, random_object_group);
    mutate(FIXED(section_group(below(ZONE_TOTAL)) + 4), 2, random_entry_flags);
}

static void prepare_registration(recomp_context* ctx) {
    const gpr counter = FIXED(OBJECTS);
    const gpr entry = FIXED(OBJECTS + 0x40);
    ctx->r4 = counter;
    ctx->r5 = FIXED(VIEW + 0x100);
    ctx->r6 = entry;
    randomize(FIXED(OBJECTS), 0x100, random_word);
    randomize(FIXED(VIEW), 0x800, random_word);
    randomize(FIXED(STACK_TOP - 0x40), 0x40, random_word);
    MEM_W(0, counter) = (int32_t)PICK(0, 1, 2, 3, 5, 46, 47, 48);
    MEM_H(4, entry) = (int16_t)random_entry_flags();
    MEM_W(0x20, entry) = below(3) == 0 ? 0 : (int32_t)CALLBACK_THREE;
    watch(FIXED(OBJECTS), 0x100);
    watch(FIXED(VIEW), 0x800);
    mutate(counter, 4, random_waypoint);
    mutate(FIXED(VIEW + 0x104 + below(6) * 0xB8), 4, random_word);
}

static void prepare_node(recomp_context* ctx) {
    ctx->r4 = FIXED(OBJECTS);
    ctx->r5 = FIXED(rnd());
    randomize(FIXED(OBJECTS), 0xC0, random_word);
    watch(FIXED(OBJECTS), 0xC0);
}

static void prepare_camera(recomp_context* ctx) {
    prepare_view(ctx);
    const gpr path = GUEST(0x8013FF68u, 0x8013CFE8u);
    ctx->r5 = below(5) == 0 ? 0 : FIXED(VIEW + 0x20);
    if (below(6) == 0) MEM_W(8, ctx->r4) = 0;
    MEM_W(0, path) = (int32_t)(OBJECTS + 0x40);
    MEM_W(4, FIXED(OBJECTS + 0x40)) = (int32_t)rnd();
    MEM_B(0, GUEST(0x8013FF9Bu, 0x8013D01Bu)) = (int8_t)PICK(0, 1, 1, 2, 0xFF);
    MEM_W(0, GUEST(0x8010CA30u, 0x80109B20u)) = (int32_t)rnd();
    MEM_W(4, GUEST(0x8010CA30u, 0x80109B20u)) = (int32_t)rnd();
    watch(GUEST(0x8010CA30u, 0x80109B20u), 8);
    mutate(ctx->r4 + 8, 4, random_view);
}

static void section_seams(void) {
    REQUIRE(seam_count == 1);
    expect_seam(0, SEAM_COURSE_SECTIONS, 0, initial_a0);
}
static void object_seams(void) {
    const int loaded = MEM_W(0, GUEST(0x8013FF44u, 0x8013CFC4u)) != 0;
    REQUIRE(seam_count == (loaded ? 1u : 0u));
    if (loaded) expect_seam(0, SEAM_COURSE_OBJECTS, 0, initial_a0);
}

#define COURSE_CASES(X) \
    X(800062A0, 80006580, aero_attach_camera, prepare_camera, no_seams, 200, 0) \
    X(8000631C, 80006604, aero_update_camera_course, prepare_camera, no_seams, 400, 0) \
    X(80007150, 8000757C, aero_register_course_sections, prepare_zones, section_seams, 1500, 1) \
    X(80007310, 80007758, aero_register_course_objects, prepare_zones, object_seams, 1500, 1) \
    X(800077B4, 80007C38, aero_register_section_node, prepare_registration, no_seams, 500, 0) \
    X(800078A8, 80007D38, aero_reset_section_list, prepare_node, no_seams, 60, 0) \
    X(8000791C, 80007DA8, aero_register_object_node, prepare_registration, no_seams, 800, 0) \
    X(800204E0, 80020E30, aero_init_node, prepare_node, no_seams, 60, 0) \
    X(80020504, 80020E54, aero_reset_node, prepare_node, no_seams, 60, 0)
