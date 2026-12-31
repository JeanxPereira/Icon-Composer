#include "Editor/Views.h"

#include <Glassier/Components/Button.h>
#include <Glassier/Components/MaterialFill.h>

#include <algorithm>
#include <string>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;

namespace {

constexpr double kIconSize = 32.0, kIconPadding = 8.0;

// A name over an icon of the bar, on a capsule of material.
Element Title(std::string text) {
    return Text(std::move(text), 11.0, HierarchicalLevel::Secondary).FixedSize(true, true).Padding(Glassier::Runtime::EdgeInsets{2.0, 10.0, 2.0, 10.0}).Background(FillMaterial::Thick, Capsule);
}

Glassier::Color Spectrum(double at) {
    static constexpr float kStops[7][3] = {{255, 14, 0}, {255, 155, 0}, {255, 212, 0}, {0, 215, 33}, {0, 7, 255}, {161, 0, 242}, {255, 14, 0}};
    const double place = std::clamp(at, 0.0, 1.0) * 6.0;
    const int from = std::min(5, static_cast<int>(place));
    const auto mix = [&](int c) { return std::lerp(kStops[from][c], kStops[from + 1][c], static_cast<float>(place - from)) / 255.0f; };
    return {mix(0), mix(1), mix(2), 1.0f};
}

Glassier::Color TowardWhite(const Glassier::Color& color, float by) { return {std::lerp(color.r, 1.0f, by), std::lerp(color.g, 1.0f, by), std::lerp(color.b, 1.0f, by), 1.0f}; }

// A value from 0 to 1 along a ramp of colours.
struct ColorSlider {
    std::vector<Glassier::Color> ramp;
    double value;
    std::function<void(double)> change;
    Element body() {
        constexpr double kHeight = 24.0;
        return GeometryReader([ramp = ramp, value = value, change = change](const GeometryProxy& proxy) {
            const double width = proxy.GetSize().width, travel = std::max(1.0, width - kHeight);
            return Canvas([ramp, value, travel](GraphicsContext& context, Glassier::Size size) {
                       const Path track = Path::Capsule({0.5, 0.5, size.width - 1.0, size.height - 1.0});
                       context.Fill(track, Gradient::Linear(ramp, {0.0, 0.0}, {size.width, 0.0}));
                       context.Stroke(track, Glassier::Color{0.5f, 0.5f, 0.5f, 0.5f}, {.width = 1.0});
                       const Path knob = Path::Ellipse({value * travel + 3.0, 3.0, size.height - 6.0, size.height - 6.0});
                       context.Stroke(knob, Glassier::Color{1.0f, 1.0f, 1.0f, 1.0f}, {.width = 2.0});
                   })
                .ContentShape()
                .Gesture(DragGesture(0.0).OnChanged([change, travel](const DragValue& drag) { change(std::clamp((drag.location.x - kHeight / 2.0) / travel, 0.0, 1.0)); }));
        }).Frame({.height = kHeight});
    }
};

Element TintOptions(const std::shared_ptr<Editor>& editor) {
    const Viewer& viewer = editor->viewer;
    const bool tinted = viewer.lastMono == Rendition::LightTint || viewer.lastMono == Rendition::DarkTint;
    const bool dark = viewer.lastMono == Rendition::DarkTint || viewer.lastMono == Rendition::DarkClear;
    const auto look = [editor](bool nowTinted, bool nowDark) {
        editor->Look([&](Viewer& changed) {
            changed.lastMono = nowTinted ? (nowDark ? Rendition::DarkTint : Rendition::LightTint) : nowDark ? Rendition::DarkClear : Rendition::LightClear;
            changed.rendition = changed.lastMono;
        });
    };
    std::vector<Glassier::Color> spectrum;
    for (int i = 0; i < 7; ++i) spectrum.push_back(TowardWhite(Spectrum(i / 6.0), 0.25f));
    const Glassier::Color tint = Spectrum(viewer.tintPosition);
    return VStack(Leading, 12.0, HStack(Center, 8.0, Text("Tinted"), Spacer(), Switch(tinted, [look, dark](bool on) { look(on, dark); }).ControlSize(Small)),
                  HStack(Center, 14.0, RadioButton("Light", !dark, [look, tinted] { look(tinted, false); }), RadioButton("Dark", dark, [look, tinted] { look(tinted, true); })),
                  VStack(Leading, 6.0, Text("Tint color", 11.0, HierarchicalLevel::Secondary), Element(ColorSlider{std::move(spectrum), viewer.tintPosition, [editor](double at) { editor->Look([&](Viewer& changed) { changed.tintPosition = at; }); }}),
                         Text("Tint intensity", 11.0, HierarchicalLevel::Secondary),
                         Element(ColorSlider{{TowardWhite(tint, 0.99f), TowardWhite(tint, 0.25f)}, viewer.tintAlpha, [editor](double at) { editor->Look([&](Viewer& changed) { changed.tintAlpha = at; }); }}))
                      .Disabled(!tinted))
        .Frame({.width = 220.0})
        .Padding(16.0);
}

} // namespace

Element RenditionBar::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const Viewer& viewer = editor->viewer;
    const double scale = Env<Glassier::Components::DisplayScaleKey>();
    // Of a group of the bar: the one shown, and whether another of it is under the pointer.
    const auto item = [&](int index, std::string name, bool current, bool groupHovered, Idiom platform, Rendition rendition, std::function<void(Viewer&)> choose) {
        const bool titled = groupHovered ? *over == index : current;
        const auto picture = desk.pictures->Of("1 bar " + std::to_string(index), editor->Document(), editor->history.Version(), AskFor(*editor, platform, rendition, kIconSize, 2.0 * scale));
        const bool mono = index == 12;
        Element title = Title(mono && current ? name + "  Options\u2026" : name);
        if (mono && current) title = PlainButton(std::move(title), [tinting = tinting] { tinting = true; }).Popover(tinting, TintOptions(editor), Edge::Bottom).AccessibilityHint("Opens tint options");
        Element icon = PlainButton((picture ? UI::Picture(picture) : Element(Spacer())).Frame({.width = kIconSize, .height = kIconSize}).Padding(kIconPadding).ContentShape(),
                                   [editor, choose = std::move(choose)] { editor->Look(choose); });
        const double wide = kIconSize + 2.0 * kIconPadding;
        return VStack(Center, 2.0, std::move(title).Opacity(titled ? 1.0 : 0.0).AllowsHitTesting(titled).Frame({.width = wide}), std::move(icon))
            .ContentShape()
            .OnHover([over = over, index](bool now) { over.Update([now, index](int& at) { at = now ? index : at == index ? -1 : at; }); })
            .AccessibilityLabel("Previews " + name)
            .AccessibilityValue(current ? "Selected" : "");
    };
    std::vector<Element> parts;
    const std::vector<Idiom> platforms = editor->Platforms();
    if (platforms.size() > 1) {
        for (std::size_t i = 0; i < platforms.size(); ++i)
            parts.push_back(item(static_cast<int>(i), NameOf(platforms[i]), platforms[i] == viewer.platform, *over >= 0 && *over < 10, platforms[i], viewer.rendition,
                                 [platform = platforms[i]](Viewer& changed) { changed.platform = platform; }));
        parts.push_back(Spacer(40.0));
    } else {
        parts.push_back(Spacer());
    }
    // The watch has one appearance.
    if (viewer.platform != Idiom::WatchOS) {
        const Appearance shown = AppearanceOf(viewer.rendition);
        const std::pair<Appearance, Rendition> appearances[] = {{Appearance::Light, Rendition::LightColor}, {Appearance::Dark, Rendition::DarkColor}, {Appearance::Tinted, viewer.lastMono}};
        int index = 10;
        for (const auto& [appearance, rendition] : appearances)
            parts.push_back(item(index++, NameOf(appearance), appearance == shown, *over >= 10, viewer.platform, rendition, [rendition](Viewer& changed) { changed.rendition = rendition; }));
    }
    return HStack(Glassier::Runtime::HStackOptions{Center, 0.0}, std::move(parts)).Padding(Glassier::Runtime::EdgeInsets{0.0, 24.0, 0.0, 24.0});
}

} // namespace IconComposer
