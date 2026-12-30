#include "aero_guest_sdk.h"
#include "aero_pak_layout.h"

enum {
    TOO_FEW_FREE_PAGES = 0x15,
    NO_FREE_NOTE = 0x1B,
    NOTE_COUNT_FAILED = 1,
    PAGE_BYTES = 0x100,
    SAVE_PAGES = 0x5D,
};

static int32_t save_space_status(uint8_t* rdram, recomp_context* ctx, gpr pak) {
    const int32_t pages = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY_US(aero_check_free_pages), pak, 0, 0, 0);
    if (pages != PAK_OK) return pages == TOO_FEW_FREE_PAGES ? TOO_FEW_FREE_PAGES : PAK_OK;
    const int32_t notes = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY_US(aero_check_free_notes), pak, 0, 0, 0);
    if (notes != PAK_OK) return notes == NO_FREE_NOTE ? NO_FREE_NOTE : PAK_OK;
    aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_report_pak_error), PAK_OK, 0, 0, 0);
    return PAK_OK;
}

void aero_check_save_pak(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x88, PAK = 0x18 };
    const gpr channel = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr pak = ADD32(ctx->r29, PAK);
    int32_t status = PAK_OK;
    aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_remove_scheduler_client), SCHEDULER, SCHEDULER_CLIENT, 0, 0);
    LOOKUP_FUNC(AERO_ENTRY_US(aero_begin_pak_access))(rdram, ctx);
    int32_t error =
        (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY_US(aero_open_pak), PAK_ACCESS_SERIAL_QUEUE, pak, channel, 0);
    if (error != PAK_OK) {
        aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_report_pak_error), error, 0, 0, 0);
        if (error == PAK_CHANGED) status = PAK_CHANGED;
    } else {
        error = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY_US(aero_find_save_note), pak, 0, 0, 0);
        if (error != PAK_OK) {
            aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_report_pak_error), error, 0, 0, 0);
            status = save_space_status(rdram, ctx, pak);
        }
    }
    LOOKUP_FUNC(AERO_ENTRY_US(aero_end_pak_access))(rdram, ctx);
    aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_add_scheduler_client), SCHEDULER, SCHEDULER_CLIENT, FRAME_QUEUE, 0);
    ctx->r2 = status;
    ctx->r29 = caller_stack;
}

void aero_find_save_note(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, SUFFIX = 0x10, RESULT = 0x14, NOTE_NUMBER = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(SUFFIX, ctx->r29) = (int32_t)CONTROLLER_SAVE_NOTE_SUFFIX;
    MEM_W(RESULT, ctx->r29) = (int32_t)ADD32(ctx->r29, NOTE_NUMBER);
    aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_find_pak_note), ctx->r4,
                    MEM_HU(NOTE_COMPANY_CODE, CONTROLLER_SAVE_NOTE), MEM_W(NOTE_GAME_CODE, CONTROLLER_SAVE_NOTE),
                    CONTROLLER_SAVE_NOTE_NAME);
    ctx->r29 = caller_stack;
}

void aero_check_free_notes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, CAPACITY = 0x20, USED = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr error = aero_guest_result(rdram, ctx, AERO_ENTRY_US(aero_count_pak_notes), ctx->r4,
                                        ADD32(ctx->r29, CAPACITY), ADD32(ctx->r29, USED), 0);
    if (error != PAK_OK) ctx->r2 = NOTE_COUNT_FAILED;
    else ctx->r2 = (int32_t)SUB32(MEM_W(CAPACITY, ctx->r29), MEM_W(USED, ctx->r29)) > 0 ? PAK_OK : NO_FREE_NOTE;
    ctx->r29 = caller_stack;
}

void aero_check_free_pages(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, FREE_BYTES = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr error = aero_guest_result(rdram, ctx, AERO_ENTRY_US(aero_count_free_pak_bytes), ctx->r4,
                                        ADD32(ctx->r29, FREE_BYTES), 0, 0);
    if (error == PAK_OK) {
        ctx->r2 = MEM_W(FREE_BYTES, ctx->r29) / PAGE_BYTES < SAVE_PAGES ? TOO_FEW_FREE_PAGES : PAK_OK;
    }
    ctx->r29 = caller_stack;
}

void aero_report_pak_error(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}
