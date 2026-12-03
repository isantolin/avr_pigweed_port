load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# Chip-specific ESP32-S3 libraries from the exact Arduino-ESP32 4.0.0 release.
filegroup(
    name = "all_files",
    srcs = glob(["**/*"], exclude = ["BUILD", "BUILD.bazel"]),
)

# The release archive's directory layout is not identical across IDF
# component families. Discover headers from the archive root so shared
# components (for example esp_timer) are not silently excluded.
_SDK_HEADERS = glob([
    "**/*.h",
    "**/*.hpp",
], exclude = ["BUILD", "BUILD.bazel"], allow_empty = True)

# ESP-IDF 6.x keeps the FreeRTOS kernel headers in a component-specific
# include tree instead of the flattened top-level include directory. Derive
# the include root from the actual pinned archive layout so
# #include <freertos/FreeRTOS.h> resolves without exporting every SDK directory.
_FREERTOS_INCLUDE_ROOTS = [
    path[:-len("/freertos/FreeRTOS.h")]
    for path in glob(["**/freertos/FreeRTOS.h"])
]
# Arduino-ESP32's ring-buffer API includes the FreeRTOS component header
# as <freertos/ringbuf.h>; derive its public include root from the archive.
_FREERTOS_RINGBUF_INCLUDE_ROOTS = [
    path[:-len("/freertos/ringbuf.h")]
    for path in glob(["**/freertos/ringbuf.h"])
]
# The pinned SDK includes FreeRTOSConfig.h both by basename
# ("FreeRTOSConfig.h") and by installed path ("freertos/FreeRTOSConfig.h").
# Export both containing roots from the single declared header.
_FREERTOS_CONFIG_INCLUDE_ROOTS = [
    path[:-len("/freertos/FreeRTOSConfig.h")]
    for path in glob(["**/freertos/FreeRTOSConfig.h"])
]
_FREERTOS_CONFIG_BASENAME_INCLUDE_ROOTS = [
    path[:-len("/FreeRTOSConfig.h")]
    for path in glob(["**/freertos/FreeRTOSConfig.h"])
]

# FreeRTOS.h includes ESP-IDF's API additions as <freertos/idf_additions.h>.
# The IDF 6 SDK ships that header from the freertos/esp_additions component;
# derive its include root from the declared header instead of assuming layout.
_FREERTOS_IDF_ADDITIONS_INCLUDE_ROOTS = [
    path[:-len("/freertos/idf_additions.h")]
    for path in glob(["**/freertos/idf_additions.h"])
]
# FreeRTOSConfig.h includes this architecture-specific header using
# <freertos/FreeRTOSConfig_arch.h>. Its include root is distinct from the
# generic FreeRTOS config include directory, so derive it from the actual
# pinned Xtensa SDK header rather than assuming a component layout.
_FREERTOS_ARCH_INCLUDE_ROOTS = [
    path[:-len("/freertos/FreeRTOSConfig_arch.h")]
    for path in glob(["**/freertos/FreeRTOSConfig_arch.h"])
]
# FreeRTOSConfig_arch.h includes xtensa_config.h by basename. In ESP-IDF
# this header is shipped in the Xtensa port's include tree; expose the exact
# parent directory discovered in the pinned SDK archive.
_XTENSA_CONFIG_INCLUDE_ROOTS = [
    path[:-len("/xtensa_config.h")]
    for path in glob(["**/xtensa_config.h"])
]
# xtensa_config.h includes <xtensa/config/core.h>; expose the parent of the
# nested xtensa/ directory as a separate include root.
_XTENSA_CORE_INCLUDE_ROOTS = [
    path[:-len("/xtensa/config/core.h")]
    for path in glob(["**/xtensa/config/core.h"])
]
# ESP-IDF 6 moved the Xtensa spinlock API to the esp_hw_support
# component public include directory. portmacro.h includes spinlock.h by
# basename, so expose that component root explicitly from the pinned archive.
_ESP_HW_SUPPORT_SPINLOCK_INCLUDE_ROOTS = [
    path[:-len("/spinlock.h")]
    for path in glob(["**/esp_hw_support/include/spinlock.h"])
]

# FreeRTOS portable.h includes portmacro.h relative to its selected
# architecture port. Discover that header's real parent in the pinned SDK
# instead of assuming a particular FreeRTOS component directory.
_FREERTOS_PORTMACRO_INCLUDE_ROOTS = [
    path[:-len("/portmacro.h")]
    for path in glob(["**/portmacro.h"])
]

# The Xtensa FreeRTOS port directly includes public headers from the heap,
# ESP ROM and esp_libc components. Keep each component's real public root
# explicit and discover it from the pinned SDK payload.
_HEAP_INCLUDE_ROOTS = [
    path[:-len("/esp_heap_caps.h")]
    for path in glob(["**/heap/include/esp_heap_caps.h"])
]
_ESP_ROM_INCLUDE_ROOTS = [
    path[:-len("/esp_rom_sys.h")]
    for path in glob(["**/esp_rom/include/esp_rom_sys.h"])
]
_ESP_LIBC_INCLUDE_ROOTS = [
    path[:-len("/esp_newlib.h")]
    for path in glob(["**/esp_libc/platform_include/esp_newlib.h"])
]

# FreeRTOS's Xtensa port includes the cross-core interrupt API from
# esp_system's public esp_private directory. It is not part of esp_hw_support;
# derive the component's include root from the pinned IDF 6.1.1 SDK payload.
_ESP_SYSTEM_CROSSCORE_INCLUDE_ROOTS = [
    path[:-len("/esp_private/crosscore_int.h")]
    for path in glob(["**/esp_system/include/esp_private/crosscore_int.h"])
]
# Arduino-ESP32's IPAddress API includes the SDK's esp_netif address
# types by basename. Derive their public directory from the exact archive.
_ESP_NETIF_INCLUDE_ROOTS = [
    path[:-len("/esp_netif_ip_addr.h")]
    for path in glob(["**/esp_netif_ip_addr.h"])
]
# The Arduino ESP32 USB CDC layer consumes ESP-IDF's public event API.
# Resolve its include directory from the pinned SDK archive.
_ESP_EVENT_INCLUDE_ROOTS = [
    path[:-len("/esp_event.h")]
    for path in glob(["**/esp_event.h"])
]
# Arduino-ESP32's Esp API consumes the ESP-IDF partition-table
# interface. Derive its public component include root from the pinned SDK.
_ESP_PARTITION_INCLUDE_ROOTS = [
    path[:-len("/esp_partition.h")]
    for path in glob(["**/esp_partition.h"])
]
# Arduino-ESP32's Nano variant uses the ESP-IDF OTA operations API.
# Resolve the component's public include root from the pinned SDK archive.
_ESP_OTA_INCLUDE_ROOTS = [
    path[:-len("/esp_ota_ops.h")]
    for path in glob(["**/esp_ota_ops.h"])
]
# ESP-IDF's OTA operations API includes the shared application
# descriptor header by basename; derive its own component include root.
_ESP_APP_DESC_INCLUDE_ROOTS = [
    path[:-len("/esp_app_desc.h")]
    for path in glob(["**/esp_app_desc.h"])
]
# The application descriptor implementation also publishes
# esp_app_format.h, included by esp_ota_ops.h.
_ESP_APP_FORMAT_INCLUDE_ROOTS = [
    path[:-len("/esp_app_format.h")]
    for path in glob(["**/esp_app_format.h"])
]
# esp_ota_ops.h also imports the bootloader descriptor API.
_ESP_BOOTLOADER_DESC_INCLUDE_ROOTS = [
    path[:-len("/esp_bootloader_desc.h")]
    for path in glob(["**/esp_bootloader_desc.h"])
]
# Esp.cpp uses the ESP-IDF SPI flash memory-mapping API.
# Resolve the component's public include root from the pinned SDK archive.
_SPI_FLASH_INCLUDE_ROOTS = [
    path[:-len("/spi_flash_mmap.h")]
    for path in glob(["**/spi_flash_mmap.h"])
]
# esp_flash.h includes the public SPI flash HAL types by installed path.
_SPI_FLASH_HAL_INCLUDE_ROOTS = [
    path[:-len("/hal/spi_flash_types.h")]
    for path in glob(["**/hal/spi_flash_types.h"])
]
# ESP-IDF 6's MSPI low-level flash driver includes the public SPI HAL
# types by installed path. The header is provided by the SPI HAL component,
# whose include root is independent from the flash HAL include directory.
_SPI_TYPES_INCLUDE_ROOTS = [
    path[:-len("/hal/spi_types.h")]
    for path in glob(["**/hal/spi_types.h"])
]
_SPI_FLASH_LL_INCLUDE_ROOTS = [
    path[:-len("/hal/spi_flash_ll.h")]
    for path in glob(["**/hal/spi_flash_ll.h"])
]
# Arduino-ESP32's Update library consumes the ESP-IDF Mbed TLS public headers.
_MBEDTLS_INCLUDE_ROOTS = [
    path[:-len("/mbedtls/build_info.h")]
    for path in glob(["**/mbedtls/build_info.h"])
]
# Mbed TLS 4.x factors the PSA crypto implementation into tf-psa-crypto.
_TF_PSA_CRYPTO_INCLUDE_ROOTS = [
    path[:-len("/tf-psa-crypto/build_info.h")]
    for path in glob(["**/tf-psa-crypto/build_info.h"])
]
_MBEDTLS_PRIVATE_INCLUDE_ROOTS = [
    path[:-len("/mbedtls/private/crypto_adjust_config_enable_builtins.h")]
    for path in glob(["**/mbedtls/private/crypto_adjust_config_enable_builtins.h"])
]
# Arduino-ESP32's USB CDC implementation includes the TinyUSB
# public API by basename; derive its root from the pinned SDK archive.
_TINYUSB_INCLUDE_ROOTS = [
    path[:-len("/tusb.h")]
    for path in glob(["**/tusb.h"])
]
# TinyUSB selects the Espressif configuration from the same SDK archive.
# tusb_option.h includes this file by basename, so export its containing root.
_TINYUSB_CONFIG_INCLUDE_ROOTS = [
    path[:-len("/tusb_config.h")]
    for path in glob(["**/tusb_config.h"])
]
# The ESP-IDF partition API delegates block-device access to this
# component header; expose its archive-derived public include directory.
_ESP_BLOCKDEV_INCLUDE_ROOTS = [
    path[:-len("/esp_blockdev.h")]
    for path in glob(["**/esp_blockdev.h"])
]
# Arduino-ESP32's USB CDC implementation consumes the ESP-IDF
# USB Serial/JTAG public driver API. Resolve the component include root
# from the pinned archive rather than assuming its component path.
_USB_SERIAL_JTAG_INCLUDE_ROOTS = [
    path[:-len("/driver/usb_serial_jtag.h")]
    for path in glob(["**/driver/usb_serial_jtag.h"])
]

# ESP-IDF's shared esp_common component publishes register-bit definitions
# such as esp_bit_defs.h from its own public include tree. Derive that root
# from the exact pinned SDK payload because Xtensa utility headers include it
# by basename.
_ESP_COMMON_INCLUDE_ROOTS = [
    path[:-len("/esp_bit_defs.h")]
    for path in glob(["**/esp_common/include/esp_bit_defs.h"])
]

# ESP-IDF keeps chip-specific SoC capability headers in the SoC component's
# public include tree (for ESP32-S3: soc/esp32s3/include/soc/soc_caps.h).
# Derive the include root from the exact pinned SDK payload, rather than
# assuming the component's directory layout.
_SOC_CAPS_INCLUDE_ROOTS = [
    path[:-len("/soc/soc_caps.h")]
    for path in glob(["**/soc/soc_caps.h"])
]

# ESP-IDF 6 separates the GPTimer driver and timer HAL into components.
_GPTIMER_DRIVER_INCLUDE_ROOTS = [
    path[:-len("/driver/gptimer_types.h")]
    for path in glob(["**/esp_driver_gptimer/include/driver/gptimer_types.h"])
]
_TIMER_HAL_INCLUDE_ROOTS = [
    path[:-len("/hal/timer_types.h")]
    for path in glob(["**/esp_hal_timg/include/hal/timer_types.h"])
]

# Keep the split ESP-IDF 6 LEDC driver public API available as well;
# driver/ledc.h includes driver/ledc_etm.h from this same component.
_LEDC_DRIVER_INCLUDE_ROOTS = [
    path[:-len("/driver/ledc.h")]
    for path in glob(["**/esp_driver_ledc/include/driver/ledc.h"])
]

# ESP-IDF 6 moved LEDC public types into the ESP32 LEDC HAL component.
_LEDC_HAL_INCLUDE_ROOTS = [
    path[:-len("/hal/ledc_types.h")]
    for path in glob(["**/esp_hal_ledc/include/hal/ledc_types.h"])
]

# ESP32-S3 uses touch sensor hardware version 2 (SOC_TOUCH_SENSOR_VERSION),
# so resolve the public driver API, its versioned types, and HAL types from
# the exact component include roots selected by that SoC capability.
_TOUCH_DRIVER_INCLUDE_ROOTS = [
    path[:-len("/driver/touch_sens.h")]
    for path in glob(["**/esp_driver_touch_sens/include/driver/touch_sens.h"])
]
_TOUCH_VERSION_INCLUDE_ROOTS = [
    path[:-len("/driver/touch_version_types.h")]
    for path in glob(["**/esp_driver_touch_sens/hw_ver2/include/driver/touch_version_types.h"])
]
_TOUCH_HAL_INCLUDE_ROOTS = [
    path[:-len("/hal/touch_sens_types.h")]
    for path in glob(["**/esp_hal_touch_sens/include/hal/touch_sens_types.h"])
]

# The Arduino GPIO HAL consumes the public GPIO driver API from the
# split esp_driver_gpio component introduced in ESP-IDF 6.
_GPIO_DRIVER_INCLUDE_ROOTS = [
    path[:-len("/driver/gpio.h")]
    for path in glob(["**/driver/gpio.h"])
]

# Arduino-ESP32's IPAddress implementation consumes lwIP's public API.
# Resolve the include root from the exact SDK archive path containing
# lwip/ip_addr.h instead of assuming a flattened include directory.
_LWIP_INCLUDE_ROOTS = [
    path[:-len("/lwip/ip_addr.h")]
    for path in glob(["**/lwip/ip_addr.h"])
]
# lwip/opt.h includes lwipopts.h by basename. ESP-IDF ships this
# configuration header outside the lwIP source include tree; expose the
# directory that actually contains the pinned SDK's configuration header.
_LWIP_CONFIG_INCLUDE_ROOTS = [
    path[:-len("/lwipopts.h")]
    for path in glob(["**/lwipopts.h"])
]
# lwipopts.h includes arch/sys_arch.h by its installed path. The
# ESP-IDF port keeps this header in a dedicated arch include directory;
# derive that root from the pinned SDK archive.
_LWIP_SYS_ARCH_INCLUDE_ROOTS = [
    path[:-len("/arch/sys_arch.h")]
    for path in glob(["**/arch/sys_arch.h"])
]
# lwIP's public arch.h includes the port-specific arch/cc.h using
# the same installed include convention; derive its containing directory
# from the exact pinned SDK archive as well.
_LWIP_ARCH_CC_INCLUDE_ROOTS = [
    path[:-len("/arch/cc.h")]
    for path in glob(["**/arch/cc.h"])
]

# ESP-IDF UART types live in the ESP32-S3 UART HAL component, not in the
# generic HAL nor the GPIO HAL include tree.
_UART_HAL_INCLUDE_ROOTS = [
    path[:-len("/hal/uart_types.h")]
    for path in glob(["**/hal/uart_types.h"])
]

# Chip-specific ESP-ROM headers (for example rom/ets_sys.h) are published
# from the ESP32-S3 include tree, not the generic esp_rom include directory.
_ESP_ROM_ARCH_INCLUDE_ROOTS = [
    path[:-len("/rom/ets_sys.h")]
    for path in glob(["**/esp32s3/rom/ets_sys.h"])
]
# ESP-IDF's flash diagnostics API installs a chip-qualified ROM header
# as <esp32s3/rom/spi_flash.h>; derive its distinct parent include root.
_ESP_ROM_SPI_FLASH_INCLUDE_ROOTS = [
    path[:-len("/esp32s3/rom/spi_flash.h")]
    for path in glob(["**/esp32s3/rom/spi_flash.h"])
]

# Arduino's ESP32 logging layer includes the public ESP-IDF log API.
_ESP_LOG_INCLUDE_ROOTS = [
    path[:-len("/esp_log.h")]
    for path in glob(["**/log/include/esp_log.h"])
]

# ESP-IDF's timer API pulls in the Event Trigger Management API from the
# esp_hw_support/etm component.
_ESP_ETM_INCLUDE_ROOTS = [
    path[:-len("/esp_etm.h")]
    for path in glob(["**/etm/include/esp_etm.h"])
]
# ETM types are provided by the common HAL component, distinct from the
# ESP32-S3 GPIO HAL's public include tree.
_HAL_ETM_INCLUDE_ROOTS = [
    path[:-len("/hal/etm_types.h")]
    for path in glob(["**/hal/etm_types.h"])
]

# Arduino's logging layer includes ESP-IDF's public high-resolution timer
# API. The timer component has its own include root in the pinned SDK archive.
_ESP_TIMER_INCLUDE_ROOTS = [
    path[:-len("/esp_timer.h")]
    for path in glob(["**/esp_timer/include/esp_timer.h"])
]

# ESP-IDF hardware-support headers include the HAL's public gpio_types
# interface by its installed path. Discover the HAL include root from the
# exact release archive instead of assuming it is flattened into include/.
_HAL_INCLUDE_ROOTS = [
    path[:-len("/hal/gpio_types.h")]
    for path in glob(["**/hal/gpio_types.h"])
]
# The ESP-IDF MSPI flash driver includes the HAL utility header
# as <hal/misc.h>; resolve its actual component include root from the SDK.
_HAL_MISC_INCLUDE_ROOTS = [
    path[:-len("/hal/misc.h")]
    for path in glob(["**/hal/misc.h"])
]

# ESP-IDF 6 provides chip-specific GPIO numbers from esp_hal_gpio's
# ESP32-S3 public include tree, separate from the generic HAL gpio_types.h.
_SOC_GPIO_INCLUDE_ROOTS = [
    path[:-len("/soc/gpio_num.h")]
    for path in glob(["**/soc/gpio_num.h"])
]

# Some SoC register headers are shipped separately from the component's
# public include tree. The ESP32-S3 soc.h includes <soc/reg_base.h>; derive
# the root from the register header present in the pinned release archive.
_SOC_REGISTER_INCLUDE_ROOTS = [
    path[:-len("/soc/reg_base.h")]
    for path in glob(["**/soc/reg_base.h"])
]
# ESP32-S3 startup and Arduino's board runtime include the RTC SoC
# register interface through its installed soc/ path.
_SOC_RTC_INCLUDE_ROOTS = [
    path[:-len("/soc/rtc.h")]
    for path in glob(["**/soc/rtc.h"])
]

# Header search paths are supplied by the SDK's pinned response files
# (esp32s3-libs/flags/includes and esp32s3-libs/flags/c_flags). Do not derive a -I
# argument from every header's parent directory: the archive contains
# thousands of headers, and propagating all parent directories through Bazel's
# C++ toolchain exceeds the operating system's exec argument limit.
cc_library(
    name = "sdk_headers",
    hdrs = _SDK_HEADERS,
    # ESP-IDF's release archive publishes the flattened public include tree
    # here. Keep this as one include root rather than expanding thousands of
    # per-header directories into compiler arguments.
    includes = (["esp32s3-libs/include"] + _FREERTOS_INCLUDE_ROOTS + _FREERTOS_RINGBUF_INCLUDE_ROOTS +
                _FREERTOS_CONFIG_INCLUDE_ROOTS + _FREERTOS_CONFIG_BASENAME_INCLUDE_ROOTS + _FREERTOS_IDF_ADDITIONS_INCLUDE_ROOTS + _FREERTOS_ARCH_INCLUDE_ROOTS +
                _XTENSA_CONFIG_INCLUDE_ROOTS + _XTENSA_CORE_INCLUDE_ROOTS +
                _FREERTOS_PORTMACRO_INCLUDE_ROOTS +
                _ESP_HW_SUPPORT_SPINLOCK_INCLUDE_ROOTS +
                _SOC_CAPS_INCLUDE_ROOTS + _SOC_REGISTER_INCLUDE_ROOTS + _SOC_RTC_INCLUDE_ROOTS +
                _SOC_GPIO_INCLUDE_ROOTS + _HAL_INCLUDE_ROOTS + _HAL_MISC_INCLUDE_ROOTS +
                _LEDC_HAL_INCLUDE_ROOTS + _LEDC_DRIVER_INCLUDE_ROOTS +
                _GPTIMER_DRIVER_INCLUDE_ROOTS + _TIMER_HAL_INCLUDE_ROOTS +
                _GPIO_DRIVER_INCLUDE_ROOTS + _TOUCH_DRIVER_INCLUDE_ROOTS +
                _TOUCH_VERSION_INCLUDE_ROOTS + _TOUCH_HAL_INCLUDE_ROOTS +
                _UART_HAL_INCLUDE_ROOTS + _LWIP_INCLUDE_ROOTS + _LWIP_CONFIG_INCLUDE_ROOTS + _LWIP_SYS_ARCH_INCLUDE_ROOTS + _LWIP_ARCH_CC_INCLUDE_ROOTS + _HAL_ETM_INCLUDE_ROOTS + _ESP_TIMER_INCLUDE_ROOTS +
                _ESP_ETM_INCLUDE_ROOTS + _ESP_ROM_ARCH_INCLUDE_ROOTS +
                _ESP_COMMON_INCLUDE_ROOTS +
                _ESP_SYSTEM_CROSSCORE_INCLUDE_ROOTS + _ESP_NETIF_INCLUDE_ROOTS + _ESP_EVENT_INCLUDE_ROOTS + _USB_SERIAL_JTAG_INCLUDE_ROOTS + _ESP_PARTITION_INCLUDE_ROOTS + _ESP_BLOCKDEV_INCLUDE_ROOTS + _ESP_OTA_INCLUDE_ROOTS + _ESP_APP_DESC_INCLUDE_ROOTS + _ESP_APP_FORMAT_INCLUDE_ROOTS + _ESP_BOOTLOADER_DESC_INCLUDE_ROOTS + _SPI_FLASH_INCLUDE_ROOTS + _SPI_FLASH_HAL_INCLUDE_ROOTS + _SPI_FLASH_LL_INCLUDE_ROOTS + _MBEDTLS_INCLUDE_ROOTS + _TF_PSA_CRYPTO_INCLUDE_ROOTS + _MBEDTLS_PRIVATE_INCLUDE_ROOTS + _TINYUSB_INCLUDE_ROOTS + _TINYUSB_CONFIG_INCLUDE_ROOTS + _HEAP_INCLUDE_ROOTS +
                _ESP_ROM_INCLUDE_ROOTS + _ESP_LIBC_INCLUDE_ROOTS +
                _ESP_LOG_INCLUDE_ROOTS + _SPI_TYPES_INCLUDE_ROOTS +
                _ESP_ROM_SPI_FLASH_INCLUDE_ROOTS),
)

# GCC consumes these SDK response files during every C/C++ compile. They must
# be declared as compiler inputs so Bazel stages them into the sandbox; otherwise
# GCC treats the unresolved @paths as linker inputs and drops the SDK include dirs.
filegroup(
    name = "sdkconfig",
    srcs = ["esp32s3-libs/sdkconfig"],
)

filegroup(
    name = "compiler_flag_files",
    srcs = [
        "esp32s3-libs/flags/defines",
        "esp32s3-libs/flags/includes",
        "esp32s3-libs/flags/c_flags",
        "esp32s3-libs/flags/cpp_flags",
    ],
)

filegroup(
    name = "static_libraries",
    srcs = glob([
        "esp32s3-libs/lib/**/*.a",
        "esp32s3-libs/qio_opi/**/*.a",
    ], allow_empty = True),
)

filegroup(
    name = "linker_inputs",
    srcs = glob([
        "esp32s3-libs/flags/ld_flags",
        "esp32s3-libs/flags/ld_scripts",
        "esp32s3-libs/flags/ld_libs",
        "esp32s3-libs/ld/**",
        "esp32s3-libs/qio_opi/**",
    ], allow_empty = True),
)

# Exact Nano ESP32 bootloader ELF selected by Arduino-ESP32 4.0.0.
filegroup(
    name = "bootloader_qio_80m_elf",
    srcs = ["esp32s3-libs/bin/bootloader_qio_80m.elf"],
)
