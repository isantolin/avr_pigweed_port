#include <array>
#include <cstddef>
#include <cstdint>

#include "pw_bytes/span.h"
#include "pw_stream/memory_stream.h"
#include "pw_transfer/cooperative_handler_registration.h"
#include "pw_transfer/handler.h"
#include "pw_transfer/transfer.h"
#include "pw_transfer/transfer_thread.h"
#include "pw_unit_test/framework.h"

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

TEST(CooperativeTransfer, HandlerRegistrationLifecycle) {
  constexpr std::array<std::byte, 4> kPayload = {
      std::byte{0x01}, std::byte{0x02}, std::byte{0x03}, std::byte{0x04}};
  MemoryReadHandler handler(0x42U, kPayload);
  MemoryReadHandler replacement_handler(0x43U, kPayload);

  std::array<std::byte, 64> chunk_a{};
  std::array<std::byte, 64> encode_a{};
  std::array<std::byte, 64> chunk_b{};
  std::array<std::byte, 64> encode_b{};

  pw::transfer::Thread<1, 1> thread_a(chunk_a, encode_a);
  pw::transfer::Thread<1, 1> thread_b(chunk_b, encode_b);
  pw::transfer::TransferService service_a(thread_a, 64U);
  pw::transfer::TransferService service_b(thread_b, 64U);
  pw::transfer::CooperativeHandlerRegistration reg;

  EXPECT_TRUE(!reg.IsAttached());
  EXPECT_TRUE(!reg.IsAttachedTo(service_a));
  EXPECT_TRUE(!reg.DetachFrom(handler, service_a));
  reg.Detach(handler);  // no-op when detached

  // Successful attach drains the cooperative queue so 0 pending events remain.
  EXPECT_TRUE(reg.Attach(handler, service_a, thread_a));
  EXPECT_TRUE(reg.IsAttached());
  EXPECT_TRUE(reg.IsAttachedTo(service_a));
  EXPECT_TRUE(!reg.IsAttachedTo(service_b));
  EXPECT_TRUE(thread_a.PendingEventsForTest() == 0U);

  // Re-attaching to the same service is an idempotent no-op.
  EXPECT_TRUE(reg.Attach(handler, service_a, thread_a));
  EXPECT_TRUE(reg.IsAttachedTo(service_a));
  EXPECT_TRUE(thread_a.PendingEventsForTest() == 0U);

  // Replacing the handler on the same service unregisters the old handler.
  EXPECT_TRUE(reg.Attach(replacement_handler, service_a, thread_a));
  EXPECT_TRUE(reg.IsAttachedTo(service_a));
  reg.Detach(handler);  // A stale owner must not detach the replacement.
  EXPECT_TRUE(reg.IsAttachedTo(service_a));
  EXPECT_TRUE(reg.DetachFrom(replacement_handler, service_a));
  EXPECT_TRUE(!reg.IsAttached());

  // Restore the original handler for the remaining service-switch checks.
  EXPECT_TRUE(reg.Attach(handler, service_a, thread_a));

  // DetachFrom with a different service does nothing.
  EXPECT_TRUE(!reg.DetachFrom(handler, service_b));
  EXPECT_TRUE(reg.IsAttachedTo(service_a));

  // Re-attaching to service_b detaches from service_a and drains both threads.
  EXPECT_TRUE(reg.Attach(handler, service_b, thread_b));
  EXPECT_TRUE(reg.IsAttachedTo(service_b));
  EXPECT_TRUE(!reg.IsAttachedTo(service_a));
  EXPECT_TRUE(thread_a.PendingEventsForTest() == 0U);
  EXPECT_TRUE(thread_b.PendingEventsForTest() == 0U);

  // DetachFrom matching service detaches cleanly and is idempotent.
  EXPECT_TRUE(reg.DetachFrom(handler, service_b));
  EXPECT_TRUE(!reg.IsAttached());
  EXPECT_TRUE(thread_b.PendingEventsForTest() == 0U);
  EXPECT_TRUE(!reg.DetachFrom(handler, service_b));

  // Bounded queue overflow resets cleanly on Poll().
  thread_a.EnqueueTestEvent();
  thread_a.EnqueueTestEvent();
  thread_a.EnqueueTestEvent();
  EXPECT_TRUE(thread_a.Poll(2U) == pw::Status::ResourceExhausted());
  EXPECT_TRUE(thread_a.PendingEventsForTest() == 0U);
  EXPECT_TRUE(reg.Attach(handler, service_a, thread_a));
  EXPECT_TRUE(reg.DetachFrom(handler, service_a));
}

TEST(CooperativeTransfer, ResourceStatusLookupIsDeferredToPoll) {
  std::array<std::byte, 64> chunk{};
  std::array<std::byte, 64> encode{};
  pw::transfer::Thread<1, 1> thread(chunk, encode);

  bool callback_called = false;
  thread.EnqueueResourceEvent(
      0xCAFEU,
      [&callback_called](pw::Status,
                         const pw::transfer::internal::ResourceStatus& status) {
        callback_called = true;
        EXPECT_EQ(status.resource_id, 0xCAFEU);
      });

  // The RPC callback only queues the lookup; it must not run reentrantly
  // inside Server::ProcessPacket.
  EXPECT_FALSE(callback_called);
  EXPECT_EQ(thread.PendingEventsForTest(), 1U);
  EXPECT_TRUE(thread.Poll(1U).ok());
  EXPECT_TRUE(callback_called);
  EXPECT_EQ(thread.PendingEventsForTest(), 0U);
}
