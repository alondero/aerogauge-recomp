static void prepare_controls(recomp_context* ctx) {
    const gpr car = FIXED(OBJECTS);
    const gpr config = FIXED(OBJECTS + 0x400);
    ctx->r4 = car;
    ctx->r5 = FIXED(rnd() & 0xFFFF);
    ctx->r6 = FIXED(rnd());
    ctx->r7 = below(8) == 0 ? FIXED(0xFFFFFF80u) : FIXED(rnd());
    randomize(car, 0x80, random_word);
    randomize(config, 0x10, random_word);
    if (below(2)) MEM_B(0, config) = 0;
    for (unsigned i = 0; i < 3; ++i) {
        if (below(2)) MEM_H(2 + i * 2, config) = (int16_t)(1u << below(16));
    }
    MEM_W(0x10, ctx->r29) = (int32_t)config;
    watch(car, 0x80);
    mutate(car + 0x40, 2, random_word);
    mutate(config, 1, random_flag_word);
}

static void prepare_stick(recomp_context* ctx) {
    ctx->r4 = FIXED(OBJECTS);
    ctx->r5 = FIXED(below(4) == 0 ? PICK(0, 0, 1, 2, 3, 0xFFFFFFFF, 0xFFFFFFFD) : below(300) - 150);
    MEM_W(0, ctx->r4) = (int32_t)(below(8) == 0 ? below(2001) - 1000 : below(51) - 25);
}

static uint32_t random_control_float(void) {
    static const float values[] = {0.0f, -0.0f, 1.0f, 19.0f, 19.5f, 20.0f, -19.0f, -19.5f,
                                   -20.0f, 100.0f, 100.5f, 0.99f, 1.01f};
    return below(3) == 0 ? random_float() : float_bits(values[below(sizeof(values) / sizeof(values[0]))]);
}

static void prepare_control(recomp_context* ctx) {
    const gpr car = FIXED(OBJECTS);
    const gpr settings = FIXED(OBJECTS + 0x400);
    const gpr starts = GUEST(0x8008FA08u, 0x8008D968u);
    const gpr launch = GUEST(0x80098630u, 0x80095EA0u);
    const gpr setup = GUEST(0x8013FF90u, 0x8013D010u);
    ctx->r4 = car;
    randomize(car, 0x300, random_control_float);
    randomize(settings, 0x100, random_float);
    MEM_W(0, car) = (int32_t)rnd();
    MEM_B(8, car) = (int8_t)PICK(0, 1, 2, 5, 9, 0xFF);
    MEM_W(0x20, car) = (int32_t)settings;
    MEM_W(0x34, car) = (int32_t)rnd();
    MEM_H(0x40, car) = (int16_t)(below(2) ? rnd() : rnd() & 0x5FFF);
    MEM_W(0x50, car) = (int32_t)PICK(0, 3, 7, 14, 15, 16, 18, 33, 37, 0x7FFFFFFF, 0xFFFFFFFF);
    MEM_W(0x58, car) = (int32_t)(PICK(0, 1, 59, 60, 61, 255) << 24 | PICK(0, 9, 10, 11, 255) << 16 |
                                 (rnd() & 0xFFFF));
    if (below(3) == 0) MEM_W(0xDC, car) = MEM_W(4, launch);
    if (below(3) == 0) MEM_W(0xE0, car) = MEM_W(0xC, launch);
    MEM_W(0, GUEST(0x8013FF38u, 0x8013CFB8u)) = (int32_t)PICK(0, 1, 1, 1, 2, 3, 0xFFFFFFFF);
    MEM_B(0, setup) = (int8_t)PICK(0, 1, 4);
    MEM_B(0xB, setup) = (int8_t)below(8);
    for (unsigned track = 0; track < 8; ++track) {
        MEM_W(track * 4, starts) = (int32_t)(settings + track * 0x20);
    }
    watch(car, 0x300);
    mutate(car, 1, random_word);
    mutate(car + 0xA4, 4, random_float);
}

static void prepare_gauges(recomp_context* ctx) {
    prepare_control(ctx);
    ctx->r5 = ctx->r4;
    ctx->r4 = FIXED(OBJECTS + 0x1000);
    randomize(ctx->r4, 0x200, random_word);
    if (below(3) == 0) MEM_W(0x34, ctx->r5) &= ~0xC0000;
}

#define VEHICLE_CASES(X) \
    X(80010628, 80010B8C, aero_publish_car_gauges, prepare_gauges, no_seams, 300, 0) \
    X(8005C9E4, 8005CF60, aero_map_vehicle_controls, prepare_controls, no_seams, 1500, 0) \
    X(8005CB50, 8005D0E4, aero_step_steering, prepare_stick, no_seams, 2000, 0) \
    X(8005CC48, 8005D228, aero_step_pitch, prepare_stick, no_seams, 2000, 0) \
    X(8005CD40, 8005D36C, aero_control_countdown, prepare_control, no_seams, 2500, 0) \
    X(8005CED4, 8005D520, aero_control_race, prepare_control, no_seams, 1500, 0) \
    X(8005D04C, 8005D6A8, aero_control_finished, prepare_control, no_seams, 300, 0) \
    X(8005D14C, 8005D7BC, aero_control_wrecked, prepare_control, no_seams, 400, 0)
