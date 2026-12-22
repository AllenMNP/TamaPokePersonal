#include "daycare_spacing.h"
#include <cassert>
#include <cstdint>

int main() {
  const RpsBounds blue{4, 19, 0, 20, true};
  const RpsBounds orange{2, 23, 0, 20, true};
  const int16_t blueCenter = 48;
  const int16_t orangeCenter = daycareFacingCenter(blueCenter, 32, blue, 40, orange);
  const int16_t blueEnd = blueCenter - 32 * 2 / 2 + (blue.right + 1) * 2;
  const int16_t orangeStart = orangeCenter - 40 * 2 / 2 + orange.left * 2;
  assert(orangeStart - blueEnd == 5);
  // Transparent padding and uneven frame widths must not affect the gap.
  const RpsBounds wide{20, 45, 0, 10, true};
  const RpsBounds padded{16, 35, 0, 10, true};
  const int16_t x = daycareFacingCenter(blueCenter, 64, wide, 64, padded);
  assert((x - 64 + padded.left * 2) -
         (blueCenter - 64 + (wide.right + 1) * 2) == 5);
}
