// SPDX-License-Identifier: Apache-2.0
#include "Tone.h"
#include <algorithm>
#include <cmath>

namespace duet {
namespace {
// Luminance (white = 1) of an sRGB grey, and CIE lightness (white = 100) of a luminance.
double luminance(int luma) {
    const double v = luma / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}
double lightness(double y) { return y > 216.0 / 24389.0 ? 116.0 * std::cbrt(y) - 16.0 : y * 24389.0 / 27.0; }
double luminanceOf(double l) { return l > 8.0 ? std::pow((l + 16.0) / 116.0, 3.0) : l * 27.0 / 24389.0; }
uint16_t scaled(double y) { return uint16_t(std::lround(65535.0 * std::min(1.0, std::max(0.0, y)))); }
}  // namespace

void panelLevels(unsigned contrast, uint8_t levels[256], unsigned darkEnhance, unsigned lightFilter) {
    const unsigned dark = std::min(darkEnhance, 5u);
    const unsigned light = std::min(lightFilter, 5u);
    const double whiteCut = 255.0 - light * 10.0;
    const double gamma = 1.0 + dark * 0.14;
    if (contrast < 2 && dark == 0 && light == 0) {
        for (unsigned v = 0; v < 256; ++v) levels[v] = uint8_t((v + 8u) / 17u * 17u);
        return;
    }
    // Lightness of the panel's black with the panel's white as 100.
    const double black = contrast >= 2 ? lightness(1.0 / contrast) : 0.0;
    for (int v = 0; v < 256; ++v) {
        const int adj = light ? std::min(255, int(std::lround(v * 255.0 / whiteCut))) : v;
        double share = contrast >= 2 ? (lightness(luminance(adj)) - black) / (100.0 - black) : adj / 255.0;
        share = std::min(1.0, std::max(0.0, share));
        if (dark) share = std::pow(share, gamma);
        levels[v] = uint8_t(std::lround(15.0 * share) * 17);
    }
}
void panelLuminance(unsigned contrast, uint16_t levels[16], uint16_t luma[256]) {
    if (contrast < 2) {
        for (int k = 0; k < 16; ++k) levels[k] = scaled(luminance(17 * k));
        for (int v = 0; v < 256; ++v) luma[v] = scaled(luminance(v));
        return;
    }
    const double black = lightness(1.0 / contrast);
    for (int k = 0; k < 16; ++k) levels[k] = scaled(luminanceOf(black + k * (100.0 - black) / 15.0));
    for (int v = 0; v < 256; ++v) luma[v] = std::max(levels[0], scaled(luminance(v)));
}
}  // namespace duet
