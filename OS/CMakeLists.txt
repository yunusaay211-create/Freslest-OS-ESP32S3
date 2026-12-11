cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "1.5.1")
set(EXTRA_COMPONENT_DIRS "../shared_components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(freslest_os_s3)

target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE -flto)

# Optimize the included Arduino service code with the OS application.
target_compile_options(__idf_arduino PRIVATE -flto)
