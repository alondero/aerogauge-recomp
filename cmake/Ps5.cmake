set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake/ps5")
set(AERO_PS5_DEPS "${CMAKE_SOURCE_DIR}/build-ps5/deps")

set(AERO_PS5_SDL_INCLUDE "${CMAKE_BINARY_DIR}/sdl-include" "${CMAKE_BINARY_DIR}/sdl-include/SDL2")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sdl-include")
file(CREATE_LINK "${AERO_PS5_DEPS}/SDL/include" "${CMAKE_BINARY_DIR}/sdl-include/SDL2" SYMBOLIC)
add_compile_definitions(PLUME_SDL_VULKAN_ENABLED RT64_SDL_WINDOW_VULKAN)
include_directories(SYSTEM ${AERO_PS5_SDL_INCLUDE})

add_compile_options(
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include mutex>"
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include condition_variable>")

foreach(dep ZLIB BZIP2 PNG HARFBUZZ BROTLI)
    set(FT_DISABLE_${dep} ON CACHE BOOL "" FORCE)
endforeach()
add_subdirectory("${AERO_PS5_DEPS}/freetype" "${CMAKE_BINARY_DIR}/freetype")
add_library(Freetype::Freetype ALIAS freetype)

if(NOT EXISTS "${AERO_HOST_TOOLS}/file_to_c")
    message(FATAL_ERROR "Run scripts/build_ps5.py to build the host tools first")
endif()
add_executable(file_to_c IMPORTED GLOBAL)
set_target_properties(file_to_c PROPERTIES IMPORTED_LOCATION "${AERO_HOST_TOOLS}/file_to_c")

add_library(nfd STATIC "${CMAKE_SOURCE_DIR}/ps5/file_dialog.c")
target_include_directories(nfd PUBLIC
    "${CMAKE_SOURCE_DIR}/lib/rt64/src/contrib/nativefiledialog-extended/src/include")
