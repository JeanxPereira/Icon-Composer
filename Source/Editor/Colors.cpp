#include "Editor/Colors.h"

#include <algorithm>
#include <cmath>

namespace IconComposer {

namespace {

// sRGB's curve, carried on beyond 0 and 1 by its mirror image.
double Linear(double value) {
    const double size = std::abs(value);
    return std::copysign(size <= 0.04045 ? size / 12.92 : std::pow((size + 0.055) / 1.055, 2.4), value);
}

double Encoded(double value) {
    const double size = std::abs(value);
    return std::copysign(size <= 0.0031308 ? size * 12.92 : 1.055 * std::pow(size, 1.0 / 2.4) - 0.055, value);
}

} // namespace

Glassier::Color ToColor(const IconColor& color) {
    const std::array<double, 4>& c = color.components;
    const auto made = [](double r, double g, double b, double a) { return Glassier::Color{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), static_cast<float>(a)}; };
    if (ComponentCount(color.space) == 2) return made(c[0], c[0], c[0], c[1]);
    if (color.space != ColorSpace::DisplayP3) return made(c[0], c[1], c[2], c[3]);
    // Display P3 to sRGB, both of D65.
    const double r = Linear(c[0]), g = Linear(c[1]), b = Linear(c[2]);
    return made(Encoded(1.2249401762805598 * r - 0.2249401762805598 * g), Encoded(-0.0420569547096881 * r + 1.0420569547096881 * g),
                Encoded(-0.0196375545903344 * r - 0.0786360455506319 * g + 1.0982736001409663 * b), c[3]);
}

IconColor ToIconColor(const Glassier::Color& color) {
    const bool inside = std::min({color.r, color.g, color.b}) >= 0.0f && std::max({color.r, color.g, color.b}) <= 1.0f;
    return {inside ? ColorSpace::Srgb : ColorSpace::ExtendedSrgb, {color.r, color.g, color.b, color.a}};
}

} // namespace IconComposer
