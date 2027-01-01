#include "Editor/Colors.h"

#include <algorithm>
#include <array>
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

Fill PairOf(const IconColor& own) {
    const Glassier::Color shown = ToColor(own);
    // In Display P3: more of the colour itself, and toward white; a bright one toward black.
    const double r = Linear(shown.r), g = Linear(shown.g), b = Linear(shown.b);
    const std::array<double, 3> p3{Encoded(0.8224619687 * r + 0.1775380313 * g), Encoded(0.0331941989 * r + 0.9668058011 * g), Encoded(0.0170826307 * r + 0.0723974407 * g + 0.9105199286 * b)};
    const double light = 0.2126 * p3[0] + 0.7152 * p3[1] + 0.0722 * p3[2], amount = light <= 0.25 ? 0.04 : light <= 0.5 ? 0.08 : light <= 0.75 ? 0.15 : -0.05;
    IconColor made{ColorSpace::DisplayP3, {0.0, 0.0, 0.0, shown.a}};
    for (std::size_t i = 0; i < 3; ++i) {
        const double more = p3[i] - 0.2 * (light - p3[i]);
        made.components[i] = std::clamp(more + amount * (amount >= 0.0 ? 1.0 - more : more), 0.0, 1.0);
    }
    return {FillKind::LinearGradient, {made, own}, light > 0.75 ? Orientation{kDownward.stop, kDownward.start} : kDownward};
}

IconColor ToIconColor(const Glassier::Color& color) {
    const bool inside = std::min({color.r, color.g, color.b}) >= 0.0f && std::max({color.r, color.g, color.b}) <= 1.0f;
    return {inside ? ColorSpace::Srgb : ColorSpace::ExtendedSrgb, {color.r, color.g, color.b, color.a}};
}

} // namespace IconComposer
