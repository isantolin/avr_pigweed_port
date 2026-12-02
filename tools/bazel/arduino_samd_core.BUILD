package(default_visibility = ["//visibility:public"])

filegroup(
    name = "core_sources",
    srcs = glob([
        "cores/arduino/**/*.c",
        "cores/arduino/**/*.cpp",
        "cores/arduino/**/*.S",
        "variants/mkrwifi1010/*.c",
        "variants/mkrwifi1010/*.cpp",
    ]),
)

filegroup(
    name = "core_headers",
    srcs = glob([
        "cores/arduino/**/*.h",
        "cores/arduino/**/*.hpp",
        "variants/mkrwifi1010/*.h",
    ]),
)

filegroup(
    name = "startup_sources",
    srcs = [
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source/startup_samd21.c",
        "bootloaders/mzero/Bootloader_D21/src/ASF/sam0/utils/cmsis/samd21/source/system_samd21.c",
    ],
)

filegroup(
    name = "mkrwifi1010_linker_scripts",
    srcs = glob(["variants/mkrwifi1010/linker_scripts/gcc/*.ld"]),
)
