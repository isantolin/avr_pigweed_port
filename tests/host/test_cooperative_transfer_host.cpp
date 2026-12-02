#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>

#include "pw_bytes/span.h"
#include "pw_stream/memory_stream.h"
#include "pw_transfer/cooperative_handler_registration.h"
#include "pw_transfer/handler.h"
#include "pw_transfer/transfer.h"
#include "pw_transfer/transfer_thread.h"

namespace {

class MemoryReadHandler final : public pw::transfer::ReadOnlyHandler {
 public:
  MemoryReadHandler(uint32_t resource_id, pw::ConstByteSpan data)
      : pw::transfer::ReadOnlyHandler(resource_id), data_(data), reader_(data_) {}

  pw::Status PrepareRead() override {
    reader_ = pw::stream::MemoryReader(data_);
    set_reader(reader_);
    return pw::OkStatus();
  }

 private:
  pw::ConstByteSpan data_;
  pw::stream::MemoryReader reader_;
};

}  // namespace

int main() {
  constexpr std::array<std::byte, 4> kPayload = {
      std::byte{0x01}, std::byte{0x02}, std::byte{0x03}, std::byte{0x04}};
  MemoryReadHandler handler(0x42U, kPayload);\n  MemoryReadHandler replacement_handler(0x43U, kPayload);

  std::array<std::byte, 64> chunk_a{};
  std::array<std::byte, 64> encode_a{};
  std::array<std::byte, 64> chunk_b{};
  std::array<std::byte, 64> encode_b{};

  pw::transfer::Thread<1, 1> thread_a(chunk_a, encode_a);
  pw::transfer::Thread<1, 1> thread_b(chunk_b, encode_b);
  pw::transfer::TransferService service_a(thread_a, 64U);
  pw::transfer::TransferService service_b(thread_b, 64U);
  pw::transfer::CooperativeHandlerRegistration reg;

  assert(!reg.IsAttached());
  assert(!reg.IsAttachedTo(service_a));
  assert(!reg.DetachFrom(handler, service_a));
  reg.Detach(handler);  // no-op when detached

  // Successful attach drains the cooperative queue so 0 pending events remain.
  assert(reg.Attach(handler, service_a, thread_a));
  assert(reg.IsAttached());
  assert(reg.IsAttachedTo(service_a));
  assert(!reg.IsAttachedTo(service_b));
  assert(thread_a.PendingEventsForTest() == 0U);

  // Re-attaching to the same service is an idempotent no-op.
  assert(reg.Attach(handler, service_a, thread_a));
  assert(reg.IsAttachedTo(service_a));
  assert(thread_a.PendingEventsForTest() == 0U);

  // Replacing the handler on the same service unregisters the old handler.
  assert(reg.Attach(replacement_handler, service_a, thread_a));
  assert(reg.IsAttachedTo(service_a));
  reg.Detach(handler);  // A stale owner must not detach the replacement.
  assert(reg.IsAttachedTo(service_a));
  assert(reg.DetachFrom(replacement_handler, service_a));
  assert(!reg.IsAttached());

  // Restore the original handler for the remaining service-switch checks.
  assert(reg.Attach(handler, service_a, thread_a));

  // DetachFrom with a different service does nothing.
  assert(!reg.DetachFrom(handler, service_b));
  assert(reg.IsAttachedTo(service_a));

  // Re-attaching to service_b detaches from service_a and drains both threads.
  assert(reg.Attach(handler, service_b, thread_b));
  assert(reg.IsAttachedTo(service_b));
  assert(!reg.IsAttachedTo(service_a));
  assert(thread_a.PendingEventsForTest() == 0U);
  assert(thread_b.PendingEventsForTest() == 0U);

  // DetachFrom matching service detaches cleanly and is idempotent.
  assert(reg.DetachFrom(handler, service_b));
  assert(!reg.IsAttached());
  assert(thread_b.PendingEventsForTest() == 0U);
  assert(!reg.DetachFrom(handler, service_b));

  // Bounded queue overflow resets cleanly on Poll().
  thread_a.EnqueueTestEvent();
  thread_a.EnqueueTestEvent();
  thread_a.EnqueueTestEvent();
  assert(thread_a.Poll(2U) == pw::Status::ResourceExhausted());
  assert(thread_a.PendingEventsForTest() == 0U);
  assert(reg.Attach(handler, service_a, thread_a));
  assert(reg.DetachFrom(handler, service_a));

  std::cout << "[PASSED] Cooperative transfer host test passed!\n";
  return 0;
}
