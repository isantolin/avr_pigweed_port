// ATmega2560 application: upstream Pigweed pw_rpc over HDLC/UART.
#include <Arduino.h>
#include <PigweedAVR.h>
#include "avr_uart_stream.h"
#include "pw_hdlc/rpc_channel.h"
#include "pw_rpc/server.h"

namespace {
constexpr uint64_t kHdlcAddress = 1;
constexpr uint32_t kRpcChannelId = 1;
avr_port::AvrUartStream uart(115200, avr_port::UartPort::kUsart1);
pw::hdlc::RpcChannelOutput output(uart, kHdlcAddress, "avr-rpc");
pw::rpc::Channel channels[] = {pw::rpc::Channel::Create<kRpcChannelId>(&output)};
pw::rpc::Server server(pw::span<pw::rpc::Channel>(channels, 1));
std::byte decoder_storage[128]{};
pw::hdlc::Decoder decoder{pw::ByteSpan(decoder_storage)};
void PollUart() {
  while (Serial1.available() > 0) {
    const std::byte value{static_cast<uint8_t>(Serial1.read())};
    auto frame = decoder.Process(value);
    if (!frame.ok() || frame->address() != kHdlcAddress) continue;
    (void)server.ProcessPacket(frame->data());
  }
}
}  // namespace

void setup() { Serial1.begin(115200); }
void loop() { PollUart(); }
