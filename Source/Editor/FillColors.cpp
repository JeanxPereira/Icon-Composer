#include "Editor/FillColors.h"

#include "Editor/Colors.h"
#include "Editor/Program.h"
#include "Editor/Rows.h"
#include "Editor/Settings.h"

#include <Glassier/Components/ColorPanelOwners.h>
#include <Glassier/Components/ControlArt.h>
#include <Glassier/Components/HierarchicalColors.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;
using Glassier::Runtime::EdgeInsets;

namespace {

constexpr Glassier::Color kWhite{1.0f, 1.0f, 1.0f, 1.0f}, kBlack{0.0f, 0.0f, 0.0f, 1.0f};
constexpr int kColumns = 5;
constexpr double kCellWidth = 44.0, kCellHeight = 30.0, kGap = 1.0, kGridCorner = 8.0, kRim = 4.0;   // the room around a grid for the chosen cell's lines

// The last colour chosen, until the person turns to another thing: it is a recent one then.
std::optional<IconColor>& Pending() {
    static std::optional<IconColor> color;
    return color;
}
void KeepPending() {
    if (std::optional<IconColor> color = std::exchange(Pending(), std::nullopt)) KeepRecentColor(*color);
}

void DrawSample(GraphicsContext& context, const Glassier::Rect& frame, double corner, const Glassier::Color& color) {
    GraphicsContext inside = context;
    if (corner > 0.0) inside.Clip(frame, corner);
    if (color.a < 1.0f) {
        inside.Fill(Path::Rectangle(frame), kBlack);
        inside.Fill(Path().MoveTo({frame.x, frame.y}).LineTo({frame.x + frame.width, frame.y}).LineTo({frame.x, frame.y + frame.height}).Close(), kWhite);
    }
    inside.Fill(Path::Rectangle(frame), color);
}

Glassier::Rect Inset(const Glassier::Rect& rect, double by) { return {rect.x + by, rect.y + by, rect.width - 2.0 * by, rect.height - 2.0 * by}; }

std::vector<IconColor> StandardColors() {
    static constexpr const char* kNames[] = {"systemRedColor", "systemOrangeColor", "systemYellowColor", "systemGreenColor", "systemMintColor", "systemBlueColor", "systemCyanColor", "systemTealColor", "systemIndigoColor", "systemPurpleColor"};
    const std::shared_ptr<const Glassier::Components::ControlArt> art = Env<Glassier::Components::ControlArtKey>();
    std::vector<IconColor> colors;
    for (const char* const name : kNames) colors.push_back(ToIconColor((art ? art->SystemColor(name, Env<Glassier::Components::AppearanceKey>()) : std::nullopt).value_or(kWhite)));
    for (const double black : {0.0, 0.25, 0.5, 0.75, 1.0}) colors.push_back({ColorSpace::Srgb, {1.0 - black, 1.0 - black, 1.0 - black, 1.0}});
    return colors;
}

// Colours edge to edge, chosen by a press and by going on over the others.
Element ColorGrid(std::vector<IconColor> colors, const IconColor& now, std::function<void(const IconColor&)> choose) {
    const int count = static_cast<int>(colors.size()), rows = (count + kColumns - 1) / kColumns;
    const double width = kColumns * (kCellWidth + kGap) - kGap, height = rows * (kCellHeight + kGap) - kGap;
    const auto chosen = std::ranges::find(colors, now);
    const int at = chosen != colors.end() ? static_cast<int>(chosen - colors.begin()) : -1;
    const Glassier::Color line = Glassier::Components::HierarchicalColor(HierarchicalLevel::Primary, Env<Glassier::Components::AppearanceKey>());
    const auto cell = [](int index) { return Glassier::Rect{kRim + index % kColumns * (kCellWidth + kGap), kRim + index / kColumns * (kCellHeight + kGap), kCellWidth, kCellHeight}; };
    Element grid = Canvas([colors, at, width, height, line, cell](GraphicsContext& context, Glassier::Size) {
        GraphicsContext inside = context;
        inside.Clip({kRim, kRim, width, height}, kGridCorner);
        for (int i = 0; i < static_cast<int>(colors.size()); ++i) DrawSample(inside, cell(i), 0.0, ToColor(colors[static_cast<std::size_t>(i)]));
        if (at < 0) return;
        const Glassier::Rect frame = cell(at);
        Glassier::Color around = line;
        around.a *= 0.25f;
        context.Fill(Path::RoundedRectangle(Inset(frame, -1.0), kGridCorner + 2.5), around);
        context.Fill(Path::RoundedRectangle(frame, kGridCorner + 1.5), kWhite);
        DrawSample(context, Inset(frame, 1.5), kGridCorner, ToColor(colors[static_cast<std::size_t>(at)]));
    });
    const auto take = [colors, now, choose, rows](const DragValue& value) {
        const int column = std::clamp(static_cast<int>((value.location.x - kRim) / (kCellWidth + kGap)), 0, kColumns - 1), row = std::clamp(static_cast<int>((value.location.y - kRim) / (kCellHeight + kGap)), 0, rows - 1);
        const std::size_t index = static_cast<std::size_t>(row * kColumns + column);
        if (index < colors.size() && !(colors[index] == now)) choose(colors[index]);
    };
    return std::move(grid)
        .Frame({.width = width + 2.0 * kRim, .height = height + 2.0 * kRim})
        .ContentShape()
        .Gesture(DragGesture(0.0).OnChanged(take))
        .AccessibilityLabel("Contains " + std::to_string(count) + " color options")
        .Padding(-kRim);
}

Element AtHand(const FillColorWell& well) {
    const auto choose = [set = well.set](const IconColor& color) { Pending() = color, set(color, 0); };
    const auto titled = [&](const char* title, std::vector<IconColor> colors) { return VStack(Leading, 8.0, Text(title, std::nullopt, HierarchicalLevel::Secondary), ColorGrid(std::move(colors), well.color, choose)); };
    std::vector<IconColor> recent = Settings::Get().recentColors;
    recent.resize(10, IconColor{ColorSpace::Srgb, {1.0, 1.0, 1.0, 1.0}});
    std::vector<Element> parts{titled("Standard", StandardColors()), titled("Recent", std::move(recent))};
    if (well.automatic) parts.push_back(PushButton("Use Automatic Color", [use = well.automatic->use, open = well.open] { use(), open = false; }).Disabled(!well.automatic->enabled));
    // The button is the well's too: it opens the panel for the colour.
    parts.push_back(ColorPicker(Binding<Glassier::Color>([color = ToColor(well.color)] { return color; }, [choose](Glassier::Color color) { choose(ToIconColor(color)); }),
                                [](const Glassier::Color&, bool) { return Text("Show Colors\u2026").Frame({.width = 224.0, .height = 24.0}).Background(Shape(ShapeKind::Capsule, Glassier::Components::SystemFillColor(HierarchicalLevel::Tertiary, Env<Glassier::Components::AppearanceKey>()))); },
                                {.opacity = well.opacity}));
    return VStack(Glassier::Runtime::VStackOptions{Center, 12.0}, std::move(parts)).Padding(16.0);
}

} // namespace

Element FillColorWell::body() {
    const Glassier::Appearance appearance = Env<Glassier::Components::AppearanceKey>();
    const auto look = [word = word, appearance](const Glassier::Color& shown, bool active) {
        const Glassier::Color accent = Glassier::Components::AccentColor(appearance);
        Element sample = Canvas([shown, active, accent](GraphicsContext& context, Glassier::Size size) {
                             const Glassier::Rect frame{0.0, 0.0, size.width, size.height};
                             DrawSample(context, frame, 6.0, shown);
                             context.Stroke(Path::RoundedRectangle(Inset(frame, 0.5), 5.5), Glassier::Color{0.0f, 0.0f, 0.0f, 0.15f}, {.width = 1.0});
                             if (active) context.Stroke(Path::RoundedRectangle(Inset(frame, 1.0), 5.0), accent, {.width = 2.0});
                         }).Frame({.width = 64.0, .height = 22.0});
        if (word.empty()) return std::move(sample).ContentShape();
        const float light = 0.2126f * shown.r + 0.7152f * shown.g + 0.0722f * shown.b;
        return std::move(sample).Overlay(Text(word, 11.0).FontWeight(Glassier::Text::FontWeight::Medium).ForegroundStyle(light < 0.875f ? kWhite : Glassier::Color{0.5f, 0.5f, 0.5f, 1.0f})).ContentShape();
    };
    Element sample = ColorPicker(Binding<Glassier::Color>([shown = ToColor(color)] { return shown; }, [set = set](Glassier::Color next) { Pending() = ToIconColor(next), set(ToIconColor(next), 0); }), look, {.opacity = opacity});
    Element hand = PlainButton(SymbolImage("chevron.down"_symbol, 10.0).Frame({.width = 32.0, .height = 22.0}).ContentShape(), [open = open] { KeepPending(), open = true; })
                       .AccessibilityLabel("Color Options")
                       .AccessibilityHint("Opens color preset menu")
                       .Popover(open, AtHand(*this), Edge::Bottom);
    std::vector<Element> parts{std::move(sample).AccessibilityHint("Opens system color picker"), std::move(hand)};
    if (opacity) {
        const std::size_t alpha = static_cast<std::size_t>(ComponentCount(color.space)) - 1;
        parts.push_back(NumberField{.editor = editor, .value = color.components[alpha] * 100.0, .unit = "%", .symbol = "square.on.square.intersection.dashed"_symbol, .least = 0.0, .most = 100.0,
                                    .set = [set = set, color = color, alpha](double value, std::uint64_t gesture) {
                                        IconColor next = color;
                                        next.components[alpha] = value / 100.0;
                                        set(next, gesture);
                                    }});
    }
    return HStack(Glassier::Runtime::HStackOptions{Center, 8.0}, std::move(parts)).Padding(EdgeInsets{0.0, 4.0, 0.0, 0.0});
}

void ChooseColor(const Desk& desk, const Glassier::Color& color, std::function<void(Glassier::Color)> chosen) {
    if (!desk.actions) return;
    KeepPending();
    Glassier::Components::ColorPanelOwner owner;
    owner.changed = [perform = desk.actions->perform, chosen = std::move(chosen)](Glassier::Color next) {
        perform([chosen, next] { Pending() = ToIconColor(next), chosen(next); });
    };
    Glassier::Components::ActivateColorPanel(color, std::move(owner), true, std::nullopt);
}

} // namespace IconComposer
