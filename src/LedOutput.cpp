#include "LedOutput.h"

#include <math.h>

#include "Config.h"

namespace {

constexpr float kGamma = 2.8f;

uint16_t gGamma16[256];
bool gGammaReady = false;
uint8_t gFrameNo = 0;

// Frame order of the 4-step ordered dither (Bayer 2x2 in time).
constexpr uint8_t kOrder[4] = {0, 2, 1, 3};

void initTables() {
  for (int i = 0; i < 256; i++) {
    gGamma16[i] = static_cast<uint16_t>(lroundf(powf(i / 255.0f, kGamma) * 65535.0f));
  }
  gGammaReady = true;
}

// Ordered temporal dithering with 2 fractional bits. Each pattern repeats
// within 4 frames (>= 50 Hz at 200 fps). A sigma-delta with full 8-bit
// fractions produced long, irregular on/off sequences for tiny values,
// which showed up as slow "breathing" at low brightness.
uint8_t dither(uint16_t value16, uint8_t phase) {
  uint16_t base = value16 >> 8;
  uint8_t quarters = ((value16 & 0xFF) + 32) >> 6;  // 0..4, rounded
  if (quarters == 4) return base >= 255 ? 255 : base + 1;
  // Below one step: round instead of toggling between off and on, which is
  // the most visible kind of flicker.
  if (base == 0) return quarters >= 2 ? 1 : 0;
  return base + (quarters > kOrder[phase & 3] ? 1 : 0);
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
