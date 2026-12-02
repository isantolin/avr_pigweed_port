#include <stdint.h>

// Link-time smoke firmware for the MKR WiFi 1010 SAMD21G18A target.
// Hardware initialization is performed by the pinned CMSIS startup path.
int main(void) {
  volatile uint32_t heartbeat = 0;
  for (;;) {
    ++heartbeat;
  }
}
