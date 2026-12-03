// Port of src/Effects.cpp - must stay in sync with the firmware so the
// preview shows exactly what the trees show (same formulas, same epoch time).
'use strict';

const TreeEffects = (() => {
  const U32 = 4294967296;
  const u32 = (n) => ((n % U32) + U32) % U32;  // for large Numbers (int64 -> uint32 cast)

  const scale8 = (i, s) => (i * (s + 1)) >> 8;
  const sin8 = (t) => {
    const v = Math.round(128 + 127.5 * Math.sin(((t & 255) / 256) * 2 * Math.PI));
    return Math.max(0, Math.min(255, v));
  };
  const ease8InOutCubic = (i) => {
    const ii = scale8(i, i);
    const iii = scale8(ii, i);
    return Math.max(0, Math.min(255, 3 * ii - 2 * iii));
  };

  const ease8InOutQuad = (i) => {
    const j = i & 0x80 ? 255 - i : i;
    const jj2 = scale8(j, j) << 1;
    return i & 0x80 ? 255 - jj2 : jj2;
  };
  const lerp8by8 = (a, b, f) => (b > a ? a + scale8(b - a, f) : a - scale8(a - b, f));

  function hash32(x) {
    x >>>= 0;
    x ^= x >>> 16;
    x = Math.imul(x, 0x7feb352d) >>> 0;
    x ^= x >>> 15;
    x = Math.imul(x, 0x846ca68b) >>> 0;
    x ^= x >>> 16;
    return x >>> 0;
  }

  const scaledPeriod = (baseMs, speed) => Math.floor((baseMs * 5) / (speed || 1));
  const phase8 = (now, period) => Math.floor(((now % period) * 256) / period);
  const cycleIndex = (now, period) => u32(Math.floor(now / period));

  const nscale8Video = (c, s) => c.map((x) => ((x * s) >> 8) + (x && s ? 1 : 0));
  const blend = (a, b, amt) => a.map((x, k) => Math.round(x + ((b[k] - x) * amt) / 255));

  function hsv(h8) {
    const h = (h8 / 256) * 6;
    const i = Math.floor(h);
    const f = h - i;
    const q = Math.round(255 * (1 - f));
    const t = Math.round(255 * f);
    return [[255, t, 0], [q, 255, 0], [0, 255, t], [0, q, 255], [t, 0, 255], [255, 0, q]][i % 6];
  }

  // Linear-light mixing for moving light (see mixLinear() in Effects.cpp).
  const LINEAR = Array.from({ length: 256 }, (_, i) => Math.round(Math.pow(i / 255, 2.8) * 65535));
  function toPerceptual(lin) {
    if (lin === 0) return 0;
    let p = 0;
    for (let bit = 0x80; bit; bit >>= 1) if (LINEAR[p | bit] <= lin) p |= bit;
    if (p < 255 && LINEAR[p + 1] - lin < lin - LINEAR[p]) p++;
    return p;
  }
  const mixLinear = (bg, bgScale, head, w) => bg.map((x, k) => {
    const b = Math.floor((LINEAR[x] * bgScale) / 255);
    return toPerceptual(Math.floor((b * (255 - w) + LINEAR[head[k]] * w) / 255));
  });

  const BLACK = [0, 0, 0];
  const WARM_SPARKLE = [0xff, 0xb4, 0x6b];  // ~3000 K

  function hexToRgb(hex) {
    const v = parseInt(String(hex).replace('#', ''), 16);
    return [(v >> 16) & 255, (v >> 8) & 255, v & 255];
  }

  // state: {mode, colors: ['#rrggbb', ...], speed, brightness}
  function render(state, count, now) {
    const colors = (state.colors || []).map(hexToRgb);
    const n = colors.length;
    const speed = state.speed || 5;
    const at = (idx) => colors[idx % n];
    const leds = new Array(count).fill(BLACK);

    if (state.mode === 'off') return leds;
    if (n === 0 && state.mode !== 'rainbow') return leds;

    switch (state.mode) {
      case 'solid':
        for (let i = 0; i < count; i++) leds[i] = at(i);
        break;
      case 'breathe': {
        const period = scaledPeriod(4000, speed);
        const f = phase8(now, period);
        const level = 40 + scale8(sin8(f - 64), 215);
        const idx = cycleIndex(now, period);
        let c = at(idx);
        if (f >= 224) c = blend(c, at(idx + 1), (f - 224) * 8 + 7);
        leds.fill(nscale8Video(c, level));
        break;
      }
      case 'fade': {
        const period = scaledPeriod(3000, speed);
        const idx = cycleIndex(now, period);
        leds.fill(blend(at(idx), at(idx + 1), ease8InOutCubic(phase8(now, period))));
        break;
      }
      case 'rainbow': {
        const base = phase8(now, scaledPeriod(6000, speed));
        for (let i = 0; i < count; i++) leds[i] = hsv((base + Math.floor((i * 256) / count)) & 255);
        break;
      }
      case 'chase': {
        const step = scaledPeriod(150, speed);
        const headQ = Math.floor((now * 256) / step);
        const lapLen = count * 256;
        const background = n > 1 ? colors[0] : BLACK;
        const tail = [255, 115, 38, 0];
        for (let i = 0; i < count; i++) {
          const a = headQ - i * 256;
          let lap = Math.floor(a / lapLen);
          let d = a - lap * lapLen;
          if (d >= lapLen - 256) {
            d -= lapLen;
            lap++;
          }
          let level;
          if (d < 0) {
            level = Math.floor(((256 + d) * 255) / 256);
          } else {
            const k = d >> 8;
            level = k < 3 ? lerp8by8(tail[k], tail[k + 1], d & 0xff) : 0;
          }
          const head = n > 1 ? colors[1 + (lap % (n - 1))] : colors[0];
          leds[i] = mixLinear(background, 128, head, level);
        }
        break;
      }
      case 'candle': {
        const step = scaledPeriod(160, speed);
        const bright = colors[0];
        const dim = n > 1 ? colors[1] : colors[0];
        for (let i = 0; i < count; i++) {
          const local = now + (hash32(Math.imul(i, 7919)) % step);
          const k = cycleIndex(local, step);
          const f = phase8(local, step);
          const seed = Math.imul(i + 1, 40503);
          const a = hash32(Math.imul(k, 2654435761) ^ seed) >>> 24;
          const b = hash32(Math.imul((k + 1) >>> 0, 2654435761) ^ seed) >>> 24;
          const v = lerp8by8(a, b, ease8InOutQuad(f));
          leds[i] = nscale8Video(blend(dim, bright, v), 140 + scale8(v, 115));
        }
        break;
      }
      case 'twinkle':
      default: {
        const slot = scaledPeriod(1200, speed);
        const half = Math.floor(slot / 2);
        for (let i = 0; i < count; i++) {
          const local = now + (hash32(Math.imul(i, 7919)) % slot);
          const slotIdx = cycleIndex(local, slot);
          const within = local % slot;
          const r = hash32(Math.imul(slotIdx, 2654435761) ^ Math.imul(i + 1, 40503));
          const base = nscale8Video(at(i), 160);
          if (r % 3 === 0) {
            const env = Math.min(255, Math.floor(((within < half ? within : slot - within) * 255) / half));
            const sparkle = n > 1 ? at(r >>> 8) : WARM_SPARKLE;
            leds[i] = blend(base, sparkle, env);
          } else {
            leds[i] = base;
          }
        }
      }
    }
    return leds;
  }

  return { render };
})();
