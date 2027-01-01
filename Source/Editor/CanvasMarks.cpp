#include "Editor/CanvasMarks.h"

#include "Editor/Colors.h"

#include <Glassier/Components/Button.h>
#include <Glassier/Components/HierarchicalColors.h>
#include <Glassier/Components/ScrollIndicator.h>

#include <algorithm>
#include <cmath>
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

} // namespace

Element Highlights(const Desk& desk, Glassier::Point origin, double unit) {
    const Editor& editor = *desk.editor;
    std::vector<Lines> lines;
    for (const Member& group : editor.Document().icon.children) {
        const bool whole = editor.selection.contains(group.id);
        for (const Member& layer : group.children) {
            const bool hovered = editor.hovered == layer.id || editor.hovered == group.id, chosen = editor.outlined && editor.pointer && (whole || editor.selection.contains(layer.id));
            if ((!hovered && !chosen) || Hidden(editor, group) || Hidden(editor, layer)) continue;
            if (const std::shared_ptr<const Outline> outline = OutlineFor(desk, group, layer); outline && !outline->Empty()) lines.push_back({outline, PlaceOf(editor, group, layer), chosen ? (whole ? kInGroup : kSelected) : kHovered});
        }
    }
    const bool whole = editor.outlined && editor.pointer && editor.selection.contains(editor.Document().icon.id);
    if (lines.empty() && !whole) return Spacer();
    const Glassier::Color accent = Glassier::Components::AccentColor(Glassier::Appearance::Dark);
    return Canvas([lines, accent, origin, unit, whole, zoom = editor.viewer.zoom, hero = HeroPoints(editor.viewer.platform), round = editor.viewer.platform == Idiom::WatchOS](GraphicsContext& context, Glassier::Size) {
               const double gap = std::max(1.0, kLineGap * unit);
               if (whole) {
                   const double width = WidthAt(kSelected, zoom), out = gap + width / 2.0, side = hero * unit, edge = (1024.0 - hero) / 2.0 * unit;
                   const Glassier::Rect around{origin.x + edge - out, origin.y + edge - out, side + 2.0 * out, side + 2.0 * out};
                   context.Stroke(round ? Path::Ellipse(around) : Path::RoundedRectangle(around, kIconCorner * side + out), accent, {.width = width});
               }
               for (const Lines& each : lines) {
                   if (each.place.scale <= 0.0) continue;
                   const auto at = [&](Outline::Point p) { return Glassier::Point{origin.x + (512.0 + (p.x - 512.0) * each.place.scale + each.place.x) * unit, origin.y + (512.0 + (p.y - 512.0) * each.place.scale + each.place.y) * unit}; };
                   Path path;
                   const double width = WidthAt(each.look, zoom);
                   for (const std::vector<Outline::Point>& line : each.outline->Around((gap + width / 2.0) / unit / each.place.scale)) {
                       path.MoveTo(at(line.front()));
                       for (std::size_t i = 1; i + 1 < line.size(); ++i) path.LineTo(at(line[i]));
                       path.Close();
                   }
                   const auto mix = [&](float channel) { return std::lerp(channel, 1.0f, each.look.white); };
                   context.Stroke(path, Glassier::Color{mix(accent.r), mix(accent.g), mix(accent.b), 1.0f}, {.width = width});
               }
           })
        .AllowsHitTesting(false);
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
