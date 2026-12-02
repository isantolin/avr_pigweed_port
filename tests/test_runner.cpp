// File: tests/test_runner.cpp
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/sleep.h>
#include <util/delay.h>
#include <avr/pgmspace.h>
#include <stdint.h>
#include <array>
#include <utility>
#include <stddef.h>
#include <cstring>
#include <string_view>

#include "avr_uart_stream.h"
#include "pw_status/status.h"
#include "pw_status/try.h"
#include "pw_result/result.h"
#include "pw_span/span.h"
#include "pw_bytes/span.h"
#include "pw_bytes/bit.h"
#include "pw_varint/varint.h"
#include "pw_containers/vector.h"
#include "pw_stream/memory_stream.h"
#include "pw_checksum/crc32.h"
#include "pw_checksum/crc16_ccitt.h"
#include "pw_hdlc/encoder.h"
#include "pw_hdlc/decoder.h"
#include "pw_assert/assert.h"
#include "pw_assert/check.h"
#include "pw_crypto/sha256.h"
#include "pw_ring_buffer/prefixed_entry_ring_buffer.h"
#include "pw_function/function.h"
#include "pw_string/string.h"
#include "pw_base64/base64.h"
#include "pw_tokenizer/hash.h"
#include "pw_chrono/system_clock.h"
#include "pw_chrono/system_timer.h"
#include "pw_chrono_avr/system_clock_avr.h"
#include "pw_chrono_avr/system_timer.h"
#include "pw_log/log.h"
#include "pw_log_avr/log_avr.h"
#include "pw_metric/metric.h"
#include "pw_unit_test/framework.h"
#include "pw_unit_test/event_handler.h"

namespace {

namespace uart {

void Init() {
  avr_port::ConfigureAvrUsart0(115200UL, /*enable_rx=*/false);
  // Let the USART peripheral settle before the first UDRE0 poll.
  _delay_us(10);
}

void Putc(char c) {
  while (!(UCSR0A & (1 << UDRE0))) {}
  UDR0 = c;
}

// Read strings directly from Flash (PROGMEM) to preserve AVR SRAM
void Puts_P(const char* pstr) {
  for (;;) {
    const char c = static_cast<char>(pgm_read_byte(pstr++));
    if (c == '\0') break;
    Putc(c);
  }
}

void PutHexByte(uint8_t value) {
  constexpr char kHexDigits[] = "0123456789ABCDEF";
  Putc(kHexDigits[(value >> 4) & 0x0F]);
  Putc(kHexDigits[value & 0x0F]);
}

void FlushAndHalt() {
  while (!(UCSR0A & (1 << TXC0))) {}
  cli();
  sleep_enable();
  sleep_cpu();
}

}  // namespace uart

void WriteTestOutput(std::string_view message, bool newline) {
  for (char c : message) {
    uart::Putc(c);
  }
  if (newline) {
    uart::Putc('\r');
    uart::Putc('\n');
  }
}

class AvrTestEventHandler final : public pw::unit_test::EventHandler {
 public:
  void TestProgramStart(const pw::unit_test::ProgramSummary&) override {}
  void EnvironmentsSetUpEnd() override {}
  void TestSuiteStart(const pw::unit_test::TestSuite&) override {}
  void TestSuiteEnd(const pw::unit_test::TestSuite&) override {}
  void EnvironmentsTearDownEnd() override {}
  void TestProgramEnd(const pw::unit_test::ProgramSummary&) override {}

  void RunAllTestsStart() override {
    WriteTestOutput("[==========] Running all tests.", true);
  }

  void RunAllTestsEnd(
      const pw::unit_test::RunTestsSummary&) override {
    WriteTestOutput("[==========] Done running all tests.", true);
  }

  void TestCaseStart(const pw::unit_test::TestCase& test_case) override {
    WriteTestOutput("[ RUN      ] ", false);
    WriteTestOutput(test_case.suite_name, false);
    WriteTestOutput(".", false);
    WriteTestOutput(test_case.test_name, true);
  }

  void TestCaseEnd(const pw::unit_test::TestCase& test_case,
                   pw::unit_test::TestResult result) override {
    WriteTestOutput(result == pw::unit_test::TestResult::kSuccess
                        ? "[       OK ] "
                        : result == pw::unit_test::TestResult::kSkipped
                              ? "[  SKIPPED ] "
                              : "[  FAILED  ] ",
                    false);
    WriteTestOutput(test_case.suite_name, false);
    WriteTestOutput(".", false);
    WriteTestOutput(test_case.test_name, true);
  }

  void TestCaseExpect(const pw::unit_test::TestCase&,
                      const pw::unit_test::TestExpectation& expectation) override {
    if (!expectation.success) {
      WriteTestOutput("[ EXPECTATION FAILED ] ", false);
      WriteTestOutput(expectation.expression, true);
    }
  }

  void TestCaseDisabled(const pw::unit_test::TestCase& test_case) override {
    WriteTestOutput("[ DISABLED  ] ", false);
    WriteTestOutput(test_case.suite_name, false);
    WriteTestOutput(".", false);
    WriteTestOutput(test_case.test_name, true);
  }
};

// 1. Test pw_status
bool TestPwStatus() {
  pw::Status ok = pw::OkStatus();
  if (!ok.ok()) return false;

  pw::Status not_found = pw::Status::NotFound();
  if (not_found.ok()) return false;
  if (not_found != pw::Status::NotFound()) return false;

  pw::Status oom = pw::Status::ResourceExhausted();
  if (oom == ok) return false;

  auto try_helper = [](bool fail) -> pw::Status {
    if (fail) return pw::Status::InvalidArgument();
    return pw::OkStatus();
  };

  auto try_caller = [&](bool fail) -> pw::Status {
    PW_TRY(try_helper(fail));
    return pw::OkStatus();
  };

  if (!try_caller(false).ok()) return false;
  if (try_caller(true) != pw::Status::InvalidArgument()) return false;

  return true;
}

// 2. Test pw_result
bool TestPwResult() {
  pw::Result<int> res(42);
  if (!res.ok()) return false;
  if (res.value() != 42) return false;
  if (*res != 42) return false;

  pw::Result<int> err = pw::Status::OutOfRange();
  if (err.ok()) return false;
  if (err.status() != pw::Status::OutOfRange()) return false;

  auto get_val = [](bool fail) -> pw::Result<uint16_t> {
    if (fail) return pw::Status::Unavailable();
    return 1024U;
  };

  auto try_assign_caller = [&](bool fail) -> pw::Status {
    uint16_t val = 0;
    PW_TRY_ASSIGN(val, get_val(fail));
    if (val != 1024U) return pw::Status::Unknown();
    return pw::OkStatus();
  };

  if (!try_assign_caller(false).ok()) return false;
  if (try_assign_caller(true) != pw::Status::Unavailable()) return false;

  return true;
}

// 3. Test pw_span
bool TestPwSpan() {
  const uint8_t raw[] = {10, 20, 30, 40, 50};
  pw::span<const uint8_t> s(raw);

  if (s.size() != 5) return false;
  if (s.empty()) return false;
  if (s[0] != 10 || s[4] != 50) return false;

  auto sub = s.subspan(1, 3);
  if (sub.size() != 3) return false;
  if (sub[0] != 20 || sub[2] != 40) return false;

  return true;
}

// 4. Test pw_bytes
bool TestPwBytes() {
  std::byte b{0x42};
  if (std::to_integer<uint8_t>(b) != 0x42) return false;

  // Bit extraction
  uint8_t bits = pw::bytes::ExtractBits<uint8_t, 3, 0>(0xAB);
  if (bits != 0x0B) return false;

  // Sign extension
  int8_t ext = pw::bytes::SignExtend<4>(0b1111);
  if (ext != -1) return false;

  return true;
}

// 5. Test pw_varint
bool TestPwVarint() {
  std::array<std::byte, 10> buf{};

  // Unsigned 0U -> 1 byte (0x00)
  size_t len = pw::varint::Encode(0U, buf);
  if (len != 1 || buf[0] != std::byte{0x00}) return false;

  // Unsigned 127U -> 1 byte (0x7F)
  len = pw::varint::Encode(127U, buf);
  if (len != 1 || buf[0] != std::byte{0x7F}) return false;

  // Unsigned 300U -> 2 bytes (0xAC, 0x02)
  len = pw::varint::Encode(300U, buf);
  if (len != 2 || buf[0] != std::byte{0xAC} || buf[1] != std::byte{0x02}) return false;

  // Round-trip decode of unsigned value
  uint64_t decoded_val = 0;
  size_t read_bytes = pw::varint::Decode(pw::span<const std::byte>(buf.data(), len), &decoded_val);
  if (read_bytes != 2 || decoded_val != 300U) return false;

  // ZigZag encoding for signed integers
  if (pw::varint::ZigZagEncode(0) != 0U) return false;
  if (pw::varint::ZigZagEncode(-1) != 1U) return false;
  if (pw::varint::ZigZagEncode(1) != 2U) return false;
  if (pw::varint::ZigZagEncode(-2) != 3U) return false;

  // ZigZag decode
  if (pw::varint::ZigZagDecode(1U) != -1) return false;
  if (pw::varint::ZigZagDecode(2U) != 1) return false;
  if (pw::varint::ZigZagDecode(3U) != -2) return false;

  return true;
}

// Exercise non-trivial lifetimes and copy/move operations in fixed storage.
static uint8_t g_vector_tracked_live = 0U;
static uint8_t g_vector_tracked_destroyed = 0U;

struct VectorTracked {
  explicit VectorTracked(uint8_t value) : value(value) {
    ++g_vector_tracked_live;
  }
  VectorTracked(const VectorTracked& other) : value(other.value) {
    ++g_vector_tracked_live;
  }
  VectorTracked(VectorTracked&& other) noexcept : value(other.value) {
    ++g_vector_tracked_live;
    other.value = 0U;
  }
  VectorTracked& operator=(const VectorTracked& other) {
    value = other.value;
    return *this;
  }
  VectorTracked& operator=(VectorTracked&& other) noexcept {
    value = other.value;
    other.value = 0U;
    return *this;
  }
  ~VectorTracked() {
    --g_vector_tracked_live;
    ++g_vector_tracked_destroyed;
  }
  uint8_t value;
};

bool TestPwVectorNonTrivial() {
  g_vector_tracked_live = 0U;
  g_vector_tracked_destroyed = 0U;
  {
    pw::Vector<VectorTracked, 4> values;
    values.emplace_back(10U);
    VectorTracked copied(values.front());
    values.push_back(copied);
    VectorTracked moved(30U);
    values.push_back(std::move(moved));

    if (values.size() != 3U || g_vector_tracked_live != 5U) return false;
    if (values[0].value != 10U || values[1].value != 10U ||
        values[2].value != 30U) {
      return false;
    }

    // erase() move-assigns the tail and destroys exactly one live object.
    values.erase(values.begin() + 1);
    if (values.size() != 2U || values[0].value != 10U ||
        values[1].value != 30U || g_vector_tracked_live != 4U) {
      return false;
    }

    values.clear();
    if (!values.empty() || g_vector_tracked_live != 2U) return false;
  }
  return g_vector_tracked_live == 0U && g_vector_tracked_destroyed == 5U;
}

// 6. Test pw_containers (pw::Vector)
bool TestPwContainersVector() {
  pw::Vector<uint16_t, 4> vec;

  if (!vec.empty()) return false;
  if (vec.size() != 0) return false;
  if (vec.max_size() != 4) return false;

  vec.push_back(100);
  vec.push_back(200);
  vec.push_back(300);

  if (vec.size() != 3) return false;
  if (vec[0] != 100 || vec[1] != 200 || vec[2] != 300) return false;

  vec.push_back(400);
  if (!vec.full()) return false;

  vec.pop_back();
  if (vec.size() != 3 || vec.full()) return false;

  // erase() must shift the remaining elements without changing capacity.
  vec.push_back(400);
  vec.erase(vec.begin() + 1);
  if (vec.size() != 3 || vec.full()) return false;
  if (vec[0] != 100 || vec[1] != 300 || vec[2] != 400) return false;

  // Iterators expose the live range, not the entire fixed-capacity storage.
  uint16_t sum = 0;
  for (auto it = vec.begin(); it != vec.end(); ++it) {
    sum = static_cast<uint16_t>(sum + *it);
  }
  if (sum != 800) return false;

  vec.clear();
  if (!vec.empty() || vec.begin() != vec.end()) return false;

  return true;
}

// 7. Test pw_stream
bool TestPwStream() {
  std::array<std::byte, 16> buffer{};
  pw::stream::MemoryWriter writer(pw::ByteSpan(buffer.data(), buffer.size()));

  const std::byte payload[] = {std::byte{0xDE}, std::byte{0xAD}, std::byte{0xBE}, std::byte{0xEF}};
  if (!writer.Write(payload).ok()) return false;
  if (writer.bytes_written() != 4) return false;

  pw::stream::MemoryReader reader(writer.WrittenData());
  std::array<std::byte, 4> read_buf{};
  if (!reader.Read(read_buf).ok()) return false;

  if (read_buf[0] != std::byte{0xDE} ||
      read_buf[1] != std::byte{0xAD} ||
      read_buf[2] != std::byte{0xBE} ||
      read_buf[3] != std::byte{0xEF}) {
    return false;
  }

  return true;
}

// 8. Test pw_checksum (CRC-32 standard vector)
bool TestPwCrc32() {
  // Standard ASCII vector "123456789" produces IEEE 802.3 CRC-32: 0xCBF43926
  const char* kVector = "123456789";
  const uint32_t crc = pw::checksum::Crc32::Calculate(
      pw::as_bytes(pw::span(kVector, 9)));

  if (crc != 0xCBF43926UL) return false;

  // Incremental calculation
  pw::checksum::Crc32 incremental;
  incremental.Update(pw::as_bytes(pw::span(kVector, 4)));
  incremental.Update(pw::as_bytes(pw::span(kVector + 4, 5)));

  if (incremental.value() != 0xCBF43926UL) return false;

  return true;
}

// 9. Test pw_checksum (CRC-16 CCITT standard vector)
bool TestPwCrc16() {
  // Standard ASCII vector "123456789" produces CCITT CRC-16: 0x29B1
  const uint16_t crc16 = pw::checksum::Crc16Ccitt::Calculate(
      pw::as_bytes(pw::span("123456789", 9)));

  if (crc16 != 0x29B1U) return false;

  return true;
}

// 10. Test pw_hdlc (Encoder + Decoder full round-trip verification)
bool TestPwHdlcRoundtrip() {
  std::array<std::byte, 64> raw_stream{};
  pw::stream::MemoryWriter writer(pw::ByteSpan(raw_stream.data(), raw_stream.size()));

  const char* kTestData = "PIGWEED_AVR_OK";
  const uint64_t kAddress = 42;

  // Encode UI frame
  pw::Status encode_status = pw::hdlc::WriteUIFrame(
      kAddress,
      pw::as_bytes(pw::span(kTestData, 14)),
      writer);

  if (!encode_status.ok()) return false;
  if (writer.bytes_written() < 18) return false;

  // Frame must start and end with flag byte 0x7E
  if (raw_stream[0] != std::byte{0x7E}) return false;
  if (raw_stream[writer.bytes_written() - 1] != std::byte{0x7E}) return false;

  // Decode frame using pw::hdlc::DecoderBuffer
  pw::hdlc::DecoderBuffer<64> decoder;
  bool frame_found = false;

  for (const std::byte b : writer.WrittenData()) {
    pw::Result<pw::hdlc::Frame> result = decoder.Process(b);
    if (result.ok()) {
      frame_found = true;
      if (result->address() != kAddress) return false;
      if (result->data().size() != 14) return false;
      if (std::memcmp(result->data().data(), kTestData, 14) != 0) return false;
    }
  }

  return frame_found;
}

// 11. Test pw_assert
bool TestPwAssert() {
  PW_ASSERT(1 + 1 == 2);
  PW_CHECK(2 * 2 == 4);
  PW_CHECK_OK(pw::OkStatus());
  PW_CHECK_INT_EQ(10, 10);
  // Compile the fatal path without executing it.
  if (false) {
    PW_CRASH("compile-only fatal backend check");
  }
  return true;
}

// 12. Test C++20 ABI (Polymorphism and static guard runtime)
bool TestCxxAbi() {
  // Test polymorphism via base class reference
  std::array<std::byte, 16> buf{};
  pw::stream::MemoryWriter writer(pw::ByteSpan(buf.data(), buf.size()));
  pw::stream::Writer& writer_ref = writer;
  const std::byte b{0x55};
  if (!writer_ref.Write(pw::span(&b, 1)).ok()) return false;

  // Test static local initialization guard
  auto counter = []() -> int {
    static int count = 100;
    return ++count;
  };

  if (counter() != 101) return false;
  if (counter() != 102) return false;

  return true;
}

// 13. Test pw_crypto (SHA-256 NIST vectors, including two-block finalization)
bool TestPwCryptoSha256() {
  const char* msg = "abc";
  std::array<std::byte, pw::crypto::sha256::kDigestSizeBytes> digest{};
  auto status = pw::crypto::sha256::Hash(
      pw::as_bytes(pw::span(msg, 3)), pw::span(digest.data(), digest.size()));
  if (!status.ok()) return false;

  const std::array<uint8_t, 32> abc_expected = {
      0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea,
      0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
      0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c,
      0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
  if (std::memcmp(digest.data(), abc_expected.data(), abc_expected.size()) != 0) {
    return false;
  }

  // 56 bytes forces SHA-256 padding into a second compression block.
  std::array<char, 56> boundary_message{};
  boundary_message.fill('a');
  status = pw::crypto::sha256::Hash(
      pw::as_bytes(pw::span(boundary_message.data(), boundary_message.size())), pw::span(digest.data(), digest.size()));
  if (!status.ok()) return false;

  const std::array<uint8_t, 32> boundary_expected = {
      0xb3, 0x54, 0x39, 0xa4, 0xac, 0x6f, 0x09, 0x48,
      0xb6, 0xd6, 0xf9, 0xe3, 0xc6, 0xaf, 0x0f, 0x5f,
      0x59, 0x0c, 0xe2, 0x0f, 0x1b, 0xde, 0x70, 0x90,
      0xef, 0x79, 0x70, 0x68, 0x6e, 0xc6, 0x73, 0x8a};
  return std::memcmp(digest.data(), boundary_expected.data(), boundary_expected.size()) == 0;
}

// 15. Test pw_ring_buffer
bool TestPwRingBuffer() {
  std::array<std::byte, 64> raw_buffer{};
  pw::ring_buffer::PrefixedEntryRingBuffer ring;
  if (!ring.SetBuffer(pw::ByteSpan(raw_buffer.data(), raw_buffer.size())).ok()) return false;

  const std::byte entry1[] = {std::byte{0xAA}, std::byte{0xBB}};
  const std::byte entry2[] = {std::byte{0xCC}, std::byte{0xDD}, std::byte{0xEE}};

  if (!ring.PushBack(pw::span(entry1)).ok()) return false;
  if (!ring.PushBack(pw::span(entry2)).ok()) return false;
  if (ring.EntryCount() != 2) return false;

  std::array<std::byte, 8> read_buf{};
  size_t bytes_read = 0;
  if (!ring.PeekFront(pw::span(read_buf.data(), read_buf.size()), &bytes_read).ok()) return false;
  if (bytes_read != 2 || read_buf[0] != std::byte{0xAA} || read_buf[1] != std::byte{0xBB}) return false;
  if (!ring.PopFront().ok()) return false;

  if (!ring.PeekFront(pw::span(read_buf.data(), read_buf.size()), &bytes_read).ok()) return false;
  if (bytes_read != 3 || read_buf[0] != std::byte{0xCC}) return false;
  if (!ring.PopFront().ok()) return false;

  if (ring.EntryCount() != 0) return false;
  return true;
}

// 16. Test pw_function (Zero-heap callbacks and delegates)
bool TestPwFunction() {
  pw::InlineFunction<int(int), 16> triple = [](int val) { return val * 3; };
  if (triple(7) != 21) return false;

  int adder = 100;
  pw::InlineFunction<int(int), 16> add_offset = [&adder](int val) { return val + adder; };
  if (add_offset(5) != 105) return false;

  return true;
}

// 17. Test pw_string (Safe bounded inline strings)
bool TestPwString() {
  pw::InlineString<20> str = "Hello";
  str.append(" AVR");
  if (str.size() != 9) return false;
  if (str != "Hello AVR") return false;
  if (str.capacity() != 20) return false;
  return true;
}

// 18. Test pw_base64 (Encoding and decoding)
bool TestPwBase64() {
  const char* plain = "Pigweed";
  std::array<char, 16> encoded{};
  const size_t encoded_len = pw::base64::Encode(
      pw::as_bytes(pw::span(plain, 7)), pw::span(encoded.data(), encoded.size()));
  if (encoded_len != 12) {
    uart::Puts_P(PSTR("Base64: encoded length mismatch\r\n"));
    return false;
  }
  if (std::memcmp(encoded.data(), "UGlnd2VlZA==", 12) != 0) {
    uart::Puts_P(PSTR("Base64: encoded payload mismatch\r\n"));
    return false;
  }

  std::array<std::byte, 16> decoded{};
  // Check the C entry point separately from the C++ span/string_view wrapper.
  const size_t c_decoded_len = pw_Base64Decode(encoded.data(), encoded_len, decoded.data());
  if (c_decoded_len != 7 ||
      std::memcmp(decoded.data(), plain, 7) != 0) {
    uart::Puts_P(PSTR("Base64: C decoder mismatch: "));
    for (size_t i = 0; i < c_decoded_len && i < decoded.size(); ++i) {
      uart::PutHexByte(std::to_integer<uint8_t>(decoded[i]));
      uart::Putc(' ');
    }
    uart::Puts_P(PSTR("\r\n"));
    return false;
  }

  decoded.fill(std::byte{0});
  const size_t decoded_len = pw::base64::Decode(
      std::string_view(encoded.data(), encoded_len), pw::span(decoded.data(), decoded.size()));
  if (decoded_len != 7) {
    uart::Puts_P(PSTR("Base64: C++ decoded length mismatch\r\n"));
    return false;
  }
  if (std::memcmp(decoded.data(), plain, 7) != 0) {
    uart::Puts_P(PSTR("Base64: C++ decoded payload mismatch: "));
    for (size_t i = 0; i < decoded_len; ++i) {
      uart::PutHexByte(std::to_integer<uint8_t>(decoded[i]));
      uart::Putc(' ');
    }
    uart::Puts_P(PSTR("\r\n"));
    return false;
  }

  return true;
}

// 19. Test pw_tokenizer (Compile-time and runtime string hashing)
bool TestPwTokenizer() {
  constexpr uint32_t token = pw::tokenizer::Hash("Hello AVR Pigweed");
  uint32_t rt_token = pw::tokenizer::Hash("Hello AVR Pigweed");
  if (token == 0) return false;
  if (token != rt_token) return false;
  return true;
}

// 20. Test pw_chrono (SystemClock duration and time points)
bool TestPwChrono() {
  auto t1 = pw::chrono::SystemClock::now();
  auto t2 = pw::chrono::SystemClock::now();
  if (t2 < t1) return false;
  if ((t2 - t1) < pw::chrono::SystemClock::duration::zero()) return false;

  // The explicit tick hook must advance the backend clock deterministically.
  const auto before_step = pw::chrono::SystemClock::now();
  pw_chrono_avr_StepMillis(7);
  const auto after_step = pw::chrono::SystemClock::now();
  if ((after_step - before_step) < pw::chrono::SystemClock::duration(7)) {
    return false;
  }

  // SystemClock uses an extended 64-bit millisecond count across the native
  // 32-bit millis() rollover.
  const auto before_rollover = pw::chrono::SystemClock::now();
  pw_chrono_avr_StepMillis(UINT32_MAX);
  const auto after_rollover = pw::chrono::SystemClock::now();
  if ((after_rollover - before_rollover) !=
      pw::chrono::SystemClock::duration(UINT32_MAX)) {
    return false;
  }
  pw_chrono_avr_StepMillis(1U);
  return pw::chrono::SystemClock::now() > after_rollover;
}

// 21. Test pw_log (Tokenized logging to sink)
bool TestPwLog() {
  static bool sink_called = false;
  static uint8_t captured_level = 0;
  static size_t captured_size = 0;

  sink_called = false;
  captured_level = 0;
  captured_size = 0;

  pw_log_avr_SetLogSink([](uint8_t level, const uint8_t* log_data, size_t size) {
    (void)log_data;
    sink_called = true;
    captured_level = level;
    captured_size = size;
  });

  PW_LOG_INFO("AVR Log Test: val = %d", 123);

  pw_log_avr_SetLogSink(nullptr);

  if (!sink_called) return false;
  if (captured_size < 4) return false;  // Must contain at least the 4-byte token
  if (captured_level != PW_LOG_LEVEL_INFO) return false;

  return true;
}

static size_t g_system_timer_callback_count = 0U;
static size_t g_system_timer_second_callback_count = 0U;
static pw::chrono::SystemClock::time_point g_system_timer_last_deadline{};
static pw::chrono::SystemClock::time_point
    g_system_timer_second_last_deadline{};

void OnSystemTimerExpiry(pw::chrono::SystemClock::time_point expired_deadline) {
  ++g_system_timer_callback_count;
  g_system_timer_last_deadline = expired_deadline;
}

void OnSecondSystemTimerExpiry(
    pw::chrono::SystemClock::time_point expired_deadline) {
  ++g_system_timer_second_callback_count;
  g_system_timer_second_last_deadline = expired_deadline;
}

// 22. Test upstream pw::chrono::SystemTimer on the cooperative AVR backend.
bool TestPwSystemTimer() {
  using Clock = pw::chrono::SystemClock;
  g_system_timer_callback_count = 0U;
  g_system_timer_second_callback_count = 0U;
  g_system_timer_last_deadline = Clock::time_point{};
  g_system_timer_second_last_deadline = Clock::time_point{};

  pw::chrono::SystemTimer timer(&OnSystemTimerExpiry);
  pw::chrono::SystemTimer second_timer(&OnSecondSystemTimerExpiry);
  const Clock::time_point base = Clock::now();
  const Clock::time_point first_deadline = base + Clock::duration(5);
  const Clock::time_point second_deadline = base + Clock::duration(7);
#define PW_SYSTEM_TIMER_FAIL(case_id)                                      \
  do {                                                                        \
    uart::Puts_P(PSTR("[ TIMER TEST FAIL " #case_id " ]\\r\\n"));            \
    return false;                                                             \
  } while (false)

  // Two timers may be pending concurrently and both fire in one poll pass.
  timer.InvokeAt(first_deadline);
  second_timer.InvokeAt(second_deadline);
  if (pw::chrono::avr::PollSystemTimers() != 0U ||
      g_system_timer_callback_count != 0U ||
      g_system_timer_second_callback_count != 0U) {
    PW_SYSTEM_TIMER_FAIL(1);
  }

  pw_chrono_avr_StepMillis(4U);
  if (pw::chrono::avr::PollSystemTimers() != 0U ||
      g_system_timer_callback_count != 0U ||
      g_system_timer_second_callback_count != 0U) {
    PW_SYSTEM_TIMER_FAIL(2);
  }

  pw_chrono_avr_StepMillis(3U);
  if (pw::chrono::avr::PollSystemTimers() != 2U ||
      g_system_timer_callback_count != 1U ||
      g_system_timer_second_callback_count != 1U ||
      g_system_timer_last_deadline != first_deadline ||
      g_system_timer_second_last_deadline != second_deadline) {
    PW_SYSTEM_TIMER_FAIL(3);
  }

  // Cancel prevents a scheduled callback from firing.
  timer.InvokeAfter(Clock::duration(2));
  timer.Cancel();
  pw_chrono_avr_StepMillis(3U);
  if (pw::chrono::avr::PollSystemTimers() != 0U ||
      g_system_timer_callback_count != 1U ||
      g_system_timer_second_callback_count != 1U) {
    PW_SYSTEM_TIMER_FAIL(4);
  }

  // Re-arming the same timer via InvokeAfter fires exactly once, after at
  // least the requested delay.
  timer.InvokeAfter(Clock::duration(2));
  pw_chrono_avr_StepMillis(2U);
  if (pw::chrono::avr::PollSystemTimers() != 0U ||
      g_system_timer_callback_count != 1U ||
      g_system_timer_second_callback_count != 1U) {
    PW_SYSTEM_TIMER_FAIL(5);
  }
  pw_chrono_avr_StepMillis(1U);
  if (pw::chrono::avr::PollSystemTimers() != 1U ||
      g_system_timer_callback_count != 2U ||
      g_system_timer_second_callback_count != 1U) {
    PW_SYSTEM_TIMER_FAIL(6);
  }
#undef PW_SYSTEM_TIMER_FAIL
  return true;
}

// 23. Test pw_metric (groups, typed metrics, saturating atomics, & 1/2/4-byte shims)
bool TestPwMetric() {
  PW_METRIC_GROUP_STATIC(avr_group, "avr_test");
  PW_METRIC_GROUP_STATIC(avr_group, child_group, "child");
  PW_METRIC_STATIC(avr_group, avr_counter, "counter", 0u);
  PW_METRIC_TYPED_STATIC(avr_group, signed_gauge, "signed_gauge", int32_t, 0);
  PW_METRIC_TYPED_STATIC(avr_group, temp_c, "temp_c", float, 0.0f);
  PW_METRIC_TYPED_STATIC(child_group, link_up, "link_up", bool, false);

  // 4-byte uint32_t saturating atomic counter
  avr_counter.Set(0u);
  avr_counter.Decrement(1u);  // saturates at 0
  if (avr_counter.value() != 0u) return false;
  avr_counter.Increment();
  avr_counter.Increment(3u);
  avr_counter.Decrement(1u);
  if (avr_counter.value() != 3u) return false;
  avr_counter.Set(0xFFFFFFFEUL);
  avr_counter.Increment(10u);  // saturates at UINT32_MAX
  if (avr_counter.value() != 0xFFFFFFFFUL) return false;
  avr_counter.Set(3u);

  // 4-byte signed int32_t metric
  signed_gauge.Set(-10);
  signed_gauge.Increment(15);
  signed_gauge.Decrement(2);
  if (signed_gauge.value() != 3) return false;

  // 4-byte float metric
  temp_c.Set(23.5f);
  if (temp_c.value() < 23.4f || temp_c.value() > 23.6f) return false;

  // 1-byte bool metric
  link_up.Set(true);
  if (!link_up.value()) return false;
  link_up.Set(false);
  if (link_up.value()) return false;

  // 2-byte std::atomic<uint16_t> shim verification (fetch_add / add_fetch / CAS)
  std::atomic<uint16_t> u16_atom{100u};
  if (u16_atom.fetch_add(25u, std::memory_order_relaxed) != 100u) return false;
  if ((u16_atom += 5u) != 130u) return false;
  uint16_t expected = 130u;
  if (!u16_atom.compare_exchange_weak(expected, 200u, std::memory_order_relaxed)) {
    return false;
  }
  if (u16_atom.load(std::memory_order_relaxed) != 200u) return false;

  // Intrusive group/metric list structure
  if (avr_group.metrics().size() != 3u) return false;
  if (avr_group.children().size() != 1u) return false;
  if (child_group.metrics().size() != 1u) return false;
  if (avr_group.metrics().find(avr_counter.name()) != &avr_counter) return false;

  return true;
}

bool TestAvrUartBaudConfig() {
  constexpr auto k115200 = avr_port::ComputeAvrUartBaud(16000000UL, 115200UL);
  static_assert(k115200.use_u2x && k115200.ubrr == 16U);

  constexpr auto k57600 = avr_port::ComputeAvrUartBaud(16000000UL, 57600UL);
  static_assert(!k57600.use_u2x && k57600.ubrr == 16U);

  constexpr auto k300 = avr_port::ComputeAvrUartBaud(16000000UL, 300UL);
  static_assert(!k300.use_u2x && k300.ubrr == 3332U);

#if defined(UDR1) || defined(__AVR_ATmega2560__)
  // Simulate dirty bootloader state (U2X1 + MPCM1 set) before 57600 init.
  UCSR1A = static_cast<uint8_t>((UCSR1A & (1U << UDRE1)) | (1U << U2X1) |
                                (1U << MPCM1));
  {
    avr_port::AvrUartStream uart57600(57600UL, avr_port::UartPort::kUsart1);
    (void)uart57600;
    if ((UCSR1A & (1U << U2X1)) != 0U) return false;
    if ((UCSR1A & (1U << MPCM1)) != 0U) return false;
    const uint16_t ubrr1 =
        static_cast<uint16_t>((static_cast<uint16_t>(UBRR1H) << 8) | UBRR1L);
    if (ubrr1 != 16U) return false;
  }

  {
    avr_port::AvrUartStream uart115200(115200UL, avr_port::UartPort::kUsart1);
    (void)uart115200;
    if ((UCSR1A & (1U << U2X1)) == 0U) return false;
    if ((UCSR1A & (1U << MPCM1)) != 0U) return false;
    const uint16_t ubrr1 =
        static_cast<uint16_t>((static_cast<uint16_t>(UBRR1H) << 8) | UBRR1L);
    if (ubrr1 != 16U) return false;
  }
#endif

  return true;
}


}  // namespace

TEST(PigweedAvr, Status) {
  EXPECT_TRUE(TestPwStatus());
}

TEST(PigweedAvr, Result) {
  EXPECT_TRUE(TestPwResult());
}

TEST(PigweedAvr, Span) {
  EXPECT_TRUE(TestPwSpan());
}

TEST(PigweedAvr, Bytes) {
  EXPECT_TRUE(TestPwBytes());
}

TEST(PigweedAvr, Varint) {
  EXPECT_TRUE(TestPwVarint());
}

TEST(PigweedAvr, Vector) {
  EXPECT_TRUE(TestPwContainersVector());
}

TEST(PigweedAvr, VectorNonTrivial) {
  EXPECT_TRUE(TestPwVectorNonTrivial());
}

TEST(PigweedAvr, Stream) {
  EXPECT_TRUE(TestPwStream());
}

TEST(PigweedAvr, Crc32) {
  EXPECT_TRUE(TestPwCrc32());
}

TEST(PigweedAvr, Crc16) {
  EXPECT_TRUE(TestPwCrc16());
}

TEST(PigweedAvr, HdlcRoundtrip) {
  EXPECT_TRUE(TestPwHdlcRoundtrip());
}

TEST(PigweedAvr, Assert) {
  EXPECT_TRUE(TestPwAssert());
}

TEST(PigweedAvr, CxxAbi) {
  EXPECT_TRUE(TestCxxAbi());
}

TEST(PigweedAvr, CryptoSha256) {
  EXPECT_TRUE(TestPwCryptoSha256());
}

TEST(PigweedAvr, RingBuffer) {
  EXPECT_TRUE(TestPwRingBuffer());
}

TEST(PigweedAvr, Function) {
  EXPECT_TRUE(TestPwFunction());
}

TEST(PigweedAvr, String) {
  EXPECT_TRUE(TestPwString());
}

TEST(PigweedAvr, Base64) {
  EXPECT_TRUE(TestPwBase64());
}

TEST(PigweedAvr, Tokenizer) {
  EXPECT_TRUE(TestPwTokenizer());
}

TEST(PigweedAvr, Chrono) {
  EXPECT_TRUE(TestPwChrono());
}

TEST(PigweedAvr, Log) {
  EXPECT_TRUE(TestPwLog());
}

TEST(PigweedAvr, SystemTimer) {
  EXPECT_TRUE(TestPwSystemTimer());
}

TEST(PigweedAvr, Metric) {
  EXPECT_TRUE(TestPwMetric());
}

TEST(PigweedAvr, AvrUartBaudConfig) {
  EXPECT_TRUE(TestAvrUartBaudConfig());
}


int main() {
  uart::Init();
  uart::Puts_P(PSTR("\r\n========================================\r\n"));
  uart::Puts_P(PSTR("  PIGWEED AVR 8-BIT FULL PORT TEST SUITE  \r\n"));
  uart::Puts_P(PSTR("========================================\r\n"));

  AvrTestEventHandler event_handler;
  pw::unit_test::RegisterEventHandler(&event_handler);
  const int result = RUN_ALL_TESTS();
  if (result == 0) {
    uart::Puts_P(PSTR("[  PASSED  ] 100% OF PORTED PIGWEED MODULES VERIFIED OK!\r\n"));
  } else {
    uart::Puts_P(PSTR("[  FAILED  ] SOME TESTS FAILED!\r\n"));
  }
  uart::FlushAndHalt();
  return result;
}
