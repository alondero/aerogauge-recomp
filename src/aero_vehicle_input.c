#include "aero_car_layout.h"
#include "aero_control_tape.h"
#include "aero_driving_assists.h"
#include "aero_guest.h"
#include "aero_port_seams.h"

enum {
    INPUT_FRAME_SIZE = 0x30,
    REPLAY_FRAME_LIMIT = 0x16E3,
};

static gpr player_controls(uint8_t* rdram, int player) {
    return MEM_W(FIELD_ELEMENT_W(SETUP_CONTROLS, player), RACE_SETUP);
}

static void read_controls(uint8_t* rdram, recomp_context* ctx, gpr car, int player) {
    ctx->r4 = player;
    AERO_CALL(aero_pad_held);
    const uint16_t buttons = (uint16_t)ctx->r2;
    ctx->r4 = player;
    AERO_CALL(aero_pad_stick_x);
    const int8_t stick_x = (int8_t)ctx->r2;
    ctx->r4 = player;
    AERO_CALL(aero_pad_stick_y);
    const int8_t stick_y = (int8_t)ctx->r2;

    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)player_controls(rdram, player);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_map_vehicle_controls), car, buttons,
                    (gpr)(int64_t)stick_x, (gpr)(int64_t)stick_y);
    MEM_B(CAR_CONTROLS, car) = (int8_t)aero_assists_controls(rdram, car, player, MEM_BU(CAR_CONTROLS, car));
}

static void record_replay_controls(uint8_t* rdram, gpr car, int turbo_started) {
    if (MEM_B(SETUP_MODE, RACE_SETUP) != RACE_MODE_TIME_ATTACK) return;
    const uint32_t frame = (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE);
    if (frame >= REPLAY_FRAME_LIMIT) return;
    const gpr buffer = GLOBAL_W(RECORDING_GHOST);
    if (buffer == 0) return;
    const uint16_t controls = MEM_HU(CAR_CONTROLS, car);
    ELEMENT_H(buffer, frame) = (int16_t)(turbo_started ? controls | AERO_TAPE_TURBO_START : controls);
}

static void apply_control_mode(uint8_t* rdram, recomp_context* ctx, gpr car) {
    ctx->r4 = car;
    switch (MEM_BU(CAR_CONTROL_MODE, car)) {
        case CONTROL_MODE_COUNTDOWN: AERO_CALL(aero_control_countdown); break;
        case CONTROL_MODE_RACE: AERO_CALL(aero_control_race); break;
        case CONTROL_MODE_FINISHED: AERO_CALL(aero_control_finished); break;
        case CONTROL_MODE_WRECKED: AERO_CALL(aero_control_wrecked); break;
        default: break;
    }
}

static void update_vehicle_input(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr car = ctx->r4;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -INPUT_FRAME_SIZE);

    read_controls(rdram, ctx, car, player);
    const int turbo_started = aero_turbo_boost_tick(rdram, car);
    if (player == 0) {
        record_replay_controls(rdram, car, turbo_started);
    }
    apply_control_mode(rdram, ctx, car);
    if (player == 0 && aero_assists_is_coaching()) {
        const gpr config = player_controls(rdram, player);
        aero_assists_watch(rdram, car, MEM_HU(CONFIG_ACCELERATE, config), MEM_HU(CONFIG_BRAKE, config));
    }

    ctx->r4 = ELEMENT_W(PLAYER_PANELS, player);
    ctx->r5 = car;
    AERO_CALL(aero_publish_car_gauges);
    ctx->r29 = caller_stack;
}

void aero_player1_vehicle_input(uint8_t* rdram, recomp_context* ctx) {
    update_vehicle_input(rdram, ctx, 0);
}

void aero_player2_vehicle_input(uint8_t* rdram, recomp_context* ctx) {
    update_vehicle_input(rdram, ctx, 1);
}
