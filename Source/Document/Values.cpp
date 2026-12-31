#include "Document/Values.h"

#include <charconv>
#include <cstdio>
#include <span>

namespace IconComposer {

namespace {

template <class T> struct Name {
    T value;
    std::string_view text;
};

constexpr Name<ColorSpace> kSpaces[] = {{ColorSpace::DisplayP3, "display-p3"},
                                        {ColorSpace::Srgb, "srgb"},
                                        {ColorSpace::ExtendedSrgb, "extended-srgb"},
                                        {ColorSpace::Gray, "gray"},
                                        {ColorSpace::ExtendedGray, "extended-gray"}};
constexpr Name<BlendMode> kBlendModes[] = {{BlendMode::Normal, "normal"},
                                           {BlendMode::PlusLighter, "plus-lighter"},
                                           {BlendMode::PlusDarker, "plus-darker"},
                                           {BlendMode::Overlay, "overlay"},
                                           {BlendMode::Multiply, "multiply"},
                                           {BlendMode::SoftLight, "soft-light"},
                                           {BlendMode::HardLight, "hard-light"},
                                           {BlendMode::Darken, "darken"},
                                           {BlendMode::Lighten, "lighten"},
                                           {BlendMode::Screen, "screen"}};
constexpr Name<ShadowKind> kShadows[] = {{ShadowKind::Automatic, "automatic"},
                                         {ShadowKind::Neutral, "neutral"},
                                         {ShadowKind::LayerColor, "layer-color"},
                                         {ShadowKind::None, "none"}};
constexpr Name<SpecularHighlight> kSpeculars[] = {{SpecularHighlight::Off, "off"},
                                                  {SpecularHighlight::Automatic, "automatic"},
                                                  {SpecularHighlight::Inside, "inside"},
                                                  {SpecularHighlight::Outside, "outside"}};
constexpr Name<Lighting> kLightings[] = {{Lighting::Individual, "individual"}, {Lighting::Combined, "combined"}};
constexpr Name<FillKind> kFills[] = {{FillKind::None, "none"},
                                     {FillKind::Automatic, "automatic"},
                                     {FillKind::Solid, "solid"},
                                     {FillKind::AutomaticGradient, "automatic-gradient"},
                                     {FillKind::LinearGradient, "linear-gradient"},
                                     {FillKind::SystemLight, "system-light"},
                                     {FillKind::SystemDark, "system-dark"}};

template <class T> std::optional<T> Named(std::span<const Name<T>> names, std::string_view text) {
    for (const Name<T>& name : names)
        if (name.text == text) return name.value;
    return std::nullopt;
}

template <class T> std::string_view TextOf(std::span<const Name<T>> names, T value) {
    for (const Name<T>& name : names)
        if (name.value == value) return name.text;
    return {};
}

template <class T> std::optional<T> ReadName(std::span<const Name<T>> names, const Json::Value& value) {
    return value.GetKind() == Json::Value::Kind::String ? Named(names, value.Raw()) : std::nullopt;
}

std::optional<IconColor> ColorOf(std::string_view text) {
    const std::size_t colon = text.find(':');
    if (colon == std::string_view::npos) return std::nullopt;
    const std::optional<ColorSpace> space = Named<ColorSpace>(kSpaces, text.substr(0, colon));
    if (!space) return std::nullopt;
    IconColor color{*space, {}};
    std::string_view rest = text.substr(colon + 1);
    const int count = ComponentCount(*space);
    for (int i = 0; i < count; ++i) {
        const std::size_t comma = rest.find(',');
        if ((comma == std::string_view::npos) != (i + 1 == count)) return std::nullopt;
        const std::string_view field = rest.substr(0, comma);
        const auto read = std::from_chars(field.data(), field.data() + field.size(), color.components[static_cast<std::size_t>(i)]);
        if (read.ec != std::errc() || read.ptr != field.data() + field.size()) return std::nullopt;
        rest.remove_prefix(comma == std::string_view::npos ? rest.size() : comma + 1);
    }
    return color;
}

std::optional<UnitPoint> PointOf(const Json::Value* value) {
    if (value == nullptr) return std::nullopt;
    const std::optional<double> x = Read<double>(value->Find("x")), y = Read<double>(value->Find("y"));
    if (!x || !y) return std::nullopt;
    return UnitPoint{*x, *y};
}

Json::Value Written(UnitPoint point) { return Json::Value::Object({{"x", Json::Value::Number(point.x)}, {"y", Json::Value::Number(point.y)}}); }

} // namespace

int ComponentCount(ColorSpace space) { return space == ColorSpace::Gray || space == ColorSpace::ExtendedGray ? 2 : 4; }

template <> std::optional<bool> Read(const Json::Value& value) { return value.AsBool(); }
template <> std::optional<double> Read(const Json::Value& value) { return value.AsNumber(); }
template <> std::optional<std::string> Read(const Json::Value& value) { return value.AsString(); }
template <> std::optional<BlendMode> Read(const Json::Value& value) { return ReadName<BlendMode>(kBlendModes, value); }
template <> std::optional<Lighting> Read(const Json::Value& value) { return ReadName<Lighting>(kLightings, value); }

template <> std::optional<IconColor> Read(const Json::Value& value) {
    return value.GetKind() == Json::Value::Kind::String ? ColorOf(value.Raw()) : std::nullopt;
}

// On or off in the documents before generation 27, a place since.
template <> std::optional<SpecularHighlight> Read(const Json::Value& value) {
    if (const std::optional<bool> on = value.AsBool()) return *on ? SpecularHighlight::Automatic : SpecularHighlight::Off;
    return ReadName<SpecularHighlight>(kSpeculars, value);
}

template <> std::optional<Fill> Read(const Json::Value& value) {
    if (value.GetKind() == Json::Value::Kind::String) {
        const std::optional<FillKind> kind = Named<FillKind>(kFills, value.Raw());
        if (!kind || *kind == FillKind::Solid || *kind == FillKind::AutomaticGradient || *kind == FillKind::LinearGradient) return std::nullopt;
        return Fill{*kind, {}, std::nullopt};
    }
    if (!value.IsObject()) return std::nullopt;
    Fill fill;
    if (const Json::Value* ramp = value.Find("linear-gradient")) {
        if (!ramp->IsArray()) return std::nullopt;
        fill.kind = FillKind::LinearGradient;
        for (const Json::Value& stop : ramp->Elements()) {
            const std::optional<IconColor> color = Read<IconColor>(stop);
            if (!color) return std::nullopt;
            fill.colors.push_back(*color);
        }
    } else {
        const Json::Value* solid = value.Find("solid");
        const std::optional<IconColor> color = Read<IconColor>(solid != nullptr ? solid : value.Find("automatic-gradient"));
        if (!color) return std::nullopt;
        fill.kind = solid != nullptr ? FillKind::Solid : FillKind::AutomaticGradient;
        fill.colors = {*color};
    }
    if (const Json::Value* orientation = value.Find("orientation")) {
        const std::optional<UnitPoint> start = PointOf(orientation->Find("start")), stop = PointOf(orientation->Find("stop"));
        if (!start || !stop) return std::nullopt;
        fill.orientation = Orientation{*start, *stop};
    }
    return fill;
}

template <> std::optional<Shadow> Read(const Json::Value& value) {
    const Json::Value* kind = value.Find("kind");
    const std::optional<ShadowKind> named = kind != nullptr ? ReadName<ShadowKind>(kShadows, *kind) : std::nullopt;
    const std::optional<double> opacity = Read<double>(value.Find("opacity"));
    if (!named || !opacity) return std::nullopt;
    return Shadow{*named, *opacity};
}

template <> std::optional<Position> Read(const Json::Value& value) {
    const std::optional<double> scale = Read<double>(value.Find("scale"));
    const Json::Value* moved = value.Find("translation-in-points");
    if (!scale || moved == nullptr || moved->Elements().size() != 2) return std::nullopt;
    const std::optional<double> x = Read<double>(moved->Elements()[0]), y = Read<double>(moved->Elements()[1]);
    if (!x || !y) return std::nullopt;
    return Position{*scale, *x, *y};
}

template <> std::optional<Translucency> Read(const Json::Value& value) {
    const std::optional<bool> enabled = Read<bool>(value.Find("enabled"));
    const std::optional<double> amount = Read<double>(value.Find("value"));
    if (!enabled || !amount) return std::nullopt;
    return Translucency{*enabled, *amount};
}

template <> std::optional<Refractivity> Read(const Json::Value& value) {
    const std::optional<bool> enabled = Read<bool>(value.Find("enabled"));
    const std::optional<double> strength = Read<double>(value.Find("strength")), depth = Read<double>(value.Find("depth"));
    if (!enabled || !strength || !depth) return std::nullopt;
    return Refractivity{*enabled, *strength, *depth};
}

Json::Value Written(bool value) { return Json::Value::Bool(value); }
Json::Value Written(double value) { return Json::Value::Number(value); }
Json::Value Written(std::string_view value) { return Json::Value::String(value); }
Json::Value Written(BlendMode value) { return Json::Value::String(TextOf<BlendMode>(kBlendModes, value)); }
Json::Value Written(SpecularHighlight value) { return Json::Value::String(TextOf<SpecularHighlight>(kSpeculars, value)); }
Json::Value Written(Lighting value) { return Json::Value::String(TextOf<Lighting>(kLightings, value)); }

Json::Value Written(const IconColor& value) {
    std::string text(TextOf<ColorSpace>(kSpaces, value.space));
    for (int i = 0; i < ComponentCount(value.space); ++i) {
        char field[64];
        std::snprintf(field, sizeof field, "%c%.5f", i == 0 ? ':' : ',', value.components[static_cast<std::size_t>(i)]);
        text += field;
    }
    return Json::Value::RawString(std::move(text));
}

Json::Value Written(const Fill& value) {
    Json::Value made = Json::Value::Object();
    switch (value.kind) {
        case FillKind::Solid:
        case FillKind::AutomaticGradient: made.Set(TextOf<FillKind>(kFills, value.kind), Written(value.colors.empty() ? IconColor{} : value.colors.front())); break;
        case FillKind::LinearGradient: {
            std::vector<Json::Value> ramp;
            for (const IconColor& color : value.colors) ramp.push_back(Written(color));
            made.Set("linear-gradient", Json::Value::Array(std::move(ramp)));
            break;
        }
        case FillKind::None:
        case FillKind::Automatic:
        case FillKind::SystemLight:
        case FillKind::SystemDark: return Json::Value::String(TextOf<FillKind>(kFills, value.kind));
    }
    if (value.orientation) made.Set("orientation", Json::Value::Object({{"start", Written(value.orientation->start)}, {"stop", Written(value.orientation->stop)}}));
    return made;
}

Json::Value Written(const Shadow& value) {
    return Json::Value::Object({{"kind", Json::Value::String(TextOf<ShadowKind>(kShadows, value.kind))}, {"opacity", Written(value.opacity)}});
}

Json::Value Written(const Position& value) {
    return Json::Value::Object({{"scale", Written(value.scale)}, {"translation-in-points", Json::Value::Array({Written(value.x), Written(value.y)})}});
}

Json::Value Written(const Translucency& value) {
    return Json::Value::Object({{"enabled", Written(value.enabled)}, {"value", Written(value.value)}});
}

Json::Value Written(const Refractivity& value) {
    return Json::Value::Object({{"depth", Written(value.depth)}, {"enabled", Written(value.enabled)}, {"strength", Written(value.strength)}});
}

} // namespace IconComposer
