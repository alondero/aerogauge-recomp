#include "aero_guest_sdk.h"

#define USA_ONLY(address) ((gpr)(int32_t)(address))
#define SCHEDULER          USA_ONLY(0x801A8868u)
#define PAK_CLIENT         USA_ONLY(0x801AAAF8u)
#define FRAME_QUEUE        USA_ONLY(0x801A8750u)
#define PAK_THREAD_LOCK    USA_ONLY(0x8019FB78u)
#define SAVE_NOTE          USA_ONLY(0x8008FAE0u)
#define SAVE_NOTE_SUFFIX   USA_ONLY(0x8008FAEAu)
#define SAVE_NOTE_NAME     USA_ONLY(0x8008FAEEu)
#define ADD_CLIENT         0x80064B3Cu
#define REMOVE_CLIENT      0x80064B8Cu
#define BEGIN_PAK_ACCESS   0x80060970u
#define END_PAK_ACCESS     0x800609B4u
#define PAK_INIT           0x8006B440u
#define PAK_FIND_NOTE      0x8006CDE0u
#define PAK_COUNT_NOTES    0x8006CFA0u
#define PAK_FREE_BYTES     0x8006D0F0u
#define FIND_SAVE_NOTE     0x8002648Cu
#define CHECK_FREE_NOTES   0x800264D4u
#define CHECK_FREE_PAGES   0x80026524u
#define REPORT_PAK_ERROR   0x80026578u

enum {
    PAK_OK = 0,
    PAK_CHANGED = 2,
    PAK_PAGES_FULL = 0x15,
    PAK_NOTES_FULL = 0x1B,
    PAGE_BYTES = 0x100,
    SAVE_PAGES = 0x5D,
};

static int32_t save_space_status(uint8_t* rdram, recomp_context* ctx, gpr pak) {
    const int32_t pages = (int32_t)aero_guest_result(rdram, ctx, CHECK_FREE_PAGES, pak, 0, 0, 0);
    if (pages != PAK_OK) return pages == PAK_PAGES_FULL ? PAK_PAGES_FULL : PAK_OK;
    const int32_t notes = (int32_t)aero_guest_result(rdram, ctx, CHECK_FREE_NOTES, pak, 0, 0, 0);
    if (notes != PAK_OK) return notes == PAK_NOTES_FULL ? PAK_NOTES_FULL : PAK_OK;
    aero_guest_call(rdram, ctx, REPORT_PAK_ERROR, PAK_OK, 0, 0, 0);
    return PAK_OK;
}

void aero_check_save_pak(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x88, PAK = 0x18 };
    const gpr channel = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr pak = ADD32(ctx->r29, PAK);
    int32_t status = PAK_OK;
    aero_guest_call(rdram, ctx, REMOVE_CLIENT, SCHEDULER, PAK_CLIENT, 0, 0);
    LOOKUP_FUNC(BEGIN_PAK_ACCESS)(rdram, ctx);
    int32_t error = (int32_t)aero_guest_result(rdram, ctx, PAK_INIT, PAK_THREAD_LOCK, pak, channel, 0);
    if (error != PAK_OK) {
        aero_guest_call(rdram, ctx, REPORT_PAK_ERROR, error, 0, 0, 0);
        if (error == PAK_CHANGED) status = PAK_CHANGED;
    } else {
        error = (int32_t)aero_guest_result(rdram, ctx, FIND_SAVE_NOTE, pak, 0, 0, 0);
        if (error != PAK_OK) {
            aero_guest_call(rdram, ctx, REPORT_PAK_ERROR, error, 0, 0, 0);
            status = save_space_status(rdram, ctx, pak);
        }
    }
    LOOKUP_FUNC(END_PAK_ACCESS)(rdram, ctx);
    aero_guest_call(rdram, ctx, ADD_CLIENT, SCHEDULER, PAK_CLIENT, FRAME_QUEUE, 0);
    ctx->r2 = status;
    ctx->r29 = caller_stack;
}

void aero_find_save_note(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, SUFFIX = 0x10, RESULT = 0x14, NOTE_NUMBER = 0x20, GAME_CODE = 4, COMPANY_CODE = 8 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(SUFFIX, ctx->r29) = (int32_t)SAVE_NOTE_SUFFIX;
    MEM_W(RESULT, ctx->r29) = (int32_t)ADD32(ctx->r29, NOTE_NUMBER);
    aero_guest_call(rdram, ctx, PAK_FIND_NOTE, ctx->r4, MEM_HU(COMPANY_CODE, SAVE_NOTE), MEM_W(GAME_CODE, SAVE_NOTE),
                    SAVE_NOTE_NAME);
    ctx->r29 = caller_stack;
}

void aero_check_free_notes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, CAPACITY = 0x20, USED = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr error = aero_guest_result(rdram, ctx, PAK_COUNT_NOTES, ctx->r4, ADD32(ctx->r29, CAPACITY),
                                        ADD32(ctx->r29, USED), 0);
    if (error != PAK_OK) ctx->r2 = 1;
    else ctx->r2 = (int32_t)SUB32(MEM_W(CAPACITY, ctx->r29), MEM_W(USED, ctx->r29)) > 0 ? PAK_OK : PAK_NOTES_FULL;
    ctx->r29 = caller_stack;
}

void aero_check_free_pages(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, FREE_BYTES = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr error = aero_guest_result(rdram, ctx, PAK_FREE_BYTES, ctx->r4, ADD32(ctx->r29, FREE_BYTES), 0, 0);
    if (error == PAK_OK) {
        ctx->r2 = MEM_W(FREE_BYTES, ctx->r29) / PAGE_BYTES < SAVE_PAGES ? PAK_PAGES_FULL : PAK_OK;
    }
    ctx->r29 = caller_stack;
}

void aero_report_pak_error(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}
