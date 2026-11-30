// Output stage between the effects and the strip.
//
// The effects work with "perceptual" 8-bit colours - the same values a user
// picks in the app. Before they go to the LEDs they are
//  1. gamma corrected (2.8 per channel, like WLED). Without this, mixed
//     colours such as warm white or orange look pale and bluish on WS2812,
//     because the LEDs respond linearly while the eye does not,
//  2. scaled by the brightness in 16-bit precision,
//  3. reduced back to 8 bit with a half-step temporal dither (alternating
//     at 100 Hz), which doubles the resolution of dim colours and fades
//     without visible flicker.
#pragma once

#include <FastLED.h>

void ledOutput(const CRGB* in, CRGB* out, uint16_t count, uint8_t brightness);
