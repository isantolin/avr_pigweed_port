cmake_minimum_required(VERSION 3.20)
project(pw_emu_avr_simavr_runner C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# The host simavr_pty_runner is built by //tools/pw_emu_avr:simavr_pty_runner.
# This CMake project temporarily remains only for AVR test-firmware images.

find_program(AVR_GCC_EXECUTABLE avr-gcc REQUIRED)
set(PW_EMU_TEST_FIRMWARE ${CMAKE_CURRENT_BINARY_DIR}/pw_emu_test_firmware.elf)
add_custom_command(
  OUTPUT ${PW_EMU_TEST_FIRMWARE}
  COMMAND ${AVR_GCC_EXECUTABLE}
    -mmcu=atmega328p
    -DF_CPU=16000000UL
    -std=gnu11
    -Os
    -g
    -Wall -Wextra -Werror
    ${CMAKE_CURRENT_SOURCE_DIR}/test_firmware.c
    -o ${PW_EMU_TEST_FIRMWARE}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/test_firmware.c
  VERBATIM
)
add_custom_target(pw_emu_test_firmware ALL DEPENDS ${PW_EMU_TEST_FIRMWARE})

set(PW_EMU_TEST_FIRMWARE_MEGA2560 ${CMAKE_CURRENT_BINARY_DIR}/pw_emu_test_firmware_mega2560.elf)
add_custom_command(
  OUTPUT ${PW_EMU_TEST_FIRMWARE_MEGA2560}
  COMMAND ${AVR_GCC_EXECUTABLE}
    -mmcu=atmega2560
    -DF_CPU=16000000UL
    -std=gnu11
    -Os
    -g
    -Wall -Wextra -Werror
    ${CMAKE_CURRENT_SOURCE_DIR}/test_firmware_mega2560.c
    -o ${PW_EMU_TEST_FIRMWARE_MEGA2560}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/test_firmware_mega2560.c
  VERBATIM
)
add_custom_target(pw_emu_test_firmware_mega2560 ALL DEPENDS ${PW_EMU_TEST_FIRMWARE_MEGA2560})
