/* SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com> */
/* SPDX-License-Identifier: LGPL-3.0-only */

#ifndef STM32_BNO055_HPP
#define STM32_BNO055_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "config.hpp"
#include "gpio.hpp"
#include "i2c.hpp"
#include "__internal/__utility.hpp"

#include "main.h"

namespace STM32 {

/**
 * @enum Bno055OperationMode, Operation modes of the BNO055.
 *
 * Orientation is only available in the fusion modes (Imu ... Ndof).
 */
enum class Bno055OperationMode : std::uint8_t {
    Config     = 0x00,  /**< Configuration, no sensor data */
    AccOnly    = 0x01,  /**< Accelerometer */
    MagOnly    = 0x02,  /**< Magnetometer */
    GyroOnly   = 0x03,  /**< Gyroscope */
    AccMag     = 0x04,  /**< Accelerometer and magnetometer */
    AccGyro    = 0x05,  /**< Accelerometer and gyroscope */
    MagGyro    = 0x06,  /**< Magnetometer and gyroscope */
    Amg        = 0x07,  /**< All sensors, without fusion */
    Imu        = 0x08,  /**< Fusion without magnetometer, yaw is relative and drifts */
    Compass    = 0x09,  /**< Fusion of accelerometer and magnetometer */
    M4g        = 0x0A,  /**< Like Imu, with magnetometer instead of gyroscope */
    NdofFmcOff = 0x0B,  /**< Like Ndof, without fast magnetometer calibration */
    Ndof       = 0x0C   /**< Fusion of all sensors, yaw is relative to magnetic north */
};

/**
 * @enum Bno055Placement, Mounting placements of the BNO055, as named in the
 *       axis remap section of the datasheet.
 *
 * High byte is the AXIS_MAP_CONFIG value, low byte is the AXIS_MAP_SIGN value.
 */
enum class Bno055Placement : std::uint16_t {
    P0 = 0x2104,
    P1 = 0x2400,    /**< Default placement */
    P2 = 0x2406,
    P3 = 0x2102,
    P4 = 0x2403,
    P5 = 0x2101,
    P6 = 0x2107,
    P7 = 0x2405
};

/**
 * @enum Bno055SystemStatus, Values of the SYS_STATUS register.
 */
enum class Bno055SystemStatus : std::uint8_t {
    Idle                    = 0,
    Error                   = 1,
    InitializingPeripherals = 2,
    InitializingSystem      = 3,
    ExecutingSelfTest       = 4,
    RunningWithFusion       = 5,
    RunningWithoutFusion    = 6
};

/**
 * @enum Bno055SystemError, Values of the SYS_ERR register.
 */
enum class Bno055SystemError : std::uint8_t {
    None                        = 0x00,
    PeripheralInitialization    = 0x01,
    SystemInitialization        = 0x02,
    SelfTestFailed              = 0x03,
    RegisterValueOutOfRange     = 0x04,
    RegisterAddressOutOfRange   = 0x05,
    RegisterWrite               = 0x06,
    LowPowerModeNotAvailable    = 0x07,
    AccelerometerPowerMode      = 0x08,
    FusionConfiguration         = 0x09,
    SensorConfiguration         = 0x0A
};

/**
 * @struct Bno055Vector, A measurement on the X, Y and Z axes.
 */
struct Bno055Vector {
    float x{};
    float y{};
    float z{};
};

/**
 * @struct Bno055Orientation, Orientation as Euler angles in degrees.
 */
struct Bno055Orientation {
    float roll{};   /**< -90 ... +90 */
    float pitch{};  /**< -180 ... +180 */
    float yaw{};    /**< 0 ... 360, heading */
};

/**
 * @struct Bno055CalibrationStatus, Calibration levels,
 *         from 0 (not calibrated) to 3 (fully calibrated).
 */
struct Bno055CalibrationStatus {
    std::uint8_t system{};
    std::uint8_t gyroscope{};
    std::uint8_t accelerometer{};
    std::uint8_t magnetometer{};
};

/**
 * @struct Bno055Data, Measurements read from the BNO055 in a single transfer.
 *
 * @note Values of the sensors that are not used in the current operation mode
 *       are not meaningful.
 */
struct Bno055Data {
    Bno055Vector acceleration{};            /**< m/s^2, includes gravity */
    Bno055Vector magnetic_field{};          /**< uT */
    Bno055Vector angular_velocity{};        /**< degrees per second */
    Bno055Orientation orientation{};        /**< degrees, only in fusion modes */
    Bno055Vector linear_acceleration{};     /**< m/s^2, without gravity, only in fusion modes */
    Bno055CalibrationStatus calibration_status{};
};

/**
 * @struct Bno055Diagnostics, Health information of the BNO055.
 */
struct Bno055Diagnostics {
    std::uint8_t self_test_result{};        /**< A set bit means passed. Bit 0: accelerometer,
                                                 1: magnetometer, 2: gyroscope, 3: microcontroller */
    Bno055SystemStatus system_status{};
    Bno055SystemError system_error{};       /**< Valid if system_status is Error */
};

/**
 * @typedef Bno055CalibrationProfile, Sensor offsets and radii of a calibrated
 *          BNO055, in register order.
 */
using Bno055CalibrationProfile = std::array<std::uint8_t, 22>;

/**
 * @class Bno055, A class to manage the Bosch BNO055 orientation sensor over I2C.
 *
 * The sensor fuses its accelerometer, gyroscope, and magnetometer internally and
 * provides the orientation at up to 100 Hz.
 *
 * @tparam WorkingModeT     Working mode of the I2c object, deduced from the constructor.
 * @tparam UniqueTagT       Unique tag of the I2c object, deduced from the constructor.
 * @tparam DeviceAddressT   I2C address of the sensor, 0x28 if the address pin is low
 *                          (default), 0x29 if it is high.
 *
 * @note Bno055 class is non-copyable and non-movable.
 * @note The constructor does not access the sensor, call Initialize() before use.
 * @note All transfers are blocking, regardless of the working mode of the I2c object.
 * @note Not thread-safe. Use a Bno055 object from a single task, and protect the
 *       I2C bus if other tasks use it too.
 *
 * @warning The sensor starts in its bootloader and does not respond if the
 *          nBOOT_LOAD_PIN is low during reset.
 * @warning The accelerometer range is fixed to +/-4g in fusion modes, and long lasting
 *          accelerations can be mistaken for gravity, which distorts roll and pitch.
 *
 * @example Usage:
 * @code {.cpp}
 * #include <stm32_library_collection/bno055.hpp>
 *
 * I2C_HandleTypeDef hi2c1; // Assume properly initialized by CubeMX
 *
 * STM32::I2c<STM32::WorkingMode::Blocking, STM32_UNIQUE_TAG> i2c{hi2c1};
 * STM32::GpioOutput imu_reset{GPIOE, GPIO_PIN_1};
 *
 * // Address pin is low, waits using HAL_Delay()
 * STM32::Bno055 imu{i2c, imu_reset};
 *
 * // Alternative for FreeRTOS, lets the other tasks run while waiting:
 * // STM32::Bno055 imu{i2c, imu_reset, [](std::uint32_t ms){ osDelay(ms + 1); }};
 *
 * // Alternative for a sensor with the address pin high:
 * // STM32::Bno055 imu{i2c, imu_reset, HAL_Delay, STM32::I2cDeviceAddress<0x29>{}};
 *
 * if (!imu.Initialize(STM32::Bno055OperationMode::Ndof)) {
 *     // Sensor is missing or faulty
 * }
 *
 * STM32::Bno055Data data{};
 * if (imu.ReadTo(data)) {
 *     // Use data.orientation.yaw, data.acceleration.x ...
 * }
 * @endcode
 */
template <
    IsWorkingMode WorkingModeT,
    __Internal::__IsUniqueTag UniqueTagT,
    IsI2cDeviceAddress DeviceAddressT = I2cDeviceAddress<0x28>
>
class Bno055 {
public:

    /**
     * @typedef DelayT, Function that blocks for at least the given number of milliseconds.
     */
    using DelayT = void (*)(std::uint32_t);

    /**
     * @brief Construct Bno055 class.
     *
     * @param i2c           I2C bus of the sensor, must outlive this object.
     * @param reset_pin     Pin connected to nRESET, must outlive this object.
     * @param delay         Delay function (default is HAL_Delay), must not be nullptr.
     */
    explicit Bno055(
        I2c<WorkingModeT, UniqueTagT>& i2c,
        GpioOutput& reset_pin,
        DelayT delay = HAL_Delay,
        DeviceAddressT = {}
    ) noexcept
      : m_i2c{i2c}, m_reset_pin{reset_pin}, m_delay{delay}
    { }

    /**
     * @defgroup Deleted copy and move members.
     * @{
     */
    Bno055(const Bno055&) = delete;
    Bno055& operator=(const Bno055&) = delete;
    Bno055(Bno055&&) = delete;
    Bno055& operator=(Bno055&&) = delete;
    /** @} */

    /**
     * @brief Destroy Bno055 class, the sensor keeps running.
     */
    ~Bno055() = default;

    /**
     * @brief Reset the sensor, check its health, configure it, and start measuring.
     *
     * Can be called again to recover a sensor that stopped responding.
     *
     * @param mode          Operation mode to start.
     * @param placement     Mounting placement of the sensor.
     *
     * @returns True on success, false if the sensor does not respond, is not a
     *          BNO055, or did not pass its power on self-test.
     *
     * @note Takes about 700 ms.
     */
    [[nodiscard]]
    bool Initialize(
        Bno055OperationMode mode = Bno055OperationMode::Ndof,
        Bno055Placement placement = Bno055Placement::P1
    ) noexcept
    {
        Reset();
        if (!IsConnected()){
            return false;
        }
        Bno055Diagnostics diagnostics{};
        if (!ReadDiagnosticsTo(diagnostics) ||
            diagnostics.self_test_result != s_self_test_passed){
            return false;
        }
        const auto axis_map = std::to_underlying(placement);
        return WriteRegister(s_unit_selection_register, s_default_units) &&
               WriteRegister(s_axis_map_config_register, static_cast<std::uint8_t>(axis_map >> 8)) &&
               WriteRegister(s_axis_map_sign_register, static_cast<std::uint8_t>(axis_map & 0xFF)) &&
               SetOperationMode(mode);
    }

    /**
     * @brief Reset the sensor using the reset pin and wait until it is ready.
     *
     * The configuration is lost and the sensor stays in the Config mode,
     * prefer Initialize() to continue measuring.
     */
    void Reset() noexcept
    {
        m_reset_pin.Low();
        m_delay(s_reset_pulse_ms);
        m_reset_pin.High();
        m_operation_mode = Bno055OperationMode::Config;
        m_delay(s_startup_ms);
    }

    /**
     * @returns True if a BNO055 responds on the bus.
     */
    [[nodiscard]]
    bool IsConnected() noexcept
    {
        std::array<std::uint8_t, 1> chip_id{};
        return ReadRegisters<s_chip_id_register>(chip_id) &&
               chip_id[0] == s_chip_id;
    }

    /**
     * @returns Operation mode that was last set.
     */
    [[nodiscard]]
    Bno055OperationMode GetOperationMode() const noexcept
    {
        return m_operation_mode;
    }

    /**
     * @brief Change the operation mode, always passing through the Config mode.
     *
     * @param mode      Operation mode to set.
     *
     * @returns True on success, false otherwise.
     */
    [[nodiscard]]
    bool SetOperationMode(Bno055OperationMode mode) noexcept
    {
        if (!WriteRegister(s_operation_mode_register, std::to_underlying(Bno055OperationMode::Config))){
            return false;
        }
        m_operation_mode = Bno055OperationMode::Config;
        m_delay(s_enter_config_ms);
        if (mode == Bno055OperationMode::Config){
            return true;
        }
        if (!WriteRegister(s_operation_mode_register, std::to_underlying(mode))){
            return false;
        }
        m_operation_mode = mode;
        m_delay(s_leave_config_ms);
        return true;
    }

    /**
     * @brief Read all measurements in a single transfer.
     *
     * @tparam TimeoutT     Timeout of the transfer (default is 100ms).
     *
     * @param data          Measurements, unchanged on failure.
     *
     * @note Measurements can be zero until the first sample is ready, about 10 ms
     *       after the operation mode is set.
     *
     * @returns True on success, false if the transfer failed or the data is not
     *          valid: the sensor is in the Config mode, reports a system error, or
     *          has left the operation mode that was set (e.g., it was reset by a
     *          voltage drop). Call Initialize() to recover.
     */
    template <IsI2cTimeout TimeoutT = I2cTimeout<100>>
    [[nodiscard]]
    bool ReadTo(Bno055Data& data) noexcept
    {
        if (m_operation_mode == Bno055OperationMode::Config){
            return false;
        }
        std::array<std::uint8_t, s_operation_mode_register - s_data_register + 1> buffer{};
        if (!ReadRegisters<s_data_register, TimeoutT>(buffer)){
            return false;
        }
        const auto status = buffer[s_system_status_register - s_data_register];
        const auto mode = buffer[s_operation_mode_register - s_data_register] & 0x0F;
        if (status == std::to_underlying(Bno055SystemStatus::Error) ||
            mode != std::to_underlying(m_operation_mode)){
            return false;
        }
        const auto calibration = buffer[s_calibration_status_register - s_data_register];
        /* Buffer indices are offsets from s_data_register. */
        data = Bno055Data{
            .acceleration = ToVector(&buffer[0], s_lsb_per_meter_per_second_squared),
            .magnetic_field = ToVector(&buffer[6], s_lsb_per_microtesla),
            .angular_velocity = ToVector(&buffer[12], s_lsb_per_degree),
            .orientation = {
                .roll = ToFloat(&buffer[20], s_lsb_per_degree),
                .pitch = ToFloat(&buffer[22], s_lsb_per_degree),
                .yaw = ToFloat(&buffer[18], s_lsb_per_degree)
            },
            .linear_acceleration = ToVector(&buffer[32], s_lsb_per_meter_per_second_squared),
            .calibration_status = {
                .system = static_cast<std::uint8_t>((calibration >> 6) & 0x03),
                .gyroscope = static_cast<std::uint8_t>((calibration >> 4) & 0x03),
                .accelerometer = static_cast<std::uint8_t>((calibration >> 2) & 0x03),
                .magnetometer = static_cast<std::uint8_t>(calibration & 0x03)
            }
        };
        return true;
    }

    /**
     * @brief Read the self-test result, system status, and system error.
     *
     * @param diagnostics   Health information, unchanged on failure.
     *
     * @returns True on success, false otherwise.
     */
    [[nodiscard]]
    bool ReadDiagnosticsTo(Bno055Diagnostics& diagnostics) noexcept
    {
        std::array<std::uint8_t, s_system_error_register - s_self_test_register + 1> buffer{};
        if (!ReadRegisters<s_self_test_register>(buffer)){
            return false;
        }
        diagnostics = Bno055Diagnostics{
            .self_test_result = static_cast<std::uint8_t>(buffer[0] & 0x0F),
            .system_status = static_cast<Bno055SystemStatus>(
                buffer[s_system_status_register - s_self_test_register]
            ),
            .system_error = static_cast<Bno055SystemError>(
                buffer[s_system_error_register - s_self_test_register]
            )
        };
        return true;
    }

    /**
     * @brief Read the calibration profile, to be restored after the next reset.
     *
     * Measurement is paused while reading.
     *
     * @param profile       Calibration profile, not valid on failure.
     *
     * @returns True on success, false otherwise.
     *
     * @note Read it only when the sensors used in the current operation mode are
     *       fully calibrated, see Bno055Data::calibration_status.
     */
    [[nodiscard]]
    bool ReadCalibrationProfileTo(Bno055CalibrationProfile& profile) noexcept
    {
        const auto mode = m_operation_mode;
        if (!SetOperationMode(Bno055OperationMode::Config)){
            return false;
        }
        const bool is_read = ReadRegisters<s_calibration_profile_register>(profile);
        return SetOperationMode(mode) && is_read;
    }

    /**
     * @brief Write a calibration profile that was read from the same sensor.
     *
     * Measurement is paused while writing. Call it after Initialize(), because a
     * reset clears the profile.
     *
     * @param profile       Calibration profile.
     *
     * @returns True on success, false otherwise.
     */
    [[nodiscard]]
    bool WriteCalibrationProfile(const Bno055CalibrationProfile& profile) noexcept
    {
        const auto mode = m_operation_mode;
        if (!SetOperationMode(Bno055OperationMode::Config)){
            return false;
        }
        bool is_written = true;
        for (std::size_t i = 0; i < profile.size() && is_written; ++i){
            is_written = WriteRegister(
                static_cast<std::uint8_t>(s_calibration_profile_register + i),
                profile[i]
            );
        }
        return SetOperationMode(mode) && is_written;
    }

private:
    /* Register addresses (page 0) */
    static constexpr std::uint8_t s_chip_id_register             = 0x00;
    static constexpr std::uint8_t s_data_register                = 0x08;
    static constexpr std::uint8_t s_calibration_status_register  = 0x35;
    static constexpr std::uint8_t s_self_test_register           = 0x36;
    static constexpr std::uint8_t s_system_status_register       = 0x39;
    static constexpr std::uint8_t s_system_error_register        = 0x3A;
    static constexpr std::uint8_t s_unit_selection_register      = 0x3B;
    static constexpr std::uint8_t s_operation_mode_register      = 0x3D;
    static constexpr std::uint8_t s_axis_map_config_register     = 0x41;
    static constexpr std::uint8_t s_axis_map_sign_register       = 0x42;
    static constexpr std::uint8_t s_calibration_profile_register = 0x55;

    /* Register values */
    static constexpr std::uint8_t s_chip_id          = 0xA0;
    static constexpr std::uint8_t s_self_test_passed = 0x0F;
    static constexpr std::uint8_t s_default_units    = 0x00;    /* m/s^2, dps, degrees, Windows format */

    /* Minimum waiting times */
    static constexpr std::uint32_t s_reset_pulse_ms  = 1;       /* 20 ns is enough */
    static constexpr std::uint32_t s_startup_ms      = 650;
    static constexpr std::uint32_t s_enter_config_ms = 19;
    static constexpr std::uint32_t s_leave_config_ms = 7;

    /* Scales of the raw measurements */
    static constexpr float s_lsb_per_meter_per_second_squared = 100.0F;
    static constexpr float s_lsb_per_microtesla               = 16.0F;
    static constexpr float s_lsb_per_degree                   = 16.0F;   /* also degrees per second */

    /* Read consecutive registers, starting from RegisterV. */
    template <std::uint8_t RegisterV, IsI2cTimeout TimeoutT = I2cTimeout<100>>
    bool ReadRegisters(IsI2cMessage auto& buffer) noexcept
    {
        return m_i2c.template MemoryReadTo<
            DeviceAddressT,
            I2cMemoryAddress<RegisterV, I2cMemoryAddressSize::Bits8>,
            WorkingMode::Blocking,
            TimeoutT
        >(buffer);
    }

    /* Write a single register, the datasheet does not define multi-byte writes. */
    bool WriteRegister(std::uint8_t address, std::uint8_t value) noexcept
    {
        const std::array<std::uint8_t, 2> message{address, value};
        return m_i2c.template Transmit<DeviceAddressT, WorkingMode::Blocking>(message);
    }

    /* Convert a little-endian, signed 16-bit raw value to its unit. */
    static float ToFloat(const std::uint8_t* bytes, float lsb_per_unit) noexcept
    {
        const auto raw = static_cast<std::int16_t>(bytes[0] | (bytes[1] << 8));
        return static_cast<float>(raw) / lsb_per_unit;
    }

    static Bno055Vector ToVector(const std::uint8_t* bytes, float lsb_per_unit) noexcept
    {
        return {
            .x = ToFloat(bytes, lsb_per_unit),
            .y = ToFloat(bytes + 2, lsb_per_unit),
            .z = ToFloat(bytes + 4, lsb_per_unit)
        };
    }

    I2c<WorkingModeT, UniqueTagT>& m_i2c;
    GpioOutput& m_reset_pin;
    DelayT m_delay;
    Bno055OperationMode m_operation_mode{Bno055OperationMode::Config};
};

} /* namespace STM32 */

#endif /* STM32_BNO055_HPP */
