/* SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com> */
/* SPDX-License-Identifier: LGPL-3.0-only */

#ifndef STM32_ETL_HPP
#define STM32_ETL_HPP

/**
 * @file etl.hpp
 * @brief Bridge between this collection and the Embedded Template Library.
 *
 * ETL keeps its own namespace and needs no configuration here; the CMake
 * target already carries it. This header checks that and owns what happens when
 * an ETL operation is violated.
 */

#include "etl/error_handler.h"
#include "etl/exception.h"
#include "etl/platform.h"
#include "etl/version.h"

/**
 * @defgroup EtlConfigurationChecks, ETL build configuration guards.
 *
 * The CMake target sets these; a translation unit that differs fails here.
 *
 * @{
 */
#if !defined(ETL_NO_STL)
#error "ETL_NO_STL must be defined."
#endif /* config check */

#if !defined(ETL_FORCE_STD_INITIALIZER_LIST)
#error "ETL_FORCE_STD_INITIALIZER_LIST must be defined."
#endif /* config check */

#if !defined(ETL_USE_ASSERT_FUNCTION)
#error "ETL_USE_ASSERT_FUNCTION must be defined."
#endif /* config check */

#if ETL_USING_EXCEPTIONS
#error "ETL must not throw; this image is built with -fno-exceptions."
#endif /* config check */
/** @} */

namespace STM32 {

/**
 * @namespace Etl, Routes ETL violations to application code.
 */
namespace Etl {

/**
 * @typedef AssertHandlerT, Signature of an ETL violation handler: a plain
 *        function, not a lambda that captures.
 */
using AssertHandlerT = void (*)(const etl::exception&);

namespace __Internal {

/**
 * @brief __EtlFailSafe, The built-in destination of an ETL violation.
 *
 * Spins forever, so the operation stops here. This header starts no watchdog:
 * recovery belongs to the board policy, which needs either a watchdog of its
 * own or a peer that notices this card went quiet.
 *
 * @param[in] exception The violation.
 *
 * @note An internal function. Do not use it in application code.
 */
[[noreturn]] inline void __EtlFailSafe(
    [[maybe_unused]] const etl::exception& exception
) noexcept
{
    for (;;) {
    }
}

} /* namespace __Internal */

/**
 * @brief Init, Route ETL violations to the built-in fail-safe.
 *
 * Call once at start-up, before the first task runs. Until then a violation
 * reaches ETL's default handler, which is `assert(false)`: with NDEBUG the
 * check is compiled out and the operation carries on with a violated
 * invariant, and without it the C library asserts into `_exit`. Neither is a
 * policy anyone chose, so this call is not optional.
 */
inline void Init() noexcept
{
    etl::set_assert_function(&__Internal::__EtlFailSafe);
}

/**
 * @brief SetAssertHandler, Route ETL violations to application policy.
 *
 * @param[in] handler The handler, or null for the fail-safe above.
 *
 * A start-up call, and the last one wins: `Init()` and this both just replace
 * the pointer an interrupt reads.
 */
inline void SetAssertHandler(AssertHandlerT handler) noexcept
{
    etl::set_assert_function(
        (handler != nullptr) ? handler : &__Internal::__EtlFailSafe
    );
}

} /* namespace Etl */

} /* namespace STM32 */

#endif /* STM32_ETL_HPP */
