// File: src/PigweedAVR.h
#pragma once

// AVR RPC runs on the cooperative single-threaded event loop. Match the
// ATmega2560 Bazel platform's upstream Pigweed no-global-mutex configuration;
// do not pull in an unavailable/unsafe bare-metal mutex backend.
#ifndef PW_RPC_USE_GLOBAL_MUTEX
#define PW_RPC_USE_GLOBAL_MUTEX 0
#endif

#ifndef PW_TRANSFER_COOPERATIVE
#define PW_TRANSFER_COOPERATIVE 1
#endif
#ifndef PW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY
#define PW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY 2
#endif
#ifndef PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE
#define PW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE 128
#endif

/// Master header for Pigweed AVR Arduino Library
/// Provides full access to ported Pigweed modules and AVR backends.

#include <stdint.h>
#include <stddef.h>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#ifdef abs
#undef abs
#endif
#ifdef round
#undef round
#endif

// 1. Foundation and Error Handling
#include "pw_status/status.h"
#include "pw_status/try.h"
#include "pw_result/result.h"
#include "pw_span/span.h"
#include "pw_bytes/span.h"

namespace pw {
using byte = std::byte;
}
#include "pw_varint/varint.h"
// pw::Vector is supported by the Port's C++17 avr-libstdcpp toolchain. Include
// it explicitly in applications that use the fixed-capacity container.
#include "pw_function/function.h"

// 2. Framing and Data Streaming
#include "pw_stream/stream.h"
#include "pw_stream/memory_stream.h"
#include "pw_checksum/crc32.h"
#include "pw_checksum/crc16_ccitt.h"
#include "pw_hdlc/encoder.h"
#include "pw_hdlc/decoder.h"
#include "pw_hdlc/rpc_channel.h"
#include "pw_rpc/client.h"
#include "pw_rpc/server.h"
#include "pw_rpc/raw/client_reader_writer.h"
#include "pw_rpc/raw/server_reader_writer.h"
// The generated pw_transfer PWPB/raw-RPC bindings are produced by the
// Bazel protocol-generation targets. Keep host and non-Mega Arduino exports
// independent of those optional generated headers.
#if defined(__AVR_ATmega2560__)
#include "pw_transfer/handler.h"
#include "pw_transfer/transfer_thread.h"
#include "pw_transfer/transfer.h"
#include "pw_transfer/client.h"
#include "pw_transfer/cooperative_handler_registration.h"
#endif
#include "arduino_stream.h"

// 3. Tokenization and Utilities
#include "pw_tokenizer/hash.h"
#include "pw_string/string.h"
#include "pw_base64/base64.h"

// 4. Diagnostics and Logging
#include "pw_chrono/system_clock.h"
#include "pw_chrono/system_timer.h"
#include "pw_chrono_avr/system_clock_avr.h"
#include "pw_log/log.h"
#include "pw_log_avr/log_avr.h"

// 5. Cooperative Timer and Arduino HAL Backends
#include "pw_chrono_avr/system_timer.h"
#if __has_include(<SPI.h>)
#include "pw_spi_avr/initiator.h"
#endif
#if __has_include(<Arduino.h>)
#include "pw_digital_io_avr/digital_io.h"
#include "pw_analog_avr/analog_input.h"
#endif

// 6. Metrics (with AVR ATOMIC_BLOCK shims and optional pwpb MetricService)
#if __has_include("pw_metric/metric.h")
#include "pw_metric/metric.h"
#endif
#if __has_include("pw_metric/global.h")
#include "pw_metric/global.h"
#endif
#if defined(__AVR_ATmega2560__) && \
    __has_include("pw_metric/metric_service_pwpb.h") && \
    __has_include("pw_metric_proto/metric_service.pwpb.h") && \
    __has_include("pw_metric_proto/metric_service.raw_rpc.pb.h")
#include "pw_metric/metric_service_pwpb.h"
#endif
