# SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com>
# SPDX-License-Identifier: LGPL-3.0-only

cmake_minimum_required(VERSION 3.20)

project(STM32LibraryCollection
    VERSION 1.0.0
    DESCRIPTION "Useful, header-only C++ library collection for STM32 microcontrollers."
    LANGUAGES CXX
)

message(STATUS "STM32LibraryCollection Build type: " ${CMAKE_BUILD_TYPE})

set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

set(STM32LibraryCollection_INCLUDE_DIR
    ${STM32LibraryCollection_SOURCE_DIR}/include/stm32_library_collection
)

set(STM32LibraryCollection_HEADER_FILES
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__callback_manager.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__constant.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__inplace_function.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__message.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__range.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__unique_tag.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__utility.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/adc.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/bno055.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/config.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/crc16.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/dac.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/exti.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/gpio.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/hcsr04.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/i2c.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/l298n.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/pwm.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/servo.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/spi.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/timer.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/uart.hpp
)

add_library(STM32LibraryCollection INTERFACE)

add_library(STM32::LibraryCollection ALIAS STM32LibraryCollection)

include(GNUInstallDirs)

target_include_directories(STM32LibraryCollection
    INTERFACE
        $<BUILD_INTERFACE:${STM32LibraryCollection_INCLUDE_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

set_target_properties(STM32LibraryCollection PROPERTIES
    CXX_STANDARD 23
    CXX_EXTENSIONS OFF
    CXX_STANDARD_REQUIRED ON
    VERSION ${STM32LibraryCollection_VERSION}
    SOVERSION ${STM32LibraryCollection_VERSION_MAJOR}
)

target_sources(STM32LibraryCollection
    INTERFACE
        FILE_SET headers
        TYPE HEADERS
        BASE_DIRS ./include
        FILES ${STM32LibraryCollection_HEADER_FILES}
)

install(
    TARGETS
        STM32LibraryCollection
    EXPORT
        STM32LibraryCollectionTargets
    FILE_SET
        headers
    LIBRARY DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/STM32LibraryCollection
    COMPONENT
        Library
)

install(
    EXPORT
        STM32LibraryCollectionTargets
    NAMESPACE
        STM32::
    DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/STM32LibraryCollection
)
