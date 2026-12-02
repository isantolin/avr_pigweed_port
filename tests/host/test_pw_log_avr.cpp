#include <cstddef>
#include <cstdint>

#include "pw_log_avr/log_avr.h"
#include "pw_unit_test/framework.h"

namespace {

uint8_t g_levels[4]{};
size_t g_log_count = 0U;

void CaptureLog(uint8_t level, const uint8_t*, size_t) {
  if (g_log_count < sizeof(g_levels)) {
    g_levels[g_log_count] = level;
  }
  ++g_log_count;
}

void ResetCapture() {
  g_levels[0] = 0U;
  g_levels[1] = 0U;
  g_levels[2] = 0U;
  g_levels[3] = 0U;
  g_log_count = 0U;
}

void ReplacementSink(uint8_t level, const uint8_t*, size_t) {
  if (level == 3U) {
    ++g_log_count;
  }
}

void ReplacingSink(uint8_t, const uint8_t*, size_t) {
  // The backend must invoke sinks outside its atomic snapshot section.
  pw_log_avr_SetLogSink(&ReplacementSink);
}

}  // namespace

TEST(PwLogAvr, LevelFilteringAndSinkReplacement) {
  const uint8_t payload[] = {0x12U, 0x34U};

  pw_log_avr_SetLogSink(&CaptureLog);
  pw_log_avr_SetMinLevel(0U);
  EXPECT_TRUE(pw_log_avr_GetMinLevel() == 0U);
  ResetCapture();
  pw_log_avr_HandleLog(0U, payload, sizeof(payload));
  pw_log_avr_HandleLog(4U, payload, sizeof(payload));
  EXPECT_TRUE(g_log_count == 2U);
  EXPECT_TRUE(g_levels[0] == 0U);
  EXPECT_TRUE(g_levels[1] == 4U);

  pw_log_avr_SetMinLevel(2U);
  EXPECT_TRUE(pw_log_avr_GetMinLevel() == 2U);
  ResetCapture();
  pw_log_avr_HandleLog(1U, payload, sizeof(payload));
  pw_log_avr_HandleLog(2U, payload, sizeof(payload));
  pw_log_avr_HandleLog(4U, payload, sizeof(payload));
  EXPECT_TRUE(g_log_count == 2U);
  EXPECT_TRUE(g_levels[0] == 2U);
  EXPECT_TRUE(g_levels[1] == 4U);

  pw_log_avr_SetLogSink(&ReplacingSink);
  ResetCapture();
  pw_log_avr_HandleLog(2U, payload, sizeof(payload));
  EXPECT_TRUE(g_log_count == 0U);
  pw_log_avr_HandleLog(3U, payload, sizeof(payload));
  EXPECT_TRUE(g_log_count == 1U);

  pw_log_avr_SetLogSink(nullptr);
  pw_log_avr_HandleLog(4U, payload, sizeof(payload));
  pw_log_avr_SetMinLevel(0U);
}
