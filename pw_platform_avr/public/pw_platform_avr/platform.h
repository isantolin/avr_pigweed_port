#pragma once

#include <stddef.h>
#include <stdint.h>

namespace pw::platform::avr {

// Arduino-core bindings not currently provided by an upstream Pigweed AVR
// backend. These functions are deliberately limited to MCU primitives;
// application policy and protocol identity stay in the consuming product.
void WatchdogKick();
void InitWatchdog(bool enabled);

uint32_t GetFreeMemory();
void InitStackCanary(uint32_t canary);
bool CheckStackBoundary(uint32_t canary);
bool RunSramScratchProbe();

uint8_t DigitalPinCount();
bool HasHardwareSerial1();
size_t CopyBoardName(char* destination, size_t capacity);

// ATmega2560 bootloader entry is a board/MCU-specific reset primitive.
[[noreturn]] void EnterAtmega2560Bootloader();

}  // namespace pw::platform::avr
