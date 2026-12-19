# SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com>
# SPDX-License-Identifier: LGPL-3.0-only

# -----------------------------------------------------------------------------
# Find clang-format
# -----------------------------------------------------------------------------
find_program(CLANG_FORMAT clang-format)

if(NOT CLANG_FORMAT)
    message(STATUS "clang-format not found, the 'format' target is disabled.")
    return()
endif()

# -----------------------------------------------------------------------------
# Format source code target
# -----------------------------------------------------------------------------
add_custom_target(format
    COMMAND
        ${CLANG_FORMAT}
        -i
        -style=file
        ${STM32LibraryCollection_HEADER_FILES}
    WORKING_DIRECTORY
        ${STM32LibraryCollection_SOURCE_DIR}
    COMMENT
        "Formatting source code..."
    VERBATIM
)
