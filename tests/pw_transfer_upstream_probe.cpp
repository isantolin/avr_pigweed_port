#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>
#include <avr/sleep.h>

#include "avr_uart_stream.h"
#include "pw_bytes/span.h"
#include "pw_chrono/system_clock.h"
#include "pw_chrono_avr/system_clock_avr.h"
#include "pw_hdlc/decoder.h"
#include "pw_hdlc/rpc_channel.h"
#include "pw_rpc/client.h"
#include "pw_rpc/server.h"
#include "pw_status/status.h"
#include "pw_stream/memory_stream.h"
#include "pw_transfer/client.h"
#include "pw_transfer/cooperative_handler_registration.h"
#include "pw_transfer/internal/config.h"
#include "pw_transfer/handler.h"
#include "pw_transfer/internal/event.h"
#include "pw_transfer/transfer.h"

namespace {

constexpr uint64_t kHdlcAddress = 1;
constexpr uint32_t kRpcChannelId = 1;
constexpr uint32_t kReadResourceId = 0x1234;
constexpr uint32_t kWriteResourceId = 0x5678;
constexpr uint32_t kCancelResourceId = 0x1235;
constexpr uint32_t kRetryResourceId = 0x1236;
constexpr uint32_t kTimeoutResourceId = 0x1237;
constexpr uint32_t kRegistrationResourceId = 0x1238;
constexpr size_t kHdlcDecoderBufferSize = 96;

bool first_callback_called = false;
bool duplicate_rejected = false;
bool read_complete = false;
bool write_complete = false;
bool cancel_complete = false;
bool retry_complete = false;
bool timeout_complete = false;
uint8_t g_pump_failure_reason = 0;
size_t g_client_to_server_frames = 0;
size_t g_server_to_client_frames = 0;
size_t g_server_process_packets = 0;
uint8_t g_server_process_status = 0;
bool g_timeout_trace = false;
pw::Status read_completion_status = pw::Status::Unknown();
pw::Status write_completion_status = pw::Status::Unknown();
pw::Status cancel_completion_status = pw::Status::Unknown();
pw::Status retry_completion_status = pw::Status::Unknown();
pw::Status timeout_completion_status = pw::Status::Unknown();

pw::transfer::TransferThread* g_resource_status_thread = nullptr;

void OnDuplicateResourceStatus(
    pw::Status status,
    const pw::transfer::internal::ResourceStatus&) {
  duplicate_rejected = status == pw::Status::Unavailable();
}

void OnFirstResourceStatus(
    pw::Status status,
    const pw::transfer::internal::ResourceStatus&) {
  first_callback_called = status == pw::Status::NotFound();
  // Re-enter while the first callback is still staged. The single-in-flight
  // guard must reject this nested lookup rather than overwrite its callback.
  if (g_resource_status_thread != nullptr) {
    g_resource_status_thread->EnqueueResourceEvent(
        0x999A, OnDuplicateResourceStatus);
  }
}

void OnReadComplete(pw::Status status) {
  read_completion_status = status;
  read_complete = true;
}

void OnWriteComplete(pw::Status status) {
  write_completion_status = status;
  write_complete = true;
}


void OnCancelComplete(pw::Status status) {
  cancel_completion_status = status;
  cancel_complete = true;
}

void OnRetryComplete(pw::Status status) {
  retry_completion_status = status;
  retry_complete = true;
}

void OnTimeoutComplete(pw::Status status) {
  timeout_completion_status = status;
  timeout_complete = true;
}

void MarkFailure(bool& success, uint8_t& failure_code, uint8_t code) {
  success = false;
  if (failure_code == 0) failure_code = code;
}

void InitializeUart() {
  avr_port::ConfigureAvrUsart0(115200UL, /*enable_rx=*/false);
}

void EmitProgress(char marker) {
  while (!(UCSR0A & (1 << UDRE0))) {}
  UDR0 = static_cast<uint8_t>(marker);
  while (!(UCSR0A & (1 << UDRE0))) {}
  UDR0 = static_cast<uint8_t>('\n');
}

void EmitHex32(uint32_t value) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  for (int shift = 28; shift >= 0; shift -= 4) {
    EmitProgress(kHex[(value >> shift) & 0x0FU]);
  }
}

void EmitResult(bool success, uint8_t failure_code) {
  InitializeUart();
  char failure_marker[] = "PW_TRANSFER_PROBE_FAIL_00\r\n";
  const size_t code_index = sizeof("PW_TRANSFER_PROBE_FAIL_") - 1;
  failure_marker[code_index] =
      static_cast<char>('0' + (failure_code / 10U));
  failure_marker[code_index + 1] =
      static_cast<char>('0' + (failure_code % 10U));
  const char* marker =
      success ? "PW_TRANSFER_PROBE_PASS\r\n" : failure_marker;
  while (*marker != '\0') {
    while (!(UCSR0A & (1 << UDRE0))) {}
    UDR0 = static_cast<uint8_t>(*marker++);
  }
  while (!(UCSR0A & (1 << TXC0))) {}
  cli();
  sleep_enable();
  sleep_cpu();
}

class HdlcFrameQueue final {
 public:
  pw::Status Enqueue(pw::ConstByteSpan frame) {
    if (size_ >= kQueueCapacity || frame.size() > kHdlcDecoderBufferSize) {
      return pw::Status::ResourceExhausted();
    }
    Frame& slot = frames_[tail_];
    slot.size = static_cast<uint8_t>(frame.size());
    std::memcpy(slot.data.data(), frame.data(), frame.size());
    tail_ = static_cast<uint8_t>((tail_ + 1U) % kQueueCapacity);
    ++size_;
    return pw::OkStatus();
  }

  pw::Status DeliverToServer(pw::rpc::Server& server) {
    while (size_ != 0) {
      Frame& frame = frames_[head_];
      ++g_server_process_packets;
      if (g_server_process_packets == 1) EmitProgress('x');
      if (g_server_process_packets == 2) {
        // Capture the second client-to-server RPC payload before dispatch.
        // The first dispatch returns; the current SimAVR trace stalls in the
        // next ProcessPacket call, before any server response reaches HDLC.
        EmitProgress('Q');
        EmitHex32(static_cast<uint32_t>(frame.size));
        for (size_t i = 0; i < frame.size; ++i) {
          EmitHex32(static_cast<uint8_t>(frame.data[i]));
        }
        EmitProgress('q');
      }
      const pw::Status status =
          server.ProcessPacket(pw::ConstByteSpan(frame.data.data(), frame.size));
      if (g_server_process_packets == 1) EmitProgress('y');
      if (g_server_process_packets == 2) EmitProgress('R');
      g_server_process_status = static_cast<uint8_t>(status.code());
      if (!status.ok()) return status;
      if (g_server_process_packets == 1) EmitProgress('z');
      Pop();
      if (g_server_process_packets == 1) EmitProgress('w');
    }
    return pw::OkStatus();
  }

  pw::Status DeliverToClient(pw::rpc::Client& client) {
    while (size_ != 0) {
      Frame& frame = frames_[head_];
      const pw::Status status =
          client.ProcessPacket(pw::ConstByteSpan(frame.data.data(), frame.size));
      if (!status.ok()) {
        // Preserve one exact rejected response for the probe diagnostics.
        static bool decode_trace_emitted = false;
        if (!decode_trace_emitted) {
          decode_trace_emitted = true;
          EmitProgress('!');
          EmitHex32(static_cast<uint32_t>(status.code()));
          EmitProgress('D');
          EmitHex32(static_cast<uint32_t>(frame.size));
          for (size_t i = 0; i < frame.size; ++i) {
            EmitHex32(static_cast<uint8_t>(frame.data[i]));
          }
          EmitProgress('F');
        }
        return status;
      }
      Pop();
    }
    return pw::OkStatus();
  }

  bool empty() const { return size_ == 0; }

 private:
  struct Frame {
    std::array<std::byte, kHdlcDecoderBufferSize> data{};
    uint8_t size = 0;
  };

  void Pop() {
    head_ = static_cast<uint8_t>((head_ + 1U) % kQueueCapacity);
    --size_;
  }

  static constexpr uint8_t kQueueCapacity = 2;
  std::array<Frame, kQueueCapacity> frames_{};
  uint8_t head_ = 0;
  uint8_t tail_ = 0;
  uint8_t size_ = 0;
};

class HdlcLoopbackWriter final : public pw::stream::NonSeekableWriter {
 public:
  explicit HdlcLoopbackWriter(HdlcFrameQueue& queue)
      : queue_(&queue), decoder_(pw::ByteSpan(decoder_storage_.data(), decoder_storage_.size())) {}

  HdlcLoopbackWriter(HdlcFrameQueue& queue, pw::rpc::Server& server)
      : queue_(&queue),
        server_(&server),
        decoder_(pw::ByteSpan(decoder_storage_.data(), decoder_storage_.size())) {}

  void set_client(pw::rpc::Client& client) { client_ = &client; }
  void DropNextFrames(size_t count) { frames_to_drop_ = count; }
  void SetDropAll(bool enabled) { drop_all_frames_ = enabled; }
  size_t dropped_frames() const { return dropped_frames_; }

 private:
  pw::Status DoWrite(pw::ConstByteSpan data) override {
    if (client_ != nullptr && g_server_to_client_frames == 0) {
      EmitProgress('W');
      EmitHex32(static_cast<uint32_t>(data.size()));
      for (std::byte byte : data) {
        EmitHex32(static_cast<uint8_t>(byte));
      }
      EmitProgress('w');
    }
    if (drop_all_frames_ || frames_to_drop_ > 0) {
      if (frames_to_drop_ > 0) --frames_to_drop_;
      ++dropped_frames_;
      return pw::OkStatus();
    }
    for (std::byte byte : data) {
      auto frame = decoder_.Process(byte);
      if (frame.status() == pw::Status::Unavailable()) continue;
      if (!frame.ok()) return frame.status();
      if (frame->address() != kHdlcAddress) continue;
      if (server_ != nullptr) {
        ++g_client_to_server_frames;
      } else if (client_ != nullptr) {
        ++g_server_to_client_frames;
      } else {
        return pw::Status::FailedPrecondition();
      }
      const pw::Status status = queue_->Enqueue(frame->data());
      if (!status.ok()) return status;
    }
    return pw::OkStatus();
  }

  HdlcFrameQueue* queue_;
  pw::rpc::Server* server_ = nullptr;
  pw::rpc::Client* client_ = nullptr;
  size_t frames_to_drop_ = 0;
  size_t dropped_frames_ = 0;
  bool drop_all_frames_ = false;
  std::array<std::byte, kHdlcDecoderBufferSize> decoder_storage_{};
  pw::hdlc::Decoder decoder_;
};

bool PumpTransfers(pw::transfer::Thread<1, 1>& transfer_thread,
                   bool& complete,
                   HdlcFrameQueue& client_to_server_queue,
                   pw::rpc::Server& server,
                   HdlcFrameQueue& server_to_client_queue,
                   pw::rpc::Client& client,
                   HdlcLoopbackWriter* client_to_server_writer = nullptr) {
  g_pump_failure_reason = 0;
  g_client_to_server_frames = 0;
  g_server_to_client_frames = 0;
  g_server_process_packets = 0;
  g_server_process_status = 0;
  for (size_t i = 0; i < 2048 && !complete; ++i) {
    if ((i & 0x0FU) == 0) EmitProgress('.');
    if (i == 0) EmitProgress('a');
    if (g_timeout_trace && i < 3) EmitProgress('T');
    const pw::Status client_status = transfer_thread.Poll(1);
    if (g_timeout_trace && i < 3) EmitProgress('t');
    if (i == 0) EmitProgress('b');
    if (client_status == pw::Status::ResourceExhausted()) {
      g_pump_failure_reason = 1;
      return false;
    }
    if (!client_status.ok() &&
        client_status != pw::Status::Unavailable()) {
      g_pump_failure_reason = 3;
      return false;
    }
    const pw::Status client_delivery =
        client_to_server_queue.DeliverToServer(server);
    if (g_timeout_trace && i < 3) EmitProgress('u');
    if (!client_delivery.ok()) {
      g_pump_failure_reason = 5;
      return false;
    }

    if (i == 0) EmitProgress('c');
    if (g_timeout_trace && i < 3) EmitProgress('V');
    const pw::Status server_status = transfer_thread.Poll(1);
    if (g_timeout_trace && i < 3) EmitProgress('v');
    if (i == 0) EmitProgress('d');
    if (server_status == pw::Status::ResourceExhausted()) {
      g_pump_failure_reason = 2;
      return false;
    }
    if (!server_status.ok() &&
        server_status != pw::Status::Unavailable()) {
      g_pump_failure_reason = 4;
      return false;
    }
    // Once the server has accepted the initial request, stop client-side
    // retransmissions in the timeout probe. Repeated start packets can refresh
    // the server's handshake deadline and prevent this test from isolating
    // the server timeout behavior.
    if (client_to_server_writer != nullptr &&
        transfer_thread.ActiveServerTransfersForTest() != 0) {
      client_to_server_writer->SetDropAll(true);
    }

    const pw::Status server_delivery =
        server_to_client_queue.DeliverToClient(client);
    if (g_timeout_trace && i < 3) EmitProgress('w');
    if (!server_delivery.ok()) {
      g_pump_failure_reason = 6;
      return false;
    }
    pw_chrono_avr_StepMillis(1);
    if (g_timeout_trace && i < 3) EmitProgress('z');
  }
  if (!complete) {
    if (g_client_to_server_frames < 2) {
      if (transfer_thread.PendingEventsForTest() != 0) {
        g_pump_failure_reason = 17;
      } else if (transfer_thread.ActiveClientTransfersForTest() == 0) {
        g_pump_failure_reason = 18;
      } else {
        g_pump_failure_reason = 19;
      }
    } else if (g_server_to_client_frames == 0) {
      if (g_client_to_server_frames < 2) {
        g_pump_failure_reason = 8;
      } else if (g_server_process_packets < 2) {
        g_pump_failure_reason = 9;
      } else if (g_server_process_status != 0) {
        g_pump_failure_reason = 10;
      } else if (transfer_thread.PendingEventsForTest() != 0) {
        g_pump_failure_reason = static_cast<uint8_t>(
            20U + transfer_thread.PendingEventTypeForTest());
      } else if (transfer_thread.ActiveServerTransfersForTest() == 0) {
        g_pump_failure_reason = 13;
      } else if (transfer_thread.ActiveClientTransfersForTest() == 0) {
        g_pump_failure_reason = 15;
      } else {
        g_pump_failure_reason = 16;
      }
    } else {
      g_pump_failure_reason = 7;
    }
    return false;
  }

  // Completion is reported by the client before the peer necessarily handles
  // the final acknowledgement. Drain both cooperative endpoints and both
  // bounded frame queues before allowing the next transfer to claim a role.
  for (size_t i = 0; i < 2048; ++i) {
    const bool settled =
        transfer_thread.PendingEventsForTest() == 0 &&
        transfer_thread.ActiveClientTransfersForTest() == 0 &&
        transfer_thread.ActiveServerTransfersForTest() == 0 &&
        client_to_server_queue.empty() &&
        server_to_client_queue.empty();
    if (settled) return true;

    const pw::Status client_status = transfer_thread.Poll(1);
    if (client_status == pw::Status::ResourceExhausted()) {
      g_pump_failure_reason = 21;
      return false;
    }
    if (!client_status.ok() &&
        client_status != pw::Status::Unavailable()) {
      g_pump_failure_reason = 23;
      return false;
    }
    const pw::Status client_delivery =
        client_to_server_queue.DeliverToServer(server);
    if (!client_delivery.ok()) {
      g_pump_failure_reason = 24;
      return false;
    }

    const pw::Status server_status = transfer_thread.Poll(1);
    if (server_status == pw::Status::ResourceExhausted()) {
      g_pump_failure_reason = 22;
      return false;
    }
    if (!server_status.ok() &&
        server_status != pw::Status::Unavailable()) {
      g_pump_failure_reason = 25;
      return false;
    }
    const pw::Status server_delivery =
        server_to_client_queue.DeliverToClient(client);
    if (!server_delivery.ok()) {
      g_pump_failure_reason = 26;
      return false;
    }
    pw_chrono_avr_StepMillis(1);
  }
  if (transfer_thread.ActiveServerTransfersForTest() != 0) {
    if (transfer_thread.TimedOutServerTransfersForTest() != 0) {
      g_pump_failure_reason = 35;
    } else if (transfer_thread.ServerTransfersWithTimeoutForTest() != 0) {
      g_pump_failure_reason = 36;
    } else {
      g_pump_failure_reason = 30;
    }
  } else if (transfer_thread.PendingEventsForTest() != 0) {
    g_pump_failure_reason = 31;
  } else if (transfer_thread.ActiveClientTransfersForTest() != 0) {
    g_pump_failure_reason = 32;
  } else {
    g_pump_failure_reason = 34;
  }
  return false;
}

}  // namespace

extern "C" void pw_transfer_probe_marker(char marker) {
  EmitProgress(marker);
}

namespace pw::transfer::internal {
extern "C" void pw_transfer_probe_values(uint32_t max_chunk_size,
                                         uint32_t max_payload_size) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  ::EmitProgress('m');
  for (int shift = 28; shift >= 0; shift -= 4) {
    ::EmitProgress(kHex[(max_chunk_size >> shift) & 0x0FU]);
  }
  ::EmitProgress('n');
  for (int shift = 28; shift >= 0; shift -= 4) {
    ::EmitProgress(kHex[(max_payload_size >> shift) & 0x0FU]);
  }
}
}  // namespace pw::transfer::internal

int main() {
  InitializeUart();
  EmitProgress('S');
  pw_chrono_avr_InitTimer0();
  sei();

  // Pigweed permits a TransferService and Client to share one cooperative
  // Thread. A single Thread<1, 1> avoids duplicating transfer state on Mega.
  static std::array<std::byte, 32> transfer_chunk{};
  static std::array<std::byte, 96> transfer_encode{};
  static std::array<std::byte, 80> source_buffer{};
  static std::array<std::byte, 96> output_buffer{};
  static_assert(source_buffer.size() > PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE,
                "transfer cancellation must span multiple chunks");
  static_assert(transfer_encode.size() > transfer_chunk.size());
  static pw::transfer::Thread<1, 1> transfer_thread{
      pw::ByteSpan(transfer_chunk.data(), transfer_chunk.size()), pw::ByteSpan(transfer_encode.data(), transfer_encode.size())};

  // Fill the bounded event queue and verify overflow is explicit, observable,
  // and resets the queue so subsequent transfer events can proceed.
  bool success = true;
  uint8_t failure_code = 0;
  const uint32_t clock_before = pw_chrono_avr_GetMillis();
  const auto system_clock_before = pw::chrono::SystemClock::now();
  pw_chrono_avr_StepMillis(1);
  if (pw_chrono_avr_GetMillis() != clock_before + 1U ||
      pw::chrono::SystemClock::now() <= system_clock_before) {
    MarkFailure(success, failure_code, 32);
  }
  transfer_thread.EnqueueTestEvent();
  transfer_thread.EnqueueTestEvent();
  transfer_thread.EnqueueTestEvent();
  if (transfer_thread.Poll(0) != pw::Status::ResourceExhausted()) {
    MarkFailure(success, failure_code, 1);
  }

  // The resource-status responder is a single staged upstream callback.
  // Verify the cooperative queue preserves that contract and honors budgets.
  first_callback_called = false;
  duplicate_rejected = false;
  g_resource_status_thread = &transfer_thread;
  transfer_thread.EnqueueResourceEvent(0x9999, OnFirstResourceStatus);
  // The cooperative event is dispatched by Poll. Keep the thread pointer
  // valid while the first callback re-enters EnqueueResourceEvent so the
  // in-flight resource-status guard can reject the nested lookup.
  // A zero budget leaves the queued resource lookup pending.
  if (transfer_thread.Poll(0) != pw::Status::Unavailable()) {
    MarkFailure(success, failure_code, 2);
  }
  // Dispatch the queued lookup while the pointer is valid. The callback
  // re-enters EnqueueResourceEvent synchronously; the in-flight guard must
  // reject that nested request with Unavailable.
  if (!transfer_thread.Poll(1).ok()) {
    MarkFailure(success, failure_code, 3);
  }
  g_resource_status_thread = nullptr;

  if (!duplicate_rejected) MarkFailure(success, failure_code, 31);
  if (!first_callback_called) MarkFailure(success, failure_code, 4);
  EmitProgress('1');

  static HdlcFrameQueue client_to_server_queue;
  static HdlcFrameQueue server_to_client_queue;
  static HdlcLoopbackWriter server_to_client_writer(server_to_client_queue);
  static pw::hdlc::RpcChannelOutput server_output(
      server_to_client_writer, kHdlcAddress, "pw-transfer-server-hdlc");
  static std::array<pw::rpc::Channel, 1> server_channels{{
      pw::rpc::Channel::Create<kRpcChannelId>(&server_output)}};
  static pw::rpc::Server server(pw::span<pw::rpc::Channel>(
      server_channels.data(), server_channels.size()));

  static HdlcLoopbackWriter client_to_server_writer(client_to_server_queue, server);
  static pw::hdlc::RpcChannelOutput client_output(
      client_to_server_writer, kHdlcAddress, "pw-transfer-client-hdlc");
  static std::array<pw::rpc::Channel, 1> client_channels{{
      pw::rpc::Channel::Create<kRpcChannelId>(&client_output)}};
  static pw::rpc::Client rpc_client(pw::span<pw::rpc::Channel>(
      client_channels.data(), client_channels.size()));
  server_to_client_writer.set_client(rpc_client);
  EmitProgress('A');

  // Server retries are disabled so an unanswered request expires and
  // releases the server context; client retries remain independently tested.
  static pw::transfer::TransferService transfer_service(
      transfer_thread,
      64,
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(100)),
      0);
  server.RegisterService(transfer_service);
  EmitProgress('B');
  static pw::transfer::Client transfer_client(
      rpc_client, kRpcChannelId, transfer_thread, 64);

  for (size_t i = 0; i < source_buffer.size(); ++i) {
    source_buffer[i] = static_cast<std::byte>(i + 1);
  }
  pw::stream::MemoryReader read_source{pw::ConstByteSpan(source_buffer.data(), source_buffer.size())};
  pw::transfer::ReadOnlyHandler read_handler(kReadResourceId, read_source);
  if (!transfer_service.RegisterHandler(read_handler)) MarkFailure(success, failure_code, 5);
  EmitProgress('C');

  pw::stream::MemoryWriter read_output{pw::ByteSpan(output_buffer.data(), output_buffer.size())};
  read_complete = false;
  g_client_to_server_frames = 0;
  g_server_to_client_frames = 0;
  g_server_process_packets = 0;
  g_server_process_status = 0;
  auto read_result =
      transfer_client.Read(kReadResourceId, read_output, OnReadComplete);
  EmitProgress('D');
  if (!read_result.ok()) {
    MarkFailure(success, failure_code, 6);
  } else {
    EmitProgress('r');
    if (!PumpTransfers(transfer_thread, read_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
      MarkFailure(success, failure_code,
                  static_cast<uint8_t>(40U + g_pump_failure_reason));
    }
  }
  if (!read_completion_status.ok() ||
      read_output.bytes_written() != source_buffer.size() ||
      std::memcmp(read_output.data(), source_buffer.data(), source_buffer.size()) != 0) {
    MarkFailure(success, failure_code, 8);
  }
  EmitProgress('2');

  for (size_t i = 0; i < source_buffer.size(); ++i) {
    source_buffer[i] = static_cast<std::byte>(0xA0 + i);
  }
  pw::stream::MemoryWriter write_sink{pw::ByteSpan(output_buffer.data(), output_buffer.size())};
  pw::transfer::WriteOnlyHandler write_handler(kWriteResourceId, write_sink);
  if (!transfer_service.RegisterHandler(write_handler)) MarkFailure(success, failure_code, 9);

  pw::stream::MemoryReader write_source{pw::ConstByteSpan(source_buffer.data(), source_buffer.size())};
  write_complete = false;
  auto write_result =
      transfer_client.Write(kWriteResourceId, write_source, OnWriteComplete);
  if (!write_result.ok()) {
    MarkFailure(success, failure_code, 10);
  } else if (!PumpTransfers(transfer_thread, write_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
    MarkFailure(success, failure_code, 11);
  }
  if (!write_completion_status.ok()) {
    MarkFailure(success, failure_code,
                static_cast<uint8_t>(30U +
                    static_cast<uint8_t>(write_completion_status.code())));
  } else if (write_sink.bytes_written() != source_buffer.size()) {
    MarkFailure(success, failure_code, 23);
  } else if (std::memcmp(write_sink.data(),
                         source_buffer.data(),
                         source_buffer.size()) != 0) {
    MarkFailure(success, failure_code, 24);
  }
  EmitProgress('3');

  // Cancel an in-flight read before its payload is drained. The transfer
  // callback must report CANCELLED and release the client role.
  for (size_t i = 0; i < source_buffer.size(); ++i) {
    source_buffer[i] = static_cast<std::byte>(0x20 + (i & 0x3F));
  }
  pw::stream::MemoryReader cancel_source{pw::ConstByteSpan(source_buffer.data(), source_buffer.size())};
  pw::transfer::ReadOnlyHandler cancel_handler(kCancelResourceId,
                                                cancel_source);
  if (!transfer_service.RegisterHandler(cancel_handler)) MarkFailure(success, failure_code, 13);

  pw::stream::MemoryWriter cancel_output{pw::ByteSpan(output_buffer.data(), output_buffer.size())};
  cancel_complete = false;
  auto cancel_result =
      transfer_client.Read(kCancelResourceId, cancel_output, OnCancelComplete);
  if (!cancel_result.ok()) {
    MarkFailure(success, failure_code, 14);
  } else {
    (void)transfer_thread.Poll(1);
    (void)transfer_thread.Poll(1);
    cancel_result->Cancel();
    if (!PumpTransfers(transfer_thread, cancel_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
      MarkFailure(success, failure_code, 15);
    }
  }
  if (cancel_completion_status != pw::Status::Cancelled()) MarkFailure(success, failure_code, 16);
  EmitProgress('4');

  // Drop one server response. A zero initial-chunk timeout forces an upstream
  // retry; the next response is delivered and the transfer must complete.
  for (size_t i = 0; i < source_buffer.size(); ++i) {
    source_buffer[i] = static_cast<std::byte>(0x60 + i);
  }
  pw::stream::MemoryReader retry_source{pw::ConstByteSpan(source_buffer.data(), source_buffer.size())};
  pw::transfer::ReadOnlyHandler retry_handler(kRetryResourceId, retry_source);
  if (!transfer_service.RegisterHandler(retry_handler)) MarkFailure(success, failure_code, 17);
  pw::stream::MemoryWriter retry_output{pw::ByteSpan(output_buffer.data(), output_buffer.size())};
  server_to_client_writer.DropNextFrames(1);
  if (!transfer_client.set_max_retries(2).ok()) MarkFailure(success, failure_code, 18);
  retry_complete = false;
  auto retry_result = transfer_client.Read(
      kRetryResourceId,
      retry_output,
      OnRetryComplete,
      pw::transfer::cfg::kDefaultClientTimeout,
      // Give the first response a real deadline. A zero-duration
      // initial-chunk timeout expires before the dropped response can be
      // observed by the cooperative Poll loop, producing UNAVAILABLE rather
      // than exercising the intended retry path.
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(10)));
  if (!retry_result.ok()) {
    MarkFailure(success, failure_code, 19);
  } else if (!PumpTransfers(transfer_thread, retry_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
    MarkFailure(success, failure_code, 20);
  }
  if (!retry_completion_status.ok() ||
      retry_output.bytes_written() != source_buffer.size() ||
      std::memcmp(retry_output.data(), source_buffer.data(), source_buffer.size()) != 0 ||
      server_to_client_writer.dropped_frames() != 1) {
    MarkFailure(success, failure_code, 21);
  }
  // Emit retry diagnostics so failures identify whether the callback,
  // payload length, or intentional dropped-frame count diverged.
  EmitProgress('q');
  EmitHex32(static_cast<uint32_t>(retry_completion_status.code()));
  EmitHex32(static_cast<uint32_t>(retry_output.bytes_written()));
  EmitHex32(static_cast<uint32_t>(server_to_client_writer.dropped_frames()));
  EmitProgress(retry_complete ? '1' : '0');
  EmitProgress('Q');
  EmitProgress('5');

  // Drop every server response and exhaust the retry budget. The cooperative
  // Poll path must complete the client with DEADLINE_EXCEEDED.
  source_buffer.fill(std::byte{0});
  pw::stream::MemoryReader timeout_source{pw::ConstByteSpan(source_buffer.data(), source_buffer.size())};
  pw::transfer::ReadOnlyHandler timeout_handler(kTimeoutResourceId,
                                                 timeout_source);
  if (!transfer_service.RegisterHandler(timeout_handler)) MarkFailure(success, failure_code, 22);
  pw::stream::MemoryWriter timeout_output{pw::ByteSpan(output_buffer.data(), output_buffer.size())};
  server_to_client_writer.SetDropAll(true);
  if (!transfer_client.set_max_retries(1).ok()) MarkFailure(success, failure_code, 23);
  timeout_complete = false;
  // Keep the initial deadline nonzero so the server can dispatch the
  // first request and establish its context before the client retries. Give
  // the server's 100 ms transfer timeout time to expire before the client's
  // overall deadline; otherwise both deadlines race and the server context
  // can remain active after the client reports DEADLINE_EXCEEDED. All server
  // responses are dropped, so the retry budget still expires.
  auto timeout_result = transfer_client.Read(
      kTimeoutResourceId,
      timeout_output,
      OnTimeoutComplete,
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(250)),
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(10)));
  if (!timeout_result.ok()) {
    MarkFailure(success, failure_code, 24);
  } else {
    g_timeout_trace = true;
    const bool timeout_pumped = PumpTransfers(
        transfer_thread, timeout_complete, client_to_server_queue, server,
        server_to_client_queue, rpc_client, &client_to_server_writer);
    g_timeout_trace = false;
    EmitProgress('f');
    EmitHex32(g_pump_failure_reason);
    EmitProgress(timeout_pumped ? 'P' : 'F');
    if (!timeout_pumped) {
      MarkFailure(success, failure_code,
                  static_cast<uint8_t>(50U + g_pump_failure_reason));
    }
  }
  client_to_server_writer.SetDropAll(false);
  server_to_client_writer.SetDropAll(false);
  if (timeout_completion_status != pw::Status::DeadlineExceeded()) {
    MarkFailure(success, failure_code, 26);
  }
  EmitProgress('6');

  // Exercise the upstream cooperative handler registration contract on the
  // existing server endpoint. Reusing its service avoids a second RPC
  // server/client/channel graph in this SRAM-constrained integration image.
  pw::stream::MemoryWriter registration_sink{pw::ByteSpan(output_buffer.data(), output_buffer.size())};
  pw::transfer::WriteOnlyHandler registration_handler(
      kRegistrationResourceId, registration_sink);
  pw::transfer::CooperativeHandlerRegistration registration;
  if (!registration.Attach(registration_handler, transfer_service,
                           transfer_thread) ||
      !registration.IsAttachedTo(transfer_service) ||
      !registration.Attach(registration_handler, transfer_service,
                           transfer_thread) ||
      !registration.DetachFrom(registration_handler, transfer_service) ||
      registration.IsAttached()) {
    MarkFailure(success, failure_code, 27);
  }
  EmitProgress('7');

  EmitResult(success, failure_code);
  return success ? 0 : 1;
}
