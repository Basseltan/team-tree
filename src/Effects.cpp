#include "Effects.h"

namespace {

// Deterministic integer hash - identical on every tree, so "random" twinkles
// still happen on the same LEDs at the same time everywhere.
uint32_t hash32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

// speed 5 = base period, 10 = twice as fast, 1 = five times slower.
uint32_t scaledPeriod(uint32_t baseMs, uint8_t speed) {
  return baseMs * 5U / (speed == 0 ? 1U : speed);
}

// Position within the current period, 0..255.
uint8_t phase8(int64_t nowMs, uint32_t periodMs) {
  return static_cast<uint8_t>(static_cast<uint64_t>(nowMs % periodMs) * 256U / periodMs);
}

uint32_t cycleIndex(int64_t nowMs, uint32_t periodMs) {
  return static_cast<uint32_t>(nowMs / periodMs);
}

const CRGB& colorAt(const TreeState& s, uint32_t index) {
  return s.colors[index % s.colorCount];
}

void renderSolid(const TreeState& s, CRGB* leds, uint16_t count) {
  for (uint16_t i = 0; i < count; i++) leds[i] = colorAt(s, i);
}

void renderBreathe(const TreeState& s, CRGB* leds, uint16_t count, int64_t now) {
  uint32_t period = scaledPeriod(4000, s.speed);
  // Start at the dark point of the sine so the colour switches while dim.
  // (Levels are perceptual; the output stage applies gamma.)
  uint8_t f = phase8(now, period);
  uint8_t level = 40 + scale8(sin8(f - 64), 215);
  uint32_t idx = cycleIndex(now, period);
  CRGB c = colorAt(s, idx);
  // Cross-fade to the next colour during the dim end of the cycle instead
  // of switching abruptly at the darkest point.
  if (f >= 224) c = blend(c, colorAt(s, idx + 1), (f - 224) * 8 + 7);
  c.nscale8_video(level);
  fill_solid(leds, count, c);
}

void renderFade(const TreeState& s, CRGB* leds, uint16_t count, int64_t now) {
  uint32_t period = scaledPeriod(3000, s.speed);
  uint32_t idx = cycleIndex(now, period);
  CRGB c = blend(colorAt(s, idx), colorAt(s, idx + 1), ease8InOutCubic(phase8(now, period)));
  fill_solid(leds, count, c);
}

void renderRainbow(const TreeState& s, CRGB* leds, uint16_t count, int64_t now) {
  uint8_t base = phase8(now, scaledPeriod(6000, s.speed));
  for (uint16_t i = 0; i < count; i++) {
    leds[i] = CHSV(base + i * 256 / count, 255, 255);
  }
}

void renderChase(const TreeState& s, CRGB* leds, uint16_t count, int64_t now) {
  uint32_t step = scaledPeriod(150, s.speed);
  // Head position in 1/256 LED, so it glides between LEDs instead of jumping.
  int64_t headQ = now * 256 / step;
  int64_t lapLen = static_cast<int64_t>(count) * 256;
  // With >1 colour: first colour is the background, the head cycles through
  // the remaining colours lap by lap.
  CRGB background = s.colorCount > 1 ? s.colors[0] : CRGB::Black;
  background.nscale8_video(130);
  // Level 0, 1, 2, 3 LEDs behind the head (interpolated in between).
  constexpr uint8_t kTail[] = {255, 190, 120, 0};
  for (uint16_t i = 0; i < count; i++) {
    int64_t a = headQ - static_cast<int64_t>(i) * 256;
    int64_t lap = a / lapLen;
    int32_t d = static_cast<int32_t>(a % lapLen);  // distance behind the head
    // The LED just ahead of the head fades in (and belongs to the next lap,
    // so the colour doesn't change while it is lit).
    if (d >= lapLen - 256) {
      d -= lapLen;
      lap++;
    }
    uint8_t level;
    if (d < 0) {
      level = static_cast<uint8_t>((256 + d) * 255 / 256);
    } else {
      uint32_t k = d >> 8;
      level = k < 3 ? lerp8by8(kTail[k], kTail[k + 1], d & 0xFF) : 0;
    }
    CRGB head = s.colorCount > 1 ? s.colors[1 + lap % (s.colorCount - 1)] : s.colors[0];
    leds[i] = blend(background, head, level);
  }
}

void renderTwinkle(const TreeState& s, CRGB* leds, uint16_t count, int64_t now) {
  uint32_t slot = scaledPeriod(1200, s.speed);
  for (uint16_t i = 0; i < count; i++) {
    // Stagger the slots per LED so not all LEDs change at once.
    int64_t local = now + hash32(i * 7919U) % slot;
    uint32_t slotIdx = cycleIndex(local, slot);
    uint32_t within = static_cast<uint32_t>(local % slot);
    uint32_t r = hash32(slotIdx * 2654435761U ^ (i + 1) * 40503U);

    CRGB base = colorAt(s, i);
    base.nscale8_video(160);
    if (r % 3 == 0) {
      // Triangle envelope 0 -> 255 -> 0 across the slot.
      uint32_t half = slot / 2;
      uint8_t env = within < half ? within * 255 / half : (slot - within) * 255 / half;
      CRGB sparkle = s.colorCount > 1 ? colorAt(s, r >> 8) : CRGB(0xFFB46B);  // ~3000 K
      leds[i] = blend(base, sparkle, env);
    } else {
      leds[i] = base;
    }
  }
}

// Flickering candles: every LED follows its own smooth random curve. When
// it dims, it also shifts from the first colour towards the second (a
// candle gets redder when the flame shrinks).
void renderCandle(const TreeState& s, CRGB* leds, uint16_t count, int64_t now) {
  uint32_t step = scaledPeriod(160, s.speed);
  const CRGB& bright = s.colors[0];
  const CRGB& dim = s.colorCount > 1 ? s.colors[1] : s.colors[0];
  for (uint16_t i = 0; i < count; i++) {
    int64_t local = now + hash32(i * 7919U) % step;
    uint32_t k = cycleIndex(local, step);
    uint8_t f = phase8(local, step);
    uint32_t seed = (i + 1) * 40503U;
    uint8_t a = hash32(k * 2654435761U ^ seed) >> 24;
    uint8_t b = hash32((k + 1) * 2654435761U ^ seed) >> 24;
    uint8_t n = lerp8by8(a, b, ease8InOutQuad(f));
    CRGB c = blend(dim, bright, n);
    c.nscale8_video(140 + scale8(n, 115));
    leds[i] = c;
  }
}

}  // namespace

void renderEffect(const TreeState& state, CRGB* leds, uint16_t count, int64_t nowMs) {
  if (state.colorCount == 0 && state.mode != Mode::Rainbow && state.mode != Mode::Off) {
    fill_solid(leds, count, CRGB::Black);
    return;
  }
  switch (state.mode) {
    case Mode::Off:
      fill_solid(leds, count, CRGB::Black);
      break;
    case Mode::Solid:
      renderSolid(state, leds, count);
      break;
    case Mode::Breathe:
      renderBreathe(state, leds, count, nowMs);
      break;
    case Mode::Fade:
      renderFade(state, leds, count, nowMs);
      break;
    case Mode::Rainbow:
      renderRainbow(state, leds, count, nowMs);
      break;
    case Mode::Chase:
      renderChase(state, leds, count, nowMs);
      break;
    case Mode::Twinkle:
      renderTwinkle(state, leds, count, nowMs);
      break;
    case Mode::Candle:
      renderCandle(state, leds, count, nowMs);
      break;
  }
}
