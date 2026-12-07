cmake_minimum_required(VERSION 3.22.1)
project(captain_android_classic LANGUAGES C CXX)

if(NOT ANDROID)
    message(FATAL_ERROR "Use the Android NDK toolchain; for host checks use verify_android_scaffold.py --host")
endif()

set(SDL2_SOURCE_DIR "" CACHE PATH "External SDL2 source tree, matching the Gradle Java source tree")
if(NOT EXISTS "${SDL2_SOURCE_DIR}/include/SDL_version.h" OR
   NOT EXISTS "${SDL2_SOURCE_DIR}/android-project/app/src/main/java/org/libsdl/app/SDLActivity.java")
    message(FATAL_ERROR "SDL2_SOURCE_DIR must point to a complete external SDL2 source checkout")
endif()

file(READ "${SDL2_SOURCE_DIR}/include/SDL_version.h" SDL_VERSION_HEADER)
foreach(PART MAJOR_VERSION MINOR_VERSION PATCHLEVEL)
    string(REGEX MATCH "#define[ \t]+SDL_${PART}[ \t]+([0-9]+)" MATCHED_VERSION "${SDL_VERSION_HEADER}")
    if(NOT MATCHED_VERSION)
        message(FATAL_ERROR "Cannot parse SDL2 version component ${PART}")
    endif()
    set(SDL_${PART} "${CMAKE_MATCH_1}")
endforeach()
set(SDL_CHECKED_VERSION "${SDL_MAJOR_VERSION}.${SDL_MINOR_VERSION}.${SDL_PATCHLEVEL}")
if(SDL_CHECKED_VERSION VERSION_LESS "2.30.12" OR NOT SDL_CHECKED_VERSION VERSION_LESS "3.0.0")
    message(FATAL_ERROR "SDL2 >= 2.30.12 and < 3.0.0 is required; got ${SDL_CHECKED_VERSION}")
endif()

set(SDL_SHARED ON CACHE BOOL "Build SDL2 shared library" FORCE)
set(SDL_STATIC OFF CACHE BOOL "No extra static SDL2 library" FORCE)
set(SDL_TEST OFF CACHE BOOL "Do not build SDL2 test programs" FORCE)
add_subdirectory("${SDL2_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/sdl2" EXCLUDE_FROM_ALL)

# This is a standalone client: do not configure the repository's root project.
get_filename_component(CAPTAIN_ENGINE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
add_library(classic_android SHARED
    jni/classic_android_bridge.cpp
    "${CAPTAIN_ENGINE_ROOT}/engine/src/classic_agy_touch_controls.cpp"
    "${CAPTAIN_ENGINE_ROOT}/engine/src/classic_agy_widescreen_layout.cpp"
)
target_compile_features(classic_android PRIVATE cxx_std_17)
target_include_directories(classic_android PRIVATE "${CAPTAIN_ENGINE_ROOT}/engine/include")
target_link_libraries(classic_android PRIVATE SDL2::SDL2)
target_compile_options(classic_android PRIVATE -Wall -Wextra)
# NDK r28 supplies 16 KiB-compatible defaults for this target and source-built SDL2.
