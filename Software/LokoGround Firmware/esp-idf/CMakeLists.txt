# Top-level ESP-IDF project file for the Loko ground station (C port of main.py).
cmake_minimum_required(VERSION 3.16)
# Firmware version lives in version.txt (ESP-IDF reads it as PROJECT_VER).
# Re-run CMake when it changes so a bump is picked up by the next build.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_LIST_DIR}/version.txt")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(loko_ground)
