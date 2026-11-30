#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(std::is_same_v<std::remove_cv_t<const volatile std::uint16_t>,
                             std::uint16_t>);

int main() {
  constexpr std::array<std::uint8_t, 4> values{{1, 2, 3, 4}};
  constexpr std::string_view text = "avr-libstdcpp";
  std::optional<std::uint8_t> selected = values[2];
  std::function<std::uint8_t(std::uint8_t)> transform =
      [](std::uint8_t value) { return static_cast<std::uint8_t>(value + 1); };
  std::vector<std::uint8_t> dynamic_values;
  dynamic_values.push_back(transform(*selected));
  return (text.size() == 13 && dynamic_values.size() == 1 &&
          dynamic_values[0] == 4 && std::move(dynamic_values).size() == 1)
             ? 0
             : 1;
}
