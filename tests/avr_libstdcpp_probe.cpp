// Compile/link regression for the real avr-libstdcpp headers and sources.
// This deliberately uses only fixed-capacity storage: STL availability must
// not silently introduce heap allocation into the production AVR runtime.
#include <algorithm>
#include <cstdarg>
#include <array>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <utility>

#include <cstddef>
#include <cstdint>
#include <cstdio>

static_assert(std::is_same_v<std::remove_cv_t<const std::uint16_t>,
                             std::uint16_t>);
static_assert(std::numeric_limits<std::uint16_t>::max() == 65535U);

static int FormatV(char* buffer, std::size_t size, const char* format, ...) {
  va_list args;
  va_start(args, format);
  const int result = std::vsnprintf(buffer, size, format, args);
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

  const std::uint16_t moved = std::move(values[2]);
  return values[0] == 100 && values[1] == 200 && moved == 300 && total == 6
             ? 0
             : 1;
}
