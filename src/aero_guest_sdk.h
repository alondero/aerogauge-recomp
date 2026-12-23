#ifndef AERO_GUEST_SDK_H
#define AERO_GUEST_SDK_H

#include "aero_guest.h"

#define SDK_OS_AI_GET_LENGTH              AERO_ADDR(0x80067FE0u, 0x80068A70u)
#define SDK_OS_AI_SET_FREQUENCY           AERO_ADDR(0x80067990u, 0x80068420u)
#define SDK_OS_AI_SET_NEXT_BUFFER         AERO_ADDR(0x80067F30u, 0x800689C0u)
#define SDK_OS_CONT_GET_READ_DATA         AERO_ADDR(0x8006B2ACu, 0x8006BDF4u)
#define SDK_OS_CONT_INIT                  AERO_ADDR(0x8006AEE0u, 0x8006B970u)
#define SDK_OS_CONT_START_READ_DATA       AERO_ADDR(0x8006B220u, 0x8006BD30u)
#define SDK_OS_CREATE_MESG_QUEUE          AERO_ADDR(0x80065E30u, 0x800668C0u)
#define SDK_OS_CREATE_PI_MANAGER          AERO_ADDR(0x80070600u, 0x80070840u)
#define SDK_OS_CREATE_THREAD              AERO_ADDR(0x80067BB0u, 0x80068640u)
#define SDK_OS_CREATE_VI_MANAGER          AERO_ADDR(0x8006F7F0u, 0x8006FCF0u)
#define SDK_OS_DP_SET_NEXT_BUFFER         AERO_ADDR(0x800701C0u, 0x80070690u)
#define SDK_OS_EEPROM_LONG_READ           AERO_ADDR(0x8006E2F0u, 0x8006EF20u)
#define SDK_OS_EEPROM_LONG_WRITE          AERO_ADDR(0x8006E200u, 0x8006EDE0u)
#define SDK_OS_EEPROM_PROBE               AERO_ADDR(0x8006DE40u, 0x8006EA70u)
#define SDK_OS_EEPROM_READ                AERO_ADDR(0x8006DEE0u, 0x8006EAE0u)
#define SDK_OS_EEPROM_WRITE               AERO_ADDR(0x800775C0u, 0x80078350u)
#define SDK_OS_GET_COUNT                  AERO_ADDR(0x80076D10u, 0x80077BD0u)
#define SDK_OS_GET_THREAD_PRI             AERO_ADDR(0x80077FA0u, 0x80078830u)
#define SDK_OS_GET_TIME                   AERO_ADDR(0x8006C800u, 0x8006D8E0u)
#define SDK_OS_INVAL_D_CACHE              AERO_ADDR(0x80065E60u, 0x800668F0u)
#define SDK_OS_JAM_MESG                   AERO_ADDR(0x8006FD30u, 0x80070230u)
#define SDK_OS_MOTOR_INIT                 AERO_ADDR(0x8006E83Cu, 0x8007B7A4u)
#define SDK_OS_MOTOR_START                AERO_ADDR(0x8006E520u, 0x8007B93Cu)
#define SDK_OS_MOTOR_STOP                 AERO_ADDR(0x8006E380u, 0x8007BA64u)
#define SDK_OS_PI_START_DMA               AERO_ADDR(0x80065F10u, 0x800669A0u)
#define SDK_OS_RECV_MESG                  AERO_ADDR(0x80066090u, 0x80066B20u)
#define SDK_OS_SEND_MESG                  AERO_ADDR(0x800686D0u, 0x80069160u)
#define SDK_OS_SET_EVENT_MESG             AERO_ADDR(0x8006AE00u, 0x8006B890u)
#define SDK_OS_SET_THREAD_PRI             AERO_ADDR(0x80070520u, 0x80070760u)
#define SDK_OS_SET_TIME                   AERO_ADDR(0x80076F24u, 0x80077DE4u)
#define SDK_OS_SET_TIMER                  AERO_ADDR(0x80074160u, 0x80074480u)
#define SDK_OS_SP_TASK_LOAD               AERO_ADDR(0x8006FFECu, 0x800704DCu)
#define SDK_OS_SP_TASK_START_GO           AERO_ADDR(0x8007017Cu, 0x80070644u)
#define SDK_OS_SP_TASK_YIELD              AERO_ADDR(0x80070270u, 0x80070740u)
#define SDK_OS_SP_TASK_YIELDED            AERO_ADDR(0x8006FC30u, 0x80070130u)
#define SDK_OS_START_THREAD               AERO_ADDR(0x80067D00u, 0x80068790u)
#define SDK_OS_VI_BLACK                   AERO_ADDR(0x8006CC60u, 0x8006DD40u)
#define SDK_OS_VI_GET_CURRENT_FRAMEBUFFER AERO_ADDR(0x8006FCB0u, 0x800701B0u)
#define SDK_OS_VI_GET_NEXT_FRAMEBUFFER    AERO_ADDR(0x8006FCF0u, 0x800701F0u)
#define SDK_OS_VI_SET_EVENT               AERO_ADDR(0x8006FBC0u, 0x800700C0u)
#define SDK_OS_VI_SET_MODE                AERO_ADDR(0x8006FB50u, 0x80070050u)
#define SDK_OS_VI_SET_SPECIAL_FEATURES    AERO_ADDR(0x8006CAA0u, 0x8006DB80u)
#define SDK_OS_VI_SWAP_BUFFER             AERO_ADDR(0x8006FE80u, 0x80070380u)
#define SDK_OS_VIRTUAL_TO_PHYSICAL        AERO_ADDR(0x80067EB0u, 0x80068940u)
#define SDK_OS_WRITEBACK_D_CACHE          AERO_ADDR(0x80077100u, 0x80078670u)

enum { OS_MESG_NOBLOCK = 0, OS_MESG_BLOCK = 1, OS_EVENT_SI = 5 };

static inline gpr aero_guest_enter(recomp_context* ctx, int32_t frame_size) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -frame_size);
    return caller_stack;
}

static inline gpr aero_guest_result(uint8_t* rdram, recomp_context* ctx, uint32_t function,
                                    gpr a0, gpr a1, gpr a2, gpr a3) {
    aero_guest_call(rdram, ctx, function, a0, a1, a2, a3);
    return ctx->r2;
}

#endif
