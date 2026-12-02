#include <array>
#include <cstddef>
#include <cstring>
#include <cstdint>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/sleep.h>
#include <utility>

#include "avr_uart_stream.h"
#include "pw_bytes/span.h"
#include "pw_function/function.h"
#include "pw_hdlc/decoder.h"
#include "pw_hdlc/rpc_channel.h"
#include "pw_metric/metric.h"
#include "pw_metric/metric_service_pwpb.h"
#include "pw_protobuf/decoder.h"
#include "pw_rpc/client.h"
#include "pw_rpc/raw/client_reader_writer.h"
#include "pw_rpc/raw/server_reader_writer.h"
#include "pw_rpc/server.h"
#include "pw_span/span.h"
#include "pw_status/status.h"
#include "pw_stream/stream.h"
#include "tests/rpc_probe.raw_rpc.pb.h"

namespace {

constexpr uint64_t kHdlcAddress = 1;
constexpr uint32_t kRpcChannelId = 1;
constexpr size_t kHdlcDecoderBufferSize = 128;

void EmitProgress(char marker) {
  while (!(UCSR0A & (1 << UDRE0))) {}
  UDR0 = static_cast<uint8_t>(marker);
  while (!(UCSR0A & (1 << UDRE0))) {}
  UDR0 = static_cast<uint8_t>('\n');
}

void EmitResult(uint8_t failure_code) {
  avr_port::ConfigureAvrUsart0(115200UL, /*enable_rx=*/false);
  std::array<char, sizeof("PW_RPC_PROBE_FAIL_00\r\n")> failure_marker{
      "PW_RPC_PROBE_FAIL_00\r\n"};
  const size_t code_index = sizeof("PW_RPC_PROBE_FAIL_") - 1;
  failure_marker[code_index] = static_cast<char>('0' + (failure_code / 10U));
  failure_marker[code_index + 1] = static_cast<char>('0' + (failure_code % 10U));
  const char* marker =
      failure_code == 0 ? "PW_RPC_PROBE_PASS\r\n" : failure_marker.data();
  while (*marker != '\0') {
    while (!(UCSR0A & (1 << UDRE0))) {}
    UDR0 = static_cast<uint8_t>(*marker++);
  }
  while (!(UCSR0A & (1 << TXC0))) {}
  cli();
  sleep_enable();
  sleep_cpu();
}

std::array<std::byte, 3> expected_request{};
bool unary_response_ok = false;
bool unary_status_ok = false;
size_t unary_response_size = 0;
uint8_t unary_response_first = 0;
uint8_t unary_response_last = 0;
bool bidi_response_ok = false;
bool bidi_response_called = false;
size_t bidi_response_size = 0;
uint8_t bidi_response_middle = 0;
bool bidi_server_write_ok = false;

bool metric_walk_completed = false;
bool metric_walk_status_ok = false;
bool metric_walk_done = false;
uint32_t metric_walk_value = 0;
bool metric_get_received = false;
bool metric_get_completed = false;
bool metric_get_status_ok = false;
uint32_t metric_get_value = 0;

bool DecodeFirstMetricUint32(pw::ConstByteSpan response,
                             uint32_t* out_value,
                             bool* out_done) {
  pw::protobuf::Decoder resp_decoder(response);
  bool found_value = false;
  if (out_done != nullptr) {
    *out_done = false;
  }
  while (resp_decoder.Next().ok()) {
    const uint32_t field = resp_decoder.FieldNumber();
    if (field == 1u) {  // repeated Metric metrics = 1
      pw::ConstByteSpan metric_bytes;
      if (!resp_decoder.ReadBytes(&metric_bytes).ok()) return false;
      pw::protobuf::Decoder metric_decoder(metric_bytes);
      while (metric_decoder.Next().ok()) {
        if (metric_decoder.FieldNumber() == 4u) {  // uint32 as_int = 4
          if (!metric_decoder.ReadUint32(out_value).ok()) return false;
          found_value = true;
        }
      }
    } else if (field == 3u && out_done != nullptr) {  // bool done = 3
      bool done = false;
      if (!resp_decoder.ReadBool(&done).ok()) return false;
      *out_done = done;
    }
  }
  return found_value;
}

void OnMetricWalkCompleted(pw::ConstByteSpan response, pw::Status status) {
  metric_walk_completed = true;
  metric_walk_status_ok = status.ok();
  if (status.ok()) {
    (void)DecodeFirstMetricUint32(response, &metric_walk_value, &metric_walk_done);
  }
}

void OnMetricGetNext(pw::ConstByteSpan response) {
  metric_get_received = true;
  (void)DecodeFirstMetricUint32(response, &metric_get_value, nullptr);
}

void OnMetricGetCompleted(pw::Status status) {
  metric_get_completed = true;
  metric_get_status_ok = status.ok();
}

void OnUnaryResponse(pw::ConstByteSpan response, pw::Status status) {
  unary_status_ok = status.ok();
  unary_response_size = response.size();
  if (!response.empty()) {
    unary_response_first = static_cast<uint8_t>(response[0]);
    unary_response_last = static_cast<uint8_t>(response[response.size() - 1]);
  }
  unary_response_ok = unary_status_ok &&
                      response.size() == (expected_request.size()) &&
                      response[0] == expected_request[0] &&
                      response[2] == expected_request[2];
}

void OnBidiResponse(pw::ConstByteSpan response) {
  bidi_response_called = true;
  bidi_response_size = response.size();
  if (response.size() > 1) {
    bidi_response_middle = static_cast<uint8_t>(response[1]);
  }
  bidi_response_ok = response.size() == expected_request.size() &&
                     response[1] == expected_request[1];
}

class ProbeService final
    : public ::avr::port::rpc::pw_rpc::raw::RpcProbe::Service<ProbeService> {
 public:
  void Unary(pw::ConstByteSpan request,
             pw::rpc::RawUnaryResponder& responder) {
    unary_called_ = true;
    unary_request_size_ = request.size();
    (void)responder.Finish(request, pw::OkStatus());
  }

  void Bidi(pw::rpc::RawServerReaderWriter& stream) {
    bidi_stream_ = std::move(stream);
    bidi_stream_.set_on_next([this](pw::ConstByteSpan payload) {
      bidi_server_received_ = true;
      bidi_server_write_ok = bidi_stream_.Write(payload).ok();
    });
  }

  bool unary_called() const { return unary_called_; }
  size_t unary_request_size() const { return unary_request_size_; }
  bool bidi_server_received() const { return bidi_server_received_; }

 private:
  pw::rpc::RawServerReaderWriter bidi_stream_;
  bool unary_called_ = false;
  size_t unary_request_size_ = 0;
  bool bidi_server_received_ = false;
};

class HdlcLoopbackWriter final : public pw::stream::NonSeekableWriter {
 public:
  explicit HdlcLoopbackWriter(pw::rpc::Server& server)
      : server_(&server), decoder_(pw::ByteSpan(decoder_storage_.data(), decoder_storage_.size())) {}

  HdlcLoopbackWriter()
      : decoder_(pw::ByteSpan(decoder_storage_.data(), decoder_storage_.size())) {}

  void set_client(pw::rpc::Client& client) { client_ = &client; }

 private:
  pw::Status DoWrite(pw::ConstByteSpan data) override {
    for (std::byte byte : data) {
      auto frame = decoder_.Process(byte);
      if (frame.status() == pw::Status::Unavailable()) continue;
      if (!frame.ok()) return frame.status();
      if (frame->address() != kHdlcAddress) continue;
      if (server_ != nullptr) {
        EmitProgress('s');
        pw::Status status = server_->ProcessPacket(frame->data());
        EmitProgress('S');
        if (!status.ok()) return status;
      } else if (client_ != nullptr) {
        EmitProgress('c');
        pw::Status status = client_->ProcessPacket(frame->data());
        EmitProgress('C');
        if (!status.ok()) return status;
      } else {
        return pw::Status::FailedPrecondition();
      }
    }
    return pw::OkStatus();
  }

  pw::rpc::Server* server_ = nullptr;
  pw::rpc::Client* client_ = nullptr;
  std::array<std::byte, kHdlcDecoderBufferSize> decoder_storage_{};
  pw::hdlc::Decoder decoder_;
};
}  // namespace

int main() {
  avr_port::ConfigureAvrUsart0(115200UL, /*enable_rx=*/false);
  EmitProgress('0');
  uint8_t failure_code = 0;

  // Static storage keeps the nested client -> HDLC -> server -> HDLC ->
  // client dispatch stack within the SRAM budget of ATmega328P.
  static HdlcLoopbackWriter server_to_client_writer;
  static pw::hdlc::RpcChannelOutput server_output(
      server_to_client_writer, kHdlcAddress, "avr-server-hdlc");
  static std::array<pw::rpc::Channel, 1> server_channels = {{
      pw::rpc::Channel::Create<kRpcChannelId>(&server_output)}};
  static pw::rpc::Server server(pw::span<pw::rpc::Channel>(
      server_channels.data(), server_channels.size()));

  static ProbeService service;
  server.RegisterService(service);
  EmitProgress('1');

  PW_METRIC_GROUP_STATIC(probe_group, "rpc_probe");
  PW_METRIC_STATIC(probe_group, probe_counter, "hits", 0u);
  probe_counter.Set(40u);
  probe_counter.Increment(2u);
  static pw::metric::MetricList root_metrics;
  static pw::metric::GroupList root_groups;
  root_groups.push_front(probe_group);
  static pw::metric::MetricService metric_service(root_metrics, root_groups);
  server.RegisterService(metric_service);
  EmitProgress('2');

  static HdlcLoopbackWriter client_to_server_writer(server);
  static pw::hdlc::RpcChannelOutput client_output(
      client_to_server_writer, kHdlcAddress, "avr-client-hdlc");
  static std::array<pw::rpc::Channel, 1> client_channels = {{
      pw::rpc::Channel::Create<kRpcChannelId>(&client_output)}};
  static pw::rpc::Client client(pw::span<pw::rpc::Channel>(
      client_channels.data(), client_channels.size()));
  server_to_client_writer.set_client(client);

  using RawProbeClient = ::avr::port::rpc::pw_rpc::raw::RpcProbe::Client;
  static RawProbeClient raw_client(client, kRpcChannelId);

  const std::array<std::byte, 3> request = {
      std::byte{0x11}, std::byte{0x22}, std::byte{0x33}};
  expected_request = request;
  EmitProgress('3');
  auto unary_call = raw_client.Unary(pw::ConstByteSpan(request.data(), request.size()), OnUnaryResponse);
  (void)unary_call;
  EmitProgress('4');
  if (!service.unary_called()) failure_code = 1;
  if (failure_code == 0 &&
      service.unary_request_size() != request.size()) failure_code = static_cast<uint8_t>(10U + service.unary_request_size());
  if (failure_code == 0 && !unary_status_ok) failure_code = 7;
  if (failure_code == 0 &&
      unary_response_size != request.size()) failure_code = 8;
  if (failure_code == 0 &&
      (unary_response_first != static_cast<uint8_t>(request[0]) ||
       unary_response_last != static_cast<uint8_t>(request[2]))) failure_code = 9;

  EmitProgress('5');
  auto bidi_call = raw_client.Bidi();
  bidi_call.set_on_next(OnBidiResponse);
  if (!bidi_call.Write(pw::ConstByteSpan(request.data(), request.size())).ok() && failure_code == 0) failure_code = 4;
  if (!service.bidi_server_received() && failure_code == 0) failure_code = 5;
  if (!bidi_server_write_ok && failure_code == 0) failure_code = 6;
  if (!bidi_response_called && failure_code == 0) failure_code = 7;
  if (bidi_response_size != request.size() && failure_code == 0) failure_code = 8;
  if (bidi_response_middle != static_cast<uint8_t>(request[1]) &&
      failure_code == 0) failure_code = 9;
  EmitProgress('6');

  // Verify upstream pw::metric::MetricService::Walk and ::Get over HDLC/pw_rpc.
  using RawMetricClient = ::pw::metric::proto::pw_rpc::raw::MetricService::Client;
  static RawMetricClient metric_client(client, kRpcChannelId);
  auto walk_call = metric_client.Walk(
      pw::ConstByteSpan(), OnMetricWalkCompleted);
  (void)walk_call;
  EmitProgress('7');
  if (failure_code == 0 && !metric_walk_completed) failure_code = 20;
  if (failure_code == 0 && !metric_walk_status_ok) failure_code = 21;
  if (failure_code == 0 && !metric_walk_done) failure_code = 22;
  if (failure_code == 0 && metric_walk_value != 42u) failure_code = 23;

  auto get_call = metric_client.Get(
      pw::ConstByteSpan(), OnMetricGetNext, OnMetricGetCompleted);
  (void)get_call;
  EmitProgress('8');
  if (failure_code == 0 && !metric_get_received) failure_code = 24;
  if (failure_code == 0 && !metric_get_completed) failure_code = 25;
  if (failure_code == 0 && !metric_get_status_ok) failure_code = 26;
  if (failure_code == 0 && metric_get_value != 42u) failure_code = 27;

  // The RPC calls above traversed both HDLC encoders and decoders.
  EmitResult(failure_code);
  return failure_code == 0 ? 0 : 1;
}
