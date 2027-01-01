#include "Editor/CanvasMarks.h"

#include "Editor/Colors.h"

#include <Glassier/Components/Button.h>
#include <Glassier/Components/HierarchicalColors.h>
#include <Glassier/Components/ScrollIndicator.h>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;

// In the units of an icon: lines 128 apart from the middle out, the diagonals and three circles.
Element IconGrid(Idiom platform, bool dark) {
    return Canvas([platform, dark](GraphicsContext& context, Glassier::Size size) {
        const double units = HeroPoints(platform), unit = size.width / units, middle = units / 2.0;
        Path lines;
        const auto line = [&](double x1, double y1, double x2, double y2) { lines.MoveTo({x1 * unit, y1 * unit}).LineTo({x2 * unit, y2 * unit}); };
        for (double at = std::fmod(middle, 128.0); at < units; at += 128.0) {
            if (at <= 0.0) continue;
            line(at, 0.0, at, units);
            line(0.0, at, units, at);
        }
        line(0.0, 0.0, units, units);
        line(units, 0.0, 0.0, units);
        for (const double radius : {410.0, 256.0, 102.0}) lines.Add(Path::Ellipse({(middle - radius) * unit, (middle - radius) * unit, 2.0 * radius * unit, 2.0 * radius * unit}));
        const float tone = dark ? 0.0f : 1.0f;
        context.opacity = 0.55;
        context.Stroke(lines, Glassier::Color{tone, tone, tone, 1.0f}, {.width = std::max(1.0, 4.0 * unit)});
    });
}

namespace {

// How a member's lines are drawn.
struct Highlight {
    float white;    // of the accent, toward white
    double width;   // points, where the canvas is at its own size or larger
};
constexpr Highlight kSelected{0.0f, 6.0}, kInGroup{0.4f, 5.0}, kHovered{0.667f, 3.0};
constexpr double kLineGap = 4.0;       // from the shape, in the units of the canvas, and a point at least
constexpr double kIconCorner = 0.26;   // of its side

// A line is thinner on a canvas that is made smaller, less than the canvas is.
double WidthAt(const Highlight& look, double zoom) { return zoom >= 1.0 ? look.width : std::max(2.0, look.width * std::pow(zoom, 1.0 / 1.4)); }

struct Lines {
    std::shared_ptr<const Outline> outline;
    Position place;
    Highlight look;
};

// What of a line is left outside the icon, and how much of it the layers over it take.
constexpr double kLineOutside = 0.125, kLineTaken = 0.875;

Glassier::Rect HeroSquare(Glassier::Point origin, double unit, double hero) { return {origin.x + (1024.0 - hero) / 2.0 * unit, origin.y + (1024.0 - hero) / 2.0 * unit, hero * unit, hero * unit}; }

Path IconShape(const Glassier::Rect& square, bool round, double out) {
    const Glassier::Rect around{square.x - out, square.y - out, square.width + 2.0 * out, square.height + 2.0 * out};
    return round ? Path::Ellipse(around) : Path::RoundedRectangle(around, kIconCorner * square.width + out);
}

Element Line(Lines each, Glassier::Color accent, Glassier::Point origin, double unit, double zoom) {
    return Canvas([each = std::move(each), accent, origin, unit, zoom](GraphicsContext& context, Glassier::Size) {
        const auto at = [&](Outline::Point p) { return Glassier::Point{origin.x + (512.0 + (p.x - 512.0) * each.place.scale + each.place.x) * unit, origin.y + (512.0 + (p.y - 512.0) * each.place.scale + each.place.y) * unit}; };
        const double width = WidthAt(each.look, zoom), gap = std::max(1.0, kLineGap * unit);
        Path path;
        for (const std::vector<Outline::Point>& line : each.outline->Around((gap + width / 2.0) / unit / each.place.scale)) {
            path.MoveTo(at(line.front()));
            for (std::size_t i = 1; i + 1 < line.size(); ++i) path.LineTo(at(line[i]));
            path.Close();
        }
        const auto mix = [&](float channel) { return std::lerp(channel, 1.0f, each.look.white); };
        context.Stroke(path, Glassier::Color{mix(accent.r), mix(accent.g), mix(accent.b), 1.0f}, {.width = width});
    });
}

} // namespace

Element Highlights(const Desk& desk, Glassier::Point origin, double unit) {
    const Editor& editor = *desk.editor;
    const Glassier::Color accent = Glassier::Components::AccentColor(Glassier::Appearance::Dark);
    const Glassier::Size room = editor.room;
    const double zoom = editor.viewer.zoom;
    const Glassier::Rect square = HeroSquare(origin, unit, HeroPoints(editor.viewer.platform));
    const bool round = editor.viewer.platform == Idiom::WatchOS;
    // From the lowest layer up: the line of each, and what the picture of each takes of the lines beneath it.
    std::vector<Element> drawn;
    for (const Member& group : std::views::reverse(editor.Document().icon.children)) {
        const bool whole = editor.selection.contains(group.id);
        for (const Member& layer : std::views::reverse(group.children)) {
            if (Hidden(editor, group) || Hidden(editor, layer)) continue;
            const Position place = PlaceOf(editor, group, layer);
            if (place.scale <= 0.0) continue;
            if (!drawn.empty()) {
                const auto opacityOf = [&](const Member& member) { return Resolve<double>(member, "opacity", editor.Shown()).value_or(1.0); };
                const double side = place.scale * unit, taken = opacityOf(group) * opacityOf(layer) * kLineTaken;
                if (const AssetArt art = ArtFor(desk, group, layer); art.image && taken > 0.0)
                    drawn.push_back(UI::Picture(art.image)
                                        .Frame({.width = art.side * side, .height = art.side * side})
                                        .Offset(origin.x + (512.0 + place.x) * unit - room.width / 2.0, origin.y + (512.0 + place.y) * unit - room.height / 2.0)
                                        .Frame({.width = room.width, .height = room.height})
                                        .ClipShape([square, round](Glassier::Size) { return IconShape(square, round, 0.0); })
                                        .Opacity(taken)
                                        .BlendMode(Glassier::Runtime::BlendMode::DestinationOut));
            }
            const bool hovered = editor.hovered == layer.id || editor.hovered == group.id, chosen = editor.outlined && editor.pointer && (whole || editor.selection.contains(layer.id));
            if (!hovered && !chosen) continue;
            if (const std::shared_ptr<const Outline> outline = OutlineFor(desk, group, layer); outline && !outline->Empty())
                drawn.push_back(Line({outline, place, chosen ? (whole ? kInGroup : kSelected) : kHovered}, accent, origin, unit, zoom));
        }
    }
    const bool whole = editor.outlined && editor.pointer && editor.selection.contains(editor.Document().icon.id);
    if (drawn.empty() && !whole) return Spacer();
    std::vector<Element> all;
    if (!drawn.empty()) {
        all.push_back(ZStack({}, std::move(drawn)).Mask(Canvas([square, round](GraphicsContext& context, Glassier::Size size) {
            context.Fill(Path::Rectangle({0.0, 0.0, size.width, size.height}), Glassier::Color{0.0f, 0.0f, 0.0f, static_cast<float>(kLineOutside)});
            context.Fill(IconShape(square, round, 0.0), Glassier::Color{0.0f, 0.0f, 0.0f, 1.0f});
        })));
    }
    if (whole) {
        all.push_back(Canvas([square, round, accent, unit, zoom](GraphicsContext& context, Glassier::Size) {
            const double width = WidthAt(kSelected, zoom);
            context.Stroke(IconShape(square, round, std::max(1.0, kLineGap * unit) + width / 2.0), accent, {.width = width});
        }));
    }
    return ZStack({}, std::move(all)).AllowsHitTesting(false);
}

Element GuideLines(const std::vector<Guide>& guides, Glassier::Point origin, double unit) {
    if (guides.empty()) return Spacer();
    const Glassier::Color accent = Glassier::Components::AccentColor(Glassier::Appearance::Dark);
    return Canvas([guides, accent, origin, unit](GraphicsContext& context, Glassier::Size) {
               const auto draw = [&](double out, const Glassier::Color& color) {
                   for (const Guide& each : guides) {
                       const double place = (each.upright ? origin.x : origin.y) + each.place * unit, from = (each.upright ? origin.y : origin.x) + each.from * unit, length = (each.to - each.from) * unit;
                       context.Fill(Path::Rectangle(each.upright ? Glassier::Rect{place - out, from - out, 2.0 * out, length + 2.0 * out} : Glassier::Rect{from - out, place - out, length + 2.0 * out, 2.0 * out}), color);
                   }
               };
               draw(1.5, Glassier::Color{1.0f, 1.0f, 1.0f, 1.0f});
               draw(0.5, accent);
           })
        .AllowsHitTesting(false);
}

Element Scrollers(Glassier::Size room, Glassier::Size content, Glassier::Point by, bool shown) {
    using Glassier::Components::ScrollIndicatorKnob;
    const auto knob = [](double viewport, double whole, double pan) { return Glassier::Components::ScrollIndicatorOf({.viewport = viewport, .content = whole, .offset = (whole - viewport) / 2.0 - pan}); };
    const ScrollIndicatorKnob down = knob(room.height, content.height, by.y), across = knob(room.width, content.width, by.x);
    const Glassier::Color color = Glassier::Components::ScrollIndicatorKnobColor(Env<Glassier::Components::AppearanceKey>());
    return Canvas([down, across, color](GraphicsContext& context, Glassier::Size size) {
               if (down.visible) context.Fill(Path::RoundedRectangle({size.width - down.rightInset - down.width, down.y, down.width, down.length}, down.width / 2.0), color);
               if (across.visible) context.Fill(Path::RoundedRectangle({across.y, size.height - across.rightInset - across.width, across.length, across.width}, across.width / 2.0), color);
           })
        .AllowsHitTesting(false)
        .Opacity(shown ? 1.0 : 0.0)
        .Animation(Glassier::Runtime::Animation::Linear(shown ? 0.001 : 0.25), shown);
}

std::array<Glassier::Point, 2> KnobsOf(const GradientOf& gradient, Glassier::Point origin, double unit) {
    const Orientation way = gradient.fill.orientation.value_or(kDownward);
    const auto at = [&](UnitPoint point) { return Glassier::Point{origin.x + (gradient.square.x + point.x * gradient.square.width) * unit, origin.y + (gradient.square.y + point.y * gradient.square.height) * unit}; };
    return {at(way.start), at(way.stop)};
}

Element Knobs(const GradientOf& gradient, Glassier::Point origin, double unit, std::function<void(std::size_t)> openColor) {
    const std::array<Glassier::Point, 2> places = KnobsOf(gradient, origin, unit);
    const auto knob = [&](std::size_t index) {
        const Glassier::Color color = ToColor(index == 0 ? gradient.fill.colors.front() : gradient.fill.colors.back());
        return Canvas([color](GraphicsContext& context, Glassier::Size size) {
                   const Path edge = Path::Ellipse({0.0, 0.0, size.width, size.height});
                   context.Fill(edge, Glassier::Color{1.0f, 1.0f, 1.0f, 1.0f});
                   context.Stroke(edge, Glassier::Color{0.0f, 0.0f, 0.0f, 0.33f}, {.width = 0.5});
                   context.Fill(Path::Ellipse({2.0, 2.0, size.width - 4.0, size.height - 4.0}), color);
               })
            .Frame({.width = kKnob, .height = kKnob})
            .ContentShape()
            .OnTapGesture([openColor, index] { openColor(index); }, 2)
            .AccessibilityLabel(index == 0 ? "Gradient Start" : "Gradient End")
            .Offset(places[index].x - kKnob / 2.0, places[index].y - kKnob / 2.0);
    };
    return ZStack({Glassier::Runtime::Alignment::TopLeading()}, {knob(1), knob(0)});
}

} // namespace IconComposer
