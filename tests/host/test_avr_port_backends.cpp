#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

#include "Arduino.h"
#include "SPI.h"
#include "avr_uart_stream.h"
#include "pw_analog_avr/analog_input.h"
#include "pw_function/function.h"
#include "pw_chrono/system_clock.h"
#include "pw_chrono/system_timer.h"
#include "pw_chrono_avr/system_clock_avr.h"
#include "pw_chrono_avr/system_timer.h"
#include "pw_digital_io_avr/digital_io.h"
#include "pw_spi_avr/initiator.h"
#include "pw_transfer/cooperative_handler_registration.h"

extern "C" uint32_t pw_chrono_avr_GetMillis(void) {
  return host_stub::g_millis;
}

extern "C" uint64_t pw_chrono_avr_GetMillis64(void) {
  static uint32_t last_millis = 0U;
  static uint64_t high_word = 0U;
  static bool initialized = false;
  const uint32_t now = host_stub::g_millis;
  if (!initialized) {
    last_millis = now;
    initialized = true;
  } else if (now < last_millis) {
    high_word += (uint64_t{1} << 32U);
  }
  last_millis = now;
  return high_word | now;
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
  g_recursive_poll_result = pw::chrono::avr::PollSystemTimers();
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
  assert(load_fn(&cell, 0) == static_cast<T>(10));
  assert(exchange_fn(&cell, static_cast<T>(25), 0) == static_cast<T>(10));
  assert(load_fn(&cell, 0) == static_cast<T>(25));

  assert(fetch_add_fn(&cell, static_cast<T>(5), 0) == static_cast<T>(25));
  assert(fetch_sub_fn(&cell, static_cast<T>(10), 0) == static_cast<T>(30));
  assert(fetch_or_fn(&cell, static_cast<T>(0x0F), 0) == static_cast<T>(20));
  assert(fetch_and_fn(&cell, static_cast<T>(0x07), 0) == static_cast<T>(0x1F));
  assert(fetch_xor_fn(&cell, static_cast<T>(0x05), 0) == static_cast<T>(0x07));
  assert(load_fn(&cell, 0) == static_cast<T>(0x02));

  assert(add_fetch_fn(&cell, static_cast<T>(8), 0) == static_cast<T>(10));
  assert(sub_fetch_fn(&cell, static_cast<T>(3), 0) == static_cast<T>(7));
  assert(or_fetch_fn(&cell, static_cast<T>(0x10), 0) == static_cast<T>(0x17));
  assert(and_fetch_fn(&cell, static_cast<T>(0x0F), 0) == static_cast<T>(0x07));
  assert(xor_fetch_fn(&cell, static_cast<T>(0x03), 0) == static_cast<T>(0x04));

  T expected = static_cast<T>(0x04);
  assert(cas_fn(&cell, &expected, static_cast<T>(0x42), true, 0, 0));
  assert(load_fn(&cell, 0) == static_cast<T>(0x42));
  assert(expected == static_cast<T>(0x04));

  expected = static_cast<T>(0x01);
  assert(!cas_fn(&cell, &expected, static_cast<T>(0x99), false, 0, 0));
  assert(expected == static_cast<T>(0x42));
  assert(load_fn(&cell, 0) == static_cast<T>(0x42));
}

int main() {
  // 1. Upstream pw::chrono::SystemTimer: deadline, 32-bit clock rollover,
  // cancellation, and cooperative dispatch.
  {
    host_stub::g_millis = 0U;
    (void)pw_chrono_avr_GetMillis64();
    host_stub::g_millis = 0xFFFFFFF0U;
    g_system_timer_fired = false;
    g_system_timer_deadline_ms = 0U;

    pw::chrono::SystemTimer timer(&OnSystemTimerExpiry);
    const auto deadline = pw::chrono::SystemClock::now() +
                          pw::chrono::SystemClock::duration(32);
    timer.InvokeAt(deadline);
    assert(pw::chrono::avr::PollSystemTimers() == 0U);
    assert(!g_system_timer_fired);

    host_stub::g_millis = 0xFFFFFFFEU;
    assert(pw::chrono::avr::PollSystemTimers() == 0U);
    assert(!g_system_timer_fired);

    host_stub::g_millis = 0x00000010U;  // wrapped past 0xFFFFFFFF
    assert(pw::chrono::avr::PollSystemTimers() == 1U);
    assert(g_system_timer_fired);
    assert(g_system_timer_deadline_ms ==
           static_cast<uint64_t>(deadline.time_since_epoch().count()));

    g_system_timer_fired = false;
    timer.InvokeAfter(pw::chrono::SystemClock::duration(2));
    timer.Cancel();
    host_stub::g_millis += 20U;
    assert(pw::chrono::avr::PollSystemTimers() == 0U);
    assert(!g_system_timer_fired);
  }

  // A callback that re-arms itself is deferred to the next owner-loop
  // pass, and recursive polling from the callback is a harmless no-op.
  {
    g_rearm_callback_count = 0U;
    g_recursive_poll_result = 99U;
    pw::chrono::SystemTimer timer(&RearmTimerFromCallback);
    g_rearming_timer = &timer;
    timer.InvokeAt(pw::chrono::SystemClock::now());
    assert(pw::chrono::avr::PollSystemTimers() == 1U);
    assert(g_rearm_callback_count == 1U);
    assert(g_recursive_poll_result == 0U);
    assert(pw::chrono::avr::PollSystemTimers() == 1U);
    assert(g_rearm_callback_count == 2U);
    assert(g_recursive_poll_result == 0U);
    assert(pw::chrono::avr::PollSystemTimers() == 0U);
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
    host_stub::g_millis += 100U;
    assert(pw::chrono::avr::PollSystemTimers() == 0U);
    assert(!g_system_timer_fired);
  }

  // 2. pw_spi_avr: ArduinoInitiator + ChipSelectors
  {
    pw::spi::ArduinoInitiator spi(2000000U, 50U);
    assert(!spi.IsInitialized());

    const pw::spi::Config cfg{
        .polarity = pw::spi::ClockPolarity::kActiveLow,
        .phase = pw::spi::ClockPhase::kFallingEdge,
        .bits_per_word = pw::spi::BitsPerWord(8),
        .bit_order = pw::spi::BitOrder::kLsbFirst,
    };
    assert(spi.Configure(cfg).ok());

    const pw::spi::Config bad_cfg{
        .polarity = pw::spi::ClockPolarity::kActiveHigh,
        .phase = pw::spi::ClockPhase::kRisingEdge,
        .bits_per_word = pw::spi::BitsPerWord(16),
        .bit_order = pw::spi::BitOrder::kMsbFirst,
    };
    assert(spi.Configure(bad_cfg) == pw::Status::InvalidArgument());

    std::byte tx[3] = {std::byte{0x12}, std::byte{0x34}, std::byte{0x56}};
    std::byte rx[3] = {};
    assert(spi.WriteRead(tx, rx) == pw::Status::FailedPrecondition());

    spi.Begin();
    assert(spi.IsInitialized());
    SPI.tx_log.clear();
    SPI.rx_feed = {0xAA, 0xBB, 0xCC};
    SPI.rx_idx = 0;

    assert(spi.WriteRead(tx, rx).ok());
    assert(SPI.last_settings.clock_hz == 2000000U);
    assert(SPI.last_settings.bit_order == LSBFIRST);
    assert(SPI.last_settings.data_mode == SPI_MODE3);
    assert(SPI.tx_log == (std::vector<uint8_t>{0x12, 0x34, 0x56}));
    assert(rx[0] == std::byte{0xAA});
    assert(rx[1] == std::byte{0xBB});
    assert(rx[2] == std::byte{0xCC});

    pw::spi::NoOpChipSelector noop_cs;
    assert(noop_cs.SetActive(true).ok());

    pw::spi::ArduinoChipSelector pin_cs(10, true);
    assert(pin_cs.SetActive(true).ok());
    assert(host_stub::g_pin_mode[10] == OUTPUT);
    assert(host_stub::g_pin_val[10] == LOW);
    assert(pin_cs.SetActive(false).ok());
    assert(host_stub::g_pin_val[10] == HIGH);

    spi.End();
    assert(!spi.IsInitialized());
  }

  // 3. pw_digital_io_avr: DigitalIn, DigitalOut, DigitalInOut
  {
    pw::digital_io::ArduinoDigitalIn din(4, true);
    assert(din.GetState().status() == pw::Status::FailedPrecondition());
    assert(din.Enable().ok());
    assert(host_stub::g_pin_mode[4] == INPUT_PULLUP);
    host_stub::g_pin_val[4] = HIGH;
    auto s = din.GetState();
    assert(s.ok() && s.value() == pw::digital_io::State::kActive);
    assert(din.Disable().ok());
    assert(host_stub::g_pin_mode[4] == INPUT);

    pw::digital_io::ArduinoDigitalOut dout(5, pw::digital_io::State::kActive);
    assert(dout.SetState(pw::digital_io::State::kInactive) ==
           pw::Status::FailedPrecondition());
    assert(dout.Enable().ok());
    assert(host_stub::g_pin_mode[5] == OUTPUT);
    assert(host_stub::g_pin_val[5] == HIGH);
    assert(dout.SetState(pw::digital_io::State::kInactive).ok());
    assert(host_stub::g_pin_val[5] == LOW);
    assert(dout.Disable().ok());

    pw::digital_io::ArduinoDigitalInOut dio(6, false,
                                            pw::digital_io::State::kInactive);
    assert(dio.Enable().ok());
    assert(dio.SetState(pw::digital_io::State::kActive).ok());
    auto dio_state = dio.GetState();
    assert(dio_state.ok() &&
           dio_state.value() == pw::digital_io::State::kActive);
  }

  // Observation-only reads must preserve the existing pin direction and latch.
  {
    host_stub::g_pin_mode[9] = OUTPUT;
    host_stub::g_pin_val[9] = HIGH;
    pw::digital_io::ArduinoDigitalIn input(9, false, false);
    assert(input.Enable().ok());
    const auto state = input.GetState();
    assert(state.ok() && state.value() == pw::digital_io::State::kActive);
    assert(host_stub::g_pin_mode[9] == OUTPUT);
    assert(host_stub::g_pin_val[9] == HIGH);
    assert(input.Disable().ok());
    assert(host_stub::g_pin_mode[9] == OUTPUT);
    assert(host_stub::g_pin_val[9] == HIGH);

    host_stub::g_pin_mode[10] = OUTPUT;
    host_stub::g_pin_val[10] = LOW;
    pw::digital_io::ArduinoDigitalInOut input_output(
        10, false, pw::digital_io::State::kInactive, false);
    assert(input_output.Enable().ok());
    const auto input_output_state = input_output.GetState();
    assert(input_output_state.ok() &&
           input_output_state.value() == pw::digital_io::State::kInactive);
    assert(host_stub::g_pin_mode[10] == OUTPUT);
    assert(host_stub::g_pin_val[10] == LOW);
    assert(input_output.Disable().ok());
    assert(host_stub::g_pin_mode[10] == OUTPUT);
    assert(host_stub::g_pin_val[10] == LOW);
  }

  // 4. pw_analog_avr: ArduinoAnalogInput
  {
    pw::analog::ArduinoAnalogInput ain(0, 1023);
    host_stub::g_analog_val[0] = 512;
    auto limits = ain.GetLimits();
    assert(limits.min == 0 && limits.max == 1023);
    auto sample = static_cast<pw::analog::AnalogInput&>(ain).TryReadUntil(
        pw::chrono::SystemClock::now());
    assert(sample.ok() && sample.value() == 512);
  }

  // 5. pw_metric_avr: 1/2/4-byte __atomic_* shims (host test mode)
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
  }

  // 6. pw_transfer_avr: CooperativeHandlerRegistration lifecycle & drains
  {
    pw::transfer::Handler handler(0x42U);
    pw::transfer::TransferService service_a;
    pw::transfer::TransferService service_b;
    pw::transfer::TransferThread thread_a;
    pw::transfer::TransferThread thread_b;
    pw::transfer::CooperativeHandlerRegistration reg;

    assert(!reg.IsAttached());
    assert(!reg.IsAttachedTo(service_a));
    assert(!reg.DetachFrom(handler, service_a));
    reg.Detach(handler);  // no-op when detached

    // Failed registration must leave helper detached after draining.
    service_a.fail_next_register = true;
    assert(!reg.Attach(handler, service_a, thread_a));
    assert(!reg.IsAttached());
    assert(service_a.register_attempts == 1U);
    assert(thread_a.wait_count == 1U);

    // Successful attach drains before and after RegisterHandler.
    assert(reg.Attach(handler, service_a, thread_a));
    assert(reg.IsAttached());
    assert(reg.IsAttachedTo(service_a));
    assert(!reg.IsAttachedTo(service_b));
    assert(service_a.registered.size() == 1U);
    assert(thread_a.wait_count == 3U);

    // Re-attaching to the same service is an idempotent no-op.
    assert(reg.Attach(handler, service_a, thread_a));
    assert(service_a.register_attempts == 2U);
    assert(thread_a.wait_count == 3U);

    // DetachFrom with a different service does nothing.
    assert(!reg.DetachFrom(handler, service_b));
    assert(reg.IsAttachedTo(service_a));

    // Re-attaching to service_b detaches from service_a (draining thread_a
    // before & after UnregisterHandler) and attaches to service_b.
    assert(reg.Attach(handler, service_b, thread_b));
    assert(reg.IsAttachedTo(service_b));
    assert(service_a.registered.empty());
    assert(service_a.unregister_attempts == 1U);
    assert(thread_a.wait_count == 5U);
    assert(service_b.registered.size() == 1U);
    assert(thread_b.wait_count == 2U);

    // DetachFrom matching service detaches cleanly and is idempotent.
    assert(reg.DetachFrom(handler, service_b));
    assert(!reg.IsAttached());
    assert(service_b.registered.empty());
    assert(thread_b.wait_count == 4U);
    assert(!reg.DetachFrom(handler, service_b));
  }

  // 7. avr_uart_stream: U2X / UBRR baud-rate divisor selection
  {
    // 16 MHz @ 115200 bps must use U2X=1 and UBRR=16 (117647 bps, +2.12% error)
    // instead of 16x UBRR=7 (125000 bps, +8.51% error).
    constexpr auto b115200 = avr_port::ComputeAvrUartBaud(16000000UL, 115200UL);
    static_assert(b115200.use_u2x && b115200.ubrr == 16U);
    assert(b115200.use_u2x && b115200.ubrr == 16U);

    // Arduino compatibility rule: 57600 bps @ 16 MHz uses U2X=0, UBRR=16.
    constexpr auto b57600 = avr_port::ComputeAvrUartBaud(16000000UL, 57600UL);
    static_assert(!b57600.use_u2x && b57600.ubrr == 16U);
    assert(!b57600.use_u2x && b57600.ubrr == 16U);

    constexpr auto b9600 = avr_port::ComputeAvrUartBaud(16000000UL, 9600UL);
    static_assert(b9600.use_u2x && b9600.ubrr == 207U);

    // Very low baud rates exceeding 12-bit UBRR (4095) in U2X fall back to 16x.
    constexpr auto b300 = avr_port::ComputeAvrUartBaud(16000000UL, 300UL);
    static_assert(!b300.use_u2x && b300.ubrr == 3332U);

    // Max 2 Mbps @ 16 MHz in U2X mode -> UBRR=0.
    constexpr auto b2m = avr_port::ComputeAvrUartBaud(16000000UL, 2000000UL);
    static_assert(b2m.use_u2x && b2m.ubrr == 0U);

    // Zero / out-of-range baud rates never divide by zero or overflow uint32_t.
    constexpr auto b0 = avr_port::ComputeAvrUartBaud(16000000UL, 0UL);
    static_assert(b0.use_u2x && b0.ubrr == 0U);
    constexpr auto bmax = avr_port::ComputeAvrUartBaud(16000000UL, UINT32_MAX);
    static_assert(bmax.use_u2x && bmax.ubrr == 0U);
  }

  std::cout << "[PASSED] All avr_pigweed_port host backend tests passed!\n";
  return 0;
}
