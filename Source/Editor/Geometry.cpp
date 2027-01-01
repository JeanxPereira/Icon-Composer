#include "Editor/Geometry.h"

#include "Drawing/Outline.h"
#include "Editor/Guides.h"

#include <string>

namespace IconComposer {

Position PlaceOf(const Editor& editor, const Member& group, const Member& layer) {
    const Position outer = Resolve<Position>(group, "position", editor.Shown()).value_or(Position{}), inner = Resolve<Position>(layer, "position", editor.Shown()).value_or(Position{});
    return {outer.scale * inner.scale, outer.scale * inner.x + outer.x, outer.scale * inner.y + outer.y};
}

std::shared_ptr<const Outline> OutlineFor(const Desk& desk, const Member& group, const Member& layer) {
    const std::string name = Resolve<std::string>(layer, "image-name", desk.editor->Shown()).value_or(std::string());
    const auto held = desk.editor->Document().assets.find(name);
    return held != desk.editor->Document().assets.end() ? desk.pictures->OutlineOfAsset(name, held->second, PlaceOf(*desk.editor, group, layer).scale) : nullptr;
}

AssetArt ArtFor(const Desk& desk, const Member& group, const Member& layer) {
    const std::string name = Resolve<std::string>(layer, "image-name", desk.editor->Shown()).value_or(std::string());
    const auto held = desk.editor->Document().assets.find(name);
    return held != desk.editor->Document().assets.end() ? desk.pictures->ArtOfAsset(name, held->second, PlaceOf(*desk.editor, group, layer).scale) : AssetArt{};
}

bool Hidden(const Editor& editor, const Member& member) { return Resolve<bool>(member, "hidden", editor.Shown()).value_or(false); }

std::optional<Glassier::Rect> FrameOf(const Desk& desk, const Member& group, const Member& layer) {
    const std::shared_ptr<const Outline> outline = OutlineFor(desk, group, layer);
    if (!outline || outline->Empty()) return std::nullopt;
    const Position place = PlaceOf(*desk.editor, group, layer);
    const Outline::Frame& frame = outline->frame;
    return Glassier::Rect{512.0 + (frame.x - 512.0) * place.scale + place.x, 512.0 + (frame.y - 512.0) * place.scale + place.y, frame.width * place.scale, frame.height * place.scale};
}

// The topmost that shows.
std::optional<MemberId> LayerAt(const Desk& desk, Glassier::Point at) {
    const Editor& editor = *desk.editor;
    for (const Member& group : editor.Document().icon.children) {
        if (Hidden(editor, group)) continue;
        for (const Member& layer : group.children) {
            if (Hidden(editor, layer)) continue;
            const std::shared_ptr<const Outline> outline = OutlineFor(desk, group, layer);
            const Position place = PlaceOf(editor, group, layer);
            if (outline && place.scale > 0.0 && outline->Contains({512.0 + (at.x - place.x - 512.0) / place.scale, 512.0 + (at.y - place.y - 512.0) / place.scale})) return layer.id;
        }
    }
    return std::nullopt;
}

std::vector<Placed> FramesOf(const Desk& desk) {
    const Editor& editor = *desk.editor;
    std::vector<Placed> placed;
    for (const Member& group : editor.Document().icon.children) {
        std::optional<Glassier::Rect> all;
        for (const Member& layer : group.children) {
            const std::optional<Glassier::Rect> frame = FrameOf(desk, group, layer);
            if (!frame) continue;
            all = all ? Together(*all, *frame) : *frame;
            if (!editor.selection.contains(group.id) && editor.selection.contains(layer.id)) placed.push_back({layer.id, *frame});
        }
        if (all && editor.selection.contains(group.id)) placed.push_back({group.id, *all});
    }
    return placed;
}

std::optional<Moving> MovingOf(const Desk& desk) {
    const Editor& editor = *desk.editor;
    const double hero = HeroPoints(editor.viewer.platform);
    std::optional<Glassier::Rect> all;
    std::vector<Glassier::Rect> targets{{512.0 - hero / 2.0, 512.0 - hero / 2.0, hero, hero}};
    for (const Placed& each : FramesOf(desk)) all = all ? Together(*all, each.frame) : each.frame;
    if (!all) return std::nullopt;
    for (const Member& group : editor.Document().icon.children) {
        if (editor.selection.contains(group.id) || Hidden(editor, group)) continue;
        for (const Member& layer : group.children) {
            if (editor.selection.contains(layer.id) || Hidden(editor, layer)) continue;
            if (const std::optional<Glassier::Rect> frame = FrameOf(desk, group, layer)) targets.push_back(*frame);
        }
    }
    return Moving{*all, std::move(targets)};
}

std::optional<GradientOf> GradientSelected(const Desk& desk) {
    const Editor& editor = *desk.editor;
    if (editor.Kind() != SelectionKind::Layers || editor.selection.size() != 1) return std::nullopt;
    const Member& layer = *editor.Selected().front();
    const Member& group = *editor.Document().ParentOf(layer.id);
    std::optional<Fill> fill = Resolve<Fill>(layer, "fill", editor.Shown());
    const std::optional<std::string> name = Resolve<std::string>(layer, "image-name", editor.Shown());
    if (!fill || fill->kind != FillKind::LinearGradient || fill->colors.size() < 2 || !name || Hidden(editor, group) || Hidden(editor, layer)) return std::nullopt;
    // A bitmap takes no fill.
    const auto held = editor.Document().assets.find(*name);
    if (held == editor.Document().assets.end() || !SvgSizeOf(held->second)) return std::nullopt;
    const std::optional<Glassier::Rect> frame = FrameOf(desk, group, layer);
    return frame ? std::optional(GradientOf{layer.id, std::move(*fill), *frame}) : std::nullopt;
}

} // namespace IconComposer
