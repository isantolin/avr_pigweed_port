// Compile/link regression for the real avr-libstdcpp C++20 headers and sources.
// This deliberately uses only fixed-capacity storage: STL availability must
// not silently introduce heap allocation into the production AVR runtime.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <stdio.h>

static_assert(std::is_same_v<std::remove_cv_t<const std::uint16_t>,
                             std::uint16_t>);
static_assert(std::numeric_limits<std::uint16_t>::max() == 65535U);
static_assert(std::endian::native == std::endian::little);
static_assert(std::is_same_v<std::array<std::uint8_t, 4>::value_type,
                             std::uint8_t>);

static int FormatV(char* buffer, std::size_t size, const char* format, ...) {
  va_list args;
  va_start(args, format);
  const int result = ::vsnprintf(buffer, size, format, args);
  va_end(args);
  return result;
}

int main() {
  std::array<char, 4> formatted{};
  const int formatted_size =
      FormatV(formatted.data(), formatted.size(), "%u", 123U);
  if (formatted_size != 3 || formatted[0] != '1' || formatted[1] != '2' ||
      formatted[2] != '3' || formatted[3] != '\0') {
    return 2;
  }

  std::array<std::uint16_t, 4> values{{400, 100, 300, 200}};
  std::sort(values.begin(), values.end());

  const std::initializer_list<std::uint8_t> seeds{1, 2, 3};
  std::uint8_t total = 0;
  for (std::uint8_t value : seeds) {
    total = static_cast<std::uint8_t>(total + value);
  }

  constexpr std::array<std::uint8_t, 4> bytes{1, 2, 3, 4};
  constexpr std::string_view text{"avr-libstdcpp"};
  std::optional<std::uint8_t> opt_val{bytes[1]};
  const std::uint8_t prev_opt = std::exchange(*opt_val, bytes[2]);

  const std::uint16_t moved = std::move(values[2]);
  return values[0] == 100 && values[1] == 200 && moved == 300 && total == 6 &&
                 prev_opt == 2 && *opt_val == 3 && text.size() == 13
             ? 0
             : 1;
}
