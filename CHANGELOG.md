# Changelog

## Next Release

+ **[ENHANCEMENT]** Exti: Add Exti class to capture external interrupts and invoke user callbacks.

+ **[BUGFIX]** Libs, Spi, Uart, I2c: Address Copilot code review findings by claiming one completion slot per handle and callback id whatever tag a wrapper carries, releasing that slot when HAL reports an error or an abort, handing a half duplex buffer to HAL in the position its operation uses, and rejecting a receive buffer whose elements are const.

+ **[BUGFIX]** Spi, Uart, I2c: Install the completion callback before starting the transfer.

+ **[ENHANCEMENT]** Spi, Uart, I2c: Report a failed HAL registration, reject a temporary buffer at compile time, and refuse a second object on the same completion slot.

+ **[DOCUMENTATION]** Libs: Scope __CallbackManager to non-transfer events in its example, and point buffer transfers at __AsyncTransfer.

+ **[ENHANCEMENT]** Libs: Add __AsyncTransfer, holding one non-blocking transfer end to end.

+ **[ENHANCEMENT]** Libs: Remove crc16.hpp, since its functionality is now provided by the bundled ETL.

+ **[ENHANCEMENT]** Libs: Bundle the Embedded Template Library as the External/etl submodule and distribute it through the CMake interface target.

+ **[DOCUMENTATION]** Docs: Remove checklist from pull request template.

+ **[ENHANCEMENT]** Libs: Apply snake_case naming convention to files and folders.

+ **[BUGFIX]** Libs, Docs: Address Copilot code review findings by storing non-blocking transfer callbacks only after a successful HAL start, removing the unreachable branch in Timer::SleepUntil(), clarifying the I2cDeviceAddress note, and fixing project naming, and README inconsistencies.

+ **[DOCUMENTATION]** Docs: Update copyright years to 2026.

+ **[ENHANCEMENT]** Crc16: Implement compile-time configurable CRC-16 calculator with predefined variants.

+ **[ENHANCEMENT]** I2C: Add I2c class and related concepts for managing I2C functionality.

+ **[ENHANCEMENT]** Spi: Add Spi class and related concepts for managing SPI functionality.

+ **[ENHANCEMENT]** Utility: Introduce __IsMessage concept and __ClampMessageLength utility for message buffer validation and size clamping.

+ **[ENHANCEMENT]** Utility: Make __CallbackManager a self-registering RAII callback manager.

+ **[ENHANCEMENT]** Utility: Rename __FixedCallback to __InplaceFunction.

+ **[ENHANCEMENT]** Utility: Introduce __FixedCallback for fixed-size callable wrappers replacing std::function.

+ **[DOCUMENTATION]** Docs: Refactor documentation and improve clarity.

+ **[ENHANCEMENT]** Uart: Enhance Uart class with supporting different working modes, callbacks, and improved documentation.

+ **[ENHANCEMENT]** Utility: Implement callback manager for STM32 HAL peripherals.

+ **[ENHANCEMENT]** Utility: Add STM32_UNIQUE_TAG for unique tag type generation.

+ **[ENHANCEMENT]** Utility: Reorganize Utility functions into separate internal headers.

+ **[ENHANCEMENT]** Adc: Enhance Adc class with more readable template parameters and improved documentation.

+ **[ENHANCEMENT]** Dac: Enhance Dac class with more readable template parameters and better documentation.

+ **[ENHANCEMENT]** Utility: Add range_size to Range struct and update IsRange concept.

+ **[ENHANCEMENT]** Timer: Enhance Timer class with improving documentation.

+ **[ENHANCEMENT]** Servo: Separate Servo definition from Pwm.hpp to Servo.hpp.

+ **[ENHANCEMENT]** Pwm: Enhance Pwm class with more readable template parameters and better documentation.

+ **[ENHANCEMENT]** Libs: Add Utility.hpp with Constant and Range utility structs and concepts.

+ **[ENHANCEMENT]** Libs: Add Config.hpp for working mode configurations.

+ **[DOCUMENTATION]** Docs: Update README with more detailed instructions.

+ **[ENHANCEMENT]** Gpio: Refactor GPIO class.

+ **[DOCUMENTATION]** Docs: Add issue templates.

+ **[ENHANCEMENT]** Docs: Add pull request template.

+ **[ENHANCEMENT]** Libs: Change namespace name to STM32.

## [v1.0.0] - 08-12-2025

+ Initial release.
