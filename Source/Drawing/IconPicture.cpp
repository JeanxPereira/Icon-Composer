// The document read for a platform and an appearance into a scene that Glassier draws.
#include "Drawing/IconPicture.h"

#include <Glassier/Icon/IconRendering.h>
#include <Glassier/Icon/IconScene.h>
#include <Glassier/Render/GpuDevice.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace IconComposer {

namespace {

namespace Icon = Glassier::Icon;

// The spectrum the tint is chosen in, and the colour at a place of it.
Glassier::Color TintAt(double position, double alpha) {
    static constexpr double kStops[7][3] = {{255, 14, 0}, {255, 155, 0}, {255, 212, 0}, {0, 215, 33}, {0, 7, 255}, {161, 0, 242}, {255, 14, 0}};
    const double at = std::clamp(position, 0.0, 1.0) * 6.0;
    const int from = std::min(5, static_cast<int>(at));
    const auto mix = [&](int channel) { return static_cast<float>(std::lerp(kStops[from][channel], kStops[from + 1][channel], at - from) / 255.0); };
    return {mix(0), mix(1), mix(2), static_cast<float>(alpha)};
}

Icon::IconLook LookOf(Rendition rendition) {
    switch (rendition) {
        case Rendition::LightColor: return Icon::IconLook::Light;
        case Rendition::DarkColor: return Icon::IconLook::Dark;
        case Rendition::LightTint: return Icon::IconLook::TintedLight;
        case Rendition::DarkTint: return Icon::IconLook::TintedDark;
        case Rendition::LightClear: return Icon::IconLook::ClearLight;
        case Rendition::DarkClear: return Icon::IconLook::ClearDark;
    }
    return Icon::IconLook::Light;
}

// Encoded sRGB, past 0 and 1 for a colour outside it.
Glassier::Color ColorOf(const IconColor& color) {
    const auto at = [&](std::size_t i) { return static_cast<float>(color.components[i]); };
    if (ComponentCount(color.space) == 2) return {at(0), at(0), at(0), at(1)};
    const Glassier::Color plain{at(0), at(1), at(2), at(3)};
    if (color.space != ColorSpace::DisplayP3) return plain;
    Glassier::Color converted = Icon::SRGBFromDisplayP3(plain);
    converted.a = plain.a;
    return converted;
}

Icon::IconBlend BlendOf(BlendMode mode) {
    switch (mode) {
        case BlendMode::Normal: return Icon::IconBlend::Normal;
        case BlendMode::PlusLighter: return Icon::IconBlend::PlusLighter;
        case BlendMode::PlusDarker: return Icon::IconBlend::PlusDarker;
        case BlendMode::Overlay: return Icon::IconBlend::Overlay;
        case BlendMode::Multiply: return Icon::IconBlend::Multiply;
        case BlendMode::SoftLight: return Icon::IconBlend::SoftLight;
        case BlendMode::HardLight: return Icon::IconBlend::HardLight;
        case BlendMode::Darken: return Icon::IconBlend::Darken;
        case BlendMode::Lighten: return Icon::IconBlend::Lighten;
        case BlendMode::Screen: return Icon::IconBlend::Screen;
    }
    return Icon::IconBlend::Normal;
}

// A fill that says what it is; none of the two that leave it to the appearance.
std::optional<Icon::IconFill> Plain(const Fill& fill) {
    Icon::IconFill out;
    switch (fill.kind) {
        case FillKind::None:
        case FillKind::Automatic: return std::nullopt;
        case FillKind::SystemLight: return out.kind = Icon::IconFill::Kind::SystemLight, out;
        case FillKind::SystemDark: return out.kind = Icon::IconFill::Kind::SystemDark, out;
        case FillKind::Solid:
        case FillKind::AutomaticGradient:
            if (fill.colors.empty()) return std::nullopt;
            out.kind = fill.kind == FillKind::Solid ? Icon::IconFill::Kind::Solid : Icon::IconFill::Kind::AutomaticGradient, out.color = ColorOf(fill.colors[0]);
            return out;
        case FillKind::LinearGradient:
            if (fill.colors.size() != 2) return std::nullopt;
            out.kind = Icon::IconFill::Kind::LinearGradient, out.color = ColorOf(fill.colors[0]), out.second = ColorOf(fill.colors[1]);
            if (fill.orientation) out.start = {fill.orientation->start.x, fill.orientation->start.y}, out.end = {fill.orientation->stop.x, fill.orientation->stop.y};
            return out;
    }
    return std::nullopt;
}

// The icon's: without one of its own it is the appearance's. A gradient always goes straight down.
std::optional<Icon::IconFill> BackgroundOf(const Member& icon, Slot slot) {
    const std::optional<Fill> fill = Resolve<Fill>(icon, "fill", slot);
    if (!fill) return std::nullopt;
    if (fill->kind == FillKind::None || fill->kind == FillKind::Automatic) {
        if (slot.appearance == Appearance::Tinted) return Icon::IconFill{};
        return Icon::IconFill{.kind = slot.appearance == Appearance::Dark ? Icon::IconFill::Kind::SystemDark : Icon::IconFill::Kind::SystemLight};
    }
    std::optional<Icon::IconFill> out = Plain(*fill);
    if (out) out->start = {0, 0}, out->end = {0, 1};
    return out;
}

// A layer's: an automatic one is the light appearance's in the others, and the picture's own colours in it.
std::optional<Icon::IconFill> FillOf(const Member& layer, Slot slot) {
    const std::optional<Fill> fill = Resolve<Fill>(layer, "fill", slot);
    if (!fill) return std::nullopt;
    if (fill->kind != FillKind::Automatic || slot.appearance == Appearance::Light) return Plain(*fill);
    const std::optional<Fill> light = Resolve<Fill>(layer, "fill", {slot.idiom, Appearance::Light});
    return light ? Plain(*light) : std::nullopt;
}

Icon::IconPlacement PlaceOf(const Member& member, Slot slot) {
    const Position position = Resolve<Position>(member, "position", slot).value_or(Position{});
    return {position.scale, position.x, position.y};
}

Icon::IconGroup::Specular SpecularOf(SpecularHighlight specular) {
    switch (specular) {
        case SpecularHighlight::Off: return Icon::IconGroup::Specular::Off;
        case SpecularHighlight::Automatic: return Icon::IconGroup::Specular::Automatic;
        case SpecularHighlight::Inside: return Icon::IconGroup::Specular::Inside;
        case SpecularHighlight::Outside: return Icon::IconGroup::Specular::Outside;
    }
    return Icon::IconGroup::Specular::Automatic;
}

Icon::IconGroup::Shadow ShadowOf(ShadowKind shadow) {
    switch (shadow) {
        case ShadowKind::None: return Icon::IconGroup::Shadow::None;
        case ShadowKind::Automatic: return Icon::IconGroup::Shadow::Automatic;
        case ShadowKind::LayerColor: return Icon::IconGroup::Shadow::LayerColor;
        case ShadowKind::Neutral: return Icon::IconGroup::Shadow::Neutral;
    }
    return Icon::IconGroup::Shadow::Automatic;
}

bool IsSvg(std::string_view name) {
    if (name.size() < 4) return false;
    return std::ranges::equal(name.substr(name.size() - 4), std::string_view(".svg"), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; });
}

} // namespace

Appearance AppearanceOf(Rendition rendition) {
    switch (rendition) {
        case Rendition::LightColor: return Appearance::Light;
        case Rendition::DarkColor: return Appearance::Dark;
        case Rendition::LightTint:
        case Rendition::DarkTint:
        case Rendition::LightClear:
        case Rendition::DarkClear: return Appearance::Tinted;
    }
    return Appearance::Base;
}

struct IconDrawer::Impl {
    // A picture of the document's as it was read, or why it was not.
    struct Art {
        std::shared_ptr<const Icon::IconArt> art;
        std::string error;
        bool used = false;
    };
    std::unique_ptr<Icon::IconPainter> painter;
    std::string error;
    std::map<std::pair<Picture, bool>, Art> arts;   // and whether its plain colours are Display P3's

    Impl() {
        if (std::shared_ptr<Glassier::Platform::GpuDevice> gpu = Glassier::Platform::GpuDevice::Shared(&error)) painter = Icon::IconPainter::Create(std::move(gpu), &error);
    }
    const Art& ArtOf(const Picture& picture, bool svg, bool displayP3) {
        const auto [at, added] = arts.try_emplace({picture, svg && displayP3});
        Art& art = at->second;
        art.used = true;
        if (!added) return art;
        if (svg) art.art = Icon::IconArt::Svg({reinterpret_cast<const char*>(picture->data()), picture->size()}, displayP3, &art.error);
        else art.art = Icon::IconArt::Bitmap({reinterpret_cast<const std::uint8_t*>(picture->data()), picture->size()}, &art.error);
        return art;
    }
    Icon::IconScene SceneOf(const IconDocument& document, const Asked& asked, std::vector<std::string>& notes);
};

IconDrawer::IconDrawer() : impl_(std::make_unique<Impl>()) {}
IconDrawer::~IconDrawer() = default;

Icon::IconScene IconDrawer::Impl::SceneOf(const IconDocument& document, const Asked& asked, std::vector<std::string>& notes) {
    const Slot slot{asked.platform, AppearanceOf(asked.rendition)};
    const bool displayP3 = Read<std::string>(document.icon.properties.Find("color-space-for-untagged-svg-colors")) == "display-p3";
    Icon::IconScene scene{.background = BackgroundOf(document.icon, slot), .circle = asked.platform == Idiom::WatchOS, .groups = {}};
    const auto hidden = [&](const Member& member) { return Resolve<bool>(member, "hidden", slot).value_or(false); };
    for (const Member& group : document.icon.children) {
        if (hidden(group)) continue;
        Icon::IconGroup out;
        out.opacity = Resolve<double>(group, "opacity", slot).value_or(1.0);
        out.blend = BlendOf(Resolve<BlendMode>(group, "blend-mode", slot).value_or(BlendMode::Normal));
        out.place = PlaceOf(group, slot);
        out.specular = SpecularOf(Resolve<SpecularHighlight>(group, "specular", slot).value_or(SpecularHighlight::Automatic));
        out.combined = Resolve<Lighting>(group, "lighting", slot) == Lighting::Combined;
        const Shadow shadow = Resolve<Shadow>(group, "shadow", slot).value_or(Shadow{});
        out.shadow = ShadowOf(shadow.kind), out.shadowOpacity = shadow.opacity;
        if (const Translucency glass = Resolve<Translucency>(group, "translucency", slot).value_or(Translucency{}); glass.enabled) out.translucency = glass.value;
        if (const Refractivity glass = Resolve<Refractivity>(group, "refractivity", slot).value_or(Refractivity{}); glass.enabled) out.refraction = glass.strength, out.depth = glass.depth;
        out.blur = Resolve<double>(group, "blur-material", slot).value_or(0.0);
        for (const Member& layer : group.children) {
            if (hidden(layer)) continue;
            const std::string name = Resolve<std::string>(layer, "image-name", slot).value_or(std::string());
            const auto held = document.assets.find(name);
            if (name.empty() || held == document.assets.end()) {
                if (!name.empty()) notes.push_back(layer.Name() + ": " + name + " is not in the document");
                continue;
            }
            const Art& art = ArtOf(held->second, IsSvg(name), displayP3);
            if (!art.art) {
                notes.push_back(layer.Name() + ": " + art.error);
                continue;
            }
            for (const std::string& left : art.art->Notes()) notes.push_back(layer.Name() + ": not drawn: " + left);
            Icon::IconLayer made;
            made.art = art.art, made.fill = FillOf(layer, slot);
            made.glass = asked.mode != RenderMode::Disabled && Resolve<bool>(layer, "glass", slot).value_or(true);
            made.opacity = Resolve<double>(layer, "opacity", slot).value_or(1.0);
            made.blend = BlendOf(Resolve<BlendMode>(layer, "blend-mode", slot).value_or(BlendMode::Normal));
            made.place = PlaceOf(layer, slot);
            out.layers.push_back(std::move(made));
        }
        scene.groups.push_back(std::move(out));
    }
    return scene;
}

IconPicture IconDrawer::Draw(const IconDocument& document, const Asked& asked) {
    IconPicture made;
    if (!impl_->painter) return made.error = impl_->error, made;
    for (auto& [of, art] : impl_->arts) art.used = false;
    const Icon::IconScene scene = impl_->SceneOf(document, asked, made.notes);
    std::erase_if(impl_->arts, [](const auto& held) { return !held.second.used; });
    Icon::IconRequest request{.side = asked.side, .look = LookOf(asked.rendition), .year26 = asked.mode == RenderMode::Generation26, .behind = {asked.behind[0], asked.behind[1], asked.behind[2], 1}, .whole = asked.whole};
    request.tint = TintAt(asked.tintPosition, asked.tintAlpha);
    if (!impl_->painter->Paint(scene, request, made.rgba, &made.error)) return made.rgba.clear(), made;
    made.side = asked.side;
    return made;
}

} // namespace IconComposer
