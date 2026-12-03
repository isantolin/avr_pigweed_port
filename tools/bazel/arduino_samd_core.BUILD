load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

filegroup(
    name = "core_sources",
    srcs = glob([
        "cores/arduino/**/*.c",
        "cores/arduino/**/*.cpp",
        "cores/arduino/**/*.S",
        "variants/mkrwifi1010/*.c",
        "variants/mkrwifi1010/*.cpp",
    ], allow_empty = True),
)

filegroup(
    name = "core_headers",
    srcs = glob([
        "cores/arduino/**/*.h",
        "cores/arduino/**/*.hpp",
        "variants/mkrwifi1010/*.h",
    ], allow_empty = True),
)

# The core repository carries the SAMD21 CMSIS startup implementation in its
# bootloader source tree. Use the GCC startup file, not the non-existent
# source/ root path.
filegroup(
    name = "startup_sources",
    srcs = [
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source/gcc/startup_samd21.c",
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source/system_samd21.c",
    ],
)

filegroup(
    name = "mkrwifi1010_linker_scripts",
    srcs = glob(["variants/mkrwifi1010/linker_scripts/gcc/*.ld"], allow_empty = True),
)

filegroup(
    name = "mkrwifi1010_flash_with_bootloader",
    srcs = ["variants/mkrwifi1010/linker_scripts/gcc/flash_with_bootloader.ld"],
)

cc_library(
    name = "samd21_startup",
    srcs = [
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source/gcc/startup_samd21.c",
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source/system_samd21.c",
    ],
    alwayslink = True,
    hdrs = glob([
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/include/**/*.h",
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source/**/*.h",
        "bootloaders/mzero/Bootloader_D21/src/ASF/thirdparty/CMSIS/Include/**/*.h",
    ]),
    includes = [
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/include",
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source",
        "bootloaders/mzero/Bootloader_D21/src/ASF/thirdparty/CMSIS/Include",
    ],
    copts = ["-D__SAMD21G18A__"],
)

# Complete Arduino SAMD core for the MKR WiFi 1010, including the board
# variant and CMSIS startup/runtime. This is the real board framework, not
# just a compiler probe or a startup-only ELF.
cc_library(
    name = "samd21_arduino_core",
    srcs = glob([
        "cores/arduino/**/*.c",
        "cores/arduino/**/*.cpp",
        "cores/arduino/**/*.S",
        "variants/mkrwifi1010/*.c",
        "variants/mkrwifi1010/*.cpp",
    ], allow_empty = True),
    hdrs = glob([
        "cores/arduino/**/*.h",
        "cores/arduino/**/*.hpp",
        "variants/mkrwifi1010/*.h",
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/include/**/*.h",
        "bootloaders/mzero/Bootloader_D21/src/ASF/thirdparty/CMSIS/Include/**/*.h",
    ], allow_empty = True),
    includes = [
        "cores/arduino",
        "cores/arduino/api",
        "cores/arduino/api/deprecated",
        "cores/arduino/api/deprecated-avr-comp",
        "cores/arduino/USB",
        "variants/mkrwifi1010",
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/include",
        "bootloaders/mzero/Bootloader_D21/src/ASF/thirdparty/CMSIS/Include",
    ],
    defines = [
        "ARDUINO=10819",
        "ARDUINO_SAMD_MKRWIFI1010",
        "ARDUINO_ARCH_SAMD",
        "__SAMD21G18A__",
        "F_CPU=48000000L",
        "USB_VID=0x2341",
        "USB_PID=0x8054",
        "USBCON",
        "USE_ARDUINO_MKR_PIN_LAYOUT",
        "USE_BQ24195L_PMIC",
    ],
    copts = [
        "-mcpu=cortex-m0plus",
        "-mthumb",
        "-std=gnu++20",
        "-ffunction-sections",
        "-fdata-sections",
        "-fno-exceptions",
        "-fno-rtti",
    ],
    deps = [
        ":samd21_startup",
        "@//:samd21_device_header",
        "@arduino_core_api//:arduino_core_api",
    ],
)
