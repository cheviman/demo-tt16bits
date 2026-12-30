# Name:         CMakeLists.txt
# Description:  Demo TT16bits, the demo's disc made on the player's computer, with the computer's own compiler:
#                 cmake -S maker -B build-maker -DSATDISC=<Janus>/share/janus/disc -DSDL3_DIR=<SDL 3>/cmake
#                 cmake --build build-maker --config Release
#               A command line; with SDL 3 also a window. The image's builder is Janus's own (MIT), of the Janus that builds the disc.
# Version:      0.1.0
# Created:      30-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(demo_tt16bits_maker LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 14)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
# One program for a player who has installed nothing: the C runtime inside.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(SATDISC "" CACHE PATH "Janus's share/janus/disc")
if(NOT EXISTS "${SATDISC}/satdisc_iso.c")
	message(FATAL_ERROR "SATDISC: \"${SATDISC}\" is not a Janus's share/janus/disc")
endif()

add_executable(maker main.c make_disc.c zip.c inflate.c models.cpp "${SATDISC}/satdisc_iso.c")
set_target_properties(maker PROPERTIES OUTPUT_NAME "Demo TT16bits")
target_include_directories(maker PRIVATE . "${SATDISC}")
find_package(Threads REQUIRED)
target_link_libraries(maker PRIVATE Threads::Threads)
if(MSVC)
	target_compile_definitions(maker PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
	target_compile_options(maker PRIVATE /utf-8 /W3 $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
else()
	target_compile_options(maker PRIVATE -Wall -fwrapv -fno-strict-aliasing)
	target_link_libraries(maker PRIVATE m)
endif()

find_package(SDL3 CONFIG QUIET)
if(SDL3_FOUND)
	target_sources(maker PRIVATE window.c folder_dialog.c letters.c)
	target_compile_definitions(maker PRIVATE DEMO_MAKER_WINDOW
		[[FOLDER_TITLE="The folder for the disc (your drive emulator's SD card, or any)"]])
	target_link_libraries(maker PRIVATE SDL3::SDL3)
	if(WIN32)
		target_link_libraries(maker PRIVATE ole32 shell32 uuid)
		add_custom_command(TARGET maker POST_BUILD
			COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:SDL3::SDL3>" "$<TARGET_FILE_DIR:maker>")
	endif()
	add_custom_command(TARGET maker POST_BUILD
		COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_LIST_DIR}/font.bmp" "$<TARGET_FILE_DIR:maker>")
else()
	message(STATUS "No SDL 3 (SDL3_DIR): the tool is its command line alone")
endif()
