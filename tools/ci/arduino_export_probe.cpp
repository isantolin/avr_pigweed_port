#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <utility>

#include "PigweedAVR.h"
#include "pw_assert/assert.h"
#include "pw_assert/check.h"

namespace {

class NullWriter final : public pw::stream::NonSeekableWriter {
 private:
  pw::Status DoWrite(pw::ConstByteSpan) override { return pw::OkStatus(); }
};

}  // namespace

int main() {
  static_assert(std::is_same_v<std::remove_cv_t<const std::uint16_t>,
                             std::uint16_t>);
  static_assert(std::numeric_limits<std::uint16_t>::max() == 65535U);
  std::array<std::uint16_t, 3> std_values{{300, 100, 200}};
  std::sort(std_values.begin(), std_values.end());
  const std::initializer_list<std::uint8_t> std_seeds{1, 2, 3};
  std::uint8_t std_total = 0;
  for (std::uint8_t value : std_seeds) {
    std_total = static_cast<std::uint8_t>(std_total + value);
  }
  const std::uint16_t std_moved = std::move(std_values[2]);
  if (std_values[0] != 100 || std_values[1] != 200 ||
      std_moved != 300 || std_total != 6) {
    return 1;
  }
  // Compile both upstream assertion facades against the exported AVR backend.
  PW_ASSERT(true);
  PW_CHECK(true);
  PW_LOG_INFO("arduino-export-probe");
  pw::chrono::SystemTimer timer(
      [](pw::chrono::SystemClock::time_point) {});
  timer.Cancel();
  std::byte chunk_storage[128] {};
  std::byte encode_storage[128] {};
  pw::transfer::Thread<1, 1> transfer_thread{
      pw::ByteSpan(chunk_storage), pw::ByteSpan(encode_storage)};

  NullWriter writer;
  pw::hdlc::RpcChannelOutput output(writer, 1, "arduino-export-probe");
  pw::rpc::Channel channels[1] = {
      pw::rpc::Channel::Create<1>(&output)};
  pw::rpc::Server server(
      pw::span<pw::rpc::Channel>(channels, (sizeof(channels) / sizeof(channels[0]))));
  pw::rpc::Client client(
      pw::span<pw::rpc::Channel>(channels, (sizeof(channels) / sizeof(channels[0]))));

  pw::transfer::TransferService service(transfer_thread, 256);
  server.RegisterService(service);
  pw::transfer::Client transfer_client(client, 1, transfer_thread, 256);
  (void)transfer_client;

  PW_METRIC_GROUP_STATIC(probe_group, "probe");
  PW_METRIC_STATIC(probe_group, probe_hits, "hits", 0u);
  probe_hits.Increment();
  pw::metric::MetricList root_metrics;
  pw::metric::GroupList root_groups;
  root_groups.push_front(probe_group);
  pw::metric::MetricService metric_service(root_metrics, root_groups);
  server.RegisterService(metric_service);
  return 0;
}
