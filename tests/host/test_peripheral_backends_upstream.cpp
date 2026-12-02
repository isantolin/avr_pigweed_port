#include <cstddef>
#include <cstdint>

#include "Arduino.h"
#include "SPI.h"
#include "pw_analog_avr/analog_input.h"
#include "pw_digital_io_avr/digital_io.h"
#include "pw_spi_avr/initiator.h"

#include "pw_unit_test/framework.h"

namespace {

void TestAnalogInput() {
  pw_avr_bazel_test::analog_value[4] = 731;
  pw::analog::ArduinoAnalogInput input(4U, 1023);

  const auto limits = input.GetLimits();
  EXPECT_TRUE(limits.min == 0);
  EXPECT_TRUE(limits.max == 1023);

  const auto sample =
      input.TryReadUntil(pw::chrono::SystemClock::time_point{});
  EXPECT_TRUE(sample.ok());
  EXPECT_TRUE(sample.value() == 731);
}

void TestDigitalIo() {
  pw::digital_io::ArduinoDigitalIn input(9U, true);
  EXPECT_TRUE(input.Enable().ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[9] == INPUT_PULLUP);

  pw_avr_bazel_test::pin_value[9] = HIGH;
  const auto state = input.GetState();
  EXPECT_TRUE(state.ok());
  EXPECT_TRUE(state.value() == pw::digital_io::State::kActive);

  EXPECT_TRUE(input.Disable().ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[9] == INPUT);

  pw::digital_io::ArduinoDigitalOut output(
      10U, pw::digital_io::State::kActive);
  EXPECT_TRUE(output.Enable().ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[10] == OUTPUT);
  EXPECT_TRUE(pw_avr_bazel_test::pin_value[10] == HIGH);
  EXPECT_TRUE(output.SetState(pw::digital_io::State::kInactive).ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_value[10] == LOW);

  // A read-only observation must not change the pin's output mode or latch.
  pw_avr_bazel_test::pin_mode[11] = OUTPUT;
  pw_avr_bazel_test::pin_value[11] = HIGH;
  pw::digital_io::ArduinoDigitalIn observation(11U, false, false);
  EXPECT_TRUE(observation.Enable().ok());
  const auto observed = observation.GetState();
  EXPECT_TRUE(observed.ok());
  EXPECT_TRUE(observed.value() == pw::digital_io::State::kActive);
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[11] == OUTPUT);
  EXPECT_TRUE(pw_avr_bazel_test::pin_value[11] == HIGH);

  // InOut can operate on a pin whose direction is owned by another layer.
  // SetState may update the output latch, but must not silently reconfigure it.
  pw_avr_bazel_test::pin_mode[13] = INPUT_PULLUP;
  pw_avr_bazel_test::pin_value[13] = HIGH;
  pw::digital_io::ArduinoDigitalInOut shared_pin(
      13U, true, pw::digital_io::State::kInactive, false);
  EXPECT_TRUE(shared_pin.Enable().ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[13] == INPUT_PULLUP);
  EXPECT_TRUE(shared_pin.SetState(pw::digital_io::State::kInactive).ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[13] == INPUT_PULLUP);
  EXPECT_TRUE(pw_avr_bazel_test::pin_value[13] == LOW);
  EXPECT_TRUE(shared_pin.Disable().ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[13] == INPUT_PULLUP);
}

void TestSpi() {
  pw::spi::ArduinoInitiator spi(2000000U, 50U);
  const pw::spi::Config config{
      .polarity = pw::spi::ClockPolarity::kActiveLow,
      .phase = pw::spi::ClockPhase::kFallingEdge,
      .bits_per_word = pw::spi::BitsPerWord(8),
      .bit_order = pw::spi::BitOrder::kLsbFirst,
  };

  EXPECT_TRUE(spi.Configure(config).ok());
  spi.Begin();
  EXPECT_TRUE(spi.IsInitialized());
  EXPECT_TRUE(SPI.begun);

  const std::byte tx[] = {std::byte{0x12}, std::byte{0x34}};
  std::byte rx[2]{};
  SPI.rx_feed = {0xA1U, 0xB2U};
  SPI.rx_index = 0U;

  EXPECT_TRUE(spi.WriteRead(tx, rx).ok());
  EXPECT_TRUE(SPI.last_settings.clock_hz == 2000000U);
  EXPECT_TRUE(SPI.last_settings.bit_order == LSBFIRST);
  EXPECT_TRUE(SPI.last_settings.data_mode == SPI_MODE3);
  EXPECT_TRUE(SPI.tx_log.size() == 2U);
  EXPECT_TRUE(SPI.tx_log[0] == 0x12U);
  EXPECT_TRUE(SPI.tx_log[1] == 0x34U);
  EXPECT_TRUE(rx[0] == std::byte{0xA1});
  EXPECT_TRUE(rx[1] == std::byte{0xB2});
  EXPECT_TRUE(!SPI.in_transaction);

  pw::spi::NoOpChipSelector no_op;
  EXPECT_TRUE(no_op.SetActive(true).ok());
  pw::spi::ArduinoChipSelector selector(12U, true);
  EXPECT_TRUE(selector.SetActive(true).ok());
  EXPECT_TRUE(pw_avr_bazel_test::pin_mode[12] == OUTPUT);
  EXPECT_TRUE(pw_avr_bazel_test::pin_value[12] == LOW);

  spi.End();
  EXPECT_TRUE(!spi.IsInitialized());
  EXPECT_TRUE(!SPI.begun);
}

}  // namespace

TEST(PeripheralBackends, Regression) {
  TestAnalogInput();
  TestDigitalIo();
  TestSpi();
}
