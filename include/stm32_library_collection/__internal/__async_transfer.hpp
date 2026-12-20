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
 * running. A half duplex operation ignores the pointer it does not use, and
 * __AsyncTransfer hands it the same buffer in both positions, so neither
 * position ever reaches HAL as null.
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
 * @concept __IsWritableRange
 * @brief True when a range can be written through, element by element.
 *
 * @tparam RangeT   The range to check.
 * @tparam ValueT   The element type the hardware will store.
 *
 * A receive destination must satisfy this. HAL writes into it, so a range of
 * const elements - a const array, a span<const uint8_t>, a string literal -
 * would let the peripheral store data into read-only memory.
 *
 * @note An internal concept. Do not use it in application code.
 */
template <typename RangeT, typename ValueT>
concept __IsWritableRange = requires (RangeT& range) {
    { std::ranges::data(range) } -> std::same_as<ValueT*>;
};

/**
 * @struct __TransferSlot, One HAL completion slot and its transfer state.
 *
 * Every __AsyncTransfer owns exactly one of these, and every claimed one hangs
 * on a single chain, so a transfer can be found by the handle it runs on and
 * the callback id it completes through. Ownership by that pair, rather than by
 * whichever class was instantiated, is what stops two wrappers of one
 * peripheral from both believing they hold the slot.
 *
 * @note The chain is written as objects are constructed and destroyed, which
 *       happens before the kernel starts. The interrupt handlers only read it.
 */
struct __TransferSlot {
    /** @brief The HAL handle served here; null while the slot is free. */
    void* handle{};

    /** @brief The HAL callback id this slot was claimed for. */
    std::uintptr_t callback_id{};

    /** @brief Set while a transfer runs; cleared once it ended. */
    std::atomic<bool> busy{false};

    /** @brief What the completion interrupt calls. */
    __InplaceFunction<> callback;

    /** @brief The next claimed slot; null at the end of the chain. */
    __TransferSlot* next{};
};

/**
 * @class __TransferSlots, The claimed completion slots of every peripheral.
 *
 * This is where ownership lives, rather than inside any one transfer object,
 * because a slot is a fact about a handle and a callback id: two wrappers that
 * disagree about nothing else cannot both hold one.
 *
 * @note An internal class. Do not use it in application code.
 */
class __TransferSlots {
public:

    /**
     * @brief Contains, Whether a pair already has a slot.
     *
     * @param[in] handle       The HAL handle, as a bare address.
     * @param[in] callback_id  The HAL callback id.
     *
     * @returns True when some claimed slot serves that pair.
     */
    [[nodiscard]] static bool Contains(
        const void* handle,
        std::uintptr_t callback_id
    ) noexcept
    {
        for (const __TransferSlot* slot = s_head; slot != nullptr;
             slot = slot->next) {
            if (slot->handle == handle && slot->callback_id == callback_id) {
                return true;
            }
        }

        return false;
    }

    /**
     * @brief Claim, Links a slot unless someone already holds it.
     *
     * @param[in,out] slot         The storage to link.
     * @param[in]     handle       The HAL handle to serve.
     * @param[in]     callback_id  The HAL callback id to serve.
     *
     * @returns True when the slot is now linked to that pair.
     *
     * @note False covers storage already linked elsewhere, and a pair another
     *       object claimed, including an object of another tag.
     */
    static bool Claim(
        __TransferSlot& slot,
        void* handle,
        std::uintptr_t callback_id
    ) noexcept
    {
        if (slot.handle != nullptr || Contains(handle, callback_id)) {
            return false;
        }

        slot.handle = handle;
        slot.callback_id = callback_id;
        slot.next = s_head;
        s_head = &slot;

        return true;
    }

    /**
     * @brief Unlink, Drops a slot and resets it for reuse.
     *
     * @param[in,out] slot  The slot this object claimed.
     */
    static void Unlink(__TransferSlot& slot) noexcept
    {
        __TransferSlot** link = &s_head;

        while (*link != nullptr) {
            if (*link == &slot) {
                *link = slot.next;
                break;
            }

            link = &(*link)->next;
        }

        slot.handle = nullptr;
        slot.callback_id = 0;
        slot.callback = nullptr;
        slot.busy.store(false);
        slot.next = nullptr;
    }

    /**
     * @brief InUse, Whether a slot still serves a handle.
     *
     * @param[in] handle  The HAL handle, as a bare address.
     *
     * @returns True while some claimed transfer points at that handle.
     */
    [[nodiscard]] static bool InUse(const void* handle) noexcept
    {
        for (const __TransferSlot* slot = s_head; slot != nullptr;
             slot = slot->next) {
            if (slot->handle == handle) {
                return true;
            }
        }

        return false;
    }

    /**
     * @brief Release, Frees every slot one handle owns.
     *
     * @param[in] handle  The HAL handle whose transfer ended early.
     *
     * Called when a transfer ends without completing, so an accepted start
     * cannot hold the slot shut forever. Nothing is reported as finished: the
     * stored handler is dropped, not run. HAL allows one transfer per handle
     * at a time, which is why releasing every slot of that handle is right.
     *
     * @note Runs in interrupt context; it touches only the chain.
     */
    static void Release(const void* handle) noexcept
    {
        for (__TransferSlot* slot = s_head; slot != nullptr;
             slot = slot->next) {
            if (slot->handle == handle) {
                slot->callback = nullptr;
                slot->busy.store(false);
            }
        }
    }

private:

    /** @brief s_head, The head of the chain of claimed slots. */
    static inline __TransferSlot* s_head{};
};

/**
 * @struct __TransferTerminalIds, The callback ids that end a transfer early.
 *
 * @tparam IdsV  The HAL callback ids of the events that stop a transfer
 *               without completing it: the error id, and the abort ids for
 *               the ones HAL reports separately.
 *
 * One handle holds one slot per id, and a peripheral's transfers share them,
 * so the list belongs to the handle rather than to one operation. Listing it
 * per operation is what keeps this header free of knowing any HAL's enum.
 *
 * @example Usage:
 * @code {.cpp}
 * using SpiTerminalIdsT =
 *     __Internal::__TransferTerminalIds<HAL_SPI_ERROR_CB_ID,
 *                                       HAL_SPI_ABORT_CB_ID>;
 * @endcode
 *
 * @note An internal class. Do not use it in application code.
 */
template <auto... IdsV>
struct __TransferTerminalIds { };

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
 * @tparam TerminalCallV  HAL's own handler for those events, named so that an
 *                        application overriding it still runs.
 * @tparam TerminalIdsT   __TransferTerminalIds of this handle, so that an
 *                        error or abort releases the slot.
 * @tparam OperationArgsT Arguments Start forwards to the entry points, for
 *                        example the I2C addresses. Empty when the buffers and
 *                        the length are all the operation takes.
 *
 * @note A start returns false when a transfer is already running, when another
 *       object holds the completion slot - including a wrapper of another tag
 *       over the same handle, which is refused rather than stolen - or when
 *       HAL refuses to start.
 * @note A transfer that ends in an error or an abort releases the slot without
 *       running the completion handler, so the next start is accepted. What
 *       HAL itself reports for those events runs unchanged.
 * @note Registering one of the terminal ids by hand undoes that release, so
 *       do not claim them elsewhere while a transfer object lives on the
 *       handle.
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
 *     HAL_SPI_TX_COMPLETE_CB_ID, &HAL_SPI_ErrorCallback,
 *     __Internal::__TransferTerminalIds<HAL_SPI_ERROR_CB_ID,
 *                                       HAL_SPI_ABORT_CB_ID>>;
 *
 * TransmitT m_transmit{handle};
 *
 * // A source may be read-only; HAL only ever reads it.
 * bool started = m_transmit.StartTransmit<WorkingMode::Interrupt>(
 *     buffer, handler
 * );
 *
 * // A destination may not be, because the hardware writes into it.
 * started = m_transmit.StartReceive<WorkingMode::Interrupt>(buffer, handler);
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
 *     HAL_I2C_MASTER_TX_COMPLETE_CB_ID, &HAL_I2C_ErrorCallback,
 *     __Internal::__TransferTerminalIds<HAL_I2C_ERROR_CB_ID,
 *                                       HAL_I2C_ABORT_CB_ID>,
 *     std::uint16_t>;
 *
 * m_master_transmit.StartTransmit<WorkingMode::DMA>(buffer, handler, addr);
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
    auto TerminalCallV,
    typename TerminalIdsT,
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
     * @note An object that finds the slot taken registers nothing, so a second
     *       wrapper over one peripheral is inert instead of hijacking the
     *       first one's completion.
     * @note Peripheral objects are built before the kernel starts, so claiming
     *       the slot needs no synchronisation.
     */
    explicit __AsyncTransfer(HandleT& handle) noexcept
      : m_handle{handle}
    {
        if (!__TransferSlots::Claim(s_slot, &m_handle, CallbackIdV)) {
            return;
        }

        if (0 == RegisterT(&m_handle, CallbackIdV, &Invoke)) {
            m_claimed = true;

            RegisterTerminal(TerminalIdsT{ });
        } else {
            __TransferSlots::Unlink(s_slot);
        }
    }

    /**
     * @brief Destroy and unregister, but only if this object owns the slot.
     *
     * @note The terminal ids belong to the handle, not to this operation, so
     *       they are given back only once no transfer serves that handle any
     *       more. While another one does, the installed trampoline stays, and
     *       it releases by handle rather than by object.
     */
    ~__AsyncTransfer()
    {
        if (!m_claimed) {
            return;
        }

        UnregisterT(&m_handle, CallbackIdV);
        __TransferSlots::Unlink(s_slot);

        if (!__TransferSlots::InUse(&m_handle)) {
            UnregisterTerminal(TerminalIdsT{ });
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
     * @brief Start a half duplex transfer that reads one buffer.
     *
     * @tparam ModeT        WorkingMode::Interrupt or WorkingMode::DMA.
     * @tparam RangeT       Contiguous sized range, deduced.
     * @tparam CallbackT_   Callable to invoke from the completion interrupt.
     *
     * @param[in] message             Buffer the hardware reads.
     * @param[in] complete_callback   Completion handler.
     *
     * @returns True when the transfer is running.
     *
     * @note A read-only buffer is allowed here and only here: the hardware
     *       takes nothing from it. See StartReceive.
     * @note A temporary buffer is a compile error: the peripheral keeps using
     *       it after this returns.
     * @note A size above 65535 items is clamped, as HAL takes a
     *       std::uint16_t.
     * @note Arguments beyond the buffer and the callback, for example an I2C
     *       address, are used while starting and never stored. An operation
     *       that needs none takes none.
     */
    template <IsWorkingMode ModeT, typename RangeT, typename CallbackT_>
    bool StartTransmit(
        RangeT&& message,
        CallbackT_&& complete_callback,
        OperationArgsT... args
    ) noexcept
    {
        static_assert(
            std::is_lvalue_reference_v<RangeT&&>,
            "A non-blocking transfer keeps using its buffer after it "
            "returns, so the buffer cannot be a temporary."
        );

        const auto size = __Length(message);
        ValueT* data = __Source(std::forward<RangeT>(message));

        return Begin<ModeT>(
            data,
            data,
            size,
            std::forward<CallbackT_>(complete_callback),
            args...
        );
    }

    /**
     * @brief Start a half duplex transfer that writes one buffer.
     *
     * @tparam ModeT        WorkingMode::Interrupt or WorkingMode::DMA.
     * @tparam RangeT       Contiguous sized range, deduced.
     * @tparam CallbackT_   Callable to invoke from the completion interrupt.
     *
     * @param[out] message            Buffer the hardware writes.
     * @param[in]  complete_callback  Completion handler.
     *
     * @returns True when the transfer is running.
     *
     * @note The buffer must be writable. A const array or a span of const
     *       elements is a compile error, because HAL would store into
     *       read-only memory.
     * @note The other notes of StartTransmit apply unchanged.
     */
    template <IsWorkingMode ModeT, typename RangeT, typename CallbackT_>
    bool StartReceive(
        RangeT&& message,
        CallbackT_&& complete_callback,
        OperationArgsT... args
    ) noexcept
    {
        static_assert(
            std::is_lvalue_reference_v<RangeT&&>,
            "A non-blocking transfer keeps using its buffer after it "
            "returns, so the buffer cannot be a temporary."
        );

        const auto size = __Length(message);
        ValueT* data = __Destination(std::forward<RangeT>(message));

        return Begin<ModeT>(
            data,
            data,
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
     * @param[in]  tx_message             Source buffer.
     * @param[out] rx_message             Destination buffer.
     * @param[in]  complete_callback      Completion handler.
     *
     * @returns True when the transfer is running.
     *
     * @note The source may be read-only; the destination may not.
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
    bool StartTransmitReceive(
        TxRangeT&& tx_message,
        RxRangeT&& rx_message,
        CallbackT_&& complete_callback,
        OperationArgsT... args
    ) noexcept
    {
        static_assert(
            std::is_lvalue_reference_v<TxRangeT&&> &&
            std::is_lvalue_reference_v<RxRangeT&&>,
            "A non-blocking transfer keeps using its buffers after it "
            "returns, so neither may be a temporary."
        );
        static_assert(
            __IsWritableRange<RxRangeT, ValueT>,
            "A non-blocking receive writes into its buffer, so the buffer "
            "cannot hold const elements."
        );

        const auto size = std::min(
            __Length(tx_message),
            __Length(rx_message)
        );

        return Begin<ModeT>(
            __Source(std::forward<TxRangeT>(tx_message)),
            __Destination(std::forward<RxRangeT>(rx_message)),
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
     * @note False means another instance owns it, and every start fails here.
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
        s_slot.callback = nullptr;
    }

    /**
     * @brief HAL completion trampoline.
     *
     * @param[in,out] handle  The handle HAL is completing.
     *
     * @note Runs in interrupt context and touches only its own slot.
     */
    static void Invoke(HandleT* handle) noexcept
    {
        if (s_slot.handle != static_cast<void*>(handle)) {
            return;
        }

        if (s_slot.callback) {
            s_slot.callback();
        }

        s_slot.busy.store(false);
    }

    /**
     * @brief HAL error and abort trampoline.
     *
     * @param[in,out] handle  The handle whose transfer ended early.
     *
     * @note One id serves a whole handle, so this cannot know which operation
     *       failed. It releases every slot of that handle, which frees the one
     *       that failed and costs nothing for the others, as a handle runs one
     *       transfer at a time.
     * @note HAL's own handler for the event runs afterwards, so an application
     *       that wrote one loses nothing: this takes the slot, not the report.
     * @note Runs in interrupt context and touches only the chain.
     */
    static void InvokeAborted(HandleT* handle) noexcept
    {
        __TransferSlots::Release(static_cast<const void*>(handle));

        TerminalCallV(handle);
    }

private:

    /**
     * @brief RegisterTerminal, Installs the release trampoline on the handle.
     *
     * @tparam IdsV  The terminal callback ids, unpacked from TerminalIdsT.
     *
     * @param[in] terminal_ids  The list, used for its types alone.
     *
     * @note Several objects of one peripheral register the same behaviour on
     *       the same ids, which is idempotent: HAL stores one pointer per id.
     */
    template <auto... IdsV>
    void RegisterTerminal(
        [[maybe_unused]] __TransferTerminalIds<IdsV...> terminal_ids
    ) noexcept
    {
        (RegisterT(&m_handle, IdsV, &InvokeAborted), ...);
    }

    /**
     * @brief UnregisterTerminal, Gives the handle's terminal ids back.
     *
     * @tparam IdsV  The terminal callback ids, unpacked from TerminalIdsT.
     *
     * @param[in] terminal_ids  The list, used for its types alone.
     */
    template <auto... IdsV>
    void UnregisterTerminal(
        [[maybe_unused]] __TransferTerminalIds<IdsV...> terminal_ids
    ) noexcept
    {
        (UnregisterT(&m_handle, IdsV), ...);
    }

    /**
     * @brief The HAL length this range occupies, clamped.
     *
     * @tparam RangeT  Contiguous sized range.
     *
     * @param[in] range  The range to measure.
     *
     * @returns The item count HAL takes, at most std::uint16_t max.
     */
    template <typename RangeT>
    [[nodiscard]] static std::uint16_t __Length(RangeT&& range) noexcept
    {
        return __Internal::__ClampMessageLength<std::uint16_t>(
            std::ranges::size(std::forward<RangeT>(range))
        );
    }

    /**
     * @brief Take a writable pointer from a range HAL will not modify.
     *
     * @tparam RangeT  Contiguous sized range.
     *
     * @param[in] range  The range to point into.
     *
     * @returns A writable pointer to its first element.
     *
     * @note HAL insists on a non-const buffer even where it only reads, which
     *       is why the cast belongs here and nowhere else. Use it for a
     *       transmit source; a destination goes through __Destination.
     */
    template <typename RangeT>
    [[nodiscard]] static ValueT* __Source(RangeT&& range) noexcept
    {
        return const_cast<ValueT*>(
            std::ranges::data(std::forward<RangeT>(range))
        );
    }

    /**
     * @brief Take the writable pointer of a range HAL will write into.
     *
     * @tparam RangeT  Contiguous sized range.
     *
     * @param[in] range  The range to point into.
     *
     * @returns A writable pointer to its first element.
     *
     * @note No cast: a destination that cannot be written is a compile error,
     *       not something to talk HAL out of.
     */
    template <typename RangeT>
    [[nodiscard]] static ValueT* __Destination(RangeT&& range) noexcept
    {
        static_assert(
            __IsWritableRange<RangeT, ValueT>,
            "A non-blocking receive writes into its buffer, so the buffer "
            "cannot hold const elements."
        );

        return std::ranges::data(std::forward<RangeT>(range));
    }

    /**
     * @brief Claim, install the callback and start.
     *
     * @tparam ModeT       Working mode.
     * @tparam CallbackT_  Callable type.
     *
     * @param[in] tx_data    Transmit buffer.
     * @param[in] rx_data    Receive buffer, the same pointer when half duplex.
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

        if (!s_slot.busy.compare_exchange_strong(idle, true)) {
            return false;
        }

        s_slot.callback = std::forward<CallbackT_>(callback);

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
            s_slot.callback = nullptr;
            s_slot.busy.store(false);
        }

        return started;
    }

    HandleT& m_handle;
    bool m_claimed{};

    /**
     * @brief s_slot, The slot this instantiation serves.
     *
     * It carries the handle, the callback id, the busy flag and the handler
     * together, because one transfer cannot be described by some of them.
     */
    static inline __TransferSlot s_slot{};
};

} /* namespace __Internal */

} /* namespace STM32 */

#endif /* STM32_ASYNC_TRANSFER_HPP */
