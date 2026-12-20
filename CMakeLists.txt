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

set(STM32LibraryCollection_ETL_DIR
    ${STM32LibraryCollection_SOURCE_DIR}/External/etl
)

set(STM32LibraryCollection_HEADER_FILES
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__async_transfer.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__callback_manager.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__constant.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__inplace_function.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__message.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__range.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__unique_tag.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/__internal/__utility.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/adc.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/config.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/dac.hpp
    ${STM32LibraryCollection_INCLUDE_DIR}/etl.hpp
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
        $<BUILD_INTERFACE:${STM32LibraryCollection_ETL_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

set(STM32LibraryCollection_ETL_TARGET_OS "CMSIS_OS2" CACHE STRING
    "Operating system behind etl::mutex: CMSIS_OS2, FREERTOS, THREADX, NONE or AUTO."
)

set_property(CACHE STM32LibraryCollection_ETL_TARGET_OS PROPERTY STRINGS
    CMSIS_OS2
    FREERTOS
    THREADX
    NONE
    AUTO
)

if(NOT EXISTS ${STM32LibraryCollection_ETL_DIR}/include/etl/platform.h)
    message(FATAL_ERROR
        "ETL is missing from ${STM32LibraryCollection_ETL_DIR}.\n"
        "It is a submodule of this collection; populate it with\n"
        "    git submodule update --init --recursive\n"
        "before configuring."
    )
endif()

set(STM32LibraryCollection_ETL_DEFINES
    ETL_NO_STL
    ETL_FORCE_STD_INITIALIZER_LIST
    ETL_USE_ASSERT_FUNCTION
)

if(STM32LibraryCollection_ETL_TARGET_OS STREQUAL "AUTO")
elseif(STM32LibraryCollection_ETL_TARGET_OS STREQUAL "NONE")
    list(APPEND STM32LibraryCollection_ETL_DEFINES ETL_TARGET_OS_NONE)
elseif(STM32LibraryCollection_ETL_TARGET_OS MATCHES "^(CMSIS_OS2|FREERTOS|THREADX)$")
    list(APPEND
        STM32LibraryCollection_ETL_DEFINES
        ETL_TARGET_OS_${STM32LibraryCollection_ETL_TARGET_OS}
    )
else()
    message(FATAL_ERROR
        "STM32LibraryCollection_ETL_TARGET_OS must be CMSIS_OS2, FREERTOS, "
        "THREADX, NONE or AUTO, got '${STM32LibraryCollection_ETL_TARGET_OS}'."
    )
endif()

target_compile_definitions(STM32LibraryCollection
    INTERFACE ${STM32LibraryCollection_ETL_DEFINES}
)

set_property(TARGET STM32LibraryCollection APPEND PROPERTY
    INTERFACE_SYSTEM_INCLUDE_DIRECTORIES
        $<BUILD_INTERFACE:${STM32LibraryCollection_ETL_DIR}/include>
)

string(JOIN " " STM32LibraryCollection_ETL_DEFINES_TEXT
    ${STM32LibraryCollection_ETL_DEFINES}
)

message(STATUS "STM32LibraryCollection ETL defines: ${STM32LibraryCollection_ETL_DEFINES_TEXT}")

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
    DIRECTORY
        ${STM32LibraryCollection_ETL_DIR}/include/etl
    DESTINATION
        ${CMAKE_INSTALL_INCLUDEDIR}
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
