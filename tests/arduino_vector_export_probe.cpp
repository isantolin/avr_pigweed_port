// Consumer-side compile probe for the exported Pigweed AVR Arduino library.
// This intentionally lives outside production sources and Port-owned STL audits.
#include <stdint.h>

#include "pw_containers/vector.h"

int main() {
  pw::Vector<uint8_t, 4> values;
  values.push_back(0x2A);
  values.push_back(0x55);
  return values.size() == 2 && values[0] == 0x2A && values[1] == 0x55
             ? 0
             : 1;
}
