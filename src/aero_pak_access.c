#include "aero_pak_access.h"

enum {
    SERIAL_QUEUE_LENGTH = 20,
    SERIAL_MESSAGE = 1,
    BUTTON_UP = 0x0800,
    BUTTON_DOWN = 0x0400,
};

void aero_begin_pak_access(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), PAK_ACCESS_SERIAL_QUEUE, PAK_ACCESS_SERIAL_MESSAGES,
                    SERIAL_QUEUE_LENGTH, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSetEventMesg), OS_EVENT_SI, PAK_ACCESS_SERIAL_QUEUE, SERIAL_MESSAGE, 0);
    ctx->r29 = caller_stack;
}

void aero_end_pak_access(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, MESSAGE = 0x2C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    while (aero_guest_result(rdram, ctx, AERO_ENTRY(osRecvMesg), PAK_ACCESS_SERIAL_QUEUE, message, OS_MESG_NOBLOCK,
                             0) == 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), FRAME_QUEUE, POINTEE_W(message), OS_MESG_NOBLOCK, 0);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_bind_si_event), FRAME_QUEUE, 0, 0, 0);
    ctx->r29 = caller_stack;
}

int32_t aero_open_pak_channel(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr pak, int channel, gpr message) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osContStartReadData), queue, 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), queue, message, OS_MESG_BLOCK, 0);
    const int32_t error = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_open_pak), queue, pak, channel, 0);
    ctx->r29 = caller_stack;
    return error;
}

static void count_notes(uint8_t* rdram, recomp_context* ctx, gpr pak) {
    enum { FRAME = 0x28, CAPACITY = 0x24, USED = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr stack = ctx->r29;
    const int32_t error = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_count_pak_notes), pak,
                                                     ADD32(stack, CAPACITY), ADD32(stack, USED), 0);
    if (error == PAK_OK) {
        MEM_W(PAK_NOTE_CAPACITY, pak) = MEM_W(CAPACITY, stack);
        MEM_W(PAK_NOTES_USED, pak) = MEM_W(USED, stack);
    } else {
        MEM_H(PAK_ERROR_CODE, pak) = (int16_t)error;
    }
    ctx->r29 = caller_stack;
}

static void count_free_bytes(uint8_t* rdram, recomp_context* ctx, gpr pak) {
    enum { FRAME = 0x20, FREE_BYTES = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr free_bytes = ADD32(ctx->r29, FREE_BYTES);
    const int32_t error =
        (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_count_free_pak_bytes), pak, free_bytes, 0, 0);
    if (error == PAK_OK) MEM_W(PAK_FREE_BYTES, pak) = POINTEE_W(free_bytes);
    else MEM_H(PAK_ERROR_CODE, pak) = (int16_t)error;
    ctx->r29 = caller_stack;
}

static void clear_note(uint8_t* rdram, gpr note) {
    MEM_W(NOTE_BYTES, note) = 0;
    MEM_W(NOTE_GAME_CODE, note) = 0;
    MEM_H(NOTE_COMPANY_CODE, note) = 0;
    for (int i = 0; i < NOTE_SUFFIX_LENGTH; ++i) MEM_B(NOTE_SUFFIX + i, note) = 0;
    for (int i = 0; i < NOTE_NAME_LENGTH; ++i) MEM_B(NOTE_NAME + i, note) = 0;
}

void aero_list_notes(uint8_t* rdram, recomp_context* ctx, gpr pak) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    count_notes(rdram, ctx, pak);
    count_free_bytes(rdram, ctx, pak);
    for (int i = 0; i < PAK_NOTE_COUNT; ++i) {
        const gpr note = aero_pak_note(pak, i);
        const int32_t error =
            (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_describe_pak_note), pak, i, note, 0);
        MEM_W(PAK_NOTE_ERRORS + i * PAK_NOTE_ERROR_SIZE, pak) = error;
        if (error == PAK_OK) continue;
        MEM_H(PAK_ERROR_CODE, pak) = (int16_t)error;
        if (!aero_japan) clear_note(rdram, note);
    }
    ctx->r29 = caller_stack;
}

void aero_list_pak_notes(uint8_t* rdram, recomp_context* ctx) {
    aero_list_notes(rdram, ctx, ctx->r4);
}

void aero_open_pak_and_list(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr pak, int channel) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t error = aero_open_pak_channel(rdram, ctx, queue, pak, channel, PAK_ACCESS_OPEN_MESSAGE);
    switch (error) {
        case PAK_OK:
            aero_list_notes(rdram, ctx, pak);
            MEM_H(PAK_ERROR_CODE, pak) = PAK_OK;
            break;
        case PAK_MISSING:
        case PAK_CHANGED:
        case PAK_DAMAGED:
        case PAK_WRONG_DEVICE:
            MEM_H(PAK_ERROR_CODE, pak) = (int16_t)error;
            break;
        default:
            MEM_H(PAK_ERROR_CODE, pak) = PAK_NOT_RESPONDING;
            break;
    }
    ctx->r29 = caller_stack;
}

void aero_open_listed_pak(uint8_t* rdram, recomp_context* ctx) {
    aero_open_pak_and_list(rdram, ctx, ctx->r4, ctx->r5, (uint8_t)ctx->r6);
}

void aero_test_rumble(uint8_t* rdram, recomp_context* ctx) {
    const gpr motor = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_begin_pak_access(rdram, ctx);
    if ((aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_pressed), 0, 0, 0, 0) & BUTTON_UP) != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osMotorStart), motor, 0, 0, 0);
    }
    if ((aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_pressed), 0, 0, 0, 0) & BUTTON_DOWN) != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osMotorStop), motor, 0, 0, 0);
    }
    aero_end_pak_access(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_check_ghost_pak(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t channel = (uint8_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_begin_menu_pak_access(rdram, ctx);
    const int32_t error =
        aero_open_pak_channel(rdram, ctx, PAK_ACCESS_SERIAL_QUEUE, PAK_MENU_STATE, channel, CHECK_MESSAGE);
    MEM_H(PAK_ERROR_CODE, PAK_MENU_STATE) = (int16_t)error;
    aero_end_menu_pak_access(rdram, ctx);
    GLOBAL_B(GHOST_PAK_STATE) = 0;
    ctx->r2 = (uint8_t)MEM_HU(PAK_ERROR_CODE, PAK_MENU_STATE);
    ctx->r29 = caller_stack;
}

void aero_query_pak(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t channel = (uint8_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    aero_begin_pak_access(rdram, ctx);
    const int32_t error =
        aero_open_pak_channel(rdram, ctx, PAK_ACCESS_SERIAL_QUEUE, PAK_MENU_STATE, channel, QUERY_MESSAGE);
    aero_end_pak_access(rdram, ctx);
    ctx->r2 = (uint8_t)error;
    ctx->r29 = caller_stack;
}

void aero_repair_save_pak(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    aero_begin_menu_pak_access(rdram, ctx);
    const uint8_t error =
        (uint8_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_refresh_pak_id), PAK_MENU_STATE, 0, 0, 0);
    aero_end_menu_pak_access(rdram, ctx);
    ctx->r2 = error;
    ctx->r29 = caller_stack;
}
