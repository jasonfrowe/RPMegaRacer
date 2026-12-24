cmake_minimum_required(VERSION 3.28)

include(${CMAKE_CURRENT_LIST_DIR}/tools/rp6502.cmake)

project(RPMegaRacer C CXX ASM)

add_executable(RPMegaRacer)
rp6502_align(RPMegaRacer "XRAM_(?!KEYBOARD|GAMEPAD|PCM|MINIMAP).*")

rp6502_asset(RPMegaRacer help src/help.txt)

# The pictures, from tools/gen_sprites.py, and the tracks, from tools/make_tracks.py. They're committed: a build
# needs only the standard library.
rp6502_asset(RPMegaRacer XRAM(XRAM_CAR_IMG) images/cars.bin)
rp6502_asset(RPMegaRacer XRAM(XRAM_SPRITES) images/sprites.bin)
rp6502_asset(RPMegaRacer title.bin images/title.bin)
foreach(n RANGE 1 6)
    rp6502_asset(RPMegaRacer track${n}.bin tracks/built/track${n}.bin)
endforeach()

# Music for the OPL2, from tools/gen_music.py.
foreach(song Title Garage Race1 Race2 Race3 Race4 Race5 Race6 Podium Over)
    rp6502_asset(RPMegaRacer ${song}.vgm music/${song}.vgm)
endforeach()

# Sound effects, from tools/gen_sfx.py: streams for the PSG, and samples in the order of src/gen/sfx_ids.h.
rp6502_asset(RPMegaRacer XRAM(XRAM_SFX_DATA) music/sfx.bin)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(pcm)
foreach(name crash chopper cheer)
    list(APPEND pcm ${CMAKE_CURRENT_SOURCE_DIR}/music/pcm/${name}.wav)
endforeach()
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/pcm.bin
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/mkpcm.py ${CMAKE_CURRENT_BINARY_DIR}/pcm.bin ${pcm}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/mkpcm.py ${pcm}
    VERBATIM
)
rp6502_asset(RPMegaRacer pcm.bin ${CMAKE_CURRENT_BINARY_DIR}/pcm.bin)

rp6502_executable(RPMegaRacer DATA default RESET default)
# db: without one, the web player keeps no high scores.
rp6502_web(RPMegaRacer CONFIG [[
    title: 'RP Mega Racer',
    db: 'RPMegaRacer',
]])

target_include_directories(RPMegaRacer PRIVATE src)
target_compile_options(RPMegaRacer PRIVATE -Oz -fno-unroll-loops -Wall -Wextra)
target_link_options(RPMegaRacer PRIVATE -Oz -Wl,-mllvm,-inline-threshold=0)

target_sources(RPMegaRacer PRIVATE
    src/main.c
    src/gfx.c
    src/hud.c
    src/input.c
    src/track.c
    src/trig.c
    src/car.c
    src/race.c
    src/ai.c
    src/opl.c
    src/music.c
    src/vgm.c
    src/sfx.c
    src/engine.c
    src/items.c
    src/career.c
    src/screens.c
    src/log.c
)

# What runs for every car, every frame, is worth its size.
set_source_files_properties(src/car.c PROPERTIES COMPILE_OPTIONS "-Os")

# Gamepad mapper: writes JOYSTICK.DAT for the game to read.
add_executable(gamepad_mapper)
rp6502_executable(gamepad_mapper DATA default RESET default)
target_include_directories(gamepad_mapper PRIVATE src)
target_sources(gamepad_mapper PRIVATE src/gamepad_mapper.c)
