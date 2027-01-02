set(AERO_DXC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/src/contrib/dxc")
if(ANDROID)
    set(DXC ${AERO_HOST_DXC})
elseif(WIN32)
    set(DXC "${AERO_DXC_ROOT}/bin/x64/dxc.exe")
elseif(APPLE)
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
        set(DXC "DYLD_LIBRARY_PATH=${AERO_DXC_ROOT}/lib/x64" "${AERO_DXC_ROOT}/bin/x64/dxc-macos")
    else()
        set(DXC "DYLD_LIBRARY_PATH=${AERO_DXC_ROOT}/lib/arm64" "${AERO_DXC_ROOT}/bin/arm64/dxc-macos")
    endif()
elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    set(DXC "LD_LIBRARY_PATH=${AERO_DXC_ROOT}/lib/x64" "${AERO_DXC_ROOT}/bin/x64/dxc-linux")
else()
    set(DXC "LD_LIBRARY_PATH=${AERO_DXC_ROOT}/lib/arm64" "${AERO_DXC_ROOT}/bin/arm64/dxc-linux")
endif()
set(DXC_COMMON_OPTS "-I${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64/src")
set(DXC_DXIL_OPTS "-Wno-ignored-attributes")
set(DXC_SPV_OPTS "-spirv" "-fspv-target-env=vulkan1.0" "-fvk-use-dx-layout")
set(DXC_PS_OPTS "${DXC_COMMON_OPTS}" "-E" "PSMain" "-T ps_6_3")
set(DXC_VS_OPTS "${DXC_COMMON_OPTS}" "-E" "VSMain" "-T vs_6_3" "-fvk-invert-y")
set(RECOMP_FRONTEND_N64MODERNRUNTIME_PATH "${N64MR}" CACHE PATH "" FORCE)
set(RECOMP_FRONTEND_RT64_PATH "${CMAKE_CURRENT_SOURCE_DIR}/lib/rt64" CACHE PATH "" FORCE)
if(ANDROID)
    set(sdl2_SOURCE_DIR "${AERO_ANDROID_DEPS}/SDL")
elseif(AERO_PS5)
    set(sdl2_SOURCE_DIR "${AERO_PS5_DEPS}/SDL")
else()
    set(sdl2_SOURCE_DIR "${SDL2_WIN32_DEPS}")
endif()
add_subdirectory(lib/RecompFrontend)

target_link_libraries(recompui PUBLIC recompinput rt64)
target_link_libraries(recompinput PUBLIC recompui)
foreach(frontend_target recompui recompinput rmlui_core rmlui_debugger)
    if(NOT MSVC)
        target_compile_options(${frontend_target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-include>" "$<$<COMPILE_LANGUAGE:CXX>:cstdint>")
    endif()
    target_include_directories(${frontend_target} PRIVATE ${SDL2_INCLUDE_DIRS})
endforeach()
target_sources(aerogauge_modern PRIVATE src/ui/aero_flight_coach.cpp src/ui/aero_frontend_settings.cpp src/ui/aero_setting_controls.cpp
    src/ui/aero_texture_pack_ui.cpp src/ui/aero_hud_canvas.cpp src/ui/aero_hud_view.cpp src/ui/aero_modern_hud.cpp
    src/ui/aero_perf_overlay.cpp src/ui/aero_perf_view.cpp)
target_link_libraries(aerogauge_modern PRIVATE ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(aerogauge_modern PRIVATE winhttp)
endif()
target_include_directories(aerogauge_modern PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(aerogauge_modern PRIVATE recompui recompinput)

if(NOT ANDROID)
add_executable(test_texture_pack_download tests/test_texture_pack_download.cpp
    src/aero_texture_pack.cpp src/aero_http.cpp)
target_include_directories(test_texture_pack_download PRIVATE src ${N64MR}/thirdparty)
target_link_libraries(test_texture_pack_download PRIVATE Threads::Threads ${CMAKE_DL_LIBS} aero_log)
if(WIN32)
    target_link_libraries(test_texture_pack_download PRIVATE winhttp)
endif()
add_test(NAME texture_pack_download COMMAND test_texture_pack_download
    ${CMAKE_CURRENT_BINARY_DIR}/texture-pack-download-test)
add_test(NAME http_client COMMAND ${Python3_EXECUTABLE} -B
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/http_client_server.py $<TARGET_FILE:test_texture_pack_download>)
set_tests_properties(texture_pack_download http_client PROPERTIES TIMEOUT 150)

add_executable(test_texture_packs tests/test_texture_packs.cpp src/aero_mods.cpp)
target_include_directories(test_texture_packs PRIVATE src ${N64MR}/N64Recomp/include)
target_link_libraries(test_texture_packs PRIVATE librecomp ultramodern aero_log)
foreach(region us jp)
    add_test(NAME texture_packs_${region}
        COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_texture_pack_test.py
                $<TARGET_FILE:test_texture_packs> ${region})
    set_tests_properties(texture_packs_${region} PROPERTIES TIMEOUT 30)
endforeach()

add_executable(test_rom_picker tests/test_rom_picker.cpp src/aero_rom_desktop.cpp)
target_include_directories(test_rom_picker PRIVATE src ${SDL2_INCLUDE_DIRS}
    $<TARGET_PROPERTY:aerogauge_modern,INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:ultramodern,INTERFACE_INCLUDE_DIRECTORIES>
    $<TARGET_PROPERTY:nfd,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(test_rom_picker PRIVATE SDL_MAIN_HANDLED)
target_link_libraries(test_rom_picker PRIVATE aero_log)
add_test(NAME rom_picker_init_failure COMMAND test_rom_picker init)
add_test(NAME rom_picker_open_failure COMMAND test_rom_picker open)
add_test(NAME rom_picker_prompt_failure COMMAND test_rom_picker prompt-failure)
add_test(NAME rom_picker_quit COMMAND test_rom_picker quit)
add_test(NAME rom_picker_browse_cancel COMMAND test_rom_picker browse-cancel)
add_test(NAME rom_picker_browse_success COMMAND test_rom_picker browse-success)
add_test(NAME rom_picker_retry_quit COMMAND test_rom_picker retry-quit)
add_test(NAME rom_picker_exe_fallback COMMAND test_rom_picker exe-fallback)
add_test(NAME rom_picker_working_before_exe COMMAND test_rom_picker working-before-exe)
add_test(NAME rom_picker_explicit_invalid_no_dialog COMMAND test_rom_picker explicit-invalid-no-dialog)
set_tests_properties(rom_picker_init_failure rom_picker_open_failure rom_picker_prompt_failure PROPERTIES
    PASS_REGULAR_EXPRESSION "\\[rom\\] Native ROM picker failed")

add_executable(test_gyro_sdl tests/test_gyro_sdl.cpp src/aero_gyro_sdl.cpp)
target_include_directories(test_gyro_sdl PRIVATE src ${SDL2_INCLUDE_DIRS}
    $<TARGET_PROPERTY:recompinput,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(test_gyro_sdl PRIVATE SDL_MAIN_HANDLED)
target_link_libraries(test_gyro_sdl PRIVATE Threads::Threads)
add_test(NAME gyro_sdl_bridge COMMAND test_gyro_sdl)

add_executable(test_controller_db_sdl tests/test_controller_db_sdl.cpp)
target_include_directories(test_controller_db_sdl PRIVATE src ${SDL2_INCLUDE_DIRS})
target_compile_definitions(test_controller_db_sdl PRIVATE SDL_MAIN_HANDLED)
if(WIN32)
    target_link_libraries(test_controller_db_sdl PRIVATE aero_log SDL2)
    add_custom_command(TARGET test_controller_db_sdl POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${SDL2_WIN32_DEPS}/lib/x64/SDL2.dll
            $<TARGET_FILE_DIR:test_controller_db_sdl>)
else()
    target_link_libraries(test_controller_db_sdl PRIVATE aero_log ${SDL2_LIBRARIES})
endif()
add_test(NAME controller_db_sdl COMMAND test_controller_db_sdl)

add_executable(test_frontend_settings tests/test_frontend_settings.cpp
    tests/test_multiplayer_input.cpp src/ui/aero_frontend_settings.cpp src/ui/aero_setting_controls.cpp src/aero_config.cpp
    src/aero_experience.cpp src/aero_gyro_sdl.cpp
    src/aero_cheats.cpp src/aero_audio.cpp
    src/aero_audio_buses.c
    src/ui/aero_texture_pack_ui.cpp src/aero_texture_pack.cpp src/aero_http.cpp)
target_include_directories(test_frontend_settings PRIVATE src ${SDL2_INCLUDE_DIRS}
    ${N64MR}/ultramodern/include ${N64MR}/N64Recomp/include)
target_compile_definitions(test_frontend_settings PRIVATE AERO_JAPAN_SUPPORT)
target_link_libraries(test_frontend_settings PRIVATE aero_music recompui recompinput librecomp ultramodern rt64 Threads::Threads aero_log aero_settings ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(test_frontend_settings PRIVATE winhttp)
endif()
target_link_options(test_frontend_settings PRIVATE "LINKER:--wrap=SDL_GameControllerGetSerial"
    "LINKER:--wrap=SDL_GameControllerHasSensor")
add_executable(test_frontend_navigation tests/test_frontend_navigation.cpp)
target_include_directories(test_frontend_navigation PRIVATE ${SDL2_INCLUDE_DIRS})
target_link_libraries(test_frontend_navigation PRIVATE recompui recompinput librecomp ultramodern rt64)
add_executable(test_frontend_touch_scroll tests/test_frontend_touch_scroll.cpp)
add_executable(test_frontend_screen_keyboard tests/test_frontend_screen_keyboard.cpp)
target_link_libraries(test_frontend_screen_keyboard PRIVATE Threads::Threads)
foreach(frontend_test test_frontend_touch_scroll test_frontend_screen_keyboard)
    target_include_directories(${frontend_test} PRIVATE ${SDL2_INCLUDE_DIRS}
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/RecompFrontend/recompui/src)
    target_link_libraries(${frontend_test} PRIVATE RmlUi::Core)
endforeach()
add_executable(test_modern_hud_rml tests/test_modern_hud_rml.cpp src/ui/aero_hud_canvas.cpp src/ui/aero_hud_view.cpp)
target_include_directories(test_modern_hud_rml PRIVATE src)
target_link_libraries(test_modern_hud_rml PRIVATE RmlUi::Core aero_settings)
add_executable(test_perf_overlay_rml tests/test_perf_overlay_rml.cpp src/ui/aero_hud_canvas.cpp src/ui/aero_perf_view.cpp)
target_include_directories(test_perf_overlay_rml PRIVATE src)
target_link_libraries(test_perf_overlay_rml PRIVATE RmlUi::Core aero_settings)
if(WIN32)
    target_compile_definitions(test_frontend_settings PRIVATE SDL_MAIN_HANDLED NOMINMAX)
    target_link_libraries(test_frontend_settings PRIVATE SDL2 shell32)
    target_compile_definitions(test_frontend_navigation PRIVATE SDL_MAIN_HANDLED NOMINMAX)
    target_link_libraries(test_frontend_navigation PRIVATE SDL2 shell32)
    foreach(frontend_test test_frontend_settings test_frontend_navigation test_frontend_touch_scroll test_frontend_screen_keyboard
            test_modern_hud_rml test_perf_overlay_rml)
        add_custom_command(TARGET ${frontend_test} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${SDL2_WIN32_DEPS}/lib/x64/SDL2.dll
                ${AERO_DXC_ROOT}/bin/x64/dxcompiler.dll
                "${CMAKE_CURRENT_SOURCE_DIR}/lib/RecompFrontend/recompui/lib/freetype-windows-binaries/release dll/win64/freetype.dll"
                $<TARGET_FILE_DIR:${frontend_test}>)
    endforeach()
else()
    target_link_libraries(test_frontend_settings PRIVATE ${SDL2_LIBRARIES})
    target_link_libraries(test_frontend_navigation PRIVATE ${SDL2_LIBRARIES})
endif()
add_test(NAME frontend_settings COMMAND test_frontend_settings)
add_test(NAME frontend_settings_jp COMMAND test_frontend_settings jp)
add_test(NAME frontend_settings_full_track_override COMMAND test_frontend_settings AERO_FULL_TRACK)
add_test(NAME frontend_settings_draw_distance_override COMMAND test_frontend_settings AERO_DRAW_DISTANCE_SCALE)
add_test(NAME frontend_settings_car_detail_override COMMAND test_frontend_settings AERO_FORCE_FULL_LOD)
add_test(NAME frontend_navigation_wrap COMMAND test_frontend_navigation)
add_test(NAME frontend_navigation_candidates COMMAND test_frontend_navigation multi)
add_test(NAME frontend_navigation_entry COMMAND test_frontend_navigation entry)
add_test(NAME frontend_navigation_rebuild COMMAND test_frontend_navigation stale)
add_test(NAME frontend_navigation_grid COMMAND test_frontend_navigation grid)
add_test(NAME frontend_navigation_removal COMMAND test_frontend_navigation remove)
add_test(NAME frontend_touch_scroll COMMAND test_frontend_touch_scroll)
add_test(NAME frontend_screen_keyboard COMMAND test_frontend_screen_keyboard)
add_test(NAME modern_hud_rml COMMAND test_modern_hud_rml ${CMAKE_CURRENT_SOURCE_DIR}/assets/frontend)
add_test(NAME perf_overlay_rml COMMAND test_perf_overlay_rml ${CMAKE_CURRENT_SOURCE_DIR}/assets/frontend)
endif()

set(AERO_RUNTIME_ASSETS
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/RecompFrontend/recompui/lib/RmlUi/Samples/assets/LatoLatin-Regular.ttf
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/RecompFrontend/recompui/lib/RmlUi/Samples/assets/LatoLatin-Bold.ttf)
if(NOT ANDROID)
    list(APPEND AERO_RUNTIME_ASSETS
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/aerogauge-icon.bmp
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/aerogauge-icon.png)
endif()
add_custom_command(TARGET aerogauge_modern POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/frontend $<TARGET_FILE_DIR:aerogauge_modern>/assets
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${AERO_RUNTIME_ASSETS}
        $<TARGET_FILE_DIR:aerogauge_modern>/assets)
if(WIN32)
    add_custom_command(TARGET aerogauge_modern POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/lib/RecompFrontend/recompui/lib/freetype-windows-binaries/release dll/win64/freetype.dll"
            $<TARGET_FILE_DIR:aerogauge_modern>)
endif()
