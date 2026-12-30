# Name:         CMakeLists.txt
# Description:  The demo's disc, with Janus (https://github.com/cheviman/saturn-fullset):
#                 cmake -S . -B build -G Ninja --toolchain <Janus>/share/janus/cmake/sh2eb-elf.cmake -DCMAKE_BUILD_TYPE=Release
#               The target chase_kit is the disc without RUNNERS.BIN, which goes in the disc maker's package. data/RUNNERS.BIN has Sonic and Tails and
#               isn't in the repository: the maker writes it from Sonic Mania's models ("Demo TT16bits" --runners <folder> data/RUNNERS.BIN).
# Version:      0.2.0
# Created:      29-12-2026
# Modified:     30-12-2026 (0.2.0: the kit)
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(demo_tt16bits LANGUAGES C CXX ASM)

find_package(Janus 0.1 REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(ART "${CMAKE_BINARY_DIR}/art")
add_custom_command(OUTPUT "${ART}/art.c" "${ART}/art.h"
	COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_art.py" "${ART}"
	DEPENDS tools/make_art.py tools/font.txt)

saturn_add_disc(chase
	SOURCES src/main.c src/scene.c src/chase.c src/track.c "${ART}/art.c" "${ART}/art.h"
	FILES "${CMAKE_SOURCE_DIR}/data/RUNNERS.BIN"
	PLAYER_FILES RUNNERS.BIN
	LIBRARIES mic3d
	IP_TITLE "CHASE DEMO"
)
target_include_directories(chase PRIVATE src "${ART}")
target_compile_options(chase PRIVATE -O2 -std=gnu11 -fwrapv -Wall -Wextra)
