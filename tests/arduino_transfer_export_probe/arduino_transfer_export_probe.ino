#include <Arduino.h>
#include <PigweedAVR.h>
#include <pb.h>

namespace {

class NullWriter final : public pw::stream::NonSeekableWriter {
 private:
  pw::Status DoWrite(pw::ConstByteSpan) override { return pw::OkStatus(); }
};

std::byte chunk_storage[128]{};
std::byte encode_storage[256]{};
pw::transfer::Thread<1, 1> transfer_thread{
    pw::ByteSpan(chunk_storage), pw::ByteSpan(encode_storage)};

NullWriter writer;
pw::hdlc::RpcChannelOutput output(writer, 1, "mega-transfer-export-probe");
pw::rpc::Channel channels[] = {
    pw::rpc::Channel::Create<1>(&output)};
pw::rpc::Server server(pw::span<pw::rpc::Channel>(channels, 1));
pw::rpc::Client client(pw::span<pw::rpc::Channel>(channels, 1));

pw::transfer::TransferService transfer_service(transfer_thread, 256);
pw::transfer::Client transfer_client(client, 1, transfer_thread, 256);

class ProbeHandler final : public pw::transfer::ReadOnlyHandler {
 public:
  ProbeHandler() : pw::transfer::ReadOnlyHandler(1) {}
  ~ProbeHandler() override { registration_.Detach(*this); }

  bool Attach(pw::transfer::TransferService& service,
              pw::transfer::TransferThread& thread) {
    return registration_.Attach(*this, service, thread);
  }

  pw::Status PrepareRead() override { return pw::Status::FailedPrecondition(); }

 private:
  pw::transfer::CooperativeHandlerRegistration registration_;
};

ProbeHandler probe_handler;

}  // namespace

void setup() {
  server.RegisterService(transfer_service);
  (void)probe_handler.Attach(transfer_service, transfer_thread);
}

void loop() {
  // Link-time probe only: the consuming application owns the UART/HDLC pump.
  (void)transfer_thread.Poll(2);
  (void)transfer_client;
}
