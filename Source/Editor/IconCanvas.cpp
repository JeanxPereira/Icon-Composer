#include "Editor/Views.h"

#include <Glassier/Components/Button.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;

namespace {

constexpr double kPadding = 96.0;   // of the canvas around the icon
constexpr int kMostPixels = 2048;

// The grid icons are drawn on, in the units of an icon: lines 128 apart from the middle out, the diagonals and three circles.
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

Element NoPlatform() {
    return VStack(Center, 0.0, SymbolImage("exclamationmark.triangle.fill"_symbol, 48.0, HierarchicalLevel::Tertiary), Spacer().Frame({.height = 18.0}), Text("No Platform Selected").Font(Font::LargeTitle()),
                  Spacer().Frame({.height = 12.0}), Text("Please turn on at least one platform.").Font(Font::Title3()))
        .Frame({.maxWidth = 300.0})
        .ForegroundStyle(HierarchicalLevel::Secondary);
}

} // namespace

double HeroPoints(Idiom platform) { return platform == Idiom::WatchOS ? 1088.0 : 1024.0; }

double PreviewPoints(const Viewer& viewer) { return viewer.previewSize > 0.0 ? viewer.previewSize : HeroPoints(viewer.platform); }

Asked AskFor(const Editor& editor, Idiom platform, Rendition rendition, double points, double scale) {
    const Viewer& viewer = editor.viewer;
    Asked asked;
    asked.platform = platform, asked.rendition = rendition, asked.mode = viewer.mode;
    asked.side = std::clamp(static_cast<int>(std::lround(points * scale)), 16, kMostPixels);
    asked.behind = {viewer.background.r, viewer.background.g, viewer.background.b};
    asked.tintPosition = viewer.tintPosition, asked.tintAlpha = viewer.tintAlpha;
    return asked;
}

Element IconCanvas::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const Viewer& viewer = editor->viewer;
    Element behind = Shape(ShapeKind::Rectangle, viewer.background);
    if (viewer.showsPicture && viewer.picture) behind = UI::Picture(viewer.picture).AspectRatio(static_cast<double>(viewer.picture->width) / viewer.picture->height, ContentMode::Fill).Clipped();
    behind = std::move(behind).IgnoresSafeArea();
    if (editor->Platforms().empty()) return NoPlatform().Frame({.maxWidth = std::numeric_limits<double>::infinity(), .maxHeight = std::numeric_limits<double>::infinity()}).Background(std::move(behind));

    Element icon = GeometryReader([desk = desk, pan = pan, panned = panned, gesture = gesture](const GeometryProxy& proxy) -> Element {
        const std::shared_ptr<Editor>& editor = desk.editor;
        const Viewer& viewer = editor->viewer;
        const Glassier::Size room = proxy.GetSize();
        const double scale = Env<Glassier::Components::DisplayScaleKey>();
        // The hero size fills the canvas but for its padding, and is never larger than it is; a chosen size is shown as large as it is.
        const double fit = std::max(64.0, std::min(room.width, room.height) - 2.0 * kPadding);
        const double side = (viewer.previewSize > 0.0 ? viewer.previewSize : std::min(fit, HeroPoints(viewer.platform))) * viewer.zoom;
        const auto picture = desk.pictures->Of("0 canvas", editor->Document(), editor->history.Version(),
                                               AskFor(*editor, viewer.platform, viewer.rendition, side, viewer.previewSize > 0.0 ? viewer.previewScale : scale));
        Element shown = picture ? UI::Picture(picture) : Element(Spacer());
        if (viewer.grid) shown = std::move(shown).Overlay(IconGrid(viewer.platform, viewer.darkGrid));
        const double unit = HeroPoints(viewer.platform) / side;   // of the document to a point of the window
        const bool movable = editor->Kind() != SelectionKind::None && editor->Kind() != SelectionKind::Icon;
        return ZStack({}, {std::move(shown).Frame({.width = side, .height = side}).Offset(pan->x, pan->y)})
            .Frame({.width = room.width, .height = room.height})
            .Clipped()
            .ContentShape()
            .Gesture(DragGesture(3.0)
                         .OnChanged([editor, unit, movable, pan, panned, gesture](const DragValue& value) {
                             const Glassier::Point by = value.Translation();
                             if (!movable) return pan.Set({panned->x + by.x, panned->y + by.y});
                             if (*gesture == 0) gesture = editor->NewGesture(), panned = Glassier::Point{};
                             const Glassier::Point step{(by.x - panned->x) * unit, (by.y - panned->y) * unit};
                             panned = by;
                             const Slot slot = editor->Focus(SlotComponent::Idiom, editor->focusesComposition);
                             const std::vector<const Member*> members = editor->Selected();
                             std::vector<std::pair<MemberId, Position>> places;
                             for (const Member* member : members) {
                                 Position place = Resolve<Position>(*member, "position", editor->Shown()).value_or(Position{});
                                 place.x += step.x, place.y += step.y;
                                 places.emplace_back(member->id, place);
                             }
                             editor->Edit("Move", [&](IconDocument& document) {
                                 for (const auto& [id, place] : places) SetValue(*document.Find(id), "position", slot, Written(place));
                             }, *gesture);
                         })
                         .OnEnded([movable, pan, panned, gesture](const DragValue&) {
                             if (movable) panned = Glassier::Point{};
                             else panned = *pan;
                             gesture = std::uint64_t{0};
                         }));
    });
    return std::move(icon).Overlay(Element(RenditionBar{desk}).Padding(Glassier::Runtime::EdgeSet::Bottom), Glassier::Runtime::Alignment::Bottom()).Background(std::move(behind));
}

} // namespace IconComposer
