#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

using ByteVector = std::vector<std::uint8_t>;

static_assert(std::is_same_v<ByteVector::value_type, std::uint8_t>);
static_assert(std::is_same_v<std::array<std::uint8_t, 4>::value_type,
                             std::uint8_t>);

int main() {
  constexpr std::array<std::uint8_t, 4> bytes{1, 2, 3, 4};
  constexpr std::string_view text{"avr-libstdcpp"};
  std::optional<std::uint8_t> value{bytes[1]};
  const std::uint8_t previous = std::exchange(*value, bytes[2]);

  // Verify the dynamic container's type declaration without invoking its
  // allocator or introducing operator new/delete into the AVR probe.
  return previous == 2 && *value == 3 && text.size() == 13 ? 0 : 1;
}
