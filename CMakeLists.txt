cmake_minimum_required(VERSION 3.20)

project(aerogauge_modern LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(AERO_FP_COMPILE_OPTIONS)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID
   AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    list(APPEND AERO_FP_COMPILE_OPTIONS -ffp-contract=off)
endif()
add_compile_options(${AERO_FP_COMPILE_OPTIONS})

if(AERO_PS5)
    add_compile_options(-march=nehalem)
endif()

if(CMAKE_C_COMPILER_ID STREQUAL "Clang" AND CMAKE_C_COMPILER_VERSION VERSION_GREATER_EQUAL 17
   AND CMAKE_C_COMPILER_VERSION VERSION_LESS 19.1)
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:SHELL:-mllvm -aggressive-instcombine-max-scan-instrs=0>")
endif()

option(AERO_HOST_TESTS_ONLY "Build dependency-free host tests without ROMs or submodules" OFF)

add_library(aero_log STATIC src/aero_log.cpp)
target_include_directories(aero_log PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
set_target_properties(aero_log PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(aero_settings STATIC src/aero_settings.cpp src/aero_camera_math.c
    src/aero_assist_rules.c src/aero_haze_math.c src/aero_post_process.c
    src/aero_hud_telemetry.cpp src/aero_perf_telemetry.cpp src/aero_drs.cpp)
target_include_directories(aero_settings PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
set_target_properties(aero_settings PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT WIN32)
    target_link_libraries(aero_settings PUBLIC m)
endif()

if(AERO_HOST_TESTS_ONLY)
    enable_testing()
    include(cmake/HostTests.cmake)
    return()
endif()

set(N64MR ${CMAKE_CURRENT_SOURCE_DIR}/lib/N64ModernRuntime)
if(ANDROID)
    include(cmake/Android.cmake)
elseif(AERO_PS5)
    include(cmake/Ps5.cmake)
endif()

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/CMakeLists.txt)
    message(FATAL_ERROR "lib/rt64 submodule is missing. Initialise it first:\n"
        "  git submodule update --init --recursive")
endif()
set(RT64_STATIC TRUE)
if(WIN32)
    set(SDL2_WIN32_DEPS ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3)
    set(SDL2_INCLUDE_DIRS ${SDL2_WIN32_DEPS}/include)
    set(SDL2_LIBRARIES SDL2 SDL2main)
    link_directories(${SDL2_WIN32_DEPS}/lib/x64)
    include(FetchContent)
    FetchContent_Declare(DirectX-Headers
        GIT_REPOSITORY https://github.com/microsoft/DirectX-Headers
        GIT_TAG v1.614.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(DirectX-Headers)
    include_directories(BEFORE
        ${directx-headers_SOURCE_DIR}/include
        ${directx-headers_SOURCE_DIR}/include/directx
        ${directx-headers_SOURCE_DIR}/include/dxguids)
else()
    set(RT64_SDL_WINDOW_VULKAN TRUE)
    set(NFD_PORTAL ON CACHE BOOL "" FORCE)
endif()
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64 ${CMAKE_BINARY_DIR}/rt64)
target_include_directories(rt64 PRIVATE ${CMAKE_BINARY_DIR}/rt64/src)
if(WIN32)
    if(TARGET rt64)
        get_target_property(RT64_LINK_LIBRARIES rt64 LINK_LIBRARIES)
        list(REMOVE_ITEM RT64_LINK_LIBRARIES SDL2main)
        set_target_properties(rt64 PROPERTIES LINK_LIBRARIES "${RT64_LINK_LIBRARIES}")
        get_target_property(RT64_INTERFACE_LINK_LIBRARIES rt64 INTERFACE_LINK_LIBRARIES)
        list(REMOVE_ITEM RT64_INTERFACE_LINK_LIBRARIES SDL2main)
        set_target_properties(rt64 PROPERTIES
            INTERFACE_LINK_LIBRARIES "${RT64_INTERFACE_LINK_LIBRARIES}")
    endif()
endif()
if(WIN32)
    target_link_libraries(plume PRIVATE DirectX-Guids)
    target_link_libraries(rt64 DirectX-Guids dwmapi d3dcompiler)
    if(NOT MSVC)
        set(DX12_UUID_COMPAT ${CMAKE_CURRENT_SOURCE_DIR}/src/mingw_dx12_uuid_compat.h)
        foreach(dx12_target plume rt64)
            target_compile_options(${dx12_target} PRIVATE
                $<$<COMPILE_LANGUAGE:CXX>:-include${DX12_UUID_COMPAT}>)
        endforeach()
    endif()
endif()
if(NOT WIN32)
    find_package(SDL2 REQUIRED)
endif()

add_library(aero_music STATIC src/aero_music_pack.cpp src/aero_music_player.cpp
    src/aero_music_decoder.cpp src/aero_audio_decoder_libraries.c)
target_include_directories(aero_music PRIVATE third_party/audio_decoders
    ${N64MR}/thirdparty ${SDL2_INCLUDE_DIRS})
set_target_properties(aero_music PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(aero_music PUBLIC aero_settings aero_log Threads::Threads)
if(ANDROID)
    target_link_libraries(aero_music PUBLIC SDL2::SDL2)
endif()

add_subdirectory(${N64MR})

file(GLOB FUNC_C_SOURCES   CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/RecompiledFuncs/*.c)
file(GLOB FUNC_CXX_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/RecompiledFuncs/*.cpp)
if(FUNC_C_SOURCES OR FUNC_CXX_SOURCES)
    add_library(RecompiledFuncs STATIC)
    target_sources(RecompiledFuncs PRIVATE ${FUNC_C_SOURCES} ${FUNC_CXX_SOURCES})

    target_compile_options(RecompiledFuncs PRIVATE
        -fno-strict-aliasing
        -fpatchable-function-entry=16
        -falign-functions=16
        $<$<C_COMPILER_ID:GNU>:-fno-ipa-icf>
        -ggdb
        -Wno-unused-variable
        $<$<COMPILE_LANGUAGE:C>:-Wno-implicit-function-declaration>
    )

    target_include_directories(RecompiledFuncs PRIVATE
        ${N64MR}/ultramodern/include
        ${N64MR}/librecomp/include
        ${N64MR}/N64Recomp/include
    )
endif()

file(GLOB JP_FUNC_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/RecompiledFuncsJP/*.c)
set(AERO_HAS_JAPAN 0)
if(JP_FUNC_SOURCES)
    set(AERO_HAS_JAPAN 1)
    add_library(RecompiledFuncsJP STATIC ${JP_FUNC_SOURCES})
    target_compile_options(RecompiledFuncsJP PRIVATE
        -fno-strict-aliasing -ggdb
        -fpatchable-function-entry=16 -falign-functions=16
        $<$<C_COMPILER_ID:GNU>:-fno-ipa-icf>
        -Wno-unused-variable -Wno-implicit-function-declaration)
    target_include_directories(RecompiledFuncsJP PRIVATE
        ${N64MR}/ultramodern/include ${N64MR}/librecomp/include ${N64MR}/N64Recomp/include)
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/aero_japan_support.txt" "${AERO_HAS_JAPAN}")

set(AERO_FEATURE_SOURCES
    src/aero_atmosphere.c
    src/aero_audio_buses.c
    src/aero_camera_effects.c
    src/aero_driving_assists.c
    src/aero_hud_capture.c
    src/aero_race_options.c
    src/aero_scene_effects.c)
set_source_files_properties(src/aero_scene_effects.c src/aero_fx_overlay.cpp src/aero_scene_overlays.cpp PROPERTIES INCLUDE_DIRECTORIES
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/include)
set(AERO_DIFFERENTIAL_SOURCES
    src/aero_controller.c
    src/aero_math.c
    src/aero_scene_setup.c
    src/aero_utility.c
    src/aero_boot.c
    src/aero_rcp_tasks.c
    src/aero_audio_bank.c
    src/aero_audio_sequence.c
    src/aero_sound_player.c
    src/aero_synthesizer.c
    src/aero_audio_events.c
    src/aero_voice_control.c
    src/aero_sequence_player.c
    src/aero_audio_filters.c
    src/aero_audio_reverb.c
    src/aero_midi_sequence.c
    src/aero_runtime_library.c
    src/aero_serial_access.c
    src/aero_audio_players.c
    src/aero_audio_manager.c
    src/aero_audio_sequencer.c
    src/aero_race_sounds.c
    src/aero_camera_motion.c
    src/aero_course_scenery.c
    src/aero_title_screens.c
    src/aero_results_screen.c
    src/aero_results_panels.c
    src/aero_results_table.c
    src/aero_championship.c
    src/aero_course_animation.c
    src/aero_course_surfaces.c
    src/aero_finish_camera.c
    src/aero_attract.c
    src/aero_credits.c
    src/aero_race_hud.c
    src/aero_tuning.c
    src/aero_car_effects.c
    src/aero_text_format.c
    src/aero_impact_effects.c
    src/aero_cpu_driver.c
    src/aero_race_flow.c
    src/aero_race_timing.c
    src/aero_sim_rate.c
    src/aero_race_results.c
    src/aero_race_setup.c
    src/aero_race_views.c
    src/aero_model_drawing.c
    src/aero_hud_panels.c
    src/aero_hud_text.c
    src/aero_scene_lifecycle.c
    src/aero_frame_render.c
    src/aero_usa_captions.c
    src/aero_controller_pak.c
    src/aero_record_page.c
    src/aero_versus_results.c
    src/aero_options_screen.c
    src/aero_craft_page.c
    src/aero_serial_packets.c
    src/aero_kernel_support.c
    src/aero_pak_files.c
    src/aero_device_registers.c
    src/aero_cartridge_devices.c
    src/aero_craft_select.c
    src/aero_versus_select.c
    src/aero_course_select.c
    src/aero_menu_footer.c
    src/aero_menu_borders.c
    src/aero_course_records.c
    src/aero_course_records_drawing.c
    src/aero_ghost_save.c
    src/aero_ghost_save_drawing.c
    src/aero_trial_menu.c
    src/aero_options_menu.c
    src/aero_menu_tiles.c
    src/aero_menu_setup.c
    src/aero_car_setup.c
    src/aero_car_physics.c
    src/aero_car_motion.c
    src/aero_car_lighting.c
    src/aero_car_collision.c
    src/aero_early_disk_interrupt.c
    src/aero_stopwatch.c
    src/aero_car_separation.c
    src/aero_pak_access.c
    src/aero_ghost_pak.c
    src/aero_save_file.c
    src/aero_pak_text.c
    src/aero_pak_menu.c
    src/aero_scheduler.c
    src/aero_championship_reset.c
    src/aero_controller_setup.c
    src/aero_ghost_select.c
    src/aero_ghost_select_drawing.c
    src/aero_record_entry.c)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
    set(AERO_SOURCES
        src/main.cpp
        src/aero_gyro_sdl.cpp
        src/aero_haptics.cpp
        src/aero_cheats.cpp
        src/aero_cheats_runtime.cpp
        src/aero_pak.cpp
        src/aero_startup.cpp
        src/aero_rom_desktop.cpp
        src/aero_race_intro.c
        src/aero_scene_scissor.c
        src/aero_car_lod.c
        src/register_overlays.cpp
        src/stub_renderer.cpp
        src/aero_audio.cpp
        src/aero_config.cpp
        src/aero_experience.cpp
        ${AERO_FEATURE_SOURCES}
        src/aero_mods.cpp
        src/aero_menu.cpp
        src/aero_session_input.cpp
        src/aero_http.cpp
        src/aero_texture_pack.cpp
        src/aero_crash.cpp
        src/libultra_stubs.c
        src/aero_draw_distance.cpp
        src/aero_full_track.cpp
        src/aero_display_list_bounds.cpp
        src/aero_craft_light.cpp
        src/aero_craft_light_math.cpp
        src/aero_fx_modern.cpp
        src/aero_fx_overlay.cpp
        src/aero_overlay_list.cpp
        src/aero_scene_overlays.cpp
        src/aero_shadow_depth.cpp
        src/aero_warp.c
        src/aero_hud_widescreen.c
        src/aero_savestate.c
        src/aero_turbo_boost.c
        src/aero_audio_sched.c
        src/aero_scene_frame.c
        src/aero_hud_layers.c
        src/aero_race_messages.c
        src/aero_vehicle_input.c
        src/aero_car_update.c
        src/aero_standings.c
        src/aero_rcp_schedule.c
        src/aero_vehicle_controls.c
        src/aero_render_nodes.c
        src/aero_course_registry.c
        ${AERO_DIFFERENTIAL_SOURCES}
        src/aero_replay.cpp
        src/aero_replay_runtime.cpp
        src/aero_harness_report.cpp
    )
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/aspMain.cpp)
        list(APPEND AERO_SOURCES src/aspMain.cpp)
    endif()
    if(TARGET RecompiledFuncsJP)
        list(APPEND AERO_SOURCES src/register_overlays_jp.cpp)
    endif()

    if(ANDROID)
        add_library(aerogauge_modern SHARED ${AERO_SOURCES} src/android/aero_android.cpp)
        set_target_properties(aerogauge_modern PROPERTIES OUTPUT_NAME main)
        target_link_libraries(aerogauge_modern PRIVATE SDL2::SDL2 SDL2main android log aero_log)
        target_compile_definitions(aerogauge_modern PRIVATE PLUME_SDL_VULKAN_ENABLED RT64_SDL_WINDOW_VULKAN)
        add_dependencies(aerogauge_modern aero_vulkan)
    elseif(AERO_PS5)
        add_library(aerogauge_modern STATIC ${AERO_SOURCES} ps5/platform.cpp)
        set_source_files_properties(src/ui/aero_texture_pack_ui.cpp PROPERTIES COMPILE_OPTIONS -fexperimental-library)
    else()
        if(WIN32)
            add_executable(aerogauge_modern WIN32 ${AERO_SOURCES})
        else()
            add_executable(aerogauge_modern ${AERO_SOURCES})
        endif()
        target_link_libraries(aerogauge_modern PRIVATE nfd)
    endif()
    target_link_libraries(aerogauge_modern PRIVATE aero_settings aero_music)
    if(WIN32)
        target_compile_definitions(aerogauge_modern PRIVATE SDL_MAIN_HANDLED)
    endif()
    find_package(Python3 3.11 COMPONENTS Interpreter REQUIRED)
    set(AERO_MOD_GUARDS ${CMAKE_CURRENT_BINARY_DIR}/generated/aero_mod_patch_guards.inc)
    add_custom_command(OUTPUT ${AERO_MOD_GUARDS}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_mod_patch_guards.py
            ${CMAKE_CURRENT_SOURCE_DIR}/aerogauge.us.toml
            ${CMAKE_CURRENT_SOURCE_DIR}/aerogauge.syms.toml ${AERO_MOD_GUARDS}
        DEPENDS scripts/gen_mod_patch_guards.py aerogauge.us.toml aerogauge.syms.toml
        VERBATIM)
    target_sources(aerogauge_modern PRIVATE ${AERO_MOD_GUARDS})
    target_include_directories(aerogauge_modern PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
    add_executable(test_mod_guards tests/test_mod_guards.cpp ${AERO_MOD_GUARDS})
    target_include_directories(test_mod_guards PRIVATE src
        ${CMAKE_CURRENT_BINARY_DIR}/generated ${N64MR}/librecomp/include
        ${N64MR}/N64Recomp/include)
    add_test(NAME mod_guards COMMAND test_mod_guards)
    if(TARGET RecompiledFuncsJP)
        set(AERO_JP_MOD_GUARDS ${CMAKE_CURRENT_BINARY_DIR}/generated/aero_mod_patch_guards_jp.inc)
        add_custom_command(OUTPUT ${AERO_JP_MOD_GUARDS}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_mod_patch_guards.py
                ${CMAKE_CURRENT_SOURCE_DIR}/aerogauge.jp.toml
                ${CMAKE_CURRENT_SOURCE_DIR}/aerogauge.jp.syms.toml ${AERO_JP_MOD_GUARDS}
            DEPENDS scripts/gen_mod_patch_guards.py aerogauge.jp.toml aerogauge.jp.syms.toml
            VERBATIM)
        target_sources(aerogauge_modern PRIVATE ${AERO_JP_MOD_GUARDS})
        target_sources(test_mod_guards PRIVATE ${AERO_JP_MOD_GUARDS})
        target_compile_definitions(test_mod_guards PRIVATE AERO_JAPAN_SUPPORT)
        add_test(NAME mod_guards_jp COMMAND test_mod_guards jp)
        set_tests_properties(mod_guards_jp PROPERTIES LABELS "rom_backed")
        target_compile_definitions(aerogauge_modern PRIVATE AERO_JAPAN_SUPPORT)
        target_link_libraries(aerogauge_modern PRIVATE RecompiledFuncsJP)
    endif()
    target_compile_options(aerogauge_modern PRIVATE
        -fno-strict-aliasing
        -fms-extensions
        -ggdb
    )
    set_source_files_properties(src/aero_car_lod.c src/aero_car_update.c src/aero_standings.c
        src/aero_render_nodes.c src/aero_vehicle_controls.c ${AERO_DIFFERENTIAL_SOURCES}
        PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
        target_compile_options(aerogauge_modern PRIVATE -march=nehalem)
    endif()
    target_include_directories(aerogauge_modern PRIVATE
        ${N64MR}/ultramodern/include
        ${N64MR}/librecomp/include
        ${N64MR}/N64Recomp/include
        ${CMAKE_CURRENT_SOURCE_DIR}/RecompiledFuncs
    )
    target_link_libraries(aerogauge_modern PRIVATE
        librecomp
        ultramodern
        Threads::Threads
    )
    if(NOT ANDROID)
    enable_testing()
    include(cmake/HostTests.cmake)
    if(NOT WIN32 AND NOT AERO_PS5)
        add_executable(test_crash_report tests/test_crash_report.cpp src/aero_crash.cpp)
        target_include_directories(test_crash_report PRIVATE
            ${N64MR}/N64Recomp/include ${N64MR}/librecomp/include ${N64MR}/ultramodern/include)
        target_link_libraries(test_crash_report PRIVATE aero_log Threads::Threads)
        add_test(NAME crash_report COMMAND test_crash_report)
    endif()
    function(aero_add_rom_test name)
        add_test(NAME ${name} ${ARGN})
        set_tests_properties(${name} PROPERTIES LABELS "rom_backed")
    endfunction()
    add_executable(test_audio_playback tests/test_audio_playback.cpp)
    target_include_directories(test_audio_playback PRIVATE
        ${N64MR}/ultramodern/include ${N64MR}/N64Recomp/include
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue ${SDL2_INCLUDE_DIRS})
    target_link_libraries(test_audio_playback PRIVATE ${SDL2_LIBRARIES} aero_log)
    if(WIN32)
        add_custom_command(TARGET test_audio_playback POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${SDL2_WIN32_DEPS}/lib/x64/SDL2.dll
                $<TARGET_FILE_DIR:test_audio_playback>)
    endif()
    add_test(NAME audio_playback_buffering COMMAND test_audio_playback)
    add_executable(test_audio_gain tests/test_audio_gain.cpp)
    target_include_directories(test_audio_gain PRIVATE
        ${N64MR}/ultramodern/include ${N64MR}/N64Recomp/include
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue ${SDL2_INCLUDE_DIRS})
    target_link_libraries(test_audio_gain PRIVATE ${SDL2_LIBRARIES} aero_log)
    if(WIN32)
        add_custom_command(TARGET test_audio_gain POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${SDL2_WIN32_DEPS}/lib/x64/SDL2.dll
                $<TARGET_FILE_DIR:test_audio_gain>)
    endif()
    add_test(NAME audio_gain COMMAND test_audio_gain)
    add_executable(test_music_pack tests/test_music_pack.cpp src/aero_audio_buses.c)
    target_include_directories(test_music_pack PRIVATE
        ${N64MR}/ultramodern/include ${N64MR}/N64Recomp/include
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue ${SDL2_INCLUDE_DIRS})
    target_link_libraries(test_music_pack PRIVATE aero_music ${SDL2_LIBRARIES})
    if(WIN32)
        add_custom_command(TARGET test_music_pack POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${SDL2_WIN32_DEPS}/lib/x64/SDL2.dll
                $<TARGET_FILE_DIR:test_music_pack>)
    endif()
    add_test(NAME music_pack COMMAND test_music_pack ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/music)
    set_tests_properties(music_pack PROPERTIES TIMEOUT 60)
    add_executable(test_audio_locking tests/test_audio_locking.cpp)
    target_include_directories(test_audio_locking PRIVATE
        ${N64MR}/ultramodern/include ${N64MR}/N64Recomp/include
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue ${SDL2_INCLUDE_DIRS})
    target_link_libraries(test_audio_locking PRIVATE ${SDL2_LIBRARIES} aero_log Threads::Threads)
    if(WIN32)
        add_custom_command(TARGET test_audio_locking POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${SDL2_WIN32_DEPS}/lib/x64/SDL2.dll
                $<TARGET_FILE_DIR:test_audio_locking>)
    endif()
    add_test(NAME audio_locking COMMAND test_audio_locking)
    set_tests_properties(audio_locking PROPERTIES TIMEOUT 20)
    add_test(NAME renderer_platform_regressions
        COMMAND ${Python3_EXECUTABLE} -B -m unittest
            tests.test_android_resolution_limit tests.test_rt64_frame_matching tests.test_rt64_frame_rate
            tests.test_rt64_texture_retention tests.test_rt64_shared_surfaces
            tests.test_rt64_queue_barrier tests.test_rt64_shutdown_order tests.test_rt64_worker_budget
            tests.test_rt64_worker_thread_lifecycle tests.test_thread_exit_order
            tests.test_vulkan_swapchain
            tests.test_vulkan_mapped_memory tests.test_vulkan_clear_bounds tests.test_vulkan_scissor_bounds
            tests.test_vulkan_descriptor_pool tests.test_android_presentation_lifecycle
            tests.test_android_sdl_surface tests.test_frontend_event_batch
            tests.test_android_activity_lifecycle)
    set_tests_properties(renderer_platform_regressions PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 180)
    add_test(NAME android_launcher
        COMMAND ${Python3_EXECUTABLE} -B -m unittest tests.test_android_launcher)
    set_tests_properties(android_launcher PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 60)
    add_test(NAME guest_address_guard
        COMMAND ${CMAKE_COMMAND} -E env CC=${CMAKE_C_COMPILER}
            ${Python3_EXECUTABLE} -B -m unittest tests.test_guest_address_guard)
    set_tests_properties(guest_address_guard PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 60)
    add_test(NAME shader_endian_swap
        COMMAND ${Python3_EXECUTABLE} -B -m unittest tests.test_shader_endian_swap)
    set_tests_properties(shader_endian_swap PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 60)
    add_test(NAME postprocess_shaders
        COMMAND ${Python3_EXECUTABLE} -B -m unittest tests.test_postprocess_shaders)
    set_tests_properties(postprocess_shaders PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 60)
    if(RT64_SDL_WINDOW_VULKAN)
        add_executable(test_postprocess_render tests/test_postprocess_render.cpp)
        target_link_libraries(test_postprocess_render PRIVATE rt64)
        target_compile_definitions(test_postprocess_render PRIVATE
            HLSL_CPU PLUME_SDL_VULKAN_ENABLED RT64_SDL_WINDOW_VULKAN)
        target_include_directories(test_postprocess_render PRIVATE $<TARGET_PROPERTY:rt64,INCLUDE_DIRECTORIES>)
        add_test(NAME postprocess_render
            COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_postprocess_render.py
                $<TARGET_FILE:test_postprocess_render>)
        set_tests_properties(postprocess_render PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
    endif()
    add_test(NAME runtime_idle_waits
        COMMAND ${Python3_EXECUTABLE} -B -m unittest tests.test_runtime_idle_waits)
    set_tests_properties(runtime_idle_waits PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 60)
    add_test(NAME game_automation_contracts
        COMMAND ${Python3_EXECUTABLE} -B -m unittest
            tests.test_game_scenario tests.test_automation_harness)
    set_tests_properties(game_automation_contracts PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 120)

    if(WIN32)
        add_test(NAME audio_intro_playback
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_audio_intro.ps1
                -Exe $<TARGET_FILE:aerogauge_modern>
                -RepoRoot ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(audio_intro_playback PROPERTIES
            TIMEOUT 150 LABELS "e2e" SKIP_RETURN_CODE 77)
        add_test(NAME window_close_shutdown
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_window_close_shutdown.ps1
                -Exe $<TARGET_FILE:aerogauge_modern>
                -RepoRoot ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(window_close_shutdown PROPERTIES
            TIMEOUT 120 LABELS "e2e" SKIP_RETURN_CODE 77)
    endif()
    add_executable(test_accessories tests/test_accessories.cpp src/aero_pak.cpp src/aero_haptics.cpp)
    target_include_directories(test_accessories PRIVATE src ${N64MR}/N64Recomp/include)
    target_link_libraries(test_accessories PRIVATE aero_log)
    add_test(NAME controller_accessories COMMAND test_accessories)
    if(WIN32)
        add_test(NAME haptics_race_e2e
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                    -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_haptics_e2e.ps1
                    -Exe $<TARGET_FILE:aerogauge_modern>)
        set_tests_properties(haptics_race_e2e PROPERTIES
            TIMEOUT 180 LABELS "e2e" SKIP_RETURN_CODE 77)
    endif()

    add_executable(test_eeprom_flush tests/test_eeprom_flush.cpp
        ${N64MR}/librecomp/src/pi.cpp ${N64MR}/librecomp/src/files.cpp)
    target_include_directories(test_eeprom_flush PRIVATE
        ${N64MR}/N64Recomp/include ${N64MR}/ultramodern/include
        ${N64MR}/librecomp/include ${N64MR}/librecomp/include/librecomp
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue
        ${N64MR}/thirdparty/sse2neon)
    target_compile_options(test_eeprom_flush PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(test_eeprom_flush PRIVATE -Wl,--gc-sections)
    add_test(NAME eeprom_exit_flush COMMAND test_eeprom_flush)
    set_tests_properties(eeprom_exit_flush PROPERTIES TIMEOUT 30)

    add_executable(test_rsp_submission tests/test_rsp_submission.cpp
        ${N64MR}/ultramodern/src/events.cpp)
    target_include_directories(test_rsp_submission PRIVATE
        ${N64MR}/N64Recomp/include ${N64MR}/ultramodern/include
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue)
    target_compile_options(test_rsp_submission PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(test_rsp_submission PRIVATE -Wl,--gc-sections)
    set_property(TARGET test_rsp_submission PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    add_test(NAME rsp_task_submission COMMAND test_rsp_submission)
    set_tests_properties(rsp_task_submission PROPERTIES TIMEOUT 10)

    add_executable(test_shutdown_contract tests/test_shutdown_contract.cpp
        ${N64MR}/ultramodern/src/shutdown.cpp)
    target_include_directories(test_shutdown_contract PRIVATE
        ${N64MR}/ultramodern/include)
    add_test(NAME shutdown_contract COMMAND test_shutdown_contract)
    set_tests_properties(shutdown_contract PROPERTIES TIMEOUT 30)

    add_executable(test_main_thread_wait tests/test_main_thread_wait.cpp
        ${N64MR}/ultramodern/src/main_thread.cpp)
    target_include_directories(test_main_thread_wait PRIVATE
        ${N64MR}/ultramodern/include)
    target_link_libraries(test_main_thread_wait PRIVATE Threads::Threads)
    add_test(NAME main_thread_event_wait COMMAND test_main_thread_wait)
    set_tests_properties(main_thread_event_wait PROPERTIES TIMEOUT 10)

    add_executable(test_shadow_depth tests/test_shadow_depth.cpp src/aero_shadow_depth.cpp)
    target_include_directories(test_shadow_depth PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${N64MR}/ultramodern/include
        ${N64MR}/N64Recomp/include)
    add_test(NAME racer_shadow_depth COMMAND test_shadow_depth)

    foreach(region us jp)
        add_executable(test_shadow_pipeline_${region} tests/test_shadow_pipeline.cpp
            src/aero_shadow_depth.cpp src/aero_hud_layers.c src/aero_render_nodes.c
            src/aero_model_drawing.c src/aero_race_views.c src/aero_car_effects.c
            src/aero_atmosphere.c src/aero_scene_effects.c)
        target_link_libraries(test_shadow_pipeline_${region} PRIVATE aero_settings)
        target_include_directories(test_shadow_pipeline_${region} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${N64MR}/ultramodern/include
            ${N64MR}/N64Recomp/include)
        target_compile_options(test_shadow_pipeline_${region} PRIVATE -fno-strict-aliasing)
        if(region STREQUAL "jp")
            target_compile_definitions(test_shadow_pipeline_${region} PRIVATE AERO_JAPAN_SUPPORT)
        endif()
        if(NOT WIN32)
            target_link_libraries(test_shadow_pipeline_${region} PRIVATE m)
        endif()
    endforeach()
    add_test(NAME racer_shadow_pipeline COMMAND test_shadow_pipeline_us)
    add_test(NAME racer_shadow_pipeline_jp COMMAND test_shadow_pipeline_jp)

    if(TARGET RecompiledFuncs)
        if(NOT Python3_EXECUTABLE)
            if(WIN32)
                find_program(Python3_EXECUTABLE NAMES py.exe python.exe python3.exe py python3)
            else()
                find_program(Python3_EXECUTABLE NAMES python3 python py)
            endif()
        endif()
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        aero_add_rom_test(vi_special_features
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_vi_features.py
                    --exe $<TARGET_FILE:aerogauge_modern>
                    --repo ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(vi_special_features PROPERTIES TIMEOUT 100)
        function(aero_add_rom_reference region sources)
            set(directory "${CMAKE_CURRENT_BINARY_DIR}/rom_reference_${region}")
            add_custom_command(OUTPUT "${directory}/stamp"
                COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/generate_rom_reference.py
                        $<TARGET_FILE:N64RecompCLI>
                        ${CMAKE_CURRENT_SOURCE_DIR}/aerogauge.${region}.toml ${directory}
                DEPENDS N64RecompCLI tests/generate_rom_reference.py aerogauge.${region}.toml ${ARGN}
                VERBATIM)
            add_custom_target(rom_reference_${region} DEPENDS "${directory}/stamp")
            set(${sources} "${directory}/funcs" PARENT_SCOPE)
        endfunction()
        set(AERO_SDK_SOURCES
            src/sdk/sdk_controllers.c src/sdk/sdk_devices.c src/sdk/sdk_messages.c src/sdk/sdk_pak.c
            src/sdk/sdk_perspective.c src/sdk/sdk_threads.c src/sdk/sdk_video.c)
        function(aero_add_rom_differential region)
            set(sources ${AERO_DIFFERENTIAL_SOURCES} ${AERO_SDK_SOURCES})
            set(reference "${CMAKE_CURRENT_BINARY_DIR}/rom_sdk_reference_${region}")
            add_custom_command(OUTPUT "${reference}/stamp"
                COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/generate_rom_reference.py
                        --with-sdk $<TARGET_FILE:N64RecompCLI>
                        ${CMAKE_CURRENT_SOURCE_DIR}/aerogauge.${region}.toml ${reference}
                DEPENDS N64RecompCLI tests/generate_rom_reference.py aerogauge.${region}.toml
                        rom_reference_${region}
                VERBATIM)
            set(directory "${CMAKE_CURRENT_BINARY_DIR}/rom_differential_${region}")
            set(symbols aerogauge.syms.toml)
            if(region STREQUAL "jp")
                set(symbols aerogauge.jp.syms.toml)
            endif()
            set(bodies ${directory}/bodies_0.c ${directory}/bodies_1.c ${directory}/bodies_2.c ${directory}/bodies_3.c)
            add_custom_command(OUTPUT ${directory}/table.c ${bodies}
                COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/generate_rom_differential.py
                        ${reference} ${ROM_FILE_${region}}
                        ${CMAKE_CURRENT_SOURCE_DIR}/${symbols} ${directory} ${sources}
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                DEPENDS tests/generate_rom_differential.py ${symbols} ${sources}
                        "${reference}/stamp"
                VERBATIM)
            set(target test_rom_differential_${region})
            add_executable(${target} tests/test_rom_differential.c ${directory}/table.c ${AERO_FEATURE_SOURCES})
            add_library(rom_differential_bodies_${region} OBJECT ${bodies})
            add_library(rom_differential_sources_${region} OBJECT ${sources})
            target_compile_options(rom_differential_bodies_${region} PRIVATE -w -O1 -ffp-contract=off)
            target_compile_definitions(rom_differential_bodies_${region} PRIVATE NDEBUG)
            foreach(part IN ITEMS rom_differential_bodies_${region} rom_differential_sources_${region} ${target})
                target_include_directories(${part} PRIVATE src tests ${N64MR}/N64Recomp/include
                    ${reference}/funcs)
                target_compile_definitions(${part} PRIVATE AERO_JAPAN_SUPPORT)
                target_compile_options(${part} PRIVATE -fno-strict-aliasing)
                if(region STREQUAL "jp")
                    target_compile_definitions(${part} PRIVATE TEST_JP_ROM)
                endif()
            endforeach()
            foreach(part IN ITEMS rom_differential_bodies_${region} rom_differential_sources_${region})
                target_compile_options(${part} PRIVATE -fsanitize-coverage=trace-pc
                    -include ${CMAKE_CURRENT_SOURCE_DIR}/tests/differential.h)
            endforeach()
            target_compile_options(rom_differential_bodies_${region} PRIVATE -fsanitize-coverage=trace-cmp)
            target_link_libraries(${target} PRIVATE rom_differential_bodies_${region}
                rom_differential_sources_${region} aero_settings m)
            add_executable(test_car_scenes_${region} tests/test_car_scenes.c ${directory}/table.c
                ${AERO_FEATURE_SOURCES})
            target_include_directories(test_car_scenes_${region} PRIVATE src tests ${N64MR}/N64Recomp/include)
            target_compile_definitions(test_car_scenes_${region} PRIVATE AERO_JAPAN_SUPPORT)
            target_compile_options(test_car_scenes_${region} PRIVATE -fno-strict-aliasing)
            if(region STREQUAL "jp")
                target_compile_definitions(test_car_scenes_${region} PRIVATE TEST_JP_ROM)
            endif()
            target_link_libraries(test_car_scenes_${region} PRIVATE rom_differential_bodies_${region}
                rom_differential_sources_${region} aero_settings m)
            aero_add_rom_test(car_scenes_${region}
                COMMAND test_car_scenes_${region} ${ROM_FILE_${region}})
            set_tests_properties(car_scenes_${region} PROPERTIES TIMEOUT 120)
            foreach(shard RANGE 11)
                aero_add_rom_test(rom_differential_${region}_${shard}
                    COMMAND ${target} ${ROM_FILE_${region}} ${shard}/12)
                set_tests_properties(rom_differential_${region}_${shard} PROPERTIES TIMEOUT 300)
            endforeach()
        endfunction()
        aero_add_rom_reference(us ROM_REFERENCE_us aerogauge.syms.toml)
        if(TARGET RecompiledFuncsJP)
            aero_add_rom_reference(jp ROM_REFERENCE_jp aerogauge.jp.syms.toml)
        endif()
        set(ROM_FUNCTIONS_us
            80015C8C 80022408 8001C030 8001AB94 8001AC64 80019508 8001A020 8005C750
            8005C878 80058114 8001CF48 80065240 80015D70 80015F2C 80015FD0 80016238
            800162C0 80016B58 80016B7C 80010628 8005C9E4 8005CB50 8005CC48 8005CD40
            8005CED4 8005D04C 8005D14C 80018EA0 80020EA8 80021674 800216E0 800222C0
            800226AC 80022788 80022B40 80022C30 80022FD0 800062A0 8000631C 80007150
            80007310 800077B4 800078A8 8000791C 800204E0 80020504 8001E4E0 8001E540
            8001E8D8 8001EB1C 8001EC78 8001F150 8001F174 8001F2BC 8001F2E8)
        set(ROM_FUNCTIONS_jp
            800165FC 80022E38 8001C7C0 8001B628 8001B6FC 80019FB4 8001AA6C 8005CCD0
            8005CDF4 80058308 8001D720 80065BE8 800166E4 800168A0 80016940 80016BCC
            80016C58 80017500 80017524 80010B8C 8005CF60 8005D0E4 8005D228 8005D36C
            8005D520 8005D6A8 8005D7BC 80019930 80021888 80022064 800220D8 80022CE0
            800230F4 800231DC 800235FC 80023700 80023ADC 80006580 80006604 8000757C
            80007758 80007C38 80007D38 80007DA8 80020E30 80020E54 8001ED60 8001EDC0
            8001F178 8001F3C8 8001F524 8001F9F0 8001FA14 8001FB5C 8001FB88)
        set(ROM_FILE_us "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (USA).z64")
        set(ROM_FILE_jp "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (Japan) (Rev A).z64")
        foreach(region IN ITEMS us jp)
            if(NOT TARGET rom_reference_${region})
                continue()
            endif()
            set(rom_functions "${CMAKE_CURRENT_BINARY_DIR}/rom_equivalence_${region}_funcs.c")
            add_custom_command(OUTPUT ${rom_functions}
                COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_rom_functions.py
                        ${CMAKE_CURRENT_BINARY_DIR}/rom_reference_${region} ${rom_functions}
                        ${ROM_FUNCTIONS_${region}}
                DEPENDS tests/extract_rom_functions.py rom_reference_${region}
                        "${CMAKE_CURRENT_BINARY_DIR}/rom_reference_${region}/stamp"
                VERBATIM)
            set_source_files_properties(${rom_functions} PROPERTIES
                COMPILE_OPTIONS "-w;-ffp-contract=off" COMPILE_DEFINITIONS NDEBUG)
            add_executable(test_rom_equivalence_${region} tests/test_rom_equivalence.c
                src/aero_scene_frame.c src/aero_hud_layers.c src/aero_race_messages.c
                src/aero_vehicle_input.c src/aero_car_update.c src/aero_standings.c
                src/aero_sim_rate.c src/aero_rcp_schedule.c src/aero_scene_lifecycle.c
                src/aero_vehicle_controls.c src/aero_render_nodes.c
                src/aero_course_registry.c src/aero_frame_render.c ${AERO_FEATURE_SOURCES} ${rom_functions})
            target_include_directories(test_rom_equivalence_${region} PRIVATE src ${N64MR}/N64Recomp/include)
            target_compile_definitions(test_rom_equivalence_${region} PRIVATE AERO_JAPAN_SUPPORT)
            if(region STREQUAL "jp")
                target_compile_definitions(test_rom_equivalence_${region} PRIVATE TEST_JP_ROM)
            endif()
            target_compile_options(test_rom_equivalence_${region} PRIVATE -fno-strict-aliasing)
            target_link_libraries(test_rom_equivalence_${region} PRIVATE aero_settings)
            aero_add_rom_test(rom_equivalence_${region}
                COMMAND test_rom_equivalence_${region} ${ROM_FILE_${region}})
            set_tests_properties(rom_equivalence_${region} PROPERTIES TIMEOUT 120)
            if(NOT WIN32)
                aero_add_rom_differential(${region})
            endif()
        endforeach()
        set(SCISSOR_TEST_FUNCS ${CMAKE_CURRENT_BINARY_DIR}/scene_scissor_test_funcs.c)
        add_custom_command(OUTPUT ${SCISSOR_TEST_FUNCS}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_scene_scissor_test.py
                    ${ROM_REFERENCE_us} ${SCISSOR_TEST_FUNCS}
            DEPENDS tests/extract_scene_scissor_test.py rom_reference_us ${ROM_REFERENCE_us}/../stamp
            VERBATIM)
        add_executable(test_scene_scissor tests/test_scene_scissor.c
            src/aero_scene_scissor.c ${SCISSOR_TEST_FUNCS})
        target_include_directories(test_scene_scissor PRIVATE ${N64MR}/N64Recomp/include)
        target_compile_options(test_scene_scissor PRIVATE -fno-strict-aliasing)
        if(NOT WIN32)
            target_link_libraries(test_scene_scissor PRIVATE m)
        endif()
        aero_add_rom_test(scene_scissor COMMAND test_scene_scissor)
        set(CAR_LOD_TEST_FUNCS ${CMAKE_CURRENT_BINARY_DIR}/car_lod_test_funcs.c)
        add_custom_command(OUTPUT ${CAR_LOD_TEST_FUNCS}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_car_lod_test.py
                    ${ROM_REFERENCE_us} ${CAR_LOD_TEST_FUNCS}
            DEPENDS tests/extract_car_lod_test.py rom_reference_us ${ROM_REFERENCE_us}/../stamp
            VERBATIM)
        add_executable(test_car_lod tests/test_car_lod.c src/aero_car_lod.c src/aero_camera_effects.c
            ${CAR_LOD_TEST_FUNCS})
        target_link_libraries(test_car_lod PRIVATE aero_settings)
        target_include_directories(test_car_lod PRIVATE ${N64MR}/N64Recomp/include)
        target_compile_options(test_car_lod PRIVATE -fno-strict-aliasing)
        if(NOT WIN32)
            target_link_libraries(test_car_lod PRIVATE m)
        endif()
        aero_add_rom_test(car_lod COMMAND test_car_lod)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (USA).z64")
            set(startup_japan_args)
            if(TARGET RecompiledFuncsJP AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (Japan) (Rev A).z64")
                set(startup_japan_args --japan "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (Japan) (Rev A).z64")
            endif()
            aero_add_rom_test(rom_startup_e2e
                COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rom_startup_e2e.py
                        --exe $<TARGET_FILE:aerogauge_modern>
                        --usa "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (USA).z64" ${startup_japan_args})
            set_tests_properties(rom_startup_e2e PROPERTIES TIMEOUT 900)
            aero_add_rom_test(music_pack_race
                COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_music_pack_race.py
                        $<TARGET_FILE:aerogauge_modern>)
            set_tests_properties(music_pack_race PROPERTIES TIMEOUT 180)
            aero_add_rom_test(haze_render
                COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_haze_render.py
                        $<TARGET_FILE:aerogauge_modern>)
            set_tests_properties(haze_render PROPERTIES TIMEOUT 180)
        endif()
        foreach(region IN ITEMS us jp)
            if(region STREQUAL "jp" AND NOT TARGET RecompiledFuncsJP)
                continue()
            endif()
            set(input_funcs "${CMAKE_CURRENT_BINARY_DIR}/multiplayer_input_${region}_funcs.c")
            add_custom_command(OUTPUT ${input_funcs}
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_multiplayer_input_test.py
                        ${ROM_REFERENCE_${region}} ${input_funcs} ${region}
                DEPENDS tests/extract_multiplayer_input_test.py rom_reference_${region}
                        ${ROM_REFERENCE_${region}}/../stamp
                VERBATIM)
            add_executable(test_multiplayer_rom_input_${region} tests/test_multiplayer_rom_input.c ${input_funcs})
            target_include_directories(test_multiplayer_rom_input_${region} PRIVATE src ${N64MR}/N64Recomp/include)
            target_compile_options(test_multiplayer_rom_input_${region} PRIVATE -fno-strict-aliasing)
            if(region STREQUAL "jp")
                target_compile_definitions(test_multiplayer_rom_input_${region} PRIVATE AERO_JAPAN_SUPPORT)
            endif()
            if(NOT WIN32)
                target_link_libraries(test_multiplayer_rom_input_${region} PRIVATE m)
            endif()
            aero_add_rom_test(multiplayer_rom_input_${region} COMMAND test_multiplayer_rom_input_${region})
        endforeach()
        if(TARGET RecompiledFuncsJP)
            foreach(boundary IN ITEMS car_lod scene_scissor)
                set(jp_test_funcs "${CMAKE_CURRENT_BINARY_DIR}/${boundary}_jp_test_funcs.c")
                add_custom_command(OUTPUT ${jp_test_funcs}
                    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_${boundary}_test.py
                            ${ROM_REFERENCE_jp} ${jp_test_funcs} jp
                    DEPENDS tests/extract_${boundary}_test.py rom_reference_jp ${ROM_REFERENCE_jp}/../stamp
                    VERBATIM)
                add_executable(test_${boundary}_jp tests/test_${boundary}.c
                    src/aero_${boundary}.c ${jp_test_funcs})
                if(boundary STREQUAL "car_lod")
                    target_sources(test_car_lod_jp PRIVATE ${CAR_LOD_TEST_FUNCS} src/aero_camera_effects.c)
                    target_link_libraries(test_car_lod_jp PRIVATE aero_settings)
                endif()
                target_compile_definitions(test_${boundary}_jp PRIVATE AERO_JAPAN_SUPPORT)
                target_include_directories(test_${boundary}_jp PRIVATE ${N64MR}/N64Recomp/include)
                target_compile_options(test_${boundary}_jp PRIVATE -fno-strict-aliasing)
                if(NOT WIN32)
                    target_link_libraries(test_${boundary}_jp PRIVATE m)
                endif()
                aero_add_rom_test(${boundary}_jp COMMAND test_${boundary}_jp)
            endforeach()
        endif()
        set(PFS_TEST_FUNCS ${CMAKE_CURRENT_BINARY_DIR}/pfs_test_funcs.c)
        add_custom_command(OUTPUT ${PFS_TEST_FUNCS}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_pfs_test.py
                    ${ROM_REFERENCE_us} ${PFS_TEST_FUNCS}
            DEPENDS tests/extract_pfs_test.py rom_reference_us ${ROM_REFERENCE_us}/../stamp)
        add_executable(test_pfs_rom tests/test_pfs_rom.cpp src/aero_pak.cpp ${PFS_TEST_FUNCS})
        target_include_directories(test_pfs_rom PRIVATE src ${N64MR}/N64Recomp/include)
        target_link_libraries(test_pfs_rom PRIVATE aero_log)
        target_compile_options(test_pfs_rom PRIVATE -fno-strict-aliasing)
        aero_add_rom_test(controller_pak_rom_filesystem COMMAND test_pfs_rom
                 "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (USA).z64")
        set_tests_properties(controller_pak_rom_filesystem PROPERTIES TIMEOUT 30)
        add_executable(test_pak_files tests/test_pak_files.c tests/test_pak_bindings.c src/aero_pak_files.c
            ${PFS_TEST_FUNCS})
        target_include_directories(test_pak_files PRIVATE src tests ${N64MR}/N64Recomp/include)
        target_compile_options(test_pak_files PRIVATE -fno-strict-aliasing)
        aero_add_rom_test(controller_pak_equivalence_us COMMAND test_pak_files)
        set_tests_properties(controller_pak_equivalence_us PROPERTIES TIMEOUT 60)
        if(TARGET RecompiledFuncsJP)
            set(JP_PFS_TEST_FUNCS ${CMAKE_CURRENT_BINARY_DIR}/pfs_jp_test_funcs.c)
            add_custom_command(OUTPUT ${JP_PFS_TEST_FUNCS}
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_pfs_test.py
                        ${ROM_REFERENCE_jp} ${JP_PFS_TEST_FUNCS} jp
                DEPENDS tests/extract_pfs_test.py rom_reference_jp ${ROM_REFERENCE_jp}/../stamp VERBATIM)
            add_executable(test_pfs_rom_jp tests/test_pfs_rom.cpp src/aero_pak.cpp ${JP_PFS_TEST_FUNCS})
            target_compile_definitions(test_pfs_rom_jp PRIVATE AERO_JAPAN_SUPPORT)
            target_include_directories(test_pfs_rom_jp PRIVATE src ${N64MR}/N64Recomp/include)
            target_link_libraries(test_pfs_rom_jp PRIVATE aero_log)
            target_compile_options(test_pfs_rom_jp PRIVATE -fno-strict-aliasing)
            aero_add_rom_test(controller_pak_rom_filesystem_jp COMMAND test_pfs_rom_jp
                     "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (Japan) (Rev A).z64")
            set_tests_properties(controller_pak_rom_filesystem_jp PROPERTIES TIMEOUT 30)
            add_executable(test_pak_files_jp tests/test_pak_files.c tests/test_pak_bindings.c src/aero_pak_files.c
                ${JP_PFS_TEST_FUNCS})
            target_compile_definitions(test_pak_files_jp PRIVATE AERO_JAPAN_SUPPORT TEST_JP_ROM)
            target_include_directories(test_pak_files_jp PRIVATE src tests ${N64MR}/N64Recomp/include)
            target_compile_options(test_pak_files_jp PRIVATE -fno-strict-aliasing)
            aero_add_rom_test(controller_pak_equivalence_jp COMMAND test_pak_files_jp)
            set_tests_properties(controller_pak_equivalence_jp PROPERTIES TIMEOUT 60)
        endif()
        foreach(region IN ITEMS us jp)
            if(region STREQUAL "jp")
                if(NOT TARGET RecompiledFuncsJP)
                    continue()
                endif()
            endif()
            set(intro_source ${ROM_REFERENCE_${region}})
            set(intro_funcs_${region} "${CMAKE_CURRENT_BINARY_DIR}/race_intro_${region}_funcs.c")
            add_custom_command(OUTPUT ${intro_funcs_${region}}
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/extract_race_intro_test.py
                        ${intro_source} ${intro_funcs_${region}} ${region}
                DEPENDS tests/extract_race_intro_test.py rom_reference_${region} ${intro_source}/../stamp
                VERBATIM)
        endforeach()
        add_executable(test_race_intro tests/test_race_intro.c src/aero_race_intro.c ${intro_funcs_us})
        target_include_directories(test_race_intro PRIVATE src
            ${N64MR}/N64Recomp/include ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/include)
        target_compile_options(test_race_intro PRIVATE -fno-strict-aliasing)
        if(NOT WIN32)
            target_link_libraries(test_race_intro PRIVATE m)
        endif()
        aero_add_rom_test(race_intro COMMAND test_race_intro)
        if(TARGET RecompiledFuncsJP)
            add_executable(test_race_intro_jp tests/test_race_intro.c src/aero_race_intro.c
                ${intro_funcs_us} ${intro_funcs_jp})
            target_compile_definitions(test_race_intro_jp PRIVATE AERO_JAPAN_SUPPORT)
            target_include_directories(test_race_intro_jp PRIVATE src
                ${N64MR}/N64Recomp/include ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/include)
            target_compile_options(test_race_intro_jp PRIVATE -fno-strict-aliasing)
            if(NOT WIN32)
                target_link_libraries(test_race_intro_jp PRIVATE m)
            endif()
            aero_add_rom_test(race_intro_jp COMMAND test_race_intro_jp jp)
        endif()
    endif()
    add_executable(test_hud_messages tests/test_hud_messages.c)
    target_include_directories(test_hud_messages PRIVATE
        ${N64MR}/N64Recomp/include
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/include)
    target_link_libraries(test_hud_messages PRIVATE aero_log)
    add_test(NAME hud_messages COMMAND test_hud_messages)
    add_executable(test_shader_cache
        tests/test_shader_cache.cpp
        lib/rt64/src/render/rt64_shader_cache_file.cpp)
    target_include_directories(test_shader_cache PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/src
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/src/contrib)
    add_test(NAME shader_cache COMMAND test_shader_cache)

    add_executable(test_full_track_registration
        tests/test_full_track_registration.cpp src/aero_full_track.cpp
        src/aero_display_list_bounds.cpp
        src/aero_course_registry.c)
    target_include_directories(test_full_track_registration PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src ${N64MR}/N64Recomp/include
        ${N64MR}/ultramodern/include ${N64MR}/thirdparty)
    target_compile_definitions(test_full_track_registration PRIVATE AERO_JAPAN_SUPPORT)
    target_compile_options(test_full_track_registration PRIVATE -fno-strict-aliasing)
    target_link_libraries(test_full_track_registration PRIVATE aero_log)
    add_test(NAME full_track_registration COMMAND test_full_track_registration)
    add_test(NAME full_track_registration_jp COMMAND test_full_track_registration jp)

    add_executable(test_guest_overlays
        tests/test_guest_overlays.cpp src/aero_craft_light.cpp src/aero_craft_light_math.cpp
        src/aero_display_list_bounds.cpp src/aero_hud_capture.c src/aero_overlay_list.cpp)
    target_include_directories(test_guest_overlays PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src ${N64MR}/N64Recomp/include)
    target_compile_definitions(test_guest_overlays PRIVATE AERO_JAPAN_SUPPORT)
    target_compile_options(test_guest_overlays PRIVATE -fno-strict-aliasing)
    target_link_libraries(test_guest_overlays PRIVATE aero_settings aero_log)
    add_test(NAME guest_overlays COMMAND test_guest_overlays)

    add_executable(test_turbo_boost tests/test_turbo_boost.cpp src/aero_turbo_boost.c)
    target_include_directories(test_turbo_boost PRIVATE ${N64MR}/N64Recomp/include)
    add_test(NAME turbo_boost_gate COMMAND test_turbo_boost)
    add_executable(test_control_tape tests/test_control_tape.c src/aero_vehicle_input.c
        src/aero_car_motion.c src/aero_turbo_boost.c src/aero_sim_rate.c src/aero_math.c ${AERO_FEATURE_SOURCES})
    target_link_libraries(test_control_tape PRIVATE aero_settings)
    target_include_directories(test_control_tape PRIVATE src ${N64MR}/N64Recomp/include)
    target_compile_definitions(test_control_tape PRIVATE AERO_JAPAN_SUPPORT)
    target_compile_options(test_control_tape PRIVATE -fno-strict-aliasing)
    if(NOT WIN32)
        target_link_libraries(test_control_tape PRIVATE m)
    endif()
    add_test(NAME control_tape COMMAND test_control_tape)
    add_executable(test_race_qol tests/test_race_qol.c src/aero_championship.c src/aero_championship_reset.c
        src/aero_race_setup.c src/aero_race_timing.c src/aero_race_results.c src/aero_scene_setup.c
        src/aero_vehicle_controls.c src/aero_sim_rate.c src/aero_math.c ${AERO_FEATURE_SOURCES})
    target_include_directories(test_race_qol PRIVATE src ${N64MR}/N64Recomp/include)
    target_compile_options(test_race_qol PRIVATE -fno-strict-aliasing)
    target_link_libraries(test_race_qol PRIVATE aero_settings aero_log)
    add_test(NAME race_qol COMMAND test_race_qol)
    set_tests_properties(race_qol PROPERTIES TIMEOUT 30)

    add_executable(test_audio_sched tests/test_audio_sched.cpp src/aero_audio_sched.c)
    target_include_directories(test_audio_sched PRIVATE ${N64MR}/N64Recomp/include)
    target_link_libraries(test_audio_sched PRIVATE aero_log)
    add_test(NAME audio_sched_backlog COMMAND test_audio_sched)

    add_executable(test_audio_sequence tests/test_audio_sequence.c src/aero_audio_sequence.c)
    target_include_directories(test_audio_sequence PRIVATE src ${N64MR}/N64Recomp/include)
    target_compile_options(test_audio_sequence PRIVATE -fno-strict-aliasing)
    if(NOT WIN32)
        target_link_libraries(test_audio_sequence PRIVATE m)
    endif()
    add_test(NAME audio_sequence_open COMMAND test_audio_sequence)

    if(NOT WIN32)
        add_executable(test_audio_decoder tests/test_audio_decoder.c src/aero_audio_filters.c)
        target_include_directories(test_audio_decoder PRIVATE src ${N64MR}/N64Recomp/include)
        target_compile_options(test_audio_decoder PRIVATE -fno-strict-aliasing)
        target_link_libraries(test_audio_decoder PRIVATE m)
        add_test(NAME audio_decoder_commands COMMAND test_audio_decoder)
    endif()

    add_executable(test_draw_distance tests/test_draw_distance.cpp src/aero_draw_distance.cpp
        src/aero_atmosphere.c)
    target_include_directories(test_draw_distance PRIVATE src
        ${N64MR}/N64Recomp/include ${N64MR}/ultramodern/include ${N64MR}/thirdparty)
    target_compile_options(test_draw_distance PRIVATE -fno-strict-aliasing)
    target_link_libraries(test_draw_distance PRIVATE aero_settings)
    add_test(NAME draw_distance COMMAND test_draw_distance)

    add_executable(test_warp_gating tests/test_warp_gating.c src/aero_warp.c tests/warp_loader_stub.c)
    target_include_directories(test_warp_gating PRIVATE src ${N64MR}/N64Recomp/include)
    target_compile_options(test_warp_gating PRIVATE -fno-strict-aliasing)
    add_test(NAME warp_gating COMMAND test_warp_gating)

    add_executable(test_aspect_overscan tests/test_aspect_overscan.cpp
        lib/rt64/src/common/rt64_common.cpp)
    target_include_directories(test_aspect_overscan PRIVATE lib/rt64/src/contrib/hlslpp/include)
    target_compile_options(test_aspect_overscan PRIVATE -w $<TARGET_PROPERTY:rt64,INTERFACE_COMPILE_OPTIONS>)
    add_test(NAME aspect_overscan COMMAND test_aspect_overscan)

    add_executable(test_viewproj_decompose tests/test_viewproj_decompose.cpp
        lib/rt64/src/common/rt64_math.cpp)
    target_include_directories(test_viewproj_decompose PRIVATE lib/rt64/src/contrib/hlslpp/include)
    target_compile_options(test_viewproj_decompose PRIVATE -w $<TARGET_PROPERTY:rt64,INTERFACE_COMPILE_OPTIONS>)
    add_test(NAME viewproj_decompose COMMAND test_viewproj_decompose)
    if(TARGET RecompiledFuncs)
        foreach(region us jp)
            if(region STREQUAL "jp")
                if(NOT TARGET RecompiledFuncsJP)
                    continue()
                endif()
            endif()
            add_executable(test_cheats_${region} tests/test_cheats.cpp
                src/aero_cheats.cpp src/aero_cheats_runtime.cpp
                src/aero_car_update.c src/aero_sim_rate.c src/aero_standings.c)
            target_include_directories(test_cheats_${region} PRIVATE src ${N64MR}/N64Recomp/include)
            target_compile_definitions(test_cheats_${region} PRIVATE AERO_JAPAN_SUPPORT)
            if(region STREQUAL "jp")
                target_compile_definitions(test_cheats_${region} PRIVATE TEST_JP_ROM)
            endif()
            target_compile_options(test_cheats_${region} PRIVATE -fno-strict-aliasing)
            aero_add_rom_test(cheats_${region} COMMAND test_cheats_${region})
        endforeach()
    endif()
    add_executable(test_multiplayer_assists tests/test_multiplayer_assists.cpp
        src/aero_turbo_boost.c src/aero_haptics.cpp)
    target_include_directories(test_multiplayer_assists PRIVATE src ${N64MR}/N64Recomp/include)
    target_compile_definitions(test_multiplayer_assists PRIVATE AERO_JAPAN_SUPPORT)
    add_test(NAME multiplayer_assists COMMAND test_multiplayer_assists)
    add_executable(test_sim_rate tests/test_sim_rate.c src/aero_sim_rate.c src/aero_car_update.c
        src/aero_car_physics.c src/aero_car_motion.c src/aero_car_collision.c src/aero_car_setup.c
        src/aero_race_timing.c src/aero_utility.c src/aero_math.c ${AERO_FEATURE_SOURCES})
    target_include_directories(test_sim_rate PRIVATE src ${N64MR}/N64Recomp/include)
    target_compile_options(test_sim_rate PRIVATE -fno-strict-aliasing)
    target_link_libraries(test_sim_rate PRIVATE aero_settings)
    add_test(NAME sim_rate COMMAND test_sim_rate)
    if(WIN32)
        add_test(NAME turbo_boost_e2e
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                    -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_turbo_boost_e2e.ps1)
        set_tests_properties(turbo_boost_e2e PROPERTIES
            TIMEOUT 180 LABELS "e2e" SKIP_RETURN_CODE 77)
        if(TARGET plume)
            add_executable(test_d3d12_target_memory tests/test_d3d12_target_memory.cpp)
            target_include_directories(test_d3d12_target_memory PRIVATE
                $<TARGET_PROPERTY:plume,INCLUDE_DIRECTORIES>)
            target_link_libraries(test_d3d12_target_memory PRIVATE plume DirectX-Guids d3d12 dxgi)
            add_test(NAME d3d12_target_memory COMMAND test_d3d12_target_memory)
            set_tests_properties(d3d12_target_memory PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
        endif()
    endif()

    add_executable(test_live_config
        tests/test_live_config.cpp
        src/aero_config.cpp
        src/aero_experience.cpp
    )
    target_include_directories(test_live_config PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${N64MR}/ultramodern/include
        ${N64MR}/thirdparty
    )
    target_link_libraries(test_live_config PRIVATE Threads::Threads aero_log aero_settings)
    add_test(NAME live_config_updates COMMAND test_live_config)

    add_executable(test_experience_presets tests/test_experience_presets.cpp src/aero_config.cpp
        src/aero_experience.cpp)
    target_include_directories(test_experience_presets PRIVATE src ${N64MR}/ultramodern/include
        ${N64MR}/thirdparty)
    target_link_libraries(test_experience_presets PRIVATE Threads::Threads aero_log aero_settings)
    add_test(NAME experience_presets COMMAND test_experience_presets)

    add_executable(test_input_scaling tests/test_input_scaling.cpp
        ${N64MR}/ultramodern/src/input.cpp)
    target_include_directories(test_input_scaling PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${N64MR}/N64Recomp/include ${N64MR}/ultramodern/include
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue)
    target_compile_options(test_input_scaling PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(test_input_scaling PRIVATE -Wl,--gc-sections)
    if(NOT WIN32)
        target_link_libraries(test_input_scaling PRIVATE m)
    endif()
    add_test(NAME input_stick_scaling COMMAND test_input_scaling)
    set_tests_properties(input_stick_scaling PROPERTIES TIMEOUT 10)

    add_executable(test_graphics_config_threadsafe
        tests/test_graphics_config_threadsafe.cpp
        ${N64MR}/ultramodern/src/renderer_context.cpp)
    target_include_directories(test_graphics_config_threadsafe PRIVATE
        ${N64MR}/N64Recomp/include ${N64MR}/ultramodern/include
        ${N64MR}/thirdparty ${N64MR}/thirdparty/concurrentqueue)
    target_compile_options(test_graphics_config_threadsafe PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(test_graphics_config_threadsafe PRIVATE -Wl,--gc-sections)
    target_link_libraries(test_graphics_config_threadsafe PRIVATE Threads::Threads)
    add_test(NAME graphics_config_threadsafe COMMAND test_graphics_config_threadsafe)
    set_tests_properties(graphics_config_threadsafe PROPERTIES TIMEOUT 60)
    if(WIN32)
        add_test(NAME audio_task_crash COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                 -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_audio_task_crash.ps1)
        set_tests_properties(audio_task_crash PROPERTIES
            TIMEOUT 180 LABELS "e2e" SKIP_RETURN_CODE 77)
        add_test(NAME savestate_roundtrip COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                 -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_savestate_roundtrip.ps1)
        set_tests_properties(savestate_roundtrip PROPERTIES
            TIMEOUT 300 LABELS "e2e" SKIP_RETURN_CODE 77)
        add_test(NAME savestate_hotkey COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                 -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_savestate_hotkey.ps1
                 -Exe $<TARGET_FILE:aerogauge_modern>)
        set_tests_properties(savestate_hotkey PROPERTIES
            TIMEOUT 150 LABELS "e2e" SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    endif()

    if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/AeroGauge (USA).z64")
        add_test(NAME play_logging_quiet
                 COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                         -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_play_logging_quiet.ps1"
                         -Exe $<TARGET_FILE:aerogauge_modern>
                         -RepoRoot "${CMAKE_CURRENT_SOURCE_DIR}")
        set_tests_properties(play_logging_quiet PROPERTIES TIMEOUT 180)

        add_test(NAME coordinated_shutdown
                 COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                         -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_coordinated_shutdown.ps1"
                         -Exe $<TARGET_FILE:aerogauge_modern>
                         -RepoRoot "${CMAKE_CURRENT_SOURCE_DIR}")
        set_tests_properties(coordinated_shutdown PROPERTIES TIMEOUT 180)
    endif()

    endif()
    if(TARGET RecompiledFuncs)
        target_link_libraries(aerogauge_modern PRIVATE RecompiledFuncs)
    endif()

    target_sources(aerogauge_modern PRIVATE src/rt64_renderer.cpp src/aero_rt64_performance.cpp)
    include(cmake/Frontend.cmake)
    set(RT64_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64)
    target_include_directories(aerogauge_modern PRIVATE
        ${RT64_DIR}/include
        ${RT64_DIR}/src
        ${RT64_DIR}/src/rhi
        ${RT64_DIR}/src/render
        ${RT64_DIR}/src/contrib
        ${RT64_DIR}/src/contrib/plume
        ${RT64_DIR}/src/contrib/imgui
        ${RT64_DIR}/src/contrib/hlslpp/include
        ${RT64_DIR}/src/contrib/nativefiledialog-extended/src/include
        ${SDL2_INCLUDE_DIRS}
    )
    set(AERO_SDL_LIBRARIES ${SDL2_LIBRARIES})
    if(WIN32)
        list(REMOVE_ITEM AERO_SDL_LIBRARIES SDL2main)
    endif()
    target_link_libraries(aerogauge_modern PRIVATE rt64 ${AERO_SDL_LIBRARIES} aero_log)

    if(WIN32)
        find_program(AERO_WINDRES_EXECUTABLE NAMES windres REQUIRED)
        set(AERO_WINDOWS_RESOURCES_OBJ ${CMAKE_CURRENT_BINARY_DIR}/aero_resources.rc.o)
        add_custom_command(OUTPUT ${AERO_WINDOWS_RESOURCES_OBJ}
            COMMAND ${AERO_WINDRES_EXECUTABLE}
                -I ${CMAKE_CURRENT_SOURCE_DIR}/src
                -I ${CMAKE_CURRENT_SOURCE_DIR}/assets
                -O coff -o ${AERO_WINDOWS_RESOURCES_OBJ}
                ${CMAKE_CURRENT_SOURCE_DIR}/src/aero_manifest.rc
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/aero_manifest.rc
                    ${CMAKE_CURRENT_SOURCE_DIR}/src/app.manifest
                    ${CMAKE_CURRENT_SOURCE_DIR}/assets/aerogauge-icon.ico
            COMMENT "Embedding Windows manifest and application icon")
        target_sources(aerogauge_modern PRIVATE ${AERO_WINDOWS_RESOURCES_OBJ})

        target_link_libraries(aerogauge_modern PRIVATE shell32)
        target_link_libraries(aerogauge_modern PRIVATE dbghelp)
        target_link_options(aerogauge_modern PRIVATE -static-libgcc -static-libstdc++
            -Wl,-Bstatic,--whole-archive -lwinpthread -Wl,--no-whole-archive,-Bdynamic)
        if(MINGW)
            target_sources(aerogauge_modern PRIVATE src/aero_thread_exit.c)
            target_link_options(aerogauge_modern PRIVATE -Wl,--wrap=__cxa_thread_atexit)
        endif()
        set(RT64_DXC_BIN ${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/src/contrib/dxc/bin/x64)
        add_custom_command(TARGET aerogauge_modern POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${SDL2_WIN32_DEPS}/lib/x64/SDL2.dll
                ${RT64_DXC_BIN}/dxcompiler.dll
                ${RT64_DXC_BIN}/dxil.dll
                $<TARGET_FILE_DIR:aerogauge_modern>)
    endif()
endif()
