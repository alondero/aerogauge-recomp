static uint32_t random_phase(void) { return PICK(0, 1, 2, 3, 3, 3, 4, 5, 6, 7, 8); }
static uint32_t random_flag_word(void) { return PICK(0, 0, 1); }
static uint32_t random_race_mode(void) { return PICK(0, 2, 3, 4, 4, 5, 5, 6, 7, 8, 9, 0xFF); }
static uint32_t random_race_flags(void) { return rnd() & PICK(0xFFFF, 0xEFFF, 0xCFFF); }
static uint32_t random_cooldown(void) { return PICK(0, 0, 1, 1, 8, 0xFFFFFFFF); }

static void prepare_lifecycle(recomp_context* ctx) {
    (void)ctx;
    const gpr views = GUEST(0x8013FC70u, 0x8013CCF0u);
    const gpr race = GUEST(0x8013FC88u, 0x8013CD08u);
    const gpr phase = GUEST(0x8013FF88u, 0x8013D008u);
    const gpr setup = GUEST(0x8013FF90u, 0x8013D010u);
    const gpr path = GUEST(0x8013FF68u, 0x8013CFE8u);
    const gpr launched = GUEST(0x8008B1F0u, 0x8008ADA0u);
    const gpr cooldown = GUEST(0x8008B204u, 0x8008ADB4u);
    const gpr finish_wait = GUEST(0x8008B20Cu, 0x8008ADB8u);
    const gpr hud = GUEST(0x8019DDF0u, 0x8019ADF0u);
    const gpr cars = GUEST(0x8013FFB0u, 0x8013D030u);
    const unsigned stride = AERO_BRANCH(0x20A0, 0x2094);
    randomize(race, 0x2C0, random_word);
    randomize(setup, 0x20, random_word);
    randomize(hud, 0x260, random_word);
    randomize(launched, 0x24, random_word);
    randomize(FIXED(OBJECTS), 0x800, random_word);
    for (unsigned i = 0; i < 6; ++i) {
        MEM_W(i * 4, views) = (int32_t)(OBJECTS + i * 0x100);
    }
    MEM_W(0, path) = (int32_t)(OBJECTS + 0x700);
    for (unsigned i = 0; i < 12; ++i) MEM_B(i * stride + 2, cars) = (int8_t)PICK(0, 0, 1, 2);
    MEM_W(0, phase) = (int32_t)random_phase();
    MEM_W(4, phase) = below(2) ? MEM_W(0, phase) : (int32_t)random_phase();
    MEM_H(4, race) = (int16_t)random_race_flags();
    MEM_B(9, race) = (int8_t)PICK(0, 1, 2, 10);
    MEM_W(0x2B0, race) = (int32_t)random_flag_word();
    MEM_W(0x2B4, race) = (int32_t)random_flag_word();
    MEM_W(0x2B8, race) = (int32_t)random_flag_word();
    MEM_B(0, setup) = (int8_t)random_race_mode();
    MEM_H(2, setup) = (int16_t)PICK(0, 1);
    MEM_B(0xB, setup) = (int8_t)PICK(0, 0, 1, 2, 7);
    MEM_W(0, launched) = (int32_t)random_flag_word();
    MEM_W(8, launched) = (int32_t)random_flag_word();
    MEM_W(0, cooldown) = (int32_t)random_cooldown();
    MEM_W(0, finish_wait) = (int32_t)PICK(0, 0, 200);
    watch(views, 0x320);
    watch(launched, 0x24);
    watch(hud, 0x260);
    if (below(2)) return;
    mutate(phase, 4, random_phase);
    mutate(phase + 4, 4, random_phase);
    mutate(race + 4, 2, random_race_flags);
    mutate(race + 0x2B0, 4, random_flag_word);
    mutate(race + 0x2B4, 4, random_flag_word);
    mutate(setup, 1, random_race_mode);
    mutate(cooldown, 4, random_cooldown);
    mutate(finish_wait, 4, random_flag_word);
}

static void prepare_race_time(recomp_context* ctx) {
    ctx->r4 = FIXED(OBJECTS);
    ctx->r5 = FIXED(OBJECTS + 4);
    ctx->r6 = FIXED(OBJECTS + 8);
    ctx->r7 = FIXED(PICK(0, 999, 1000, 999999, 1000000, 59999999, 60000000, 0x7FFFFFFF,
                         0x80000000, 0xFFFFFFFF, rnd(), rnd(), rnd()));
}

#define SCENE_CASES(X) \
    X(80015D70, 800166E4, aero_load_scene_overlay, prepare_lifecycle, no_seams, 40, 1) \
    X(80015F2C, 800168A0, aero_load_common_assets, prepare_lifecycle, no_seams, 40, 1) \
    X(80015FD0, 80016940, aero_run_race_scene, prepare_lifecycle, no_seams, 3000, 0) \
    X(80016238, 80016BCC, aero_split_race_time, prepare_race_time, no_seams, 300, 0) \
    X(800162C0, 80016C58, aero_enter_race_phase, prepare_lifecycle, no_seams, 1000, 0) \
    X(80016B58, 80017500, aero_toggle_pause, prepare_lifecycle, no_seams, 40, 1) \
    X(80016B7C, 80017524, aero_setup_race, prepare_lifecycle, no_seams, 600, 0)
