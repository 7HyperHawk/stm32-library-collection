/* SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com> */
/* SPDX-License-Identifier: LGPL-3.0-only */

#ifndef STM32_ASYNC_TRANSFER_HPP
#define STM32_ASYNC_TRANSFER_HPP

#include <algorithm>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <type_traits>
#include <utility>

#include "../config.hpp"
#include "__inplace_function.hpp"
#include "__message.hpp"
#include "__unique_tag.hpp"

namespace STM32 {

namespace __Internal {

/**
 * @concept __IsTransferOperation
 * @brief Requires the two HAL entry points one transfer needs.
 *
 * @tparam T          The operation type to check.
 * @tparam HandleT    HAL handle type.
 * @tparam ValueT     Buffer element type.
 * @tparam ArgsT      Arguments the entry points take besides the buffers, for
 *                    example the I2C addresses. Empty when none are needed.
 *
 * Both entry points take the handle, a transmit buffer, a receive buffer, a
 * length and the trailing arguments, and return true when the transfer is
 * running. A half duplex operation ignores the pointer it does not use.
 *
 * @note The return type must be exactly bool. HAL reports success as HAL_OK,
 *       which is zero, so returning the status directly inverts it.
 *
 * @note The trailing arguments are used while starting only; the completion
 *       callback needs none of them, so nothing here keeps them alive.
 *
 * @note An internal concept. Do not use it in application code.
 */
template <typename T, typename HandleT, typename ValueT, typename... ArgsT>
concept __IsTransferOperation = requires (
    HandleT& handle,
    ValueT* tx_data,
    ValueT* rx_data,
    std::uint16_t size,
    ArgsT... args
) {
    { T::Interrupt(handle, tx_data, rx_data, size, args...) };
    { T::Dma(handle, tx_data, rx_data, size, args...) };
    requires std::same_as<
        decltype(
            T::Interrupt(handle, tx_data, rx_data, size, args...)
        ),
        bool
    >;
    requires std::same_as<
        decltype(T::Dma(handle, tx_data, rx_data, size, args...)), bool
    >;
};

/**
 * @class __AsyncTransfer, One non-blocking HAL transfer, written once.
 *
 * A peripheral composes one of these per asynchronous operation.
 *
 * @tparam HandleT        HAL handle type, for example SPI_HandleTypeDef.
 * @tparam ValueT         Buffer element type, for example std::uint8_t.
 * @tparam OperationT     Model of __IsTransferOperation.
 * @tparam UniqueTagT     STM32_UNIQUE_TAG, one distinct type per peripheral
 *                        instance so that two instances get two slots.
 * @tparam RegisterT      HAL registration function.
 * @tparam UnregisterT    HAL unregistration function.
 * @tparam CallbackIdV    HAL callback id for this completion.
 * @tparam OperationArgsT Arguments Start forwards to the entry points, for
 *                        example the I2C addresses. Empty when the buffers and
 *                        the length are all the operation takes.
 *
 * @note Start() returns false when a transfer is already running, when another
 *       object holds the completion slot, or when HAL refuses to start.
 * @note The completion callback runs in interrupt context. It cannot start the
 *       next transfer on the same slot; sequence transfers from task context.
 * @note Interrupts are never disabled here: the completion interrupt stays live
 *       throughout, and a peripheral may be destroyed while its transfer runs.
 *
 * @note This is an internal class. Do not use it in application code.
 *
 * @example Usage:
 * @code {.cpp}
 * struct TransmitOpT {
 *     static bool Interrupt(
 *         SPI_HandleTypeDef& handle,
 *         std::uint8_t* tx_data,
 *         std::uint8_t* rx_data,
 *         std::uint16_t size
 *     ) noexcept
 *     {
 *         return HAL_OK == HAL_SPI_Transmit_IT(&handle, tx_data, size);
 *     }
 *
 *     static bool Dma(
 *         SPI_HandleTypeDef& handle,
 *         std::uint8_t* tx_data,
 *         std::uint8_t* rx_data,
 *         std::uint16_t size
 *     ) noexcept
 *     {
 *         return HAL_OK == HAL_SPI_Transmit_DMA(&handle, tx_data, size);
 *     }
 * };
 *
 * using TransmitT = __Internal::__AsyncTransfer<
 *     SPI_HandleTypeDef, std::uint8_t, TransmitOpT, STM32_UNIQUE_TAG,
 *     HAL_SPI_RegisterCallback, HAL_SPI_UnRegisterCallback,
 *     HAL_SPI_TX_COMPLETE_CB_ID>;
 *
 * TransmitT m_transmit{handle};
 *
 * bool started = m_transmit.Start<WorkingMode::Interrupt>(buffer, handler);
 *
 * // An operation whose HAL call takes more than the buffer declares those
 * // arguments as the trailing template parameters.
 * struct MasterTransmitOpT {
 *     static bool Interrupt(
 *         I2C_HandleTypeDef& handle,
 *         std::uint8_t* tx_data,
 *         std::uint8_t* rx_data,
 *         std::uint16_t size,
 *         std::uint16_t device_address
 *     ) noexcept
 *     {
 *         return HAL_OK == HAL_I2C_Master_Transmit_IT(
 *             &handle, device_address, tx_data, size
 *         );
 *     }
 *
 *     static bool Dma(
 *         I2C_HandleTypeDef& handle,
 *         std::uint8_t* tx_data,
 *         std::uint8_t* rx_data,
 *         std::uint16_t size,
 *         std::uint16_t device_address
 *     ) noexcept
 *     {
 *         return HAL_OK == HAL_I2C_Master_Transmit_DMA(
 *             &handle, device_address, tx_data, size
 *         );
 *     }
 * };
 *
 * using MasterTransmitT = __Internal::__AsyncTransfer<
 *     I2C_HandleTypeDef, std::uint8_t, MasterTransmitOpT, STM32_UNIQUE_TAG,
 *     HAL_I2C_RegisterCallback, HAL_I2C_UnRegisterCallback,
 *     HAL_I2C_MASTER_TX_COMPLETE_CB_ID, std::uint16_t>;
 *
 * m_master_transmit.Start<WorkingMode::DMA>(buffer, handler, dev_addr);
 * @endcode
 */
template <
    typename HandleT,
    typename ValueT,
    typename OperationT,
    __Internal::__IsUniqueTag UniqueTagT,
    auto RegisterT,
    auto UnregisterT,
    auto CallbackIdV,
    typename... OperationArgsT
>
requires __IsTransferOperation<
    OperationT, HandleT, ValueT, OperationArgsT...
>
class __AsyncTransfer {
public:

    /**
     * @brief Construct and register with HAL.
     *
     * @param[in,out] handle  Handle already initialised by CubeMX or HAL.
     *
     * @note An object that finds the slot taken registers nothing.
     * @note Peripheral objects are built before the kernel starts, so claiming
     *       the slot needs no synchronisation.
     */
    explicit __AsyncTransfer(HandleT& handle) noexcept
      : m_handle{handle}
    {
        if (s_owner == nullptr) {
            s_owner = &handle;

            if (0 == RegisterT(&m_handle, CallbackIdV, &Invoke)) {
                m_claimed = true;
            } else {
                s_owner = nullptr;
            }
        }
    }

    /**
     * @brief Destroy and unregister, but only if this object owns the slot.
     */
    ~__AsyncTransfer()
    {
        if (m_claimed) {
            UnregisterT(&m_handle, CallbackIdV);
            s_owner = nullptr;
            s_busy.store(false);
            s_callback = nullptr;
        }
    }

    /**
     * @defgroup Deleted copy and move members.
     * @{
     */
    __AsyncTransfer(const __AsyncTransfer&) = delete;
    __AsyncTransfer& operator=(const __AsyncTransfer&) = delete;
    __AsyncTransfer(__AsyncTransfer&&) = delete;
    __AsyncTransfer& operator=(__AsyncTransfer&&) = delete;
    /** @} */

    /**
     * @brief Start a half duplex transfer.
     *
     * @tparam ModeT        WorkingMode::Interrupt or WorkingMode::DMA.
     * @tparam RangeT       Contiguous sized range, deduced.
     * @tparam CallbackT_   Callable to invoke from the completion interrupt.
     *
     * @param[in] message             Buffer the hardware reads or writes.
     * @param[in] complete_callback   Completion handler.
     *
     * @returns True when the transfer is running.
     *
     * @note A temporary buffer is a compile error: the peripheral keeps using
     *       it after this returns.
     * @note A size above 65535 items is clamped, as HAL takes a
     *       std::uint16_t.
     * @note Arguments beyond the buffer and the callback, for example an I2C
     *       address, are used while starting and never stored. An operation
     *       that needs none takes none.
     */
    template <IsWorkingMode ModeT, typename RangeT, typename CallbackT_>
    bool Start(
        RangeT&& message,
        CallbackT_&& complete_callback,
        OperationArgsT... args
    ) noexcept
    {
        static_assert(
            std::is_lvalue_reference_v<RangeT&&>,
            "A non-blocking transfer keeps using its buffer after Start() "
            "returns, so the buffer cannot be a temporary."
        );

        ValueT* data = __Writable(std::forward<RangeT>(message));
        const std::size_t items = std::ranges::size(message);
        const auto size = __Internal::__ClampMessageLength<std::uint16_t>(items);

        return Begin<ModeT>(
            data,
            nullptr,
            size,
            std::forward<CallbackT_>(complete_callback),
            args...
        );
    }

    /**
     * @brief Start a full duplex transfer.
     *
     * @tparam ModeT        WorkingMode::Interrupt or WorkingMode::DMA.
     * @tparam TxRangeT     Contiguous sized range to send.
     * @tparam RxRangeT     Contiguous sized range to receive into.
     * @tparam CallbackT_   Callable to invoke from the completion interrupt.
     *
     * @param[in] tx_message            Source buffer.
     * @param[in] rx_message            Destination buffer.
     * @param[in] complete_callback     Completion handler.
     *
     * @returns True when the transfer is running.
     *
     * @note The shorter of the two sizes is used, matching HAL.
     * @note Arguments beyond the buffers and the callback are used while
     *       starting and never stored.
     */
    template <
        IsWorkingMode ModeT,
        typename TxRangeT,
        typename RxRangeT,
        typename CallbackT_
    >
    bool Start(
        TxRangeT&& tx_message,
        RxRangeT&& rx_message,
        CallbackT_&& complete_callback,
        OperationArgsT... args
    ) noexcept
    {
        static_assert(
            std::is_lvalue_reference_v<TxRangeT&&> &&
            std::is_lvalue_reference_v<RxRangeT&&>,
            "A non-blocking transfer keeps using its buffers after Start() "
            "returns, so neither may be a temporary."
        );

        ValueT* tx_data = __Writable(std::forward<TxRangeT>(tx_message));
        ValueT* rx_data = __Writable(std::forward<RxRangeT>(rx_message));
        const std::size_t items = std::min(
            std::ranges::size(tx_message),
            std::ranges::size(rx_message)
        );
        const auto size = __Internal::__ClampMessageLength<std::uint16_t>(items);

        return Begin<ModeT>(
            tx_data,
            rx_data,
            size,
            std::forward<CallbackT_>(complete_callback),
            args...
        );
    }

    /**
     * @brief Whether this object registered with HAL.
     *
     * @returns True when this instance owns the completion slot.
     *
     * @note False means another instance owns it, and Start() always fails here.
     */
    [[nodiscard]] bool IsClaimed() const noexcept
    {
        return m_claimed;
    }

    /**
     * @brief Drop the stored completion callback.
     *
     * @note Only meaningful while idle. A running transfer holds its own.
     */
    void Clear() noexcept
    {
        s_callback = nullptr;
    }

    /**
     * @brief HAL completion trampoline.
     *
     * @param[in,out] handle  The handle HAL is completing.
     *
     * @note Runs in interrupt context and touches only statics.
     */
    static void Invoke(HandleT* handle) noexcept
    {
        if (s_owner != handle) {
            return;
        }

        if (s_callback) {
            s_callback();
        }

        s_busy.store(false);
    }

private:

    /**
     * @brief Take a writable pointer from a range HAL will not modify.
     *
     * @tparam RangeT  Contiguous sized range.
     *
     * @param[in] range  The range to point into.
     *
     * @returns A writable pointer to its first element.
     *
     * @note HAL insists on a non-const buffer even where it only reads.
     */
    template <typename RangeT>
    [[nodiscard]] static ValueT* __Writable(RangeT&& range) noexcept
    {
        return const_cast<ValueT*>(
            std::ranges::data(std::forward<RangeT>(range))
        );
    }

    /**
     * @brief Claim, install the callback and start.
     *
     * @tparam ModeT       Working mode.
     * @tparam CallbackT_  Callable type.
     *
     * @param[in] tx_data    Transmit buffer, or null.
     * @param[in] rx_data    Receive buffer, or null.
     * @param[in] size       HAL length in items.
     * @param[in] callback   Completion handler.
     *
     * @returns True when HAL accepted the transfer.
     *
     * @note The callback is written only while the claim is held, so the
     *       trampoline cannot be reading it.
     * @note The arguments go to the HAL entry point and are not stored.
     */
    template <IsWorkingMode ModeT, typename CallbackT_>
    bool Begin(
        ValueT* tx_data,
        ValueT* rx_data,
        std::uint16_t size,
        CallbackT_&& callback,
        OperationArgsT... args
    ) noexcept
    {
        static_assert(
            !std::same_as<ModeT, WorkingMode::Blocking>,
            "Blocking transfers call HAL directly; there is nothing to claim."
        );

        if (!m_claimed) {
            return false;
        }

        bool idle{};

        if (!s_busy.compare_exchange_strong(idle, true)) {
            return false;
        }

        s_callback = std::forward<CallbackT_>(callback);

        const bool started = [&] noexcept {
            if constexpr (std::same_as<ModeT, WorkingMode::Interrupt>) {
                return OperationT::Interrupt(
                    m_handle, tx_data, rx_data, size, args...
                );
            } else {
                return OperationT::Dma(
                    m_handle, tx_data, rx_data, size, args...
                );
            }
        }();

        if (!started) {
            s_callback = nullptr;
            s_busy.store(false);
        }

        return started;
    }

    HandleT& m_handle;
    bool m_claimed{};

    /** @brief The handle this slot serves; null when unclaimed. */
    static inline HandleT* s_owner{};

    /** @brief Set while a transfer runs; cleared once it completed. */
    static inline std::atomic<bool> s_busy{false};

    /** @brief What the completion interrupt calls. */
    static inline __InplaceFunction<> s_callback{};
};

} /* namespace __Internal */

} /* namespace STM32 */

#endif /* STM32_ASYNC_TRANSFER_HPP */
