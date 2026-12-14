cmake_minimum_required(VERSION 3.16)
project(FeatherGUI_PSP LANGUAGES C)

if(NOT PSP)
    message(FATAL_ERROR "Configure through psp-cmake.")
endif()

add_executable(FeatherGUI main.c ../src/core.c ../src/input.c ../src/draw.c)
target_include_directories(FeatherGUI PRIVATE ../include)
target_compile_options(FeatherGUI PRIVATE -std=gnu11 -O2 -Wall -Wextra -Werror -G0)
target_link_libraries(FeatherGUI PRIVATE pspctrl pspdisplay pspge)
create_pbp_file(TARGET FeatherGUI TITLE "FeatherGUI Widget Factory" VERSION 01.10 BUILD_PRX)
