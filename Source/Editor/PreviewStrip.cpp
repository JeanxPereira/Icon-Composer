#include "Editor/PreviewStrip.h"

#include "Editor/Export.h"
#include "Editor/Settings.h"

#include <Glassier/Components/HierarchicalColors.h>
#include <Glassier/Components/ScrollContainer.h>
#include <Glassier/Components/SegmentedControl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Runtime::EdgeInsets;
using Glassier::Runtime::EdgeSet;

namespace {

constexpr double kSides = 16.0, kBetweenRows = 12.0, kMostHero = 128.0;

// A size in points, 0 for the platform's whole one, and its scale.
struct Size {
    double points = 0.0;
    int scale = 1;
    bool operator==(const Size&) const = default;
};
std::string IdOf(const Size& size) { return Number(size.points) + "@" + std::to_string(size.scale); }
Size Chosen(const Viewer& viewer) { return viewer.previewSize > 0.0 ? Size{viewer.previewSize, viewer.previewScale} : Size{}; }

double Luminance(const Glassier::Color& color) { return 0.2126 * color.r + 0.7152 * color.g + 0.0722 * color.b; }

// The colour behind the icon, told from it: a bright one darker, any other a quarter of the way to white or to black.
Glassier::Color BesideColor(const Glassier::Color& color) {
    const double light = Luminance(color);
    if (light >= 0.85) return {color.r * 0.75f, color.g * 0.75f, color.b * 0.75f, 1.0f};
    const float to = light <= 0.15 || light > 0.5 ? 1.0f : 0.0f;
    return {std::lerp(color.r, to, 0.25f), std::lerp(color.g, to, 0.25f), std::lerp(color.b, to, 0.25f), 1.0f};
}

struct StripRow {
    Desk desk;
    Size size;
    double room;   // across
    Binding<bool> focused;   // the strip's
    Element body() {
        const std::shared_ptr<Editor> editor = desk.editor;
        const double display = Env<Glassier::Components::DisplayScaleKey>();
        const double points = size.points > 0.0 ? size.points : HeroPoints(editor->viewer.platform);
        // As many pixels of the display as the picture has, or what there is room for.
        const double whole = points * size.scale / display, part = std::min(room / whole, 1.0), side = whole * part;
        // A picture made much smaller needs no more than twice the pixels it is shown with.
        const double pixels = std::min(points * size.scale, 2.0 * side * display);
        const auto [document, version] = editor->Steady();
        const auto picture = desk.pictures->Of("2 strip " + IdOf(size), *document, version, AskFor(*editor, editor->viewer.platform, editor->viewer.rendition, pixels, 1.0));
        const bool chosen = Chosen(editor->viewer) == size, strong = chosen && focused.Get() && Env<Glassier::Components::AppearsActiveKey>();
        const Glassier::Appearance appearance = Env<Glassier::Components::AppearanceKey>();
        std::string name = size.points > 0.0 ? Number(size.points) + "pt " + std::to_string(size.scale) + "x" : "Full size";
        if (part < 1.0) name += " (" + std::to_string(std::lround(part * 100.0)) + "%)";
        Element title = Text(name).LineLimit(1);
        if (strong) title = std::move(title).ForegroundStyle(Glassier::Color{1.0f, 1.0f, 1.0f, 1.0f});
        const Glassier::Color ground = strong ? Glassier::Components::AccentColor(appearance) : chosen ? Glassier::Components::HierarchicalColor(Glassier::Components::HierarchicalLevel::Quaternary, appearance) : Glassier::Color{};
        return PlainButton(VStack(Center, 8.0, (picture ? UI::Picture(picture) : Element(Spacer())).Frame({.width = side, .height = side}),
                                  std::move(title).Padding(EdgeInsets{2.0, 10.0, 2.0, 10.0}).Background(Shape(ShapeKind::Capsule, ground)))
                               .ContentShape(),
                           [editor, size = size, focused = focused] { focused.Set(true), editor->Look([size](Viewer& viewer) { viewer.previewSize = size.points, viewer.previewScale = size.scale; }); })
            .Help("Preview this size in the canvas")
            .AccessibilityLabel(name);
    }
};

// Where a key goes from the size chosen: the sizes are in rows of `across`, the whole one under them all.
std::optional<Size> Next(const std::vector<Size>& sizes, std::size_t across, const Size& now, int lastScale, Key key, bool command) {
    const bool every = across > 1;
    const auto at = std::ranges::find(sizes, now);
    const auto ofScale = [&](const Size& size) { return !every || size.scale == lastScale; };
    if (now.points == 0.0 || at == sizes.end()) {
        if (key != Key::Up) return std::nullopt;
        if (command) {
            const auto first = std::ranges::find_if(sizes, ofScale);
            return first != sizes.end() ? std::optional(*first) : std::nullopt;
        }
        for (std::size_t i = sizes.size(); i-- > 0;)
            if (ofScale(sizes[i])) return sizes[i];
        return std::nullopt;
    }
    const std::size_t index = static_cast<std::size_t>(at - sizes.begin()), column = index % across;
    switch (key) {
        case Key::Up: return command ? std::optional(sizes[column]) : index >= across ? std::optional(sizes[index - across]) : std::nullopt;
        case Key::Down: return !command && index + across < sizes.size() ? sizes[index + across] : Size{};
        case Key::Left: return every && column > 0 ? std::optional(sizes[index - 1]) : std::nullopt;
        case Key::Right: return every && column + 1 < across ? std::optional(sizes[index + 1]) : std::nullopt;
        default: return std::nullopt;
    }
}

} // namespace

Element PreviewStrip::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const bool every = Settings::Get().showsEveryScale;
    std::vector<int> scales{1, 2, 3};
    if (!every) scales = {editor->viewer.previewScale};
    std::vector<Size> sizes;
    for (const double points : EffectiveSizes(editor->viewer.platform, editor->SharedSquares()))
        for (const int scale : scales) sizes.push_back({points, scale});
    const Glassier::Color ground = BesideColor(editor->viewer.background);
    const Glassier::Appearance appearance = Luminance(ground) > 0.5 ? Glassier::Appearance::Light : Glassier::Appearance::Dark;

    Element strip = GeometryReader([desk = desk, focused = focused, sizes, scales, every](const GeometryProxy& proxy) {
        const double width = proxy.GetSize().width, count = static_cast<double>(scales.size()), room = std::max(10.0, (width - 2.0 * kSides - (count - 1.0) * kSides) / count);
        Element bar = HStack(Center, 0.0, Spacer(), SegmentedControl({"Auto", "All scales"}, every ? 1 : 0, [editor = desk.editor](int chosen) {
                                                         Settings::Get().showsEveryScale = chosen == 1;
                                                         Settings::Get().Keep(), editor->Tell();
                                                     }), Spacer())
                          .Padding(EdgeInsets{8.0, kSides, 8.0, kSides});
        Element rows = ScrollViewReader([=](const ScrollViewProxy& scroll) {
            const Size chosen = Chosen(desk.editor->viewer);
            Element grid = LazyVGrid({.columns = std::vector<Glassier::Runtime::GridItem>(scales.size(), {.spacing = kSides}), .spacing = kBetweenRows},
                                     {ForEach(sizes, IdOf, [=](const Size& size) { return VStack(Center, 0.0, Spacer(0.0), Element(StripRow{desk, size, room, Binding<bool>(focused)})); })});
            return Element(Glassier::Components::ScrollContainer{.options = {}, .content = std::move(grid).Padding(EdgeInsets{kSides, kSides, kSides, kSides})})
                .OnChange(IdOf(chosen), [scroll](const std::string&, const std::string& now) { scroll.ScrollTo(now); });
        });
        return VStack(Center, 0.0, std::move(rows).SafeAreaBar(true, std::move(bar)).Frame({.maxHeight = std::numeric_limits<double>::infinity()}), Divider(),
                      Element(StripRow{desk, Size{}, std::min(width - 2.0 * kSides, kMostHero), Binding<bool>(focused)}).Padding(kSides));
    });
    return std::move(strip)
        .OnGeometryChange([](const GeometryProxy& proxy) { return proxy.GetSize().width; }, [](double now) { Settings::Get().stripWidth = now; })
        .Focusable()
        .FocusEffectDisabled()
        .Focused(focused)
        .OnKeyPress([editor, sizes, across = scales.size()](const KeyPress& press) {
            if (press.key != Key::Up && press.key != Key::Down && press.key != Key::Left && press.key != Key::Right) return false;
            if (press.phase == Glassier::Runtime::KeyPhase::Up) return true;
            if (const std::optional<Size> next = Next(sizes, across, Chosen(editor->viewer), editor->viewer.previewScale, press.key, press.modifiers.control))
                editor->Look([&](Viewer& viewer) {
                    viewer.previewSize = next->points;
                    if (next->points > 0.0) viewer.previewScale = next->scale;
                });
            return true;
        })
        .Background(Shape(ShapeKind::Rectangle, ground).IgnoresSafeArea())
        .Environment<Glassier::Components::AppearanceKey>(appearance);
}

} // namespace IconComposer
