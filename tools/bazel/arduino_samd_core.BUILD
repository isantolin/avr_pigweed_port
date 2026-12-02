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
    hdrs = glob([
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/include/**/*.h",
        "bootloaders/mzero/Bootloader_D21/src/ASF/thirdparty/CMSIS/Include/**/*.h",
    ]),
    includes = [
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/include",
        "bootloaders/mzero/Bootloader_D21/src/ASF/thirdparty/CMSIS/Include",
    ],
    copts = ["-D__SAMD21G18A__"],
)
