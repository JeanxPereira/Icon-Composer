#pragma once

// What an icon's properties hold, read from the document's JSON and written back to it. A value that does not read is none: the document
// keeps it as it was.

#include "Document/Json.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace IconComposer {

enum class ColorSpace { DisplayP3, Srgb, ExtendedSrgb, Gray, ExtendedGray };

// The gray spaces have two components, luminance and alpha; the others red, green, blue and alpha.
struct IconColor {
    ColorSpace space = ColorSpace::Srgb;
    std::array<double, 4> components{};
    bool operator==(const IconColor&) const = default;
};

int ComponentCount(ColorSpace space);

enum class BlendMode { Normal, PlusLighter, PlusDarker, Overlay, Multiply, SoftLight, HardLight, Darken, Lighten, Screen };
enum class ShadowKind { Automatic, Neutral, LayerColor, None };
enum class SpecularHighlight { Off, Automatic, Inside, Outside };
enum class Lighting { Individual, Combined };
enum class FillKind { None, Automatic, Solid, AutomaticGradient, LinearGradient, SystemLight, SystemDark };

struct UnitPoint {
    double x{}, y{};
    bool operator==(const UnitPoint&) const = default;
};

struct Orientation {
    UnitPoint start, stop;
    bool operator==(const Orientation&) const = default;
};

// A gradient's without one of its own.
inline constexpr Orientation kDownward{{0.5, 0.0}, {0.5, 1.0}};

struct Fill {
    FillKind kind = FillKind::Automatic;
    std::vector<IconColor> colors;   // one for a solid and an automatic gradient, the ramp for a linear one
    std::optional<Orientation> orientation;
    bool operator==(const Fill&) const = default;
};

// What a group is that does not say: the same as a new one.
struct Shadow {
    ShadowKind kind = ShadowKind::Neutral;
    double opacity = 0.5;
    bool operator==(const Shadow&) const = default;
};

struct Position {
    double scale = 1.0;
    double x{}, y{};   // points of the canvas of 1024
    bool operator==(const Position&) const = default;
};

struct Translucency {
    bool enabled = true;
    double value = 0.3;
    bool operator==(const Translucency&) const = default;
};

struct Refractivity {
    bool enabled{};
    double strength{}, depth{};
    bool operator==(const Refractivity&) const = default;
};

// Read<T> of the types above, of bool, double and std::string.
template <class T> std::optional<T> Read(const Json::Value& value);
template <class T> std::optional<T> Read(const Json::Value* value) { return value != nullptr ? Read<T>(*value) : std::nullopt; }

Json::Value Written(bool value);
Json::Value Written(double value);
Json::Value Written(std::string_view value);
inline Json::Value Written(const char* value) { return Written(std::string_view(value)); }
Json::Value Written(const IconColor& value);
Json::Value Written(BlendMode value);
Json::Value Written(SpecularHighlight value);
Json::Value Written(Lighting value);
Json::Value Written(const Fill& value);
Json::Value Written(const Shadow& value);
Json::Value Written(const Position& value);
Json::Value Written(const Translucency& value);
Json::Value Written(const Refractivity& value);

} // namespace IconComposer
