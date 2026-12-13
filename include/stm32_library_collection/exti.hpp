/* SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com> */
/* SPDX-License-Identifier: LGPL-3.0-only */

#ifndef STM32_EXTI_HPP
#define STM32_EXTI_HPP

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "__internal/__utility.hpp"

#include "main.h"

#if !defined(HAL_GPIO_MODULE_ENABLED) /* module check */
#error "HAL GPIO module is not enabled!"
#endif /* module check */

namespace STM32 {

namespace __Internal {

/**
 * @class __InterruptLock, RAII guard that disables interrupts within a scope.
 *
 * Restores the previous interrupt state on destruction, so it is safe to nest
 * and to use while interrupts are already disabled. Interrupts that occur
 * within the scope stay pending and are served afterwards.
 *
 * @note This is an internal class. Do not use directly in application code.
 */
class __InterruptLock {
public:
    __InterruptLock() noexcept
      : m_primask{__get_PRIMASK()}
    {
        __disable_irq();
    }

    ~__InterruptLock()
    {
        __set_PRIMASK(m_primask);
    }

    __InterruptLock(const __InterruptLock&) = delete;
    __InterruptLock& operator=(const __InterruptLock&) = delete;
    __InterruptLock(__InterruptLock&&) = delete;
    __InterruptLock& operator=(__InterruptLock&&) = delete;

private:
    std::uint32_t m_primask;
};

/**
 * @brief Callback of the active Exti object of each GPIO EXTI line (0-15),
 *        nullptr if the line is unused.
 *
 * @note This is an internal variable. Do not use directly in application code.
 */
inline constinit std::array<CallbackT*, 16> __exti_callbacks{};

} /* namespace __Internal */

/**
 * @brief IsExtiPin, A concept to check if a value is a single GPIO pin.
 *
 * @tparam PinV     GPIO pin number to be checked.
 *
 * @example Usage:
 * @code {.cpp}
 * #include <stm32_library_collection/exti.hpp>
 *
 * static_assert(STM32::IsExtiPin<GPIO_PIN_13>);
 * static_assert(!STM32::IsExtiPin<GPIO_PIN_All>);
 * @endcode
 */
template <std::uint16_t PinV>
concept IsExtiPin = std::has_single_bit(PinV);

/**
 * @brief Invoke the callback of the Exti object that owns the given pin.
 *
 * Must be called from HAL_GPIO_EXTI_Callback(). Does nothing if there is no
 * Exti object for the pin.
 *
 * @param pin       GPIO pin number, as provided by HAL.
 */
inline void ExtiDispatch(std::uint16_t pin) noexcept
{
    if (!std::has_single_bit(pin)){
        return;
    }
    const auto line = static_cast<std::size_t>(std::countr_zero(pin));
    if (auto* callback = __Internal::__exti_callbacks[line]){
        (*callback)();
    }
}

/**
 * @class Exti, A class to capture external interrupts of a GPIO pin.
 *
 * Invokes the user callback each time the configured edge occurs on the pin.
 * The trigger edge, pull resistor, and NVIC settings are not changed by this
 * class, configure them using STM32CubeMX.
 *
 * @tparam PinV     GPIO pin number (GPIO_PIN_0 ... GPIO_PIN_15).
 *
 * @note Exti class is non-copyable and non-movable.
 * @note EXTI lines are shared between ports: PA0 and PB0 both use line 0, so
 *       only one of them can be an interrupt source. Create at most one Exti
 *       object per pin number.
 * @note HAL calls a single function for all EXTI lines. Define it once in your
 *       project and forward it to ExtiDispatch(), otherwise the callbacks are
 *       never invoked. Some series (e.g., STM32G0, STM32U5) have
 *       HAL_GPIO_EXTI_Rising_Callback() and HAL_GPIO_EXTI_Falling_Callback()
 *       instead, forward the ones you need.
 *
 * @warning The callback runs in interrupt context. Keep it short, do not block,
 *          and use only the FromISR variants of the FreeRTOS functions.
 * @warning Call SetCallback() and ClearCallback(), and destroy Exti objects only
 *          from thread context (main loop or a task), never from an interrupt or
 *          a callback. Otherwise, a callback that is still running or preempted
 *          by a higher-priority interrupt may be destroyed while in use.
 *
 * @example Usage:
 * @code {.cpp}
 * #include <stm32_library_collection/exti.hpp>
 *
 * // Define once in a single source file.
 * extern "C" void HAL_GPIO_EXTI_Callback(std::uint16_t pin)
 * {
 *     STM32::ExtiDispatch(pin);
 * }
 *
 * volatile bool is_pressed = false;
 *
 * STM32::Exti<GPIO_PIN_13> button{[](){
 *     is_pressed = true;
 * }};
 *
 * // Replace the callback
 * button.SetCallback([](){
 *     // ...
 * });
 *
 * // Ignore the interrupts
 * button.ClearCallback();
 * @endcode
 */
template <std::uint16_t PinV>
requires IsExtiPin<PinV>
class Exti {
public:

    /**
     * @brief Construct Exti class.
     *
     * @param callback      Callback function to be called on each interrupt.
     */
    explicit Exti(CallbackT&& callback = nullptr) noexcept
      : m_callback{std::move(callback)}
    {
        const __Internal::__InterruptLock lock{};
        __Internal::__exti_callbacks[s_line] = &m_callback;
    }

    /**
     * @defgroup Deleted copy and move members.
     * @{
     */
    Exti(const Exti&) = delete;
    Exti& operator=(const Exti&) = delete;
    Exti(Exti&&) = delete;
    Exti& operator=(Exti&&) = delete;
    /** @} */

    /**
     * @brief Destroy Exti class, the callback is no longer invoked.
     */
    ~Exti()
    {
        const __Internal::__InterruptLock lock{};
        if (__Internal::__exti_callbacks[s_line] == &m_callback){
            __Internal::__exti_callbacks[s_line] = nullptr;
        }
    }

    /**
     * @returns GPIO pin number.
     */
    [[nodiscard]]
    static constexpr std::uint16_t GetPin() noexcept
    {
        return PinV;
    }

    /**
     * @brief Set the callback, replacing the previous one.
     *
     * @param callback      Callback function to be called on each interrupt.
     */
    void SetCallback(CallbackT&& callback) noexcept
    {
        const __Internal::__InterruptLock lock{};
        m_callback = std::move(callback);
    }

    /**
     * @brief Clear the callback, subsequent interrupts are ignored.
     */
    void ClearCallback() noexcept
    {
        SetCallback(nullptr);
    }

private:
    static constexpr auto s_line = static_cast<std::size_t>(std::countr_zero(PinV));

    CallbackT m_callback;
};

} /* namespace STM32 */

#endif /* STM32_EXTI_HPP */
