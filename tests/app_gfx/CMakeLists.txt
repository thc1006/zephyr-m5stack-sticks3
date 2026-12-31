# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20.0)
list(APPEND DTS_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(gfx_test)

set(APP_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../app/src)
target_sources(app PRIVATE src/main.c ${APP_SRC}/gfx.c ${APP_SRC}/font.c)
target_include_directories(app PRIVATE ${APP_SRC})
# A descriptor field that is left unset must not be zero by chance.
target_compile_options(app PRIVATE -ftrivial-auto-var-init=pattern)
