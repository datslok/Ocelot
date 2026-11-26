#pragma once

namespace base {

/*
 * The sRGB curve (IEC 61966-2-1), from GameEngine's srgb: a straight line near black, then a 2.4 power, close to a
 * plain 2.2 gamma. Linear light is what mixing is right in; sRGB is what screens and image files hold. Values 0 to 1,
 * in float as Skia's mask gamma builds its tables (text/mask_gamma.h).
 */
float srgbToLinear(float encoded);

// The inverse, its switch point where the line meets the curve in linear terms.
float linearToSrgb(float linear);

} // namespace base
