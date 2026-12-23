#!/usr/bin/env python3
"""Generate the runtime-addressed whole-ROM syms.toml + us.toml for AeroGauge (USA).

Model: the ROM+symbols mode supported by N64Recomp — ONE contiguous .text section
at rom=0x1000 / vram=0x80000400 (the ROM-header entrypoint), functions listed with
name/vram/size, absolute addressing, no relocs.

There is no checked-in disassembly for this ROM, so this script derives function
boundaries from the ROM itself:

  * Measured code extent during ROM analysis; see
    docs/reference/rom.md: CPU text is
    contiguous at ROM 0x1000..0x7CA00. Every jal located inside that window targets
    inside it (zero out-of-window targets), after which instruction decoding turns to
    data/RSP-ucode noise. The tail (last ~0x100) is the CP0 exception handler.
  * Function STARTS = the real entrypoint trampoline (0x80000400), its static jr
    targets (see BOOT_EXTRA below), every in-window jal target, plus every
    `addiu $sp,$sp,-N` prologue that immediately follows a function terminator
    (jr + delay slot, or nop padding) — the standard IDO function-boundary signal.
    Sizes span to the next start (oversize is harmless; branches stay internal).
  * PRE-STUBS: functions containing CP0/cache instructions (the libultra kernel layer
    ultramodern replaces wholesale) and functions whose branches escape their derived
    range (mis-split shared-tail code) are emitted as `stubs` so the whole-ROM
    recompile succeeds. Region-specific force_stub.txt / force_stub.jp.txt add
    hand-curated entries on top (one name per line, '#' comments) — the iteration
    loop for recompiler errors.

Usage:  python scripts/gen_syms_toml.py    (from the repo root; reads the ROM +
        force_stub.txt, writes aerogauge.syms.toml + aerogauge.us.toml)
"""
import struct
import sys
import argparse
import hashlib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ROM_FILE = REPO / "AeroGauge (USA).z64"
OUT_SYMS = REPO / "aerogauge.syms.toml"
OUT_CFG = REPO / "aerogauge.us.toml"
FORCE_STUB = REPO / "force_stub.txt"

ENTRY = 0x80000400
SECTION_ROM = 0x1000
CODE_ROM_END = 0x7CA00


def rom_to_vram(off):
    return ENTRY + (off - SECTION_ROM)


def vram_to_rom(v):
    return SECTION_ROM + (v - ENTRY)


LIBULTRA_NAMES = {
    0x80070290: "__osInitialize_common",
    0x80067BB0: "osCreateThread",
    0x80067D00: "osStartThread",
    0x80070520: "osSetThreadPri",
    0x80065E30: "osCreateMesgQueue",
    0x800686D0: "osSendMesg",
    0x80066090: "osRecvMesg",
    0x8006FD30: "osJamMesg",
    0x8006AE00: "osSetEventMesg",
    0x8006FBC0: "osViSetEvent",
    0x8006FB50: "osViSetMode",
    0x8006CAA0: "osViSetSpecialFeatures",
    0x8006FE80: "osViSwapBuffer",
    0x8006FCB0: "osViGetCurrentFramebuffer",
    0x8006FCF0: "osViGetNextFramebuffer",
    0x8006CC60: "osViBlack",
    0x80077FA0: "osGetThreadPri",
    0x80070600: "osCreatePiManager",
    0x80065F10: "osPiStartDma",
    0x80067EB0: "osVirtualToPhysical",
    0x80065E60: "osInvalDCache",
    0x80078670: "osWritebackDCache",
    0x80076D10: "osGetCount",
    0x80076F24: "osSetTime",
    0x80067990: "osAiSetFrequency",
    0x80067F30: "osAiSetNextBuffer",
    0x80067FE0: "osAiGetLength",
    0x8006F7F0: "osCreateViManager",
    0x80074160: "osSetTimer",
    0x8006FFEC: "osSpTaskLoad",
    0x8007017C: "osSpTaskStartGo",
    0x80070270: "osSpTaskYield",
    0x8006FC30: "osSpTaskYielded",
    0x800701C0: "osDpSetNextBuffer",
    0x8006AEE0: "osContInit",
    0x8006C800: "osGetTime",
    0x8006B220: "osContStartReadData",
    0x8006B2AC: "osContGetReadData",
    0x8006DE40: "osEepromProbe",
    0x8006DEE0: "osEepromRead",
    0x800775C0: "osEepromWrite",
    0x8006E2F0: "osEepromLongRead",
    0x8006E200: "osEepromLongWrite",
    0x8006E83C: "osMotorInit",
    0x8006E380: "osMotorStop",
    0x8006E520: "osMotorStart",
}

NATIVE_NAMES = {
    0x800742F0: "aero_pak_status",
    0x80075290: "aero_pak_read",
    0x80077260: "aero_pak_write",

    0x8006BA60: "guPerspectiveF",
}

ABSENT = 0

NATIVE_REPLACEMENTS = (
    (0x80000450, 0x80000450, "aero_init_audio"),
    (0x800005C0, 0x800005C0, "aero_play_music_slot"),
    (0x80000610, 0x8000060C, "aero_stop_music_slot"),
    (0x80000638, 0x80000634, "aero_init_sequence_slots"),
    (0x800008D0, 0x800008D0, "aero_load_sequence"),
    (0x80000978, 0x80000974, "aero_update_sequences"),
    (0x80000AFC, 0x80000B14, "aero_depth_to_cents"),
    (0x80000B4C, 0x80000B64, "aero_create_oscillator"),
    (0x80000E24, 0x80000E88, "aero_update_oscillator"),
    (0x800013A0, 0x80001480, "aero_destroy_oscillator"),
    (0x800013C0, 0x800014A0, "aero_play_effect"),
    (0x80001418, 0x800014F8, "aero_stop_effect"),
    (0x8000144C, 0x8000152C, "aero_init_effect_slots"),
    (0x800015C4, 0x800016AC, "aero_update_effects"),
    (0x80001760, 0x80001850, "aero_create_audio_manager"),
    (0x80001A54, 0x80001B5C, "aero_run_audio_thread"),
    (0x80001CA0, 0x80001DC8, "aero_build_audio_frame"),
    (0x80001E50, 0x80001F78, "aero_finish_audio_frame"),
    (0x80001E90, 0x80001FB8, "aero_read_samples"),
    (0x80002028, 0x80002164, "aero_open_sample_cache"),
    (0x80002060, 0x8000219C, "aero_release_sample_buffers"),
    (0x80002180, 0x800022C0, "aero_update_race_sounds"),
    (0x80002E3C, 0x80002F90, "aero_select_engine_sound"),
    (0x80002F74, 0x800030D0, "aero_update_engine_pitch"),
    (0x80003030, 0x80003198, "aero_update_contact_sound"),
    (0x800031D8, 0x80003340, "aero_play_contact_sound"),
    (0x80003288, 0x800033F4, "aero_update_boost_sound"),
    (0x80003344, 0x800034AC, "aero_update_single_ambience"),
    (0x80003A4C, 0x80003BF8, "aero_update_versus_ambience"),
    (0x80003FC8, 0x800041C8, "aero_update_engine_echo"),
    (0x800048B0, 0x80004ACC, "aero_fade_sequence"),
    (0x80004A34, 0x80004C74, "aero_update_audio_players"),
    (0x80004A5C, 0x80004C9C, "aero_reset_effects"),
    (0x80004BF8, 0x80004E38, "aero_stop_all_effects"),
    (0x80004C50, 0x80004E90, "aero_create_sequence_player"),
    (0x80004DBC, 0x80004FFC, "aero_run_music_player"),
    (0x800052FC, 0x80005560, "aero_post_next_sequence_event"),
    (0x8000536C, 0x800055D0, "aero_read_music_event"),
    (0x80005434, 0x80005694, "aero_handle_sequence_midi"),
    (0x80005D6C, 0x8000600C, "aero_change_sequence_tempo"),
    (0x80005EFC, 0x800061A4, "aero_requeue_sequence_event"),
    (0x80005F9C, 0x80006254, "aero_set_sequence_tempo"),
    (0x80005FE0, 0x800062B0, "aero_set_voice_pan"),
    (0x80006090, 0x80006360, "aero_init_race_camera"),
    (0x80006188, 0x80006458, "aero_run_race_camera"),
    (0x800061C4, 0x80006498, "aero_set_camera_lens"),
    (0x80006214, 0x800064EC, "aero_reset_race_camera"),
    (0x800062A0, 0x80006580, "aero_attach_camera"),
    (0x8000631C, 0x80006604, "aero_update_camera_course"),
    (0x800063D0, 0x800066B0, "aero_init_course_sky"),
    (0x8000644C, 0x80006730, "aero_init_course_sections"),
    (0x80006564, 0x80006844, "aero_init_course_objects"),
    (0x80006704, 0x800069E0, "aero_advance_camera_waypoint"),
    (0x80006888, 0x80006B60, "aero_animate_bikini_lights"),
    (0x80006FE0, 0x800073E0, "aero_update_course_sky"),
    (0x800070C4, 0x800074F0, "aero_update_sky_visibility"),
    (0x80007150, 0x8000757C, "aero_register_course_sections"),
    (0x80007310, 0x80007758, "aero_register_course_objects"),
    (0x80007538, 0x80007980, "aero_update_car_visibility"),
    (0x800077B4, 0x80007C38, "aero_register_section_node"),
    (0x800078A8, 0x80007D38, "aero_reset_section_list"),
    (0x8000791C, 0x80007DA8, "aero_register_object_node"),
    (0x80007A70, 0x80007F10, "aero_hold_race_camera"),
    (0x80007A90, 0x80007F30, "aero_update_race_camera_matrices"),
    (0x80007AB0, 0x80007F50, "aero_circle_car_camera"),
    (0x80007BB0, 0x80008040, "aero_approach_grid_camera"),
    (0x80007D08, 0x8000819C, "aero_flyby_grid_camera"),
    (0x80007FA0, 0x8000843C, "aero_inspect_car_camera"),
    (0x80008330, 0x800087DC, "aero_ride_car_camera"),
    (0x800084AC, 0x8000896C, "aero_follow_car_camera"),
    (0x800085F0, 0x80008AB4, "aero_follow_car_far_camera"),
    (0x8000874C, 0x80008C10, "aero_fixed_offset_camera"),
    (0x8000877C, 0x80008C48, "aero_debug_orbit_camera"),
    (0x80008AF0, 0x80008FFC, "aero_debug_free_camera"),
    (0x80008CE4, 0x80009230, "aero_set_follow_offsets"),
    (0x80008D18, 0x80009264, "aero_place_camera_on_axes"),
    (0x80008ED0, 0x80009424, "aero_place_camera_on_spheres"),
    (0x80009070, 0x800095E8, "aero_look_at_car"),
    (0x8000908C, 0x80009604, "aero_publish_view_camera"),
    (0x80009150, 0x800096C0, "aero_init_controllers"),
    (0x80009298, 0x80009800, "aero_bind_si_event"),
    (0x800092C4, 0x8000982C, "aero_read_controllers"),
    (0x800093DC, 0x8000994C, "aero_connected_ports"),
    (0x800093E8, 0x8000995C, "aero_pad_stick_x"),
    (0x80009410, 0x80009988, "aero_pad_stick_y"),
    (0x80009438, 0x800099B4, "aero_pad_held"),
    (0x80009460, 0x800099E0, "aero_pad_pressed"),
    (0x80009488, 0x80009A0C, "aero_present_players"),
    (0x80009494, 0x80009A1C, "aero_filter_pad"),
    (0x80009560, 0x80009B00, "aero_init_controller_pak"),
    (0x80009620, 0x80009BC0, "aero_project_onto_plane"),
    (0x8000970C, 0x80009CB4, "aero_edge_distance"),
    (0x8000983C, 0x80009DF8, "aero_edge_side"),
    (0x8000991C, 0x80009EDC, "aero_build_surface_planes"),
    (0x80009B94, 0x8000A1A4, "aero_plane_from_triangle"),
    (0x80009D10, 0x8000A330, "aero_pose_course_object"),
    (0x80009D70, 0x8000A390, "aero_place_upright_billboard"),
    (0x80009DA4, 0x8000A3CC, "aero_place_facing_billboard"),
    (0x80009DD8, 0x8000A408, "aero_pose_course_shadow"),
    (0x80009E5C, 0x8000A488, "aero_pose_course_shadow_alternate"),
    (0x80009EE0, 0x8000A508, "aero_pulse_course_red"),
    (0x80009F88, 0x8000A5AC, "aero_scroll_square_overlay"),
    (0x8000A0A8, 0x8000A6C8, "aero_bob_upright_billboard"),
    (0x8000A164, 0x8000A78C, "aero_cycle_course_lights"),
    (0x8000A2C8, 0x8000A8F0, "aero_pose_course_glass"),
    (0x8000A350, 0x8000A974, "aero_blink_course_object"),
    (0x8000A5B0, 0x8000ABD4, "aero_pulse_course_blue"),
    (0x8000A65C, 0x8000AC7C, "aero_rock_course_yaw"),
    (0x8000A728, 0x8000AD54, "aero_sweep_course_left"),
    (0x8000A808, 0x8000AE44, "aero_rock_course_pitch"),
    (0x8000A8F4, 0x8000AF38, "aero_spin_course_object_by_parameter"),
    (0x8000A9FC, 0x8000B044, "aero_fade_course_primaries"),
    (0x8000AC24, 0x8000B280, "aero_sweep_course_left_flashing"),
    (0x8000ADB4, 0x8000B420, "aero_sweep_course_side"),
    (0x8000AE94, 0x8000B508, "aero_sweep_course_side_flashing"),
    (0x8000B024, 0x8000B6A0, "aero_sweep_course_right"),
    (0x8000B104, 0x8000B790, "aero_sweep_course_right_flashing"),
    (0x8000B294, 0x8000B930, "aero_slide_shadow_out"),
    (0x8000B388, 0x8000BA24, "aero_slide_shadow_out_40"),
    (0x8000B480, 0x8000BB1C, "aero_slide_shadow_back"),
    (0x8000B574, 0x8000BC10, "aero_slide_shadow_back_40"),
    (0x8000B66C, 0x8000BD08, "aero_slide_shadow_out_80"),
    (0x8000B764, 0x8000BE00, "aero_slide_shadow_out_120"),
    (0x8000B85C, 0x8000BEF8, "aero_slide_shadow_back_80"),
    (0x8000B954, 0x8000BFF0, "aero_slide_shadow_back_120"),
    (0x8000BA4C, 0x8000C0E8, "aero_rock_course_pitch_opposite"),
    (0x8000BB3C, 0x8000C1E0, "aero_pose_course_parameter_color"),
    (0x8000BC04, 0x8000C2C4, "aero_pulse_course_pale"),
    (0x8000BCB0, 0x8000C36C, "aero_fly_course_shadow"),
    (0x8000BEDC, 0x8000C5C8, "aero_scroll_wide_overlay"),
    (0x8000C000, 0x8000C6E8, "aero_pose_course_object_c000"),
    (0x8000C020, 0x8000C708, "aero_pose_course_object_c020"),
    (0x8000C040, 0x8000C728, "aero_pose_course_object_c040"),
    (0x8000C060, 0x8000C748, "aero_pose_course_object_c060"),
    (0x8000C080, 0x8000C768, "aero_pose_course_object_c080"),
    (0x8000C0A0, 0x8000C788, "aero_pose_course_object_c0a0"),
    (0x8000C0C0, 0x8000C7A8, "aero_pose_course_object_c0c0"),
    (0x8000C0E0, 0x8000C7C8, "aero_pose_course_object_c0e0"),
    (0x8000C100, 0x8000C7E8, "aero_pose_course_object_c100"),
    (0x8000C120, 0x8000C808, "aero_spin_course_roll"),
    (0x8000C1EC, 0x8000C8E8, "aero_spin_swaying_course_object"),
    (0x8000C3D0, 0x8000CAE0, "aero_nod_course_object"),
    (0x8000C4AC, 0x8000CBC4, "aero_spin_course_lights"),
    (0x8000C4CC, 0x8000CBE4, "aero_spin_course_lights_reversed"),
    (0x8000C4EC, 0x8000CC04, "aero_spin_course_yaw"),
    (0x8000C5B4, 0x8000CCCC, "aero_scroll_lap_board"),
    (0x8000C6B4, 0x8000CDD0, "aero_spin_course_lights_by_mode"),
    (0x8000C938, 0x8000D054, "aero_pose_course_object_c938"),
    (0x8000C958, 0x8000D074, "aero_pose_course_object_c958"),
    (0x8000C978, 0x8000D094, "aero_leading_lap"),
    (0x8000C99C, 0x8000D0BC, "aero_pose_course_object_c99c"),
    (0x8000C9BC, 0x8000D0DC, "aero_spin_course_blue_tint"),
    (0x8000C9DC, 0x8000D0FC, "aero_spin_course_tint_by_mode"),
    (0x8000CBB4, 0x8000D2C4, "aero_pose_course_object_cbb4"),
    (0x8000CBD4, 0x8000D2E4, "aero_pose_course_object_cbd4"),
    (0x8000CBF4, 0x8000D304, "aero_pose_course_object_cbf4"),
    (0x8000CC14, 0x8000D324, "aero_spin_course_pitch"),
    (0x8000CCD0, 0x8000D3E0, "aero_spin_course_red_tint"),
    (0x8000CCF0, 0x8000D400, "aero_update_sequence"),
    (0x8000CD5C, 0x8000D468, "aero_draw_sequence"),
    (0x8000CDB0, 0x8000D4B8, "aero_reset_sequence"),
    (0x8000CDD0, 0x8000D4D8, "aero_invalidate_sequence"),
    (0x8000CDF8, 0x8000D500, "aero_request_sequence_step"),
    (0x8000CE04, 0x8000D50C, "aero_set_sequence_flag"),
    (0x8000CE14, 0x8000D51C, "aero_is_sequence_step"),
    (0x8000CE40, 0x8000D540, "aero_player1_finish_camera"),
    (0x8000CFC4, 0x8000D6C8, "aero_player2_finish_camera"),
    (0x8000D148, 0x8000D850, "aero_finish_camera"),
    (0x8000D188, 0x8000D890, "aero_orbiting_finish_camera"),
    (0x8000D2B8, 0x8000D9CC, "aero_trackside_finish_camera"),
    (0x8000D670, 0x00000000, "aero_find_safe_position"),
    (0x8000D708, 0x8000DDA0, "aero_intro_draw_ticker"),
    (0x8000D97C, 0x8000E144, "aero_intro_draw_banner"),
    (0x8000DBC0, 0x00000000, "aero_draw_caption_panel"),
    (0x8000DE54, 0x00000000, "aero_draw_course_caption"),
    (0x8000DEDC, 0x8000E390, "aero_begin_white_sprites"),
    (0x8000DFD0, 0x8000E480, "aero_run_intro_demo"),
    (0x8000E090, 0x8000E540, "aero_update_showcase"),
    (0x8000E204, 0x8000E6B4, "aero_draw_showcase"),
    (0x8000E428, 0x8000E8D8, "aero_draw_showcase_craft"),
    (0x8000F1D8, 0x8000F688, "aero_draw_craft_name"),
    (0x8000F51C, 0x8000F9D4, "aero_begin_sprites"),
    (0x8000F5F4, 0x8000FAAC, "aero_draw_sprite"),
    (0x8000F920, 0x8000FDF0, "aero_run_title_demo"),
    (0x8000F990, 0x8000FE60, "aero_draw_no_controller"),
    (0x8000FA40, 0x8000FF10, "aero_run_ending_race_a"),
    (0x8000FAFC, 0x8000FFCC, "aero_draw_ending_race_a"),
    (0x8000FB10, 0x8000FFE0, "aero_player_championship_rank"),
    (0x8000FB90, 0x80010080, "aero_player_championship_points"),
    (0x8000FC10, 0x80010120, "aero_run_ending_race_b"),
    (0x8000FCD0, 0x800101E0, "aero_draw_ending_race_b"),
    (0x8000FCF0, 0x80010200, "aero_update_credits"),
    (0x8000FF38, 0x8001045C, "aero_draw_credits"),
    (0x80010160, 0x800106C0, "aero_init_minimap"),
    (0x8001024C, 0x800107AC, "aero_init_race_hud"),
    (0x80010548, 0x80010AA4, "aero_update_race_hud"),
    (0x80010628, 0x80010B8C, "aero_publish_car_gauges"),
    (0x80010694, 0x80010C18, "aero_init_result_panel"),
    (0x8001071C, 0x80010CA0, "aero_update_minimap"),
    (0x80010870, 0x80010DF0, "aero_place_minimap_marker"),
    (0x80010A68, 0x80010FF0, "aero_init_hud_speed"),
    (0x80010B14, 0x8001109C, "aero_init_hud_dial"),
    (0x80010BBC, 0x80011140, "aero_init_hud_needle_node"),
    (0x80010C14, 0x80011198, "aero_init_hud_lights"),
    (0x80010C4C, 0x800111D0, "aero_init_hud_slider"),
    (0x80010C88, 0x8001120C, "aero_init_hud_position"),
    (0x80010D08, 0x8001128C, "aero_init_hud_times"),
    (0x80010D88, 0x8001130C, "aero_init_hud_map"),
    (0x80010DCC, 0x80011350, "aero_init_hud_gauge"),
    (0x80010E40, 0x800113C8, "aero_update_hud_needle"),
    (0x80010F78, 0x800114FC, "aero_update_hud_speed"),
    (0x80011214, 0x800117A8, "aero_update_hud_lights"),
    (0x800112B8, 0x80011848, "aero_update_hud_slider"),
    (0x8001136C, 0x800118FC, "aero_color_minimap_marker"),
    (0x800113A0, 0x80011940, "aero_game_random"),
    (0x800113DC, 0x8001197C, "aero_game_random_signed"),
    (0x80011428, 0x800119C4, "aero_game_random_sign"),
    (0x8001145C, 0x800119F8, "aero_seed_game_random"),
    (0x80011468, 0x80011A04, "aero_quarter_fraction"),
    (0x80011484, 0x80011A20, "aero_half_fraction"),
    (0x800114A0, 0x80011A3C, "aero_reset_effect_state"),
    (0x800114C0, 0x80011A5C, "aero_tune_color"),
    (0x8001159C, 0x80011B58, "aero_tune_height"),
    (0x80011624, 0x80011BE0, "aero_tune_tenths"),
    (0x800116AC, 0x80011C6C, "aero_tune_presets"),
    (0x800117B0, 0x80011D78, "aero_tune_by_step"),
    (0x80011820, 0x80011E00, "aero_init_car_shadow"),
    (0x800118B4, 0x80011E98, "aero_update_car_shadow"),
    (0x80011B60, 0x800121A0, "aero_init_nozzle_flames"),
    (0x80011CCC, 0x8001230C, "aero_init_boost_flames"),
    (0x80011DCC, 0x8001240C, "aero_update_car_exhaust"),
    (0x80011EC4, 0x8001252C, "aero_update_nozzle_flames"),
    (0x800122C4, 0x8001299C, "aero_update_boost_flames"),
    (0x8001270C, 0x80012E38, "aero_hide_nozzle_flames"),
    (0x80012744, 0x80012E70, "aero_hide_boost_flames"),
    (0x80012770, 0x80012EA0, "aero_init_repair_rings"),
    (0x80012848, 0x80012F78, "aero_init_repair_glow"),
    (0x800128BC, 0x80012FEC, "aero_update_repair_effect"),
    (0x80012904, 0x8001303C, "aero_update_repair_rings"),
    (0x80012B78, 0x800132E0, "aero_update_repair_glow"),
    (0x80012D5C, 0x800134E0, "aero_hide_repair_effect"),
    (0x80012DA0, 0x80013540, "aero_init_hit_sparks"),
    (0x80012EFC, 0x8001369C, "aero_update_hit_sparks"),
    (0x80012FDC, 0x8001378C, "aero_start_hit_spark"),
    (0x80013020, 0x800137D8, "aero_draw_hit_spark"),
    (0x80013428, 0x80013C0C, "aero_hide_hit_spark"),
    (0x80013460, 0x80013C40, "aero_init_water_spray"),
    (0x800135A0, 0x80013D80, "aero_update_water_spray"),
    (0x8001369C, 0x80013E80, "aero_start_water_spray"),
    (0x800136DC, 0x80013EC0, "aero_draw_water_spray"),
    (0x80013A98, 0x800142B0, "aero_hide_water_spray"),
    (0x80013B20, 0x80014330, "aero_init_damage_sparks"),
    (0x80013C8C, 0x8001449C, "aero_update_damage_sparks"),
    (0x80013F40, 0x80014790, "aero_update_car_effects"),
    (0x80013FA8, 0x800147F8, "aero_init_car_effects"),
    (0x80014000, 0x80014850, "aero_init_wreck_sprites"),
    (0x8001412C, 0x8001497C, "aero_update_wreck_sprites"),
    (0x80014420, 0x80014CB0, "aero_init_impact_effects"),
    (0x80014534, 0x80014DC4, "aero_update_impact_effects"),
    (0x80014718, 0x80014FA4, "aero_update_impact_flash"),
    (0x8001496C, 0x80015234, "aero_update_impact_flame"),
    (0x80014C78, 0x80015568, "aero_update_impact_spark"),
    (0x80015160, 0x80015AA0, "aero_control_simple_rival"),
    (0x800151E0, 0x80015B20, "aero_control_rival"),
    (0x80015260, 0x80015BA0, "aero_control_demo_car"),
    (0x800152FC, 0x80015C34, "aero_drive_racing_line"),
    (0x80015594, 0x80015EE0, "aero_cpu_wait_for_start"),
    (0x8001568C, 0x80015FE4, "aero_cpu_race_racing_line"),
    (0x800156E4, 0x80016040, "aero_cpu_race_simple_line"),
    (0x8001573C, 0x8001609C, "aero_cpu_respawn_at_start"),
    (0x8001583C, 0x800161B0, "aero_cpu_vanish"),
    (0x80015898, 0x8001620C, "aero_drive_simple_line"),
    (0x80015A2C, 0x800163A4, "aero_apply_racing_line_flags"),
    (0x80015A8C, 0x80016408, "aero_steer_to_line"),
    (0x80015C40, 0x800165B0, "aero_reset_scene_state"),
    (0x80015C8C, 0x800165FC, "aero_run_scene_frame"),
    (0x80015D70, 0x800166E4, "aero_load_scene_overlay"),
    (0x80015E04, 0x80016778, "aero_load_course_overlay"),
    (0x80015EC0, 0x80016834, "aero_reset_race_setup"),
    (0x80015F2C, 0x800168A0, "aero_load_common_assets"),
    (0x80015FD0, 0x80016940, "aero_run_race_scene"),
    (0x80016238, 0x80016BCC, "aero_split_race_time"),
    (0x800162C0, 0x80016C58, "aero_enter_race_phase"),
    (0x80016464, 0x80016DE8, "aero_update_race_progress"),
    (0x80016890, 0x80017234, "aero_update_countdown"),
    (0x800169E0, 0x8001737C, "aero_apply_race_outcome"),
    (0x80016B58, 0x80017500, "aero_toggle_pause"),
    (0x80016B7C, 0x80017524, "aero_setup_race"),
    (0x80016D44, 0x80017708, "aero_setup_race_rules"),
    (0x8001728C, 0x80017C58, "aero_prepare_ghosts"),
    (0x80017454, 0x80017E28, "aero_enter_countdown"),
    (0x8001745C, 0x80017E30, "aero_update_pause_menu"),
    (0x800176B4, 0x800180A0, "aero_update_race_exit"),
    (0x800177A0, 0x80018194, "aero_clear_race_result"),
    (0x8001787C, 0x80018270, "aero_clear_championship_rows"),
    (0x800178F0, 0x800182E4, "aero_publish_race_result"),
    (0x80017CA8, 0x800186B4, "aero_publish_ranked_rival"),
    (0x80017DBC, 0x800187E0, "aero_save_championship_row"),
    (0x80017EE0, 0x80018910, "aero_setup_course_lighting"),
    (0x80018008, 0x80018A50, "aero_setup_race_views"),
    (0x80018274, 0x80018CBC, "aero_cycle_camera_view"),
    (0x80018380, 0x80018DCC, "aero_create_race_camera"),
    (0x800187A8, 0x80019214, "aero_list_race_nodes"),
    (0x80018944, 0x80019384, "aero_list_panel_node"),
    (0x80018968, 0x800193A4, "aero_update_race_cameras"),
    (0x80018A58, 0x800194A8, "aero_start_finish_cameras"),
    (0x80018BA0, 0x80019624, "aero_create_player_panels"),
    (0x80018C40, 0x800196C8, "aero_update_player_panels"),
    (0x80018C84, 0x80019710, "aero_update_race_car_nodes"),
    (0x80018CF0, 0x80019780, "aero_draw_panel_markers"),
    (0x80018D6C, 0x800197FC, "aero_draw_panel_marker"),
    (0x80018E90, 0x80019920, "aero_ignore_camera"),
    (0x80018EA0, 0x80019930, "aero_draw_layer_overlays"),
    (0x800191FC, 0x80019C94, "aero_intro_draw_overlays"),
    (0x80019508, 0x80019FB4, "aero_draw_race_outcome"),
    (0x80019630, 0x8001A0B0, "aero_draw_race_hud"),
    (0x800199A0, 0x8001A3D8, "aero_draw_race_clock"),
    (0x80019B90, 0x8001A5D0, "aero_draw_course_markers"),
    (0x80019D0C, 0x8001A750, "aero_draw_hud_sprite"),
    (0x8001A020, 0x8001AA6C, "aero_draw_lap_times"),
    (0x8001A750, 0x8001B1BC, "aero_draw_speed"),
    (0x8001A7FC, 0x8001B290, "aero_draw_speed_gauge"),
    (0x8001A9D4, 0x8001B468, "aero_fill_hud_rectangle"),
    (0x8001AB94, 0x8001B628, "aero_draw_race_message"),
    (0x8001AC64, 0x8001B6FC, "aero_draw_wrong_way"),
    (0x8001ADC4, 0x8001B858, "aero_draw_rank"),
    (0x8001B004, 0x8001BAAC, "aero_draw_view_selector"),
    (0x8001B35C, 0x8001BE04, "aero_draw_energy_gauge"),
    (0x8001B58C, 0x8001C050, "aero_load_sprite_texture"),
    (0x8001BAD4, 0x00000000, "aero_reset_demo_position"),
    (0x8001BB20, 0x00000000, "aero_draw_demo_position"),
    (0x8001BE50, 0x8001C5F0, "aero_draw_pause_menu"),
    (0x8001BFE4, 0x8001C77C, "aero_set_pause_color"),
    (0x8001C030, 0x8001C7C0, "aero_draw_championship_results"),
    (0x8001C268, 0x8001CA04, "aero_select_course_song"),
    (0x8001C29C, 0x8001CA38, "aero_draw_round_results"),
    (0x8001C758, 0x8001CF10, "aero_draw_championship_points"),
    (0x8001C910, 0x8001D0D0, "aero_create_race_cars"),
    (0x8001CE30, 0x8001D600, "aero_select_gate_tables"),
    (0x8001CF48, 0x8001D720, "aero_update_standings"),
    (0x8001D218, 0x8001D9F8, "aero_update_race_cars"),
    (0x8001D418, 0x8001DC24, "aero_create_race_car"),
    (0x8001D598, 0x8001DDB0, "aero_distance_to_gate"),
    (0x8001D660, 0x8001DE80, "aero_update_race_time"),
    (0x8001D7F0, 0x8001E02C, "aero_measure_frame_time"),
    (0x8001D8D0, 0x8001E148, "aero_update_racer_lap"),
    (0x8001DD30, 0x8001E598, "aero_record_best_lap"),
    (0x8001DD80, 0x8001E5EC, "aero_mark_best_laps"),
    (0x8001DF40, 0x8001E7A4, "aero_retire_finished_car"),
    (0x8001DF74, 0x8001E7D8, "aero_start_final_lap_music"),
    (0x8001E004, 0x8001E868, "aero_total_lap_times"),
    (0x8001E06C, 0x8001E8D8, "aero_finish_car"),
    (0x8001E1C0, 0x8001EA30, "aero_stop_race_audio"),
    (0x8001E218, 0x8001EA88, "aero_update_race_warnings"),
    (0x8001E340, 0x8001EBB4, "aero_setup_race_audio"),
    (0x8001E46C, 0x8001ECE4, "aero_play_song_18"),
    (0x8001E4A4, 0x8001ED1C, "aero_play_song_16"),
    (0x8001E4E0, 0x8001ED60, "aero_init_render_frames"),
    (0x8001E540, 0x8001EDC0, "aero_render_game_frame"),
    (0x8001E6FC, 0x8001EF8C, "aero_finish_render_frames"),
    (0x8001E870, 0x8001F110, "aero_next_framebuffer"),
    (0x8001E8A4, 0x8001F144, "aero_last_framebuffer"),
    (0x8001E8D8, 0x8001F178, "aero_build_frame_display_list"),
    (0x8001EB1C, 0x8001F3C8, "aero_submit_graphics_task"),
    (0x8001EC78, 0x8001F524, "aero_clear_frame_buffers"),
    (0x8001EDBC, 0x8001F668, "aero_clear_split_frame_buffers"),
    (0x8001F01C, 0x8001F8C4, "aero_draw_scene_0"),
    (0x8001F040, 0x8001F8E8, "aero_draw_scene_2"),
    (0x8001F0B4, 0x8001F95C, "aero_draw_scene_3"),
    (0x8001F0D8, 0x8001F980, "aero_draw_scene_4"),
    (0x8001F10C, 0x8001F9B4, "aero_draw_scene_6"),
    (0x8001F150, 0x8001F9F0, "aero_set_segment"),
    (0x8001F174, 0x8001FA14, "aero_begin_display_list"),
    (0x8001F2BC, 0x8001FB5C, "aero_end_display_list"),
    (0x8001F2E8, 0x8001FB88, "aero_emit_clip_ratio"),
    (0x8001F59C, 0x8001FE40, "aero_emit_view_projection"),
    (0x8001F6A0, 0x8001FF50, "aero_set_text_fields"),
    (0x8001F6B4, 0x8001FF64, "aero_set_text_position"),
    (0x8001F6C8, 0x8001FF78, "aero_move_text_position"),
    (0x8001F6F4, 0x8001FFA4, "aero_set_text_advance"),
    (0x8001F700, 0x8001FFB0, "aero_set_text_scale"),
    (0x8001F75C, 0x80020014, "aero_set_text_color"),
    (0x8001F790, 0x80020048, "aero_draw_text"),
    (0x80020190, 0x80020AB0, "aero_set_directional_lights"),
    (0x80020260, 0x80020BB0, "aero_init_scene"),
    (0x80020418, 0x80020D68, "aero_init_camera"),
    (0x800204E0, 0x80020E30, "aero_init_node"),
    (0x80020504, 0x80020E54, "aero_reset_node"),
    (0x800205AC, 0x80020EFC, "aero_enable_layer"),
    (0x80020624, 0x80020F78, "aero_set_scene_fog"),
    (0x80020684, 0x80020FE0, "aero_link_scene_object"),
    (0x800206B0, 0x80021014, "aero_unlink_scene_object"),
    (0x80020748, 0x800210C4, "aero_update_camera_matrices"),
    (0x800207F4, 0x80021180, "aero_update_node_matrix_2"),
    (0x800209B0, 0x80021360, "aero_update_node_matrix_4"),
    (0x80020B68, 0x8002152C, "aero_update_node_matrix_5"),
    (0x80020D1C, 0x800216F4, "aero_compose_node_matrix"),
    (0x80020EA8, 0x80021888, "aero_colors_equal"),
    (0x80020EFC, 0x800218E8, "aero_draw_solid_rectangle"),
    (0x80021078, 0x80021A64, "aero_draw_frame_wipe"),
    (0x80021674, 0x80022064, "aero_select_material"),
    (0x800216E0, 0x800220D8, "aero_emit_geometry_mode"),
    (0x800217F4, 0x800221EC, "aero_emit_material"),
    (0x80021A80, 0x80022480, "aero_set_material_bytes"),
    (0x80021B38, 0x80022538, "aero_draw_car_model"),
    (0x800222C0, 0x80022CE0, "aero_prepare_render_frame"),
    (0x80022408, 0x80022E38, "aero_draw_hud_layers"),
    (0x800226AC, 0x800230F4, "aero_build_node_matrices"),
    (0x80022788, 0x800231DC, "aero_build_layer_viewport"),
    (0x800227E4, 0x80023238, "aero_build_scene_viewport"),
    (0x80022B40, 0x800235FC, "aero_orient_billboards"),
    (0x80022C30, 0x80023700, "aero_draw_node_tree"),
    (0x80022FD0, 0x80023ADC, "aero_emit_billboard_matrix"),
    (0x800230C8, 0x80023BD8, "aero_load_node_texture"),
    (0x80023930, 0x800244A0, "aero_draw_backdrop"),
    (0x80023C90, 0x80024800, "aero_atanf"),
    (0x80023E7C, 0x800249FC, "aero_atan2f"),
    (0x80023F70, 0x80024B00, "aero_sort_words"),
    (0x80024094, 0x80024C28, "aero_swap_words"),
    (0x800240C0, 0x80024C50, "aero_rand"),
    (0x800240F0, 0x80024C80, "aero_srand"),
    (0x80024100, 0x80024C90, "aero_midpoint_direction"),
    (0x800241F0, 0x80024D90, "aero_copy_matrix"),
    (0x80024240, 0x80024DE0, "aero_normalize_vector"),
    (0x800242E0, 0x80024E70, "aero_plane_distance"),
    (0x8002431C, 0x80024EAC, "aero_point_distance"),
    (0x80024370, 0x80024F00, "aero_matrix_concatenate"),
    (0x80024840, 0x80025400, "aero_matrix_rotation_0"),
    (0x80024988, 0x8002555C, "aero_matrix_rotation_0_fixed"),
    (0x800249D0, 0x800255A0, "aero_matrix_rotation_1"),
    (0x80024B18, 0x80025708, "aero_matrix_rotation_1_fixed"),
    (0x80024B60, 0x80025750, "aero_matrix_rotation_3"),
    (0x80024C9C, 0x8002589C, "aero_matrix_rotation_3_fixed"),
    (0x80024CE0, 0x800258E0, "aero_matrix_rotation_2"),
    (0x80024E14, 0x80025A24, "aero_matrix_rotation_2_fixed"),
    (0x80024E60, 0x80025A70, "aero_matrix_rotation_4"),
    (0x80024F94, 0x80025BC0, "aero_matrix_rotation_4_fixed"),
    (0x80024FE0, 0x80025C10, "aero_matrix_rotation_5"),
    (0x80025120, 0x80025D58, "aero_matrix_rotation_5_fixed"),
    (0x80025170, 0x80025DA0, "aero_matrix_rotate_unit_axis"),
    (0x800252D0, 0x80025F14, "aero_matrix_rotate_unit_axis_fixed"),
    (0x80025320, 0x80025F60, "aero_normalize_component_pointers"),
    (0x800253C0, 0x80026000, "aero_approach_vector_in_steps"),
    (0x80025458, 0x80026098, "aero_approach_vector_by_ratio"),
    (0x800254F0, 0x80026130, "aero_approach_in_steps"),
    (0x80025578, 0x800261B8, "aero_approach_by_ratio"),
    (0x80025610, 0x8002624C, "aero_approach_integer"),
    (0x800256C0, 0x800262FC, "aero_approach_unsigned_byte"),
    (0x80025778, 0x800263B4, "aero_approach_signed_byte"),
    (0x80025840, 0x80026470, "aero_single_bit_index"),
    (0x80025920, 0x80026600, "aero_copy_string"),
    (0x8002594C, 0x8002662C, "aero_copy_characters"),
    (0x800259C0, 0x800266A0, "aero_compare_strings"),
    (0x80025A10, 0x800266F0, "aero_run_boot_screens"),
    (0x80026000, 0x80026A58, "aero_setup_boot_logo"),
    (0x80026120, 0x80026B74, "aero_draw_boot_caption"),
    (0x80026384, 0x00000000, "aero_check_save_pak"),
    (0x8002648C, 0x00000000, "aero_find_save_note"),
    (0x800264D4, 0x00000000, "aero_check_free_notes"),
    (0x80026524, 0x00000000, "aero_check_free_pages"),
    (0x80026578, 0x00000000, "aero_report_pak_error"),
    (0x800265A0, 0x80026E00, "aero_return_to_logos"),
    (0x800265D0, 0x80026E30, "aero_run_title_screen"),
    (0x80026B34, 0x80027344, "aero_draw_resting_arrow"),
    (0x80026DE8, 0x80027600, "aero_step_upper_arrow"),
    (0x80027104, 0x80027920, "aero_step_lower_arrow"),
    (0x80027424, 0x80027C44, "aero_setup_title"),
    (0x800275EC, 0x80027E08, "aero_select_mode_picture"),
    (0x800277E0, 0x80028004, "aero_check_unlock_buttons"),
    (0x80027870, 0x80028090, "aero_run_results_screen"),
    (0x80028298, 0x80028B0C, "aero_draw_race_order_page"),
    (0x800283D4, 0x80028C48, "aero_draw_player_result_page"),
    (0x80028710, 0x80028F90, "aero_draw_course_badge"),
    (0x80028950, 0x800291D8, "aero_draw_race_heading"),
    (0x800289D4, 0x80029260, "aero_draw_place_labels"),
    (0x80028B04, 0x80029394, "aero_draw_rank_labels"),
    (0x80028C9C, 0x80029530, "aero_draw_craft_frames"),
    (0x80028DB8, 0x80029650, "aero_draw_row_rules"),
    (0x80029250, 0x80029AD4, "aero_reveal_craft_pictures"),
    (0x80029474, 0x80029D00, "aero_draw_player_marker"),
    (0x80029514, 0x80029DA4, "aero_draw_race_times"),
    (0x800297DC, 0x8002A0B8, "aero_draw_player_time"),
    (0x80029A94, 0x8002A37C, "aero_draw_player_place"),
    (0x80029B6C, 0x8002A45C, "aero_draw_winner_banner"),
    (0x80029E98, 0x8002A788, "aero_draw_first_place_panel"),
    (0x80029F70, 0x8002A86C, "aero_draw_other_place_panel"),
    (0x8002A0D0, 0x8002A9D8, "aero_draw_result_craft"),
    (0x8002A8F0, 0x8002B208, "aero_draw_course_panel"),
    (0x8002AD2C, 0x8002B644, "aero_draw_standings_panel"),
    (0x8002B128, 0x8002BA44, "aero_draw_rank_movements"),
    (0x8002B2D8, 0x8002BBF8, "aero_draw_standings_points"),
    (0x8002B6D0, 0x8002C064, "aero_draw_standings_names"),
    (0x8002B8F0, 0x8002C290, "aero_draw_tinted_name"),
    (0x8002BC28, 0x8002C5CC, "aero_draw_results_backdrop"),
    (0x8002BE5C, 0x8002C80C, "aero_draw_time_backdrop"),
    (0x8002C080, 0x8002CA3C, "aero_draw_place_backdrop"),
    (0x8002C1E8, 0x8002CBA8, "aero_blink_player_row"),
    (0x8002C300, 0x8002CCCC, "aero_start_results_exit"),
    (0x8002C480, 0x8002CE40, "aero_choose_next_scene"),
    (0x8002CB40, 0x8002D518, "aero_toggle_results_choice"),
    (0x8002CBD4, 0x8002D5AC, "aero_layout_race_order"),
    (0x8002CD88, 0x8002D760, "aero_layout_player_result"),
    (0x8002D0C4, 0x8002DA9C, "aero_layout_standings"),
    (0x8002D2A8, 0x8002DC80, "aero_place_choice_rects"),
    (0x8002D350, 0x8002DD28, "aero_setup_results"),
    (0x8002D4B0, 0x8002DE80, "aero_order_race_results"),
    (0x8002D8CC, 0x8002E2CC, "aero_estimate_finish_time"),
    (0x8002DA2C, 0x8002E42C, "aero_choose_rivals"),
    (0x8002DF78, 0x8002E9B0, "aero_score_championship"),
    (0x80038BF4, 0x80039848, "aero_draw_name_entry_title"),
    (0x80038FD0, 0x80039C28, "aero_draw_corner_marks"),
    (0x800390B0, 0x80039D0C, "aero_draw_record_times"),
    (0x800394C8, 0x8003A1C0, "aero_draw_unused_record_lap"),
    (0x80039670, 0x8003A370, "aero_draw_record_heading"),
    (0x80039868, 0x8003A570, "aero_update_course_records"),
    (0x80039D9C, 0x8003AAAC, "aero_layout_record_page"),
    (0x8003A190, 0x8003AEA0, "aero_draw_versus_results"),
    (0x8003A280, 0x8003AF94, "aero_draw_versus_panels"),
    (0x8003A7C4, 0x8003B4EC, "aero_draw_versus_row_labels"),
    (0x8003ADA8, 0x8003BAD4, "aero_draw_versus_times"),
    (0x8003B1F0, 0x8003BF78, "aero_draw_unused_versus_lap"),
    (0x8003B398, 0x8003C128, "aero_draw_versus_heading"),
    (0x8003B5C4, 0x8003C360, "aero_draw_versus_outcome"),
    (0x8003B9A8, 0x8003C744, "aero_layout_versus_results"),
    (0x8003BC40, 0x8003C9E0, "aero_setup_options"),
    (0x8003C040, 0x8003CDE0, "aero_run_options_screen"),
    (0x8003C498, 0x8003D258, "aero_run_options_music"),
    (0x8003C794, 0x8003D560, "aero_run_options_sound"),
    (0x8003C9F8, 0x8003D7D4, "aero_run_options_music_volume"),
    (0x8003CAC8, 0x8003D8B4, "aero_run_options_effect_volume"),
    (0x8003CC60, 0x8003DA54, "aero_count_preview_lengths"),
    (0x8003CD08, 0x8003DAEC, "aero_run_options_stereo"),
    (0x8003CDC4, 0x8003DBA8, "aero_draw_option_labels"),
    (0x8003CEC0, 0x8003DCA4, "aero_draw_option_panels"),
    (0x8003D300, 0x8003E110, "aero_draw_option_arrows"),
    (0x8003D5F4, 0x8003E410, "aero_draw_playing_marks"),
    (0x8003DC0C, 0x8003EA30, "aero_draw_option_speaker"),
    (0x8003DDC0, 0x8003EBE4, "aero_draw_song_cursor"),
    (0x8003DE4C, 0x8003EC74, "aero_draw_song_label"),
    (0x8003E02C, 0x8003EE60, "aero_draw_sound_label"),
    (0x8003E0FC, 0x8003EF34, "aero_draw_volume_sliders"),
    (0x8003E3C4, 0x8003F20C, "aero_draw_audio_output_marks"),
    (0x8003E8A0, 0x8003F704, "aero_shade_other_options"),
    (0x8003E9B8, 0x8003F824, "aero_adjust_volume_slider"),
    (0x8003EC6C, 0x8003FADC, "aero_blink_options_exit"),
    (0x8003ED00, 0x8003FB80, "aero_run_main_menu"),
    (0x8003EDFC, 0x8003FC94, "aero_run_race_setup"),
    (0x8003EF88, 0x8003FE28, "aero_setup_craft_select"),
    (0x8003F4A8, 0x80040348, "aero_run_craft_select"),
    (0x8003F98C, 0x80040848, "aero_draw_selected_craft_model"),
    (0x8003FC40, 0x80040B0C, "aero_draw_craft_nameplate"),
    (0x80040010, 0x80040EE8, "aero_draw_craft_maker_logo"),
    (0x80040138, 0x80041018, "aero_draw_craft_carousel"),
    (0x80040698, 0x80041588, "aero_draw_scrolling_carousel"),
    (0x80040860, 0x8004175C, "aero_draw_craft_description"),
    (0x80040BBC, 0x80041AC0, "aero_draw_craft_panel"),
    (0x80040DEC, 0x80041CF4, "aero_draw_craft_arrows"),
    (0x80058114, 0x80058308, "aero_update_car"),
    (0x8005A034, 0x8005A38C, "aero_rebuild_car_model"),
    (0x8005A2D4, 0x8005A660, "aero_update_car_animation"),
    (0x8005C750, 0x8005CCD0, "aero_player1_vehicle_input"),
    (0x8005C878, 0x8005CDF4, "aero_player2_vehicle_input"),
    (0x8005C9E4, 0x8005CF60, "aero_map_vehicle_controls"),
    (0x8005CB50, 0x8005D0E4, "aero_step_steering"),
    (0x8005CC48, 0x8005D228, "aero_step_pitch"),
    (0x8005CD40, 0x8005D36C, "aero_control_countdown"),
    (0x8005CED4, 0x8005D520, "aero_control_race"),
    (0x8005D04C, 0x8005D6A8, "aero_control_respawn"),
    (0x8005D14C, 0x8005D7BC, "aero_control_idle"),
    (0x8006502C, 0x800659BC, "aero_finish_rcp_task"),
    (0x800650D8, 0x80065A6C, "aero_append_rcp_task"),
    (0x80065140, 0x80065AD8, "aero_start_rcp_tasks"),
    (0x80065204, 0x80065BA4, "aero_yield_rcp_task"),
    (0x80065240, 0x80065BE8, "aero_schedule_rcp_tasks"),
    (0x800653F0, 0x80065DB0, "aero_boot"),
    (0x80065454, 0x80065E14, "aero_idle_thread"),
    (0x800654C0, 0x80065E80, "aero_parse_boot_options"),
    (0x80065630, 0x800660F0, "aero_init_cartridge_access"),
    (0x80065690, 0x80066150, "aero_read_cartridge"),
    (0x80065704, 0x800661C4, "aero_read_cartridge_range"),
    (0x80065740, 0x80066200, "aero_create_main_thread"),
    (0x8006578C, 0x8006624C, "aero_start_main_thread"),
    (0x800657B0, 0x80066270, "aero_main_thread"),
    (0x80065884, 0x80066340, "aero_init_systems"),
    (0x800658FC, 0x800663AC, "aero_main_loop"),
    (0x80065AD0, 0x00000000, "aero_select_video_mode"),
    (0x80065B00, 0x80066590, "aero_init_audio_heap"),
    (0x80065B40, 0x800665D0, "aero_allocate_audio"),
    (0x80065BB0, 0x80066640, "aero_relocate_instrument"),
    (0x80065CA4, 0x80066734, "aero_relocate_bank_file"),
    (0x80065DA8, 0x80066838, "aero_relocate_sequence_file"),
    (0x80065DF0, 0x80066880, "aero_set_sequencer_bank"),
    (0x80066020, 0x80066AB0, "aero_set_player_volume"),
    (0x80066060, 0x80066AF0, "aero_stop_sequence"),
    (0x80066310, 0x80066DA0, "aero_read_sequence_byte"),
    (0x800663D4, 0x80066E64, "aero_read_sequence_number"),
    (0x80066434, 0x80066EC4, "aero_read_sequence_event"),
    (0x8006672C, 0x800671BC, "aero_open_sequence"),
    (0x80066840, 0x800672D0, "aero_mark_sequence_ticks"),
    (0x800669AC, 0x8006743C, "aero_get_sequence_ticks"),
    (0x800669B4, 0x80067444, "aero_seconds_to_track_ticks"),
    (0x80066AB0, 0x80067540, "aero_track_ticks_to_seconds"),
    (0x80066B1C, 0x800675AC, "aero_next_sequence_delta"),
    (0x80066C90, 0x80067720, "aero_set_player_sequence"),
    (0x80066CD0, 0x80067760, "aero_play_sequence"),
    (0x80066D00, 0x80067790, "aero_cents_to_ratio"),
    (0x80066D50, 0x800677E0, "aero_sinf"),
    (0x80066F10, 0x800679A0, "aero_remove_sound_events"),
    (0x80066F9C, 0x80067A2C, "aero_run_sound_player"),
    (0x800674E4, 0x80067F74, "aero_create_sound_player"),
    (0x80067620, 0x800680B0, "aero_allocate_sound"),
    (0x800676C0, 0x80068150, "aero_select_sound"),
    (0x800676E0, 0x80068170, "aero_set_sound_volume"),
    (0x80067740, 0x800681D0, "aero_set_sound_pan"),
    (0x800677A0, 0x80068230, "aero_set_sound_effect"),
    (0x80067800, 0x80068290, "aero_set_sound_pitch"),
    (0x80067860, 0x800682F0, "aero_stop_target_sound"),
    (0x800678B0, 0x80068340, "aero_target_sound_state"),
    (0x800678D0, 0x80068360, "aero_release_sound"),
    (0x80067920, 0x800683B0, "aero_play_target_sound"),
    (0x80067AF0, 0x80068580, "aero_unlink_audio_node"),
    (0x80067B20, 0x800685B0, "aero_insert_audio_node"),
    (0x80067B44, 0x800685D4, "aero_stop_synthesizer"),
    (0x80067B7C, 0x8006860C, "aero_start_synthesizer"),
    (0x80067E50, 0x800688E0, "aero_configure_player_voices"),
    (0x80067E80, 0x80068910, "aero_configure_voices"),
    (0x80067FF8, 0x80068A88, "aero_microseconds_to_samples"),
    (0x80068050, 0x80068AE0, "aero_retire_voice"),
    (0x80068088, 0x80068B18, "aero_free_retired_voices"),
    (0x800680E8, 0x80068B78, "aero_free_synth_update"),
    (0x80068100, 0x80068B90, "aero_allocate_synth_update"),
    (0x80068138, 0x80068BC8, "aero_render_audio"),
    (0x800683D0, 0x80068E60, "aero_create_synthesizer"),
    (0x80068820, 0x800692B0, "aero_set_channel_instrument"),
    (0x80068874, 0x80069304, "aero_reset_channel"),
    (0x800688F4, 0x80069384, "aero_load_player_bank"),
    (0x800689B0, 0x80069440, "aero_envelope_remaining"),
    (0x800689D4, 0x80069464, "aero_note_volume"),
    (0x80068A5C, 0x800694EC, "aero_release_note_voice"),
    (0x80068B88, 0x80069618, "aero_voice_needs_release"),
    (0x80068C30, 0x800696C0, "aero_free_note"),
    (0x80068CA0, 0x80069730, "aero_queue_sequence_event"),
    (0x80068D7C, 0x8006980C, "aero_change_tempo"),
    (0x80068DF4, 0x80069884, "aero_note_pan"),
    (0x80068E3C, 0x800698CC, "aero_find_note"),
    (0x80068EB0, 0x80069940, "aero_allocate_note"),
    (0x80068F20, 0x800699B0, "aero_find_channel_sound"),
    (0x8006901C, 0x80069AAC, "aero_handle_midi_event"),
    (0x8006983C, 0x8006A2CC, "aero_run_sequence_player"),
    (0x80069E60, 0x8006A8F0, "aero_stop_oscillators"),
    (0x80069F64, 0x8006A9F4, "aero_clear_channels"),
    (0x80069FD4, 0x8006AA64, "aero_init_track_player"),
    (0x8006A160, 0x8006ABF0, "aero_remove_audio_events"),
    (0x8006A20C, 0x8006AC9C, "aero_discard_audio_events"),
    (0x8006A27C, 0x8006AD0C, "aero_post_audio_event"),
    (0x8006A3A0, 0x8006AE30, "aero_take_audio_event"),
    (0x8006A42C, 0x8006AEBC, "aero_init_audio_events"),
    (0x8006A4A0, 0x8006AF30, "aero_add_synth_player"),
    (0x8006A4F0, 0x8006AF80, "aero_stop_voice"),
    (0x8006A570, 0x8006B000, "aero_free_voice"),
    (0x8006A620, 0x8006B0B0, "aero_set_voice_volume"),
    (0x8006A6C0, 0x8006B150, "aero_set_voice_pitch"),
    (0x8006A750, 0x8006B1E0, "aero_find_voice_channel"),
    (0x8006A838, 0x8006B2C8, "aero_allocate_voice"),
    (0x8006A980, 0x8006B410, "aero_start_voice_with"),
    (0x8006AA70, 0x8006B500, "aero_set_voice_effect"),
    (0x8006ABB0, 0x8006B640, "aero_matrix_scale"),
    (0x8006AC04, 0x8006B694, "aero_matrix_scale_fixed"),
    (0x8006AC50, 0x8006B6E0, "aero_coss"),
    (0x8006AC80, 0x8006B710, "aero_cosf"),
    (0x8006ADF0, 0x8006B880, "aero_sqrtf"),
    (0x8006AE70, 0x8006B900, "aero_limit_controllers"),
    (0x8006B050, 0x8006BB68, "aero_parse_controllers"),
    (0x8006B120, 0x8006BC38, "aero_pack_controller_request"),
    (0x8006B354, 0x8006BE9C, "aero_pack_button_read"),
    (0x8006B440, 0x00000000, "aero_open_pak"),
    (0x8006B6E0, 0x8006C520, "aero_sins"),
    (0x8006B750, 0x8006C590, "aero_matrix_translate"),
    (0x8006B798, 0x8006C5D8, "aero_matrix_translate_fixed"),
    (0x8006B7F0, 0x8006C630, "aero_matrix_rotate"),
    (0x8006B984, 0x8006C7C4, "aero_matrix_rotate_fixed"),
    (0x8006B9E0, 0x8006D300, "aero_append_text"),
    (0x8006BA04, 0x8006D324, "aero_format_text"),
    (0x8006BC90, 0x8006CA50, "aero_matrix_perspective_fixed"),
    (0x8006BCF0, 0x8006CAB0, "aero_matrix_look_at"),
    (0x8006BFA8, 0x8006CD68, "aero_matrix_look_at_fixed"),
    (0x8006C020, 0x8006CDE0, "aero_matrix_transform"),
    (0x8006C0C0, 0x8006CE80, "aero_matrix_multiply"),
    (0x8006C230, 0x8006CFF0, "aero_matrix_to_fixed"),
    (0x8006C330, 0x8006D0F0, "aero_matrix_identity"),
    (0x8006C3B8, 0x8006D178, "aero_matrix_identity_fixed"),
    (0x8006C3E8, 0x8006D1A8, "aero_matrix_from_fixed"),
    (0x8006C4A0, 0x8006D260, "aero_clear_memory"),
    (0x8006C540, 0x8006D380, "aero_shift_right_u64"),
    (0x8006C56C, 0x8006D3AC, "aero_remainder_u64"),
    (0x8006C5A8, 0x8006D3E8, "aero_divide_u64"),
    (0x8006C5E4, 0x8006D424, "aero_shift_left_u64"),
    (0x8006C610, 0x8006D450, "aero_modulo_u64"),
    (0x8006C64C, 0x8006D48C, "aero_divide_s64"),
    (0x8006C6A8, 0x8006D4E8, "aero_multiply_u64"),
    (0x8006C6D8, 0x8006D518, "aero_divide_with_remainder"),
    (0x8006C738, 0x8006D578, "aero_modulo_s64"),
    (0x8006C7D4, 0x8006D614, "aero_shift_right_s64"),
    (0x8006CA34, 0x8006DB14, "aero_u64_to_double"),
    (0x8006CA68, 0x8006DB48, "aero_u64_to_float"),
    (0x8006CD00, 0x8006DDE0, "aero_discard_text"),
    (0x8006CD1C, 0x8006DDF4, "aero_print_debug_text"),
    (0x8006CD40, 0x8006DE40, "aero_copy_memory"),
    (0x8006CD6C, 0x8006DE6C, "aero_text_length"),
    (0x8006CD94, 0x8006DE94, "aero_find_character"),
    (0x8006CDE0, 0x00000000, "aero_find_pak_note"),
    (0x8006CFA0, 0x00000000, "aero_count_pak_notes"),
    (0x8006D0F0, 0x00000000, "aero_count_free_pak_bytes"),
    (0x8006D240, 0x8006DEE0, "aero_normalize_components"),
    (0x8006D2D0, 0x00000000, "aero_describe_pak_note"),
    (0x8006D5C0, 0x00000000, "aero_refresh_pak_id"),
    (0x8006D820, 0x00000000, "aero_delete_pak_note"),
    (0x8006DB00, 0x00000000, "aero_release_pak_pages"),
    (0x8006DD48, 0x00000000, "aero_sum_pak_page"),
    (0x8006E0FC, 0x8006ECD0, "aero_pack_eeprom_read"),
    (0x8006E6C0, 0x00000000, "aero_pack_pak_write_block"),
    (0x8006EB20, 0x00000000, "aero_follow_pak_link"),
    (0x8006EC1C, 0x00000000, "aero_transfer_pak_note"),
    (0x8006F040, 0x00000000, "aero_create_pak_note"),
    (0x8006F4C4, 0x00000000, "aero_allocate_pak_pages"),
    (0x8006F728, 0x00000000, "aero_clear_pak_page"),
    (0x8006FED0, 0x800703D0, "aero_copy_task_for_hardware"),
    (0x800707F0, 0x800709D0, "aero_dequeue_thread"),
    (0x80070830, 0x80070A10, "aero_cartridge_command_queue"),
    (0x80070FCC, 0x8007119C, "aero_enqueue_thread"),
    (0x80071014, 0x800711E4, "aero_pop_thread"),
    (0x800711B0, 0x80071380, "aero_start_voice_wave"),
    (0x80071240, 0x80071560, "aero_close_synthesizer"),
    (0x80071250, 0x80071570, "aero_remove_synth_player"),
    (0x800713E0, 0x80071700, "aero_init_save_filter"),
    (0x80071424, 0x80071744, "aero_init_main_bus"),
    (0x80071478, 0x80071798, "aero_init_auxiliary_bus"),
    (0x800714CC, 0x800717EC, "aero_init_resampler"),
    (0x80071554, 0x80071874, "aero_init_decoder"),
    (0x800715FC, 0x8007191C, "aero_init_envelope_mixer"),
    (0x800716A0, 0x800719C0, "aero_configure_low_pass"),
    (0x80071740, 0x80071A60, "aero_init_reverb"),
    (0x80071B80, 0x80071EA0, "aero_create_reverb"),
    (0x80071C20, 0x80071F40, "aero_set_main_bus"),
    (0x80071C50, 0x80071F70, "aero_render_main_bus"),
    (0x80071D70, 0x80072090, "aero_set_decoder"),
    (0x80071F44, 0x80072264, "aero_render_raw_wave"),
    (0x800722F0, 0x80072610, "aero_decode_frames"),
    (0x8007241C, 0x8007273C, "aero_render_decoder"),
    (0x800728C0, 0x80072BE0, "aero_set_resampler"),
    (0x800729AC, 0x80072CCC, "aero_render_resampler"),
    (0x80072BB4, 0x80072ED4, "aero_scale_by_power_of_two"),
    (0x80072BE8, 0x80072F08, "aero_split_exponent"),
    (0x80072CD4, 0x80072FF4, "aero_set_envelope_mixer"),
    (0x80072DB4, 0x800730D4, "aero_envelope_volume_rate"),
    (0x80072F84, 0x800732A4, "aero_mix_envelope_part"),
    (0x8007321C, 0x8007353C, "aero_envelope_volume_after"),
    (0x800732CC, 0x800735EC, "aero_render_envelope_mixer"),
    (0x80073820, 0x80073B40, "aero_set_auxiliary_bus"),
    (0x80073850, 0x80073B70, "aero_render_auxiliary_bus"),
    (0x80073930, 0x80073C50, "aero_set_save_filter"),
    (0x80073964, 0x80073C84, "aero_render_save_filter"),
    (0x800739F0, 0x80073D10, "aero_get_sequence_marker"),
    (0x80073A0C, 0x80073D2C, "aero_set_sequence_marker"),
    (0x80073A28, 0x80073D48, "aero_sequence_ticks"),
    (0x80073A38, 0x80073D58, "aero_read_sequence_ticks"),
    (0x80073A84, 0x80073DA4, "aero_read_midi_event"),
    (0x80073C08, 0x80073F28, "aero_find_sequence_marker"),
    (0x80073D28, 0x80074048, "aero_seconds_to_sequence_ticks"),
    (0x80073E0C, 0x8007412C, "aero_sequence_ticks_to_seconds"),
    (0x80073E60, 0x80074180, "aero_next_sequence_ticks"),
    (0x80073EB8, 0x800741D8, "aero_read_sequence_word"),
    (0x80073F08, 0x80074228, "aero_read_sequence_half"),
    (0x80073F38, 0x80074258, "aero_open_midi_sequence"),
    (0x80074010, 0x80074330, "aero_set_voice_priority"),
    (0x80074020, 0x80074340, "aero_copy_audio_bytes"),
    (0x800740A0, 0x800743C0, "aero_create_serial_lock"),
    (0x800740F0, 0x80074410, "aero_acquire_serial"),
    (0x80074134, 0x80074454, "aero_release_serial"),
    (0x800743D4, 0x00000000, "aero_pack_channel_status"),
    (0x80074494, 0x00000000, "aero_parse_channel_status"),
    (0x80074530, 0x00000000, "aero_sum_pak_bytes"),
    (0x8007458C, 0x00000000, "aero_sum_pak_id"),
    (0x800745F4, 0x00000000, "aero_repair_pak_id"),
    (0x80074A0C, 0x00000000, "aero_restore_pak_id"),
    (0x80074BA4, 0x00000000, "aero_reload_pak_id"),
    (0x80074E00, 0x00000000, "aero_check_pak_id"),
    (0x80074EFC, 0x00000000, "aero_access_pak_index"),
    (0x8007521C, 0x00000000, "aero_select_pak_bank"),
    (0x800754AC, 0x00000000, "aero_pack_pak_read"),
    (0x800755F0, 0x00000000, "aero_repair_pak_files"),
    (0x80075CB4, 0x00000000, "aero_map_pak_links"),
    (0x80075E68, 0x00000000, "aero_count_pak_links"),
    (0x80076050, 0x80076370, "aero_format_field"),
    (0x800766C0, 0x800769E0, "aero_format_arguments"),
    (0x80076D20, 0x80077BE0, "aero_init_timer_list"),
    (0x80076DAC, 0x80077C6C, "aero_run_timers"),
    (0x80076F98, 0x80077E58, "aero_insert_timer"),
    (0x80077464, 0x00000000, "aero_pack_pak_write"),
    (0x800777AC, 0x80078500, "aero_pack_eeprom_write"),
    (0x800778B8, 0x8007860C, "aero_query_eeprom"),
    (0x80077AE0, 0x00000000, "aero_find_paks"),
    (0x80077C80, 0x00000000, "aero_pack_pak_request"),
    (0x80077D50, 0x00000000, "aero_parse_pak_status"),
    (0x80077E20, 0x8007A3F0, "aero_pak_address_checksum"),
    (0x80077ED0, 0x8007A4A0, "aero_pak_data_checksum"),
    (0x80077FC0, 0x80078850, "aero_current_video_state"),
    (0x80078360, 0x80078BD0, "aero_move_memory"),
    (0x80078C40, 0x80079020, "aero_create_cartridge_lock"),
    (0x80078C90, 0x80079070, "aero_acquire_cartridge"),
    (0x80078CD4, 0x800790B4, "aero_release_cartridge"),
    (0x80079D20, 0x80079650, "aero_destroy_thread"),
    (0x80079E30, 0x80079750, "aero_init_filter"),
    (0x80079E50, 0x80079770, "aero_modulate_delay"),
    (0x80079EF8, 0x80079818, "aero_filter_low_pass"),
    (0x80079FB0, 0x800798D0, "aero_save_reverb_samples"),
    (0x8007A138, 0x80079A58, "aero_load_reverb_samples"),
    (0x8007A2C4, 0x80079BE4, "aero_load_delay_output"),
    (0x8007A4E8, 0x80079E08, "aero_change_reverb"),
    (0x8007A744, 0x8007A064, "aero_set_reverb"),
    (0x8007A75C, 0x8007A07C, "aero_render_reverb"),
    (0x8007AAD0, 0x8007A570, "aero_format_integer"),
    (0x8007AD70, 0x8007A810, "aero_arrange_double"),
    (0x8007B2E0, 0x8007AD80, "aero_format_double"),
    (0x8007B840, 0x8007B3D0, "aero_disable_interrupt_sources"),
    (0x8007BBD0, 0x00000000, "aero_enable_interrupt_sources"),
    (0x8007BC20, 0x8007B480, "aero_yield_thread"),
    (0x8007BC70, 0x8007B4D0, "aero_divide_wide"),
    (0x8007BD70, 0x8007B5D0, "aero_divide_words"),
)

BOOT_EXTRA = [0x80000400, 0x80000450, 0x800653F0]

INDIRECT_STARTS = [
    0x80002028, 0x8000DFD0, 0x80009D70, 0x8000E090, 0x8000F920, 0x8000FAFC,
    0x8000FCD0, 0x800013A0, 0x80007BB0, 0x80007D08, 0x80007FA0, 0x8000D148,
    0x80018E90, 0x8005C95C, 0x8007A4E8, 0x800240F0, 0x80024988, 0x80024B18,
    0x80024C9C, 0x80024E14, 0x80024F94, 0x80025120, 0x8006AC04, 0x8006B984,
    0x8006C020, 0x8006C3E8, 0x800206B0, 0x80025610, 0x80072BB4, 0x8007A2C4,
    0x800739F0, 0x8006C540, 0x8006C5E4, 0x8006C610, 0x8006C6D8, 0x8006CA68,
    0x800061C4, 0x80006214, 0x80008AF0, 0x80009DA4, 0x8000CDD0, 0x8000CE04,
    0x80011468, 0x80011484, 0x80073D28, 0x80073E0C, 0x80021A80, 0x8001F6A0,
    0x8001E870, 0x800669AC, 0x800669B4, 0x8006C7D4, 0x80078C90, 0x80066AB0,
    0x8006CD00,
]


def region_replacements(japanese):
    return {address: name for us, jp, name in NATIVE_REPLACEMENTS
            if (address := jp if japanese else us) != ABSENT}


def main():
    global ROM_FILE, OUT_SYMS, OUT_CFG, CODE_ROM_END, FORCE_STUB
    global LIBULTRA_NAMES, NATIVE_NAMES, BOOT_EXTRA, INDIRECT_STARTS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--region", choices=("us", "jp"), default="us")
    parser.add_argument("--rom", type=Path)
    args = parser.parse_args()
    japanese = args.region == "jp"
    if japanese:
        import japan_rev_a as profile
        FORCE_STUB = REPO / "force_stub.jp.txt"
        ROM_FILE = REPO / "AeroGauge (Japan) (Rev A).z64"
        OUT_SYMS = REPO / "aerogauge.jp.syms.toml"
        OUT_CFG = REPO / "aerogauge.jp.toml"
        CODE_ROM_END = 0x7C790
        LIBULTRA_NAMES = profile.LIBULTRA_NAMES
        NATIVE_NAMES = profile.NATIVE_NAMES
        BOOT_EXTRA = profile.BOOT_EXTRA
        INDIRECT_STARTS = profile.INDIRECT_STARTS
    replacements = region_replacements(japanese)
    NATIVE_NAMES = NATIVE_NAMES | replacements
    if args.rom:
        ROM_FILE = args.rom
    if not ROM_FILE.exists():
        sys.exit(f"missing ROM: {ROM_FILE}")
    rom = ROM_FILE.read_bytes()
    if len(rom) != 8 * 1024 * 1024:
        sys.exit("Expected an 8 MiB AeroGauge ROM")
    if rom[:4] == bytes.fromhex("37804012"):
        rom = bytes(x for pair in zip(rom[1::2], rom[::2]) for x in pair)
    elif rom[:4] == bytes.fromhex("40123780"):
        rom = bytes(x for word in zip(rom[3::4], rom[2::4], rom[1::4], rom[::4]) for x in word)
    expected = ("1abff752862450bbfd3cfbb75b1c217daa57f524bee65f14ae436519a615368a" if japanese
                else "2cc529109b11b00289d87f693a40591ef260d1dc7c1129113966ba6ddb1be4a5")
    if hashlib.sha256(rom).hexdigest() != expected:
        sys.exit(f"ROM does not match the supported {args.region} revision")
    normalized_path = REPO / ("AeroGauge (Japan) (Rev A).z64" if japanese else "AeroGauge (USA).z64")
    if not normalized_path.exists() or normalized_path.read_bytes() != rom:
        normalized_path.write_bytes(rom)

    def word(off):
        return struct.unpack(">I", rom[off:off + 4])[0]

    lo, hi = SECTION_ROM, CODE_ROM_END
    vlo, vhi = rom_to_vram(lo), rom_to_vram(hi)

    starts = set(BOOT_EXTRA) | set(INDIRECT_STARTS)
    for off in range(lo, hi, 4):
        w = word(off)
        if (w >> 26) == 3:
            t = 0x80000000 | ((w & 0x03FFFFFF) << 2)
            if vlo <= t < vhi:
                starts.add(t)
    def is_jr(w):
        return (w >> 26) == 0 and (w & 0x3F) == 8
    for off in range(lo + 8, hi, 4):
        w = word(off)
        if (w >> 16) == 0x27BD and (w & 0x8000):
            if word(off - 4) == 0 or is_jr(word(off - 8)):
                starts.add(rom_to_vram(off))

    starts = sorted(starts)

    funcs = []
    auto_stubs = set()
    for i, v in enumerate(starts):
        end_v = starts[i + 1] if i + 1 < len(starts) else vhi
        size = end_v - v
        name = LIBULTRA_NAMES.get(v) or NATIVE_NAMES.get(v) or ("jp_func_%08X" if japanese else "func_%08X") % v
        cop0 = False
        branch_out = False
        for off in range(vram_to_rom(v), vram_to_rom(end_v), 4):
            w = word(off)
            op = w >> 26
            if op == 0x10 or op == 0x2F:
                cop0 = True
            is_branch = op in (4, 5, 6, 7, 0x14, 0x15, 0x16, 0x17)
            if op == 1 and ((w >> 16) & 0x1F) in (0, 1, 2, 3, 0x10, 0x11, 0x12, 0x13):
                is_branch = True
            if is_branch:
                imm = struct.unpack(">h", struct.pack(">H", w & 0xFFFF))[0]
                tgt = rom_to_vram(off) + 4 + imm * 4
                if not (v <= tgt < end_v):
                    branch_out = True
        if cop0 or branch_out:
            auto_stubs.add(name)
        funcs.append((name, v, size))


    force = set()
    if FORCE_STUB.exists():
        for line in FORCE_STUB.read_text().splitlines():
            line = line.split("#", 1)[0].strip()
            if line:
                force.add(line)
    known = {n for n, _, _ in funcs}
    missing_replacements = sorted(set(replacements.values()) - known)
    if missing_replacements:
        raise SystemExit(f"native replacements are not {args.region} function starts: {missing_replacements}")
    unknown_force = force - known
    if unknown_force:
        raise SystemExit(f"{FORCE_STUB.name}: names not in the {args.region} function map: {sorted(unknown_force)}")
    stubs = sorted(((auto_stubs | force) & known)
                   - set(LIBULTRA_NAMES.values()) - set(NATIVE_NAMES.values()))

    with OUT_SYMS.open("w", newline="\n", encoding="utf-8") as f:
        f.write("# Autogenerated by scripts/gen_syms_toml.py -- DO NOT EDIT BY HAND.\n")
        f.write("# Runtime-addressed whole-ROM symbols for ultramodern/librecomp.\n")
        f.write("# Source: jal-target + prologue scan of the ROM (no splat project exists).\n")
        f.write("[[section]]\n")
        f.write('name = ".text"\n')
        f.write(f"rom = 0x{SECTION_ROM:X}\n")
        f.write(f"vram = 0x{ENTRY:08X}\n")
        f.write(f"size = 0x{hi - lo:X}\n\n")
        f.write("functions = [\n")
        for name, v, size in funcs:
            f.write(f'    {{ name = "{name}", vram = 0x{v:08x}, size = 0x{size:x} }},\n')
        f.write("]\n")

    with OUT_CFG.open("w", newline="\n", encoding="utf-8") as f:
        f.write("# AUTOGENERATED by scripts/gen_syms_toml.py -- DO NOT EDIT BY HAND.\n")
        f.write("# Whole-ROM recompile config (ROM+syms mode; see the script docstring).\n")
        f.write("# Run (see BUILDING.md step 3):\n")
        f.write("#   cmake --build build --target N64RecompCLI\n")
        f.write(f"#   ./build/lib/N64ModernRuntime/librecomp/N64Recomp/N64Recomp {OUT_CFG.name}\n\n")
        f.write("[input]\n")
        f.write(f"entrypoint = 0x{ENTRY:08X}\n")
        f.write(f'output_func_path = "{"RecompiledFuncsJP" if japanese else "RecompiledFuncs"}"\n')
        f.write(f'symbols_file_path = "{OUT_SYMS.name}"\n')
        f.write(f'rom_file_path = "{normalized_path.name}"\n\n')
        f.write("[patches]\n")
        glyph = "jp_func_8002025C" if japanese else "func_8001F998"
        f.write(f'aero_mod_guards = ["{glyph}"]\n')
        f.write("stubs = [\n")
        for n in stubs:
            f.write(f'    "{n}",\n')
        f.write("]\n")
        f.write("ignored = [\n")
        for n in sorted(n for n in NATIVE_NAMES.values() if n in known):
            f.write(f'    "{n}",\n')
        f.write("]\n")
        f.write("aero_native_replacements = [\n")
        for n in sorted(replacements.values()):
            f.write(f'    "{n}",\n')
        f.write("]\n")

    n_auto = len(auto_stubs & known)
    named = sorted(n for n in LIBULTRA_NAMES.values() if n in known)
    missing_named = sorted((set(LIBULTRA_NAMES.values()) | set(NATIVE_NAMES.values())) - known)
    if missing_named:
        print(f"WARNING: LIBULTRA_NAMES/NATIVE_NAMES vram not a derived function start: {missing_named}")
    print(f"native-named (toml ignored): {sorted(n for n in NATIVE_NAMES.values() if n in known)}")
    print(f"functions: {len(funcs)}  (jal+prologue-derived)")
    print(f"libultra-named: {len(named)}  {named}")
    print(f"stubs: {len(stubs)}  (auto CP0/branch-out: {n_auto}, {FORCE_STUB.name}: {len(force & known)})")
    print(f"wrote {OUT_SYMS.name} + {OUT_CFG.name}")


if __name__ == "__main__":
    main()
