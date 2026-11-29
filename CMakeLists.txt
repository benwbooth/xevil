cmake_minimum_required(VERSION 3.16)
project(xevil-modern CXX C)

# Modern build for XEvil fork (modern-qt branch).
# Legacy makefiles still work; CMake adds GCC15 fixes + optional SDL2.
#
#   cmake -B build -DXEVIL_SDL_AUDIO=ON -DXEVIL_GAMEPAD=ON -DXEVIL_OPL3=ON
#   cmake --build build
#
# Qt6 frontend lives in qt/ (scaffold, phase 3). This CMake builds the
# X11 + SDL hybrid: cmn/ + x11/ + sdl/. Music MIDIs render through an
# OPL3 emulator (libADLMIDI) when XEVIL_OPL3 is on, else SDL_mixer.

option(XEVIL_SDL_AUDIO "Enable SDL2_mixer SFX + music backend (SoundManager)" ON)
option(XEVIL_GAMEPAD "Enable SDL2 gamepad -> virtual keys" ON)
option(XEVIL_OPL3 "Render MIDI music via OPL3 emulator (libADLMIDI)" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Legacy code needs permissive + old headers on GCC 14/15.
add_compile_options(-fpermissive -Wno-deprecated -Wno-write-strings)
add_compile_definitions(X11=1 _GNU_SOURCE)
if(XEVIL_SDL_AUDIO)
  add_compile_definitions(XEVIL_SDL_AUDIO=1)
endif()
if(XEVIL_GAMEPAD)
  add_compile_definitions(XEVIL_GAMEPAD=1)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(X11_DEP REQUIRED x11)
pkg_check_modules(XPM REQUIRED xpm)

if(XEVIL_SDL_AUDIO OR XEVIL_GAMEPAD)
  pkg_check_modules(SDL2_DEP REQUIRED sdl2)
  pkg_check_modules(SDL_MIXER REQUIRED SDL2_mixer)
endif()

if(XEVIL_OPL3)
  if(NOT XEVIL_SDL_AUDIO)
    message(FATAL_ERROR "XEVIL_OPL3 requires XEVIL_SDL_AUDIO=ON")
  endif()
  # libADLMIDI installs libADLMIDI.pc; accept lowercase name too.
  pkg_check_modules(ADLMIDI libADLMIDI)
  if(NOT ADLMIDI_FOUND)
    pkg_check_modules(ADLMIDI adlmidi)
  endif()
  if(NOT ADLMIDI_FOUND)
    message(FATAL_ERROR "XEVIL_OPL3=ON but libADLMIDI not found. Install it, set PKG_CONFIG_PATH/CMAKE_PREFIX_PATH, or use -DXEVIL_OPL3=OFF for SDL_mixer MIDI.")
  endif()
  add_compile_definitions(XEVIL_OPL3=1)
endif()

file(GLOB CMN_SRCS cmn/*.cpp)
# Exclude server-only? Keep all; main links what it needs.
file(GLOB X11_SRCS x11/*.cpp)
list(FILTER X11_SRCS EXCLUDE REGEX "serverping\\.cpp$")

set(SDL_SRCS "")
if(XEVIL_SDL_AUDIO)
  list(APPEND SDL_SRCS sdl/xevil_sdl_sound.cpp)
endif()
if(XEVIL_GAMEPAD)
  list(APPEND SDL_SRCS sdl/xevil_gamepad.cpp)
endif()

add_executable(xevil
  ${CMN_SRCS}
  ${X11_SRCS}
  ${SDL_SRCS}
)

target_include_directories(xevil PRIVATE
  cmn x11 x11/bitmaps sdl
  ${X11_DEP_INCLUDE_DIRS}
  ${XPM_INCLUDE_DIRS}
)
target_link_libraries(xevil PRIVATE
  ${X11_DEP_LIBRARIES}
  ${XPM_LIBRARIES}
)
if(XEVIL_SDL_AUDIO OR XEVIL_GAMEPAD)
  target_include_directories(xevil PRIVATE ${SDL2_DEP_INCLUDE_DIRS} ${SDL_MIXER_INCLUDE_DIRS})
  target_link_libraries(xevil PRIVATE ${SDL2_DEP_LIBRARIES} ${SDL_MIXER_LIBRARIES})
endif()
if(XEVIL_OPL3)
  target_include_directories(xevil PRIVATE ${ADLMIDI_INCLUDE_DIRS})
  target_link_libraries(xevil PRIVATE ${ADLMIDI_LIBRARIES})
endif()

# serverping utility (no UI, no SDL needed)
add_executable(xevil-serverping
  cmn/utils.cpp cmn/streams.cpp cmn/xetp_basic.cpp cmn/id.cpp
  x11/serverping.cpp
)
target_include_directories(xevil-serverping PRIVATE cmn x11)
target_compile_definitions(xevil-serverping PRIVATE X11=1)
target_link_libraries(xevil-serverping PRIVATE X11 Xpm)

install(TARGETS xevil xevil-serverping RUNTIME DESTINATION bin)
install(DIRECTORY assets/sounds assets/music DESTINATION share/xevil/assets)
