cmake_minimum_required(VERSION 3.16)
project(xevil-modern CXX C)

# Modern build for XEvil fork (modern-qt branch).
# Legacy makefiles still work; CMake adds GCC15 fixes + SDL3/Qt6.
#
#   cmake -B build -DXEVIL_SDL_AUDIO=ON -DXEVIL_GAMEPAD=ON -DXEVIL_OPL3=ON
#   cmake --build build
#   cmake -B build-qt -DXEVIL_QT=ON -DXEVIL_SDL_AUDIO=ON -DXEVIL_GAMEPAD=ON -DXEVIL_OPL3=ON
#   cmake --build build-qt
#
# X11 frontend: cmn/ + x11/ + sdl/. Qt6 frontend (native Wayland):
# cmn/ + qt/ + sdl/. Music MIDIs render through an OPL3 emulator
# (libADLMIDI) when XEVIL_OPL3 is on, else music is silent.

option(XEVIL_SDL_AUDIO "Enable SDL3 audio: SFX + OPL3 music (SoundManager)" ON)
option(XEVIL_GAMEPAD "Enable SDL3 gamepad -> virtual keys" ON)
option(XEVIL_OPL3 "Render MIDI music via OPL3 emulator (libADLMIDI)" ON)
option(XEVIL_QT "Build the Qt6 frontend (native Wayland) instead of X11" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Legacy code needs permissive + old headers on GCC 14/15.
add_compile_options(-fpermissive -Wno-deprecated -Wno-write-strings -Wno-undef)
if(XEVIL_QT)
  set(PLATFORM_DEFS QT_BACKEND=1)
else()
  set(PLATFORM_DEFS X11=1)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(X11_DEP REQUIRED x11)
  pkg_check_modules(XPM REQUIRED xpm)
endif()
add_compile_definitions(${PLATFORM_DEFS} _GNU_SOURCE)
if(XEVIL_SDL_AUDIO)
  add_compile_definitions(XEVIL_SDL_AUDIO=1)
endif()
if(XEVIL_GAMEPAD)
  add_compile_definitions(XEVIL_GAMEPAD=1)
endif()

if(XEVIL_SDL_AUDIO OR XEVIL_GAMEPAD)
  find_package(PkgConfig REQUIRED)
  if(XEVIL_SDL_AUDIO OR XEVIL_GAMEPAD)
    pkg_check_modules(SDL3_DEP REQUIRED sdl3)
  endif()
endif()

if(XEVIL_OPL3)
  if(NOT XEVIL_SDL_AUDIO)
    message(FATAL_ERROR "XEVIL_OPL3 requires XEVIL_SDL_AUDIO=ON")
  endif()
  # libADLMIDI installs libADLMIDI.pc; accept lowercase name too.
  # Fall back to find_path/find_library (the upstream .pc has joined
  # prefix+libdir paths that pkg-config may reject).
  pkg_check_modules(ADLMIDI libADLMIDI)
  if(NOT ADLMIDI_FOUND)
    pkg_check_modules(ADLMIDI adlmidi)
  endif()
  if(NOT ADLMIDI_FOUND)
    find_path(ADLMIDI_INCLUDE_DIRS adlmidi.h)
    find_library(ADLMIDI_LIBRARIES NAMES ADLMIDI libADLMIDI)
    if(ADLMIDI_INCLUDE_DIRS AND ADLMIDI_LIBRARIES)
      set(ADLMIDI_FOUND True)
    endif()
  endif()
  if(NOT ADLMIDI_FOUND)
    message(FATAL_ERROR "XEVIL_OPL3=ON but libADLMIDI not found. Install it, set PKG_CONFIG_PATH/CMAKE_PREFIX_PATH, or use -DXEVIL_OPL3=OFF (music will be silent).")
  endif()
  add_compile_definitions(XEVIL_OPL3=1)
endif()

file(GLOB CMN_SRCS cmn/*.cpp)
# Exclude server-only? Keep all; main links what it needs.

set(PLATFORM_SRCS "")
set(PLATFORM_INCLUDES "")
if(XEVIL_QT)
  # Qt frontend: same cmn game logic, Qt platform headers + widgets.
  file(GLOB QT_SRCS qt/*.cpp)
  list(FILTER QT_SRCS EXCLUDE REGEX "main_qt\\.cpp$")
  set(PLATFORM_SRCS ${QT_SRCS} qt/main_qt.cpp)
  # qt/ first so bare "xdata.h"/"ui.h"/"sound.h" resolve to Qt versions;
  # x11/ only for generated XPM art (gen_xpm/) used by cmn/bitmaps.
  set(PLATFORM_INCLUDES cmn qt sdl x11)
  find_package(Qt6 REQUIRED COMPONENTS Widgets)
else()
  # X11 frontend (legacy).
  file(GLOB X11_SRCS x11/*.cpp)
  list(FILTER X11_SRCS EXCLUDE REGEX "serverping\\.cpp$")
  set(PLATFORM_SRCS ${X11_SRCS})
  set(PLATFORM_INCLUDES cmn x11 x11/bitmaps sdl)
endif()

set(SDL_SRCS "")
if(XEVIL_SDL_AUDIO)
  list(APPEND SDL_SRCS sdl/xevil_sdl_sound.cpp)
endif()
if(XEVIL_GAMEPAD)
  list(APPEND SDL_SRCS sdl/xevil_gamepad.cpp)
endif()

add_executable(xevil
  ${CMN_SRCS}
  ${PLATFORM_SRCS}
  ${SDL_SRCS}
)

target_include_directories(xevil PRIVATE
  ${PLATFORM_INCLUDES}
)
if(NOT XEVIL_QT)
  # X11 frontend needs Xlib/Xpm headers and libraries.
  target_include_directories(xevil PRIVATE
    ${X11_DEP_INCLUDE_DIRS}
    ${XPM_INCLUDE_DIRS}
  )
  target_link_libraries(xevil PRIVATE
    ${X11_DEP_LIBRARIES}
    ${XPM_LIBRARIES}
  )
endif()
if(XEVIL_QT)
  target_link_libraries(xevil PRIVATE Qt6::Widgets)
endif()
if(XEVIL_SDL_AUDIO OR XEVIL_GAMEPAD)
  target_include_directories(xevil PRIVATE ${SDL3_DEP_INCLUDE_DIRS})
  target_link_libraries(xevil PRIVATE ${SDL3_DEP_LIBRARIES})
endif()
if(XEVIL_OPL3)
  target_include_directories(xevil PRIVATE ${ADLMIDI_INCLUDE_DIRS})
  target_link_libraries(xevil PRIVATE ${ADLMIDI_LIBRARIES})
endif()

# serverping utility (backend-neutral, same defines as the game)
add_executable(xevil-serverping
  cmn/utils.cpp cmn/streams.cpp cmn/xetp_basic.cpp cmn/id.cpp
  x11/serverping.cpp
)
target_include_directories(xevil-serverping PRIVATE cmn sdl x11)
if(XEVIL_QT)
  target_include_directories(xevil-serverping PRIVATE qt)
endif()
target_compile_definitions(xevil-serverping PRIVATE ${PLATFORM_DEFS})
if(XEVIL_QT)
  # Needs Qt headers (xdata.h types); QtCore satisfies qt_version_tag.
  target_include_directories(xevil-serverping PRIVATE ${Qt6Widgets_INCLUDE_DIRS})
  target_link_libraries(xevil-serverping PRIVATE Qt6::Core)
else()
  target_link_libraries(xevil-serverping PRIVATE X11 Xpm)
endif()

install(TARGETS xevil xevil-serverping RUNTIME DESTINATION bin)
install(DIRECTORY assets/sounds assets/music DESTINATION share/xevil/assets)
