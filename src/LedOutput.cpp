#include "LedOutput.h"

#include <math.h>

#include "Config.h"

namespace {

constexpr float kGamma = 2.8f;

uint16_t gGamma16[256];
bool gGammaReady = false;
uint8_t gFrameNo = 0;

void initTables() {
  for (int i = 0; i < 256; i++) {
    gGamma16[i] = static_cast<uint16_t>(lroundf(powf(i / 255.0f, kGamma) * 65535.0f));
  }
  gGammaReady = true;
}

// Temporal dithering with one extra bit: a value halfway between two steps
// alternates every frame (100 Hz at 200 fps). Tested on the tree:
//  - sigma-delta with 8-bit fractions: slow "breathing" for small values
//    (long, irregular on/off sequences),
//  - 4-frame patterns (2 extra bits): visible 50 Hz flicker.
uint8_t dither(uint16_t value16, uint8_t phase) {
  uint16_t base = value16 >> 8;
  uint8_t halves = ((value16 & 0xFF) + 64) >> 7;  // fraction rounded to 0, 1/2, 1
  if (halves == 2) return base >= 255 ? 255 : base + 1;
  // Below one step: round instead of toggling between off and on, which is
  // the most visible kind of flicker.
  if (base == 0) return halves;
  return base + (halves & phase & 1);
}

}  // namespace

void ledOutput(const CRGB* in, CRGB* out, uint16_t count, uint8_t brightness) {
  if (!gGammaReady) initTables();
  gFrameNo++;
  for (uint16_t i = 0; i < count; i++) {
    // Shift the pattern per LED so the LEDs don't all step up together;
    // the three channels of one LED share it to keep the hue steady.
    uint8_t phase = gFrameNo + i;
    for (uint8_t c = 0; c < 3; c++) {
      uint32_t v = static_cast<uint32_t>(gGamma16[in[i].raw[c]]) * brightness / 255;
      out[i].raw[c] = dither(static_cast<uint16_t>(v), phase);
    }
  }
}
