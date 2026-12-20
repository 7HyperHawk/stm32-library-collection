/* SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com> */
/* SPDX-License-Identifier: LGPL-3.0-only */

#ifndef STM32_UTILITY_HPP
#define STM32_UTILITY_HPP

/**
 * @file __utility.hpp
 * @brief Aggregate header for internal utility components.
 * 
 * This header provides a convenient single include for all internal utilities:
 * - __AsyncTransfer: Non-blocking HAL transfer with callback handling.
 * - __CallbackManager: Self-registering RAII callback manager for HAL peripherals.
 * - __Constant: Compile-time constant value wrapper.
 * - __InplaceFunction: Non-allocating callable wrapper for embedded systems.
 * - __Message: Message buffer concept and size clamping utility.
 * - __Range: Compile-time numeric range definition.
 * - __UniqueTag: Unique type generation for template differentiation.
 * 
 * @note These are internal utilities. Application code should not include
 *       this header directly. Use the public peripheral headers instead.
 */

#include "__async_transfer.hpp"
#include "__callback_manager.hpp"
#include "__constant.hpp"
#include "__inplace_function.hpp"
#include "__message.hpp"
#include "__range.hpp"
#include "__unique_tag.hpp"

#endif /* STM32_UTILITY_HPP */
