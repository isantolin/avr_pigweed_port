#include <array>
#include <optional>
#include <type_traits>

namespace {
constexpr std::array<unsigned, 4> kProbe{{1U, 2U, 3U, 4U}};
static_assert(std::is_trivially_copyable_v<decltype(kProbe)>);
static_assert(std::tuple_size_v<decltype(kProbe)> == 4U);

[[maybe_unused]] unsigned CrossCompileProbe(unsigned value) {
  const std::optional<unsigned> result{value + kProbe[0]};
  return result.value_or(0U);
}
}  // namespace
