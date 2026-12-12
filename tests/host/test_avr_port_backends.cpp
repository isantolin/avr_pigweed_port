#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

#include "Arduino.h"
#include "Stream.h"
#include "pw_stream_avr/arduino_stream.h"
#include "SPI.h"
#include "avr_uart_stream.h"
#include "pw_analog_avr/analog_input.h"
#include "pw_chrono/system_clock.h"
#include "pw_chrono/system_timer.h"
#include "pw_chrono_mcu/system_clock_avr.h"
#include "pw_chrono_cooperative/system_timer.h"
#include "pw_chrono_mcu/monotonic_counter.h"
#include "pw_digital_io_avr/digital_io.h"
#include "pw_function/function.h"
#include "pw_spi_avr/initiator.h"

#include "pw_unit_test/framework.h"

extern "C" unsigned long millis(void) {
  return pw_avr_bazel_test::now_ms;
}

namespace {
bool g_system_timer_fired = false;
uint64_t g_system_timer_deadline_ms = 0U;
pw::chrono::SystemTimer* g_rearming_timer = nullptr;
size_t g_rearm_callback_count = 0U;
size_t g_recursive_poll_result = 0U;

void OnSystemTimerExpiry(pw::chrono::SystemClock::time_point deadline) {
  g_system_timer_fired = true;
  g_system_timer_deadline_ms =
      static_cast<uint64_t>(deadline.time_since_epoch().count());
}

void RearmTimerFromCallback(pw::chrono::SystemClock::time_point) {
  ++g_rearm_callback_count;
  g_recursive_poll_result = pw::chrono::cooperative::PollSystemTimers();
  if (g_rearm_callback_count == 1U && g_rearming_timer != nullptr) {
    g_rearming_timer->InvokeAt(pw::chrono::SystemClock::now());
  }
}
}  // namespace

extern "C" {
#define DECLARE_ATOMIC_SHIM(SIZE, TYPE)                                        \
  TYPE __atomic_load_##SIZE(const volatile void*, int);                        \
  void __atomic_store_##SIZE(volatile void*, TYPE, int);                       \
  TYPE __atomic_exchange_##SIZE(volatile void*, TYPE, int);                    \
  TYPE __atomic_fetch_add_##SIZE(volatile void*, TYPE, int);                   \
  TYPE __atomic_fetch_sub_##SIZE(volatile void*, TYPE, int);                   \
  TYPE __atomic_fetch_and_##SIZE(volatile void*, TYPE, int);                   \
  TYPE __atomic_fetch_or_##SIZE(volatile void*, TYPE, int);                    \
  TYPE __atomic_fetch_xor_##SIZE(volatile void*, TYPE, int);                   \
  TYPE __atomic_add_fetch_##SIZE(volatile void*, TYPE, int);                   \
  TYPE __atomic_sub_fetch_##SIZE(volatile void*, TYPE, int);                   \
  TYPE __atomic_and_fetch_##SIZE(volatile void*, TYPE, int);                   \
  TYPE __atomic_or_fetch_##SIZE(volatile void*, TYPE, int);                    \
  TYPE __atomic_xor_fetch_##SIZE(volatile void*, TYPE, int);                   \
  bool __atomic_compare_exchange_##SIZE(                                       \
      volatile void*, void*, TYPE, bool, int, int);

DECLARE_ATOMIC_SHIM(1, uint8_t)
DECLARE_ATOMIC_SHIM(2, uint16_t)
DECLARE_ATOMIC_SHIM(4, uint32_t)
#undef DECLARE_ATOMIC_SHIM

bool pw_avr_atomic_test_and_set(volatile void*, int)
    __asm__("__atomic_test_and_set");
void pw_avr_atomic_clear(volatile void*, int) __asm__("__atomic_clear");
}  // extern "C"

template <typename T>
void VerifyAtomicShimWidth(
    T (*load_fn)(const volatile void*, int),
    void (*store_fn)(volatile void*, T, int),
    T (*exchange_fn)(volatile void*, T, int),
    T (*fetch_add_fn)(volatile void*, T, int),
    T (*fetch_sub_fn)(volatile void*, T, int),
    T (*fetch_and_fn)(volatile void*, T, int),
    T (*fetch_or_fn)(volatile void*, T, int),
    T (*fetch_xor_fn)(volatile void*, T, int),
    T (*add_fetch_fn)(volatile void*, T, int),
    T (*sub_fetch_fn)(volatile void*, T, int),
    T (*and_fetch_fn)(volatile void*, T, int),
    T (*or_fetch_fn)(volatile void*, T, int),
    T (*xor_fetch_fn)(volatile void*, T, int),
    bool (*cas_fn)(volatile void*, void*, T, bool, int, int)) {
  volatile T cell = 0;
  store_fn(&cell, static_cast<T>(10), 0);
  EXPECT_TRUE(load_fn(&cell, 0) == static_cast<T>(10));
  EXPECT_TRUE(exchange_fn(&cell, static_cast<T>(25), 0) == static_cast<T>(10));
  EXPECT_TRUE(load_fn(&cell, 0) == static_cast<T>(25));

  EXPECT_TRUE(fetch_add_fn(&cell, static_cast<T>(5), 0) == static_cast<T>(25));
  EXPECT_TRUE(fetch_sub_fn(&cell, static_cast<T>(10), 0) == static_cast<T>(30));
  EXPECT_TRUE(fetch_or_fn(&cell, static_cast<T>(0x0F), 0) == static_cast<T>(20));
  EXPECT_TRUE(fetch_and_fn(&cell, static_cast<T>(0x07), 0) == static_cast<T>(0x1F));
  EXPECT_TRUE(fetch_xor_fn(&cell, static_cast<T>(0x05), 0) == static_cast<T>(0x07));
  EXPECT_TRUE(load_fn(&cell, 0) == static_cast<T>(0x02));

  EXPECT_TRUE(add_fetch_fn(&cell, static_cast<T>(8), 0) == static_cast<T>(10));
  EXPECT_TRUE(sub_fetch_fn(&cell, static_cast<T>(3), 0) == static_cast<T>(7));
  EXPECT_TRUE(or_fetch_fn(&cell, static_cast<T>(0x10), 0) == static_cast<T>(0x17));
  EXPECT_TRUE(and_fetch_fn(&cell, static_cast<T>(0x0F), 0) == static_cast<T>(0x07));
  EXPECT_TRUE(xor_fetch_fn(&cell, static_cast<T>(0x03), 0) == static_cast<T>(0x04));

  T expected = static_cast<T>(0x04);
  EXPECT_TRUE(cas_fn(&cell, &expected, static_cast<T>(0x42), true, 0, 0));
  EXPECT_TRUE(load_fn(&cell, 0) == static_cast<T>(0x42));
  EXPECT_TRUE(expected == static_cast<T>(0x04));

  expected = static_cast<T>(0x01);
  EXPECT_TRUE(!cas_fn(&cell, &expected, static_cast<T>(0x99), false, 0, 0));
  EXPECT_TRUE(expected == static_cast<T>(0x42));
  EXPECT_TRUE(load_fn(&cell, 0) == static_cast<T>(0x42));
}

TEST(ChronoMcu, Counter32ExtenderRollover) {
  pw::chrono::mcu::Counter32Extender counter;
  EXPECT_TRUE(counter.Update(0xFFFFFFFEU) == 0xFFFFFFFEULL);
  EXPECT_TRUE(counter.Update(0xFFFFFFFFU) == 0xFFFFFFFFULL);
  EXPECT_TRUE(counter.Update(0x00000001U) == 0x100000001ULL);
  EXPECT_TRUE(counter.Update(0x00000002U) == 0x100000002ULL);
}

TEST(AvrPortBackends, Regression) {
  // 1. Upstream pw::chrono::SystemTimer + production system_clock_avr.cpp:
  // deadline, 32-bit millis() rollover, StepMillis, cancellation, and dispatch.
  {
    pw_avr_bazel_test::now_ms = 0U;
    (void)pw_chrono_avr_GetMillis64();
    pw_avr_bazel_test::now_ms = 0xFFFFFFF0U;
    g_system_timer_fired = false;
    g_system_timer_deadline_ms = 0U;

    pw::chrono::SystemTimer timer(&OnSystemTimerExpiry);
    const auto deadline = pw::chrono::SystemClock::now() +
                          pw::chrono::SystemClock::duration(32);
    timer.InvokeAt(deadline);
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 0U);
    EXPECT_TRUE(!g_system_timer_fired);

    pw_avr_bazel_test::now_ms = 0xFFFFFFFEU;
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 0U);
    EXPECT_TRUE(!g_system_timer_fired);

    pw_avr_bazel_test::now_ms = 0x00000010U;  // wrapped past 0xFFFFFFFF
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 1U);
    EXPECT_TRUE(g_system_timer_fired);
    EXPECT_TRUE(g_system_timer_deadline_ms ==
           static_cast<uint64_t>(deadline.time_since_epoch().count()));

    g_system_timer_fired = false;
    timer.InvokeAfter(pw::chrono::SystemClock::duration(2));
    timer.Cancel();
    pw_chrono_avr_StepMillis(20U);
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 0U);
    EXPECT_TRUE(!g_system_timer_fired);
  }

  // A callback that re-arms itself is deferred to the next owner-loop
  // pass, and recursive polling from the callback is a harmless no-op.
  {
    g_rearm_callback_count = 0U;
    g_recursive_poll_result = 99U;
    pw::chrono::SystemTimer timer(&RearmTimerFromCallback);
    g_rearming_timer = &timer;
    timer.InvokeAt(pw::chrono::SystemClock::now());
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 1U);
    EXPECT_TRUE(g_rearm_callback_count == 1U);
    EXPECT_TRUE(g_recursive_poll_result == 0U);
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 1U);
    EXPECT_TRUE(g_rearm_callback_count == 2U);
    EXPECT_TRUE(g_recursive_poll_result == 0U);
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 0U);
    g_rearming_timer = nullptr;
  }

  // Destroyed timers must be unregistered; later polls must never invoke
  // callbacks through a stale NativeSystemTimer list entry.
  {
    g_system_timer_fired = false;
    for (uint32_t index = 0U; index < 16U; ++index) {
      pw::chrono::SystemTimer timer(&OnSystemTimerExpiry);
      timer.InvokeAfter(pw::chrono::SystemClock::duration(5 + index));
    }
    pw_chrono_avr_StepMillis(100U);
    EXPECT_TRUE(pw::chrono::cooperative::PollSystemTimers() == 0U);
    EXPECT_TRUE(!g_system_timer_fired);
  }

  // 2. pw_spi_avr: ArduinoInitiator + ChipSelectors
  {
    pw::spi::ArduinoInitiator spi(2000000U, 50U);
    EXPECT_TRUE(!spi.IsInitialized());

    const pw::spi::Config cfg{
        .polarity = pw::spi::ClockPolarity::kActiveLow,
        .phase = pw::spi::ClockPhase::kFallingEdge,
        .bits_per_word = pw::spi::BitsPerWord(8),
        .bit_order = pw::spi::BitOrder::kLsbFirst,
    };
    EXPECT_TRUE(spi.Configure(cfg).ok());

    const pw::spi::Config bad_cfg{
        .polarity = pw::spi::ClockPolarity::kActiveHigh,
        .phase = pw::spi::ClockPhase::kRisingEdge,
        .bits_per_word = pw::spi::BitsPerWord(16),
        .bit_order = pw::spi::BitOrder::kMsbFirst,
    };
    EXPECT_TRUE(spi.Configure(bad_cfg) == pw::Status::InvalidArgument());

    std::byte tx[3] = {std::byte{0x12}, std::byte{0x34}, std::byte{0x56}};
    std::byte rx[3] = {};
    EXPECT_TRUE(spi.WriteRead(tx, rx) == pw::Status::FailedPrecondition());

    spi.Begin();
    EXPECT_TRUE(spi.IsInitialized());
    EXPECT_TRUE(SPI.begun);
    SPI.tx_log.clear();
    SPI.rx_feed = {0xAA, 0xBB, 0xCC};
    SPI.rx_index = 0;

    EXPECT_TRUE(spi.WriteRead(tx, rx).ok());
    EXPECT_TRUE(SPI.last_settings.clock_hz == 2000000U);
    EXPECT_TRUE(SPI.last_settings.bit_order == LSBFIRST);
    EXPECT_TRUE(SPI.last_settings.data_mode == SPI_MODE3);
    EXPECT_TRUE(SPI.tx_log == (std::vector<uint8_t>{0x12, 0x34, 0x56}));
    EXPECT_TRUE(rx[0] == std::byte{0xAA});
    EXPECT_TRUE(rx[1] == std::byte{0xBB});
    EXPECT_TRUE(rx[2] == std::byte{0xCC});
    EXPECT_TRUE(!SPI.in_transaction);

    pw::spi::NoOpChipSelector noop_cs;
    EXPECT_TRUE(noop_cs.SetActive(true).ok());

    pw::spi::ArduinoChipSelector pin_cs(10, true);
    EXPECT_TRUE(pin_cs.SetActive(true).ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[10] == OUTPUT);
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[10] == LOW);
    EXPECT_TRUE(pin_cs.SetActive(false).ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[10] == HIGH);

    spi.End();
    EXPECT_TRUE(!spi.IsInitialized());
    EXPECT_TRUE(!SPI.begun);
  }

  // 3. pw_digital_io_avr: DigitalIn, DigitalOut, DigitalInOut
  {
    pw::digital_io::ArduinoDigitalIn din(4, true);
    EXPECT_TRUE(din.GetState().status() == pw::Status::FailedPrecondition());
    EXPECT_TRUE(din.Enable().ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[4] == INPUT_PULLUP);
    pw_avr_bazel_test::pin_value[4] = HIGH;
    auto s = din.GetState();
    EXPECT_TRUE(s.ok() && s.value() == pw::digital_io::State::kActive);
    EXPECT_TRUE(din.Disable().ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[4] == INPUT);

    pw::digital_io::ArduinoDigitalOut dout(5, pw::digital_io::State::kActive);
    EXPECT_TRUE(dout.SetState(pw::digital_io::State::kInactive) ==
           pw::Status::FailedPrecondition());
    EXPECT_TRUE(dout.Enable().ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[5] == OUTPUT);
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[5] == HIGH);
    EXPECT_TRUE(dout.SetState(pw::digital_io::State::kInactive).ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[5] == LOW);
    EXPECT_TRUE(dout.Disable().ok());

    pw::digital_io::ArduinoDigitalInOut dio(6, false,
                                            pw::digital_io::State::kInactive);
    EXPECT_TRUE(dio.Enable().ok());
    EXPECT_TRUE(dio.SetState(pw::digital_io::State::kActive).ok());
    auto dio_state = dio.GetState();
    EXPECT_TRUE(dio_state.ok() &&
           dio_state.value() == pw::digital_io::State::kActive);
  }

  // Observation-only reads must preserve the existing pin direction and latch.
  {
    pw_avr_bazel_test::pin_mode[9] = OUTPUT;
    pw_avr_bazel_test::pin_value[9] = HIGH;
    pw::digital_io::ArduinoDigitalIn input(9, false, false);
    EXPECT_TRUE(input.Enable().ok());
    const auto state = input.GetState();
    EXPECT_TRUE(state.ok() && state.value() == pw::digital_io::State::kActive);
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[9] == OUTPUT);
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[9] == HIGH);
    EXPECT_TRUE(input.Disable().ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[9] == OUTPUT);
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[9] == HIGH);

    pw_avr_bazel_test::pin_mode[10] = OUTPUT;
    pw_avr_bazel_test::pin_value[10] = LOW;
    pw::digital_io::ArduinoDigitalInOut input_output(
        10, false, pw::digital_io::State::kInactive, false);
    EXPECT_TRUE(input_output.Enable().ok());
    const auto input_output_state = input_output.GetState();
    EXPECT_TRUE(input_output_state.ok() &&
           input_output_state.value() == pw::digital_io::State::kInactive);
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[10] == OUTPUT);
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[10] == LOW);
    EXPECT_TRUE(input_output.Disable().ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[10] == OUTPUT);
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[10] == LOW);

    // Shared-pin InOut updates the output latch without taking mode ownership.
    pw_avr_bazel_test::pin_mode[13] = INPUT_PULLUP;
    pw_avr_bazel_test::pin_value[13] = HIGH;
    pw::digital_io::ArduinoDigitalInOut shared_pin(
        13, true, pw::digital_io::State::kInactive, false);
    EXPECT_TRUE(shared_pin.Enable().ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[13] == INPUT_PULLUP);
    EXPECT_TRUE(shared_pin.SetState(pw::digital_io::State::kInactive).ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[13] == INPUT_PULLUP);
    EXPECT_TRUE(pw_avr_bazel_test::pin_value[13] == LOW);
    EXPECT_TRUE(shared_pin.Disable().ok());
    EXPECT_TRUE(pw_avr_bazel_test::pin_mode[13] == INPUT_PULLUP);
  }

  // 4. pw_analog_avr: ArduinoAnalogInput
  {
    pw::analog::ArduinoAnalogInput ain(0, 1023);
    pw_avr_bazel_test::analog_value[0] = 512;
    auto limits = ain.GetLimits();
    EXPECT_TRUE(limits.min == 0 && limits.max == 1023);
    auto sample = static_cast<pw::analog::AnalogInput&>(ain).TryReadUntil(
        pw::chrono::SystemClock::now());
    EXPECT_TRUE(sample.ok() && sample.value() == 512);

    // Keep a second channel in the consolidated suite to verify pin selection.
    pw_avr_bazel_test::analog_value[4] = 731;
    pw::analog::ArduinoAnalogInput channel4(4, 1023);
    const auto channel4_sample = channel4.TryReadUntil(
        pw::chrono::SystemClock::now());
    EXPECT_TRUE(channel4_sample.ok() && channel4_sample.value() == 731);
  }

  // 5. pw_metric_avr: 1/2/4-byte __atomic_* and std::atomic_flag ABI shims
  {
    VerifyAtomicShimWidth<uint8_t>(
        __atomic_load_1, __atomic_store_1, __atomic_exchange_1,
        __atomic_fetch_add_1, __atomic_fetch_sub_1, __atomic_fetch_and_1,
        __atomic_fetch_or_1, __atomic_fetch_xor_1, __atomic_add_fetch_1,
        __atomic_sub_fetch_1, __atomic_and_fetch_1, __atomic_or_fetch_1,
        __atomic_xor_fetch_1, __atomic_compare_exchange_1);
    VerifyAtomicShimWidth<uint16_t>(
        __atomic_load_2, __atomic_store_2, __atomic_exchange_2,
        __atomic_fetch_add_2, __atomic_fetch_sub_2, __atomic_fetch_and_2,
        __atomic_fetch_or_2, __atomic_fetch_xor_2, __atomic_add_fetch_2,
        __atomic_sub_fetch_2, __atomic_and_fetch_2, __atomic_or_fetch_2,
        __atomic_xor_fetch_2, __atomic_compare_exchange_2);
    VerifyAtomicShimWidth<uint32_t>(
        __atomic_load_4, __atomic_store_4, __atomic_exchange_4,
        __atomic_fetch_add_4, __atomic_fetch_sub_4, __atomic_fetch_and_4,
        __atomic_fetch_or_4, __atomic_fetch_xor_4, __atomic_add_fetch_4,
        __atomic_sub_fetch_4, __atomic_and_fetch_4, __atomic_or_fetch_4,
        __atomic_xor_fetch_4, __atomic_compare_exchange_4);

    volatile uint8_t flag_cell = 0U;
    EXPECT_TRUE(!pw_avr_atomic_test_and_set(&flag_cell, 0));
    EXPECT_TRUE(flag_cell == 1U);
    EXPECT_TRUE(pw_avr_atomic_test_and_set(&flag_cell, 0));
    EXPECT_TRUE(flag_cell == 1U);
    pw_avr_atomic_clear(&flag_cell, 0);
    EXPECT_TRUE(flag_cell == 0U);
  }

  // 6. avr_uart_stream: U2X / UBRR baud-rate divisor selection
  {
    constexpr auto b115200 = avr_port::ComputeAvrUartBaud(16000000UL, 115200UL);
    static_assert(b115200.use_u2x && b115200.ubrr == 16U);
    EXPECT_TRUE(b115200.use_u2x && b115200.ubrr == 16U);

    constexpr auto b57600 = avr_port::ComputeAvrUartBaud(16000000UL, 57600UL);
    static_assert(!b57600.use_u2x && b57600.ubrr == 16U);
    EXPECT_TRUE(!b57600.use_u2x && b57600.ubrr == 16U);

    constexpr auto b9600 = avr_port::ComputeAvrUartBaud(16000000UL, 9600UL);
    static_assert(b9600.use_u2x && b9600.ubrr == 207U);

    constexpr auto b300 = avr_port::ComputeAvrUartBaud(16000000UL, 300UL);
    static_assert(!b300.use_u2x && b300.ubrr == 3332U);

    constexpr auto b2m = avr_port::ComputeAvrUartBaud(16000000UL, 2000000UL);
    static_assert(b2m.use_u2x && b2m.ubrr == 0U);

    constexpr auto b0 = avr_port::ComputeAvrUartBaud(16000000UL, 0UL);
    static_assert(b0.use_u2x && b0.ubrr == 0U);
    constexpr auto bmax = avr_port::ComputeAvrUartBaud(16000000UL, UINT32_MAX);
    static_assert(bmax.use_u2x && bmax.ubrr == 0U);
  }
}
