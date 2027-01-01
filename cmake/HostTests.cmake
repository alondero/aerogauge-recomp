find_package(Threads REQUIRED)

add_executable(test_gyro tests/test_gyro.cpp)
target_include_directories(test_gyro PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME gyro_steering COMMAND test_gyro)

add_executable(test_hud_shift_scale tests/test_hud_shift_scale.c)
target_include_directories(test_hud_shift_scale PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT WIN32)
    target_link_libraries(test_hud_shift_scale PRIVATE m)
endif()
add_test(NAME hud_shift_scale COMMAND test_hud_shift_scale)

add_executable(test_guest_byte_loads tests/test_guest_byte_loads.c)
if(NOT MSVC)
    target_compile_options(test_guest_byte_loads PRIVATE -O2)
endif()
add_test(NAME guest_byte_loads COMMAND test_guest_byte_loads)

add_executable(test_full_track_policy tests/test_full_track_policy.cpp)
target_include_directories(test_full_track_policy PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME full_track_policy COMMAND test_full_track_policy)
add_executable(test_full_track_culling tests/test_full_track_culling.cpp)
target_include_directories(test_full_track_culling PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME full_track_culling COMMAND test_full_track_culling)

add_executable(test_enhanced_craft_lighting tests/test_enhanced_craft_lighting.cpp src/aero_craft_light_math.cpp)
target_include_directories(test_enhanced_craft_lighting PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME enhanced_craft_lighting COMMAND test_enhanced_craft_lighting)

add_executable(test_modern_fx tests/test_modern_fx.cpp src/aero_fx_modern.cpp)
target_include_directories(test_modern_fx PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME modern_fx COMMAND test_modern_fx)

add_executable(test_startup_mode tests/test_startup_mode.cpp src/aero_startup.cpp)
target_include_directories(test_startup_mode PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME startup_mode COMMAND test_startup_mode)

add_executable(test_rom_startup tests/test_rom_startup.cpp)
target_include_directories(test_rom_startup PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME rom_startup COMMAND test_rom_startup)

add_executable(test_launcher_cli tests/test_launcher_cli.cpp)
target_include_directories(test_launcher_cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME launcher_cli COMMAND test_launcher_cli)

add_executable(test_input_cadence tests/test_input_cadence.cpp)
target_include_directories(test_input_cadence PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME input_cadence COMMAND test_input_cadence)

add_executable(test_replay tests/test_replay.cpp src/aero_replay.cpp)
target_include_directories(test_replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME input_trace COMMAND test_replay)

add_executable(test_replay_runtime tests/test_replay_runtime.cpp
    src/aero_replay.cpp src/aero_replay_runtime.cpp)
target_include_directories(test_replay_runtime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME input_replay_unconfigured COMMAND test_replay_runtime unconfigured)
add_test(NAME input_replay_invalid COMMAND test_replay_runtime invalid)
add_test(NAME input_replay_record COMMAND test_replay_runtime record)
add_test(NAME input_replay_playback COMMAND test_replay_runtime playback)
add_test(NAME input_replay_stay COMMAND test_replay_runtime stay)
add_test(NAME input_replay_delay COMMAND test_replay_runtime delay)

add_executable(test_harness_report tests/test_harness_report.cpp
    src/aero_replay.cpp src/aero_replay_runtime.cpp src/aero_harness_report.cpp)
target_include_directories(test_harness_report PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME harness_report COMMAND test_harness_report)
add_test(NAME harness_report_failed_replay COMMAND test_harness_report failed-replay)

add_executable(test_user_data_dir tests/test_user_data_dir.cpp)
target_include_directories(test_user_data_dir PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME user_data_dir COMMAND test_user_data_dir)

add_executable(test_controller_db tests/test_controller_db.cpp)
target_include_directories(test_controller_db PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME controller_db COMMAND test_controller_db)

add_executable(test_dev_warp_chord tests/test_dev_warp_chord.cpp)
target_include_directories(test_dev_warp_chord PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME dev_warp_chord COMMAND test_dev_warp_chord)

add_executable(test_aero_log tests/test_aero_log.cpp)
target_link_libraries(test_aero_log PRIVATE aero_log)
add_test(NAME logging_policy COMMAND test_aero_log)

add_executable(test_render_workers tests/test_render_workers.cpp)
target_include_directories(test_render_workers PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME render_workers COMMAND test_render_workers)

add_executable(test_render_health tests/test_render_health.cpp)
target_include_directories(test_render_health PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME render_health COMMAND test_render_health)
add_executable(test_race_pacing tests/test_race_pacing.cpp)
target_include_directories(test_race_pacing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME race_pacing COMMAND test_race_pacing)

add_executable(test_action_script tests/test_action_script.cpp)
target_include_directories(test_action_script PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME action_script COMMAND test_action_script)

add_executable(test_camera_modernization tests/test_camera_modernization.cpp)
target_link_libraries(test_camera_modernization PRIVATE aero_settings)
add_test(NAME camera_modernization COMMAND test_camera_modernization)

add_executable(test_analog_and_coach tests/test_analog_and_coach.cpp)
target_link_libraries(test_analog_and_coach PRIVATE aero_settings)
add_test(NAME analog_and_coach COMMAND test_analog_and_coach)

add_executable(test_filtering_and_haze tests/test_filtering_and_haze.cpp)
target_link_libraries(test_filtering_and_haze PRIVATE aero_settings)
add_test(NAME filtering_and_haze COMMAND test_filtering_and_haze)

add_executable(test_modern_hud tests/test_modern_hud.cpp)
target_link_libraries(test_modern_hud PRIVATE aero_settings Threads::Threads)
add_test(NAME modern_hud COMMAND test_modern_hud)

add_executable(test_drs_and_perf_overlay tests/test_drs_and_perf_overlay.cpp)
target_link_libraries(test_drs_and_perf_overlay PRIVATE aero_settings Threads::Threads)
add_test(NAME drs_and_perf_overlay COMMAND test_drs_and_perf_overlay)

add_executable(test_postprocess_config tests/test_postprocess_config.cpp)
target_link_libraries(test_postprocess_config PRIVATE aero_settings)
add_test(NAME postprocess_config COMMAND test_postprocess_config)
