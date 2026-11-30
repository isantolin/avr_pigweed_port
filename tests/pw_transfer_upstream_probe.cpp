#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>
#include <avr/sleep.h>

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
constexpr size_t kHdlcDecoderBufferSize = 128;

bool first_callback_called = false;
bool duplicate_rejected = false;
bool read_complete = false;
bool write_complete = false;
bool reverse_write_complete = false;
bool cancel_complete = false;
bool retry_complete = false;
bool timeout_complete = false;
uint8_t g_pump_failure_reason = 0;
size_t g_client_to_server_frames = 0;
size_t g_server_to_client_frames = 0;
size_t g_server_process_packets = 0;
uint8_t g_server_process_status = 0;
pw::Status read_completion_status = pw::Status::Unknown();
pw::Status write_completion_status = pw::Status::Unknown();
pw::Status reverse_write_completion_status = pw::Status::Unknown();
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

void OnReverseWriteComplete(pw::Status status) {
  reverse_write_completion_status = status;
  reverse_write_complete = true;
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
  const uint16_t ubrr =
      static_cast<uint16_t>((F_CPU / (16UL * 115200UL)) - 1UL);
  UBRR0H = static_cast<uint8_t>(ubrr >> 8);
  UBRR0L = static_cast<uint8_t>(ubrr & 0xFF);
  UCSR0B = (1 << TXEN0);
  UCSR0A = (1 << TXC0);
  UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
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
    std::memcpy(slot.data, frame.data(), frame.size());
    tail_ = static_cast<uint8_t>((tail_ + 1U) % kQueueCapacity);
    ++size_;
    return pw::OkStatus();
  }

  pw::Status DeliverToServer(pw::rpc::Server& server) {
    while (size_ != 0) {
      Frame& frame = frames_[head_];
      ++g_server_process_packets;
      if (g_server_process_packets == 1) EmitProgress('x');
      const pw::Status status =
          server.ProcessPacket(pw::ConstByteSpan(frame.data, frame.size));
      if (g_server_process_packets == 1) EmitProgress('y');
      g_server_process_status = static_cast<uint8_t>(status.code());
      if (!status.ok()) return status;
      Pop();
    }
    return pw::OkStatus();
  }

  pw::Status DeliverToClient(pw::rpc::Client& client) {
    while (size_ != 0) {
      Frame& frame = frames_[head_];
      const pw::Status status =
          client.ProcessPacket(pw::ConstByteSpan(frame.data, frame.size));
      if (!status.ok()) return status;
      Pop();
    }
    return pw::OkStatus();
  }

  bool empty() const { return size_ == 0; }

 private:
  struct Frame {
    std::byte data[kHdlcDecoderBufferSize] {};
    uint8_t size = 0;
  };

  void Pop() {
    head_ = static_cast<uint8_t>((head_ + 1U) % kQueueCapacity);
    --size_;
  }

  static constexpr uint8_t kQueueCapacity = 2;
  Frame frames_[kQueueCapacity] {};
  uint8_t head_ = 0;
  uint8_t tail_ = 0;
  uint8_t size_ = 0;
};

class HdlcLoopbackWriter final : public pw::stream::NonSeekableWriter {
 public:
  explicit HdlcLoopbackWriter(HdlcFrameQueue& queue)
      : queue_(&queue), decoder_(pw::ByteSpan(decoder_storage_)) {}

  HdlcLoopbackWriter(HdlcFrameQueue& queue, pw::rpc::Server& server)
      : queue_(&queue),
        server_(&server),
        decoder_(pw::ByteSpan(decoder_storage_)) {}

  void set_client(pw::rpc::Client& client) { client_ = &client; }
  void DropNextFrames(size_t count) { frames_to_drop_ = count; }
  void SetDropAll(bool enabled) { drop_all_frames_ = enabled; }
  size_t dropped_frames() const { return dropped_frames_; }

 private:
  pw::Status DoWrite(pw::ConstByteSpan data) override {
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
  std::byte decoder_storage_[kHdlcDecoderBufferSize] {};
  pw::hdlc::Decoder decoder_;
};

bool PumpTransfers(pw::transfer::Thread<1, 1>& client_thread,
                   pw::transfer::Thread<1, 1>& server_thread,
                   bool& complete,
                   HdlcFrameQueue& client_to_server_queue,
                   pw::rpc::Server& server,
                   HdlcFrameQueue& server_to_client_queue,
                   pw::rpc::Client& client) {
  g_pump_failure_reason = 0;
  g_client_to_server_frames = 0;
  g_server_to_client_frames = 0;
  g_server_process_packets = 0;
  g_server_process_status = 0;
  for (size_t i = 0; i < 2048 && !complete; ++i) {
    if ((i & 0xFFU) == 0) EmitProgress('.');
    if (i == 0) EmitProgress('a');
    const pw::Status client_status = client_thread.Poll(1);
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
    if (!client_delivery.ok()) {
      g_pump_failure_reason = 5;
      return false;
    }

    if (i == 0) EmitProgress('c');
    const pw::Status server_status = server_thread.Poll(1);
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
    const pw::Status server_delivery =
        server_to_client_queue.DeliverToClient(client);
    if (!server_delivery.ok()) {
      g_pump_failure_reason = 6;
      return false;
    }
    pw_chrono_avr_StepMillis(1);
  }
  if (!complete) {
    if (g_client_to_server_frames < 2) {
      if (client_thread.PendingEventsForTest() != 0) {
        g_pump_failure_reason = 17;
      } else if (client_thread.ActiveClientTransfersForTest() == 0) {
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
      } else if (server_thread.PendingEventsForTest() != 0) {
        g_pump_failure_reason = static_cast<uint8_t>(
            20U + server_thread.PendingEventTypeForTest());
      } else if (server_thread.ActiveServerTransfersForTest() == 0) {
        g_pump_failure_reason = 13;
      } else if (client_thread.PendingEventsForTest() != 0) {
        g_pump_failure_reason = 14;
      } else if (client_thread.ActiveClientTransfersForTest() == 0) {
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
        client_thread.PendingEventsForTest() == 0 &&
        server_thread.PendingEventsForTest() == 0 &&
        client_thread.ActiveClientTransfersForTest() == 0 &&
        client_thread.ActiveServerTransfersForTest() == 0 &&
        server_thread.ActiveClientTransfersForTest() == 0 &&
        server_thread.ActiveServerTransfersForTest() == 0 &&
        client_to_server_queue.empty() &&
        server_to_client_queue.empty();
    if (settled) return true;

    const pw::Status client_status = client_thread.Poll(1);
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

    const pw::Status server_status = server_thread.Poll(1);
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
  if (server_thread.ActiveServerTransfersForTest() != 0) {
    if (server_thread.TimedOutServerTransfersForTest() != 0) {
      g_pump_failure_reason = 35;
    } else if (server_thread.ServerTransfersWithTimeoutForTest() != 0) {
      g_pump_failure_reason = 36;
    } else {
      g_pump_failure_reason = 30;
    }
  } else if (server_thread.PendingEventsForTest() != 0) {
    g_pump_failure_reason = 31;
  } else if (client_thread.ActiveClientTransfersForTest() != 0) {
    g_pump_failure_reason = 32;
  } else if (client_thread.PendingEventsForTest() != 0) {
    g_pump_failure_reason = 33;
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

  static std::byte client_chunk[64] {};
  static std::byte client_encode[128] {};
  static std::byte server_chunk[64] {};
  static std::byte server_encode[128] {};
  // Reuse the same bounded scratch storage across sequential transfer cases.
  // This keeps the combined client/server probe's stack below the Mega SRAM budget.
  static std::byte source_buffer[80] {};
  static std::byte output_buffer[96] {};
  static_assert(sizeof(source_buffer) > PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE,
                "transfer cancellation must span multiple chunks");
  static_assert(sizeof(client_encode) > sizeof(client_chunk));
  static_assert(sizeof(server_encode) > sizeof(server_chunk));
  static pw::transfer::Thread<1, 1> client_thread{
      pw::ByteSpan(client_chunk), pw::ByteSpan(client_encode)};
  static pw::transfer::Thread<1, 1> server_thread{
      pw::ByteSpan(server_chunk), pw::ByteSpan(server_encode)};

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
  client_thread.EnqueueTestEvent();
  client_thread.EnqueueTestEvent();
  client_thread.EnqueueTestEvent();
  if (client_thread.Poll(0) != pw::Status::ResourceExhausted()) {
    MarkFailure(success, failure_code, 1);
  }

  // The resource-status responder is a single staged upstream callback.
  // Verify the cooperative queue preserves that contract and honors budgets.
  first_callback_called = false;
  duplicate_rejected = false;
  g_resource_status_thread = &client_thread;
  client_thread.EnqueueResourceEvent(0x9999, OnFirstResourceStatus);
  g_resource_status_thread = nullptr;

  if (!duplicate_rejected) MarkFailure(success, failure_code, 31);
  // Resource-status lookup is dispatched inline on the cooperative owner
  // loop; it must not leave a deferred queue event or block waiting for Poll.
  if (!client_thread.Poll(0).ok()) MarkFailure(success, failure_code, 2);
  if (!client_thread.Poll(1).ok()) MarkFailure(success, failure_code, 3);
  if (!first_callback_called) MarkFailure(success, failure_code, 4);
  EmitProgress('1');

  static HdlcFrameQueue client_to_server_queue;
  static HdlcFrameQueue server_to_client_queue;
  static HdlcLoopbackWriter server_to_client_writer(server_to_client_queue);
  static pw::hdlc::RpcChannelOutput server_output(
      server_to_client_writer, kHdlcAddress, "pw-transfer-server-hdlc");
  static pw::rpc::Channel server_channels[1] = {
      pw::rpc::Channel::Create<kRpcChannelId>(&server_output)};
  static pw::rpc::Server server(pw::span<pw::rpc::Channel>(
      server_channels, (sizeof(server_channels) / sizeof(server_channels[0]))));

  static HdlcLoopbackWriter client_to_server_writer(client_to_server_queue, server);
  static pw::hdlc::RpcChannelOutput client_output(
      client_to_server_writer, kHdlcAddress, "pw-transfer-client-hdlc");
  static pw::rpc::Channel client_channels[1] = {
      pw::rpc::Channel::Create<kRpcChannelId>(&client_output)};
  static pw::rpc::Client rpc_client(pw::span<pw::rpc::Channel>(
      client_channels, (sizeof(client_channels) / sizeof(client_channels[0]))));
  server_to_client_writer.set_client(rpc_client);
  EmitProgress('A');

  static pw::transfer::TransferService transfer_service(
      server_thread,
      64,
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(100)),
      64);
  server.RegisterService(transfer_service);
  EmitProgress('B');
  static pw::transfer::Client transfer_client(
      rpc_client, kRpcChannelId, client_thread, 64);

  for (size_t i = 0; i < (sizeof(source_buffer) / sizeof(source_buffer[0])); ++i) {
    source_buffer[i] = static_cast<std::byte>(i + 1);
  }
  pw::stream::MemoryReader read_source{pw::ConstByteSpan(source_buffer)};
  pw::transfer::ReadOnlyHandler read_handler(kReadResourceId, read_source);
  if (!transfer_service.RegisterHandler(read_handler)) MarkFailure(success, failure_code, 5);
  EmitProgress('C');

  pw::stream::MemoryWriter read_output{pw::ByteSpan(output_buffer)};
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
    if (!PumpTransfers(client_thread, server_thread, read_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
      MarkFailure(success, failure_code,
                  static_cast<uint8_t>(40U + g_pump_failure_reason));
    }
  }
  if (!read_completion_status.ok() ||
      read_output.bytes_written() != (sizeof(source_buffer) / sizeof(source_buffer[0])) ||
      std::memcmp(read_output.data(), source_buffer, (sizeof(source_buffer) / sizeof(source_buffer[0]))) != 0) {
    MarkFailure(success, failure_code, 8);
  }
  EmitProgress('2');

  for (size_t i = 0; i < (sizeof(source_buffer) / sizeof(source_buffer[0])); ++i) {
    source_buffer[i] = static_cast<std::byte>(0xA0 + i);
  }
  pw::stream::MemoryWriter write_sink{pw::ByteSpan(output_buffer)};
  pw::transfer::WriteOnlyHandler write_handler(kWriteResourceId, write_sink);
  if (!transfer_service.RegisterHandler(write_handler)) MarkFailure(success, failure_code, 9);

  pw::stream::MemoryReader write_source{pw::ConstByteSpan(source_buffer)};
  write_complete = false;
  auto write_result =
      transfer_client.Write(kWriteResourceId, write_source, OnWriteComplete);
  if (!write_result.ok()) {
    MarkFailure(success, failure_code, 10);
  } else if (!PumpTransfers(client_thread, server_thread, write_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
    MarkFailure(success, failure_code, 11);
  }
  if (!write_completion_status.ok()) {
    MarkFailure(success, failure_code,
                static_cast<uint8_t>(30U +
                    static_cast<uint8_t>(write_completion_status.code())));
  } else if (write_sink.bytes_written() != (sizeof(source_buffer) / sizeof(source_buffer[0]))) {
    MarkFailure(success, failure_code, 23);
  } else if (std::memcmp(write_sink.data(),
                         source_buffer,
                         (sizeof(source_buffer) / sizeof(source_buffer[0]))) != 0) {
    MarkFailure(success, failure_code, 24);
  }
  EmitProgress('3');

  // Cancel an in-flight read before its payload is drained. The transfer
  // callback must report CANCELLED and release the client role.
  for (size_t i = 0; i < (sizeof(source_buffer) / sizeof(source_buffer[0])); ++i) {
    source_buffer[i] = static_cast<std::byte>(0x20 + (i & 0x3F));
  }
  pw::stream::MemoryReader cancel_source{pw::ConstByteSpan(source_buffer)};
  pw::transfer::ReadOnlyHandler cancel_handler(kCancelResourceId,
                                                cancel_source);
  if (!transfer_service.RegisterHandler(cancel_handler)) MarkFailure(success, failure_code, 13);

  pw::stream::MemoryWriter cancel_output{pw::ByteSpan(output_buffer)};
  cancel_complete = false;
  auto cancel_result =
      transfer_client.Read(kCancelResourceId, cancel_output, OnCancelComplete);
  if (!cancel_result.ok()) {
    MarkFailure(success, failure_code, 14);
  } else {
    (void)client_thread.Poll(1);
    (void)server_thread.Poll(1);
    cancel_result->Cancel();
    if (!PumpTransfers(client_thread, server_thread, cancel_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
      MarkFailure(success, failure_code, 15);
    }
  }
  if (cancel_completion_status != pw::Status::Cancelled()) MarkFailure(success, failure_code, 16);
  EmitProgress('4');

  // Drop one server response. A zero initial-chunk timeout forces an upstream
  // retry; the next response is delivered and the transfer must complete.
  for (size_t i = 0; i < (sizeof(source_buffer) / sizeof(source_buffer[0])); ++i) {
    source_buffer[i] = static_cast<std::byte>(0x60 + i);
  }
  pw::stream::MemoryReader retry_source{pw::ConstByteSpan(source_buffer)};
  pw::transfer::ReadOnlyHandler retry_handler(kRetryResourceId, retry_source);
  if (!transfer_service.RegisterHandler(retry_handler)) MarkFailure(success, failure_code, 17);
  pw::stream::MemoryWriter retry_output{pw::ByteSpan(output_buffer)};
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
  } else if (!PumpTransfers(client_thread, server_thread, retry_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
    MarkFailure(success, failure_code, 20);
  }
  if (!retry_completion_status.ok() ||
      retry_output.bytes_written() != (sizeof(source_buffer) / sizeof(source_buffer[0])) ||
      std::memcmp(retry_output.data(), source_buffer, (sizeof(source_buffer) / sizeof(source_buffer[0]))) != 0 ||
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
  std::memset(source_buffer, 0, sizeof(source_buffer));
  pw::stream::MemoryReader timeout_source{pw::ConstByteSpan(source_buffer)};
  pw::transfer::ReadOnlyHandler timeout_handler(kTimeoutResourceId,
                                                 timeout_source);
  if (!transfer_service.RegisterHandler(timeout_handler)) MarkFailure(success, failure_code, 22);
  pw::stream::MemoryWriter timeout_output{pw::ByteSpan(output_buffer)};
  server_to_client_writer.SetDropAll(true);
  if (!transfer_client.set_max_retries(1).ok()) MarkFailure(success, failure_code, 23);
  timeout_complete = false;
  auto timeout_result = transfer_client.Read(
      kTimeoutResourceId,
      timeout_output,
      OnTimeoutComplete,
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(100)),
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(0)));
  if (!timeout_result.ok()) {
    MarkFailure(success, failure_code, 24);
  } else if (!PumpTransfers(client_thread, server_thread, timeout_complete, client_to_server_queue, server, server_to_client_queue, rpc_client)) {
    MarkFailure(success, failure_code,
                static_cast<uint8_t>(50U + g_pump_failure_reason));
  }
  server_to_client_writer.SetDropAll(false);
  if (timeout_completion_status != pw::Status::DeadlineExceeded()) {
    MarkFailure(success, failure_code, 26);
  }
  EmitProgress('6');

  // Reuse the same two TransferThread instances with their roles reversed.
  // The first endpoint now serves transfers and the second endpoint is client.
  static HdlcLoopbackWriter reverse_server_to_client_writer(server_to_client_queue);
  static pw::hdlc::RpcChannelOutput reverse_server_output(
      reverse_server_to_client_writer, kHdlcAddress, "pw-transfer-reverse-server");
  static pw::rpc::Channel reverse_server_channels[1] = {
      pw::rpc::Channel::Create<kRpcChannelId>(&reverse_server_output)};
  static pw::rpc::Server reverse_server(pw::span<pw::rpc::Channel>(
      reverse_server_channels, 1));

  static HdlcLoopbackWriter reverse_client_to_server_writer(client_to_server_queue, reverse_server);
  static pw::hdlc::RpcChannelOutput reverse_client_output(
      reverse_client_to_server_writer, kHdlcAddress, "pw-transfer-reverse-client");
  static pw::rpc::Channel reverse_client_channels[1] = {
      pw::rpc::Channel::Create<kRpcChannelId>(&reverse_client_output)};
  static pw::rpc::Client reverse_rpc_client(pw::span<pw::rpc::Channel>(
      reverse_client_channels, 1));
  reverse_server_to_client_writer.set_client(reverse_rpc_client);

  static pw::transfer::TransferService reverse_transfer_service(
      client_thread,
      64,
      pw::chrono::SystemClock::for_at_least(std::chrono::milliseconds(100)),
      64);
  reverse_server.RegisterService(reverse_transfer_service);
  static pw::transfer::Client reverse_transfer_client(
      reverse_rpc_client, kRpcChannelId, server_thread, 64);

  for (size_t i = 0; i < (sizeof(source_buffer) / sizeof(source_buffer[0])); ++i) {
    source_buffer[i] = static_cast<std::byte>(0x40 + i);
  }
  pw::stream::MemoryWriter reverse_sink{pw::ByteSpan(output_buffer)};
  pw::transfer::WriteOnlyHandler reverse_handler(kWriteResourceId,
                                                  reverse_sink);
  pw::transfer::CooperativeHandlerRegistration reverse_registration;
  if (!reverse_registration.Attach(reverse_handler, reverse_transfer_service,
                                   client_thread) ||
      !reverse_registration.IsAttachedTo(reverse_transfer_service) ||
      !reverse_registration.Attach(reverse_handler, reverse_transfer_service,
                                   client_thread) ||
      reverse_registration.DetachFrom(reverse_handler, transfer_service)) {
    MarkFailure(success, failure_code, 27);
  }
  pw::stream::MemoryReader reverse_source{pw::ConstByteSpan(source_buffer)};
  reverse_write_complete = false;
  auto reverse_result = reverse_transfer_client.Write(
      kWriteResourceId, reverse_source, OnReverseWriteComplete);
  if (!reverse_result.ok()) {
    MarkFailure(success, failure_code, 28);
  } else if (!PumpTransfers(server_thread, client_thread,
                            reverse_write_complete, client_to_server_queue,
                            reverse_server, server_to_client_queue,
                            reverse_rpc_client)) {
    MarkFailure(success, failure_code, 29);
  }
  if (!reverse_write_completion_status.ok() ||
      reverse_sink.bytes_written() != (sizeof(source_buffer) / sizeof(source_buffer[0])) ||
      std::memcmp(reverse_sink.data(), source_buffer,
                  (sizeof(source_buffer) / sizeof(source_buffer[0]))) != 0 ||
      !reverse_registration.DetachFrom(reverse_handler,
                                       reverse_transfer_service) ||
      reverse_registration.IsAttached()) {
    MarkFailure(success, failure_code, 30);
  }
  EmitProgress('7');

  EmitResult(success, failure_code);
  return success ? 0 : 1;
}
