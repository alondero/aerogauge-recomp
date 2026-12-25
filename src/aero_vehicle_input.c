#include "aero_control_tape.h"
#include "aero_guest.h"
#include "aero_port_seams.h"

#define RACE_FRAME      AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define RACE_MODE       AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define CONTROL_CONFIGS AERO_GUEST(0x8013FFA0u, 0x8013D020u)
#define PLAYER_CAMERAS  AERO_GUEST(0x8013FC80u, 0x8013CD00u)
#define REPLAY_BUFFER   AERO_GUEST(0x8008FA04u, 0x8008D964u)

enum {
    INPUT_FRAME_SIZE = 0x30,
    REPLAY_FRAME_LIMIT = 0x16E3,
    CAR_CONTROL_MODE = 0x02,
    CAR_CONTROLS = 0x40,
};

static void read_semantic_controls(uint8_t* rdram, recomp_context* ctx, gpr car, int player) {
    ctx->r4 = player;
    AERO_CALL(0x80009438u, 0x800099B4u);
    const uint16_t buttons = (uint16_t)ctx->r2;
    ctx->r4 = player;
    AERO_CALL(0x800093E8u, 0x8000995Cu);
    const int8_t stick_x = (int8_t)ctx->r2;
    ctx->r4 = player;
    AERO_CALL(0x80009410u, 0x80009988u);
    const int8_t stick_y = (int8_t)ctx->r2;

    MEM_W(0x10, ctx->r29) = MEM_W(player * 4, CONTROL_CONFIGS);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x8005C9E4u, 0x8005CF60u), car, buttons,
                    (gpr)(int64_t)stick_x, (gpr)(int64_t)stick_y);
}

static void record_replay_controls(uint8_t* rdram, gpr car, int turbo_started) {
    if (MEM_B(0, RACE_MODE) != 0) return;
    const uint32_t frame = (uint32_t)MEM_W(0, RACE_FRAME);
    if (frame >= REPLAY_FRAME_LIMIT) return;
    const gpr buffer = MEM_W(0, REPLAY_BUFFER);
    if (buffer == 0) return;
    const uint16_t controls = MEM_HU(CAR_CONTROLS, car);
    MEM_H(frame * 2, buffer) = (int16_t)(turbo_started ? controls | AERO_TAPE_TURBO_START : controls);
}

static void apply_control_mode(uint8_t* rdram, recomp_context* ctx, gpr car) {
    ctx->r4 = car;
    switch (MEM_BU(CAR_CONTROL_MODE, car)) {
        case 0: AERO_CALL(0x8005CD40u, 0x8005D36Cu); break;
        case 1: AERO_CALL(0x8005CED4u, 0x8005D520u); break;
        case 2: AERO_CALL(0x8005D04Cu, 0x8005D6A8u); break;
        case 3: AERO_CALL(0x8005D14Cu, 0x8005D7BCu); break;
        default: break;
    }
}

static void update_vehicle_input(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr car = ctx->r4;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -INPUT_FRAME_SIZE);

    read_semantic_controls(rdram, ctx, car, player);
    const int turbo_started = aero_turbo_boost_tick(rdram, car);
    if (player == 0) {
        record_replay_controls(rdram, car, turbo_started);
    }
    apply_control_mode(rdram, ctx, car);

    ctx->r4 = MEM_W(player * 4, PLAYER_CAMERAS);
    ctx->r5 = car;
    AERO_CALL(0x80010628u, 0x80010B8Cu);
    ctx->r29 = caller_stack;
}

void aero_player1_vehicle_input(uint8_t* rdram, recomp_context* ctx) {
    update_vehicle_input(rdram, ctx, 0);
}

void aero_player2_vehicle_input(uint8_t* rdram, recomp_context* ctx) {
    update_vehicle_input(rdram, ctx, 1);
}
