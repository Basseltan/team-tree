#include "LedOutput.h"

#include <math.h>

#include "Config.h"

namespace {

constexpr float kGamma = 2.8f;

uint16_t gGamma16[256];
bool gGammaReady = false;

// Fractional remainder per channel, carried over to the next frame.
uint8_t gError[kNumLeds * 3];

void initTables() {
  for (int i = 0; i < 256; i++) {
    gGamma16[i] = static_cast<uint16_t>(lroundf(powf(i / 255.0f, kGamma) * 65535.0f));
  }
  // Different start values so the LEDs don't all toggle in the same frame.
  for (uint16_t i = 0; i < sizeof(gError); i++) gError[i] = static_cast<uint8_t>(i * 97);
  gGammaReady = true;
}

uint8_t dither(uint16_t value16, uint8_t& error) {
  uint16_t acc = static_cast<uint16_t>(error) + (value16 & 0xFF);
  error = acc & 0xFF;
  uint16_t out = (value16 >> 8) + (acc >> 8);
  return out > 255 ? 255 : static_cast<uint8_t>(out);
}

}  // namespace

void ledOutput(const CRGB* in, CRGB* out, uint16_t count, uint8_t brightness) {
  if (!gGammaReady) initTables();
  if (count > kNumLeds) count = kNumLeds;
  for (uint16_t i = 0; i < count; i++) {
    for (uint8_t c = 0; c < 3; c++) {
      uint32_t v = static_cast<uint32_t>(gGamma16[in[i].raw[c]]) * brightness / 255;
      out[i].raw[c] = dither(static_cast<uint16_t>(v), gError[i * 3 + c]);
    }
  }
}
