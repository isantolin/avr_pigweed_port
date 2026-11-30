// Compile/link regression for the real avr-libstdcpp headers and sources.
// This deliberately uses only fixed-capacity storage: STL availability must
// not silently introduce heap allocation into the production AVR runtime.
#include <algorithm>
#include <array>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <utility>

#include <stdint.h>

static_assert(std::is_same_v<std::remove_cv_t<const uint16_t>, uint16_t>);
static_assert(std::numeric_limits<uint16_t>::max() == 65535U);

int main() {
  std::array<uint16_t, 4> values{{400, 100, 300, 200}};
  std::sort(values.begin(), values.end());

  constexpr std::initializer_list<uint8_t> seeds{1, 2, 3};
  uint8_t total = 0;
  for (uint8_t value : seeds) {
    total = static_cast<uint8_t>(total + value);
  }

  const uint16_t moved = std::move(values[2]);
  return values[0] == 100 && values[1] == 200 && moved == 300 && total == 6
             ? 0
             : 1;
}
