#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

static_assert(sizeof(std::uint8_t) == 1);
static_assert(sizeof(std::uint16_t) == 2);
static_assert(std::is_same_v<std::remove_cv_t<const std::uint16_t>, std::uint16_t>);
static_assert(std::tuple_size_v<std::array<std::uint8_t, 4>> == 4);
static_assert(std::string_view("avr").size() == 3);

int main() {
  constexpr std::array<std::uint8_t, 4> bytes{1, 2, 3, 4};
  std::optional<std::uint16_t> value{42};
  const std::string_view text = "Pigweed AVR";
  auto moved = std::move(value);
  return bytes[2] == 3 && moved.has_value() && *moved == 42 &&
                 text.substr(0, 7) == "Pigweed"
             ? 0
             : 1;
}
