// File: pw_crypto_avr/public/pw_crypto/sha256_backend.h
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace pw::crypto::sha256::backend {

struct NativeSha256Context {
  std::array<std::uint32_t, 8> state{};
  uint64_t total_bits;
  std::array<std::uint8_t, 64> buffer{};
  size_t buffer_len;
};

}  // namespace pw::crypto::sha256::backend
