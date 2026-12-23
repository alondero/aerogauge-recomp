#!/usr/bin/env python3
"""Generate the runtime-addressed whole-ROM syms.toml + us.toml for AeroGauge (USA).

Model: the ROM+symbols mode supported by N64Recomp — ONE contiguous .text section
at rom=0x1000 / vram=0x80000400 (the ROM-header entrypoint), functions listed with
name/vram/size, absolute addressing, no relocs.

There is no checked-in disassembly for this ROM, so this script derives function
boundaries from the ROM itself:

  * Measured code extent during ROM analysis; see
    docs/reference/rom.md: CPU text is
    contiguous at ROM 0x1000..~0x7F4C0. Every jal located inside that window targets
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
CODE_ROM_END = 0x7F4C0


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

NATIVE_REPLACEMENTS = (
    (0x800062A0, 0x80006580, "aero_attach_camera"),
    (0x8000631C, 0x80006604, "aero_update_camera_course"),
    (0x80007150, 0x8000757C, "aero_register_course_sections"),
    (0x80007310, 0x80007758, "aero_register_course_objects"),
    (0x80007538, 0x80007980, "aero_update_car_visibility"),
    (0x800077B4, 0x80007C38, "aero_register_section_node"),
    (0x800078A8, 0x80007D38, "aero_reset_section_list"),
    (0x8000791C, 0x80007DA8, "aero_register_object_node"),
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
    (0x8000D708, 0x8000DDA0, "aero_intro_draw_ticker"),
    (0x8000D97C, 0x8000E144, "aero_intro_draw_banner"),
    (0x80010628, 0x80010B8C, "aero_publish_car_gauges"),
    (0x80015C8C, 0x800165FC, "aero_run_scene_frame"),
    (0x80015D70, 0x800166E4, "aero_load_scene_overlay"),
    (0x80015F2C, 0x800168A0, "aero_load_common_assets"),
    (0x80015FD0, 0x80016940, "aero_run_race_scene"),
    (0x80016238, 0x80016BCC, "aero_split_race_time"),
    (0x800162C0, 0x80016C58, "aero_enter_race_phase"),
    (0x80016B58, 0x80017500, "aero_toggle_pause"),
    (0x80016B7C, 0x80017524, "aero_setup_race"),
    (0x80018EA0, 0x80019930, "aero_draw_layer_overlays"),
    (0x800191FC, 0x80019C94, "aero_intro_draw_overlays"),
    (0x80019508, 0x80019FB4, "aero_draw_race_outcome"),
    (0x8001A020, 0x8001AA6C, "aero_draw_lap_times"),
    (0x8001AB94, 0x8001B628, "aero_draw_race_message"),
    (0x8001AC64, 0x8001B6FC, "aero_draw_wrong_way"),
    (0x8001C030, 0x8001C7C0, "aero_draw_championship_results"),
    (0x8001CF48, 0x8001D720, "aero_update_standings"),
    (0x8001E4E0, 0x8001ED60, "aero_init_render_frames"),
    (0x8001E540, 0x8001EDC0, "aero_render_game_frame"),
    (0x8001E8D8, 0x8001F178, "aero_build_frame_display_list"),
    (0x8001EB1C, 0x8001F3C8, "aero_submit_graphics_task"),
    (0x8001EC78, 0x8001F524, "aero_clear_frame_buffers"),
    (0x8001F150, 0x8001F9F0, "aero_set_segment"),
    (0x8001F174, 0x8001FA14, "aero_begin_display_list"),
    (0x8001F2BC, 0x8001FB5C, "aero_end_display_list"),
    (0x8001F2E8, 0x8001FB88, "aero_emit_clip_ratio"),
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
    (0x800222C0, 0x80022CE0, "aero_prepare_render_frame"),
    (0x80022408, 0x80022E38, "aero_draw_hud_layers"),
    (0x800226AC, 0x800230F4, "aero_build_node_matrices"),
    (0x80022788, 0x800231DC, "aero_build_layer_viewport"),
    (0x800227E4, 0x80023238, "aero_build_scene_viewport"),
    (0x80022B40, 0x800235FC, "aero_orient_billboards"),
    (0x80022C30, 0x80023700, "aero_draw_node_tree"),
    (0x80022FD0, 0x80023ADC, "aero_emit_billboard_matrix"),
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
    (0x800254F0, 0x80026130, "aero_approach_in_steps"),
    (0x80025578, 0x800261B8, "aero_approach_by_ratio"),
    (0x80025610, 0x8002624C, "aero_approach_integer"),
    (0x80025840, 0x80026470, "aero_single_bit_index"),
    (0x80025920, 0x80026600, "aero_copy_string"),
    (0x8002594C, 0x8002662C, "aero_copy_characters"),
    (0x800259C0, 0x800266A0, "aero_compare_strings"),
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
    (0x8006A160, 0x8006ABF0, "aero_remove_audio_events"),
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
    (0x8006AC80, 0x8006B710, "aero_cosf"),
    (0x8006ADF0, 0x8006B880, "aero_sqrtf"),
    (0x8006B6E0, 0x8006C520, "aero_sins"),
    (0x8006B750, 0x8006C590, "aero_matrix_translate"),
    (0x8006B798, 0x8006C5D8, "aero_matrix_translate_fixed"),
    (0x8006B7F0, 0x8006C630, "aero_matrix_rotate"),
    (0x8006B984, 0x8006C7C4, "aero_matrix_rotate_fixed"),
    (0x8006BC90, 0x8006CA50, "aero_matrix_perspective_fixed"),
    (0x8006BCF0, 0x8006CAB0, "aero_matrix_look_at"),
    (0x8006BFA8, 0x8006CD68, "aero_matrix_look_at_fixed"),
    (0x8006C020, 0x8006CDE0, "aero_matrix_transform"),
    (0x8006C0C0, 0x8006CE80, "aero_matrix_multiply"),
    (0x8006C230, 0x8006CFF0, "aero_matrix_to_fixed"),
    (0x8006C330, 0x8006D0F0, "aero_matrix_identity"),
    (0x8006C3B8, 0x8006D178, "aero_matrix_identity_fixed"),
    (0x8006C3E8, 0x8006D1A8, "aero_matrix_from_fixed"),
    (0x8006D240, 0x8006DEE0, "aero_normalize_components"),
)

BOOT_EXTRA = [0x80000400, 0x80000450, 0x800653F0]

INDIRECT_STARTS = [
    0x80002028, 0x8000DFD0, 0x80009D70, 0x8000E090, 0x8000F920, 0x8000FAFC,
    0x8000FCD0, 0x800013A0, 0x80007BB0, 0x80007D08, 0x80007FA0, 0x8000D148,
    0x80018E90, 0x8005C95C, 0x8007A4E8, 0x800240F0, 0x80024988, 0x80024B18,
    0x80024C9C, 0x80024E14, 0x80024F94, 0x80025120, 0x8006AC04, 0x8006B984,
    0x8006C020, 0x8006C3E8, 0x800206B0, 0x80025610,
]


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
        CODE_ROM_END = 0x7F250
        LIBULTRA_NAMES = profile.LIBULTRA_NAMES
        NATIVE_NAMES = profile.NATIVE_NAMES
        BOOT_EXTRA = profile.BOOT_EXTRA
        INDIRECT_STARTS = profile.INDIRECT_STARTS
    replacements = {(jp if japanese else us): name for us, jp, name in NATIVE_REPLACEMENTS}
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
