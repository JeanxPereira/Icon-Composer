#pragma once

// Where the members of the icon are on its canvas of 1024, as the slot shown has them.

#include "Editor/Views.h"

#include <memory>
#include <optional>
#include <vector>

namespace IconComposer {

// A layer's place, its group's with it.
Position PlaceOf(const Editor& editor, const Member& group, const Member& layer);
bool Hidden(const Editor& editor, const Member& member);
// Null until the shape of its picture is there.
std::shared_ptr<const Outline> OutlineFor(const Desk& desk, const Member& group, const Member& layer);
// The same of the picture itself.
AssetArt ArtFor(const Desk& desk, const Member& group, const Member& layer);
std::optional<Glassier::Rect> FrameOf(const Desk& desk, const Member& group, const Member& layer);
std::optional<MemberId> LayerAt(const Desk& desk, Glassier::Point at);
// The frames of the members selected, those whose shapes are there.
std::vector<Placed> FramesOf(const Desk& desk);

// What is moved with the selection, all of it together, and what it may meet: the other layers that show and the platform's whole canvas.
struct Moving {
    Glassier::Rect frame;
    std::vector<Glassier::Rect> targets;
};
std::optional<Moving> MovingOf(const Desk& desk);

// The one layer selected, when its fill is a gradient, and the rectangle its points are of: what shows of the layer.
struct GradientOf {
    MemberId layer;
    Fill fill;
    Glassier::Rect square;
};
std::optional<GradientOf> GradientSelected(const Desk& desk);

// A drag on the canvas: of the selection, or of a knob of its gradient.
struct CanvasDrag {
    std::uint64_t gesture = 0;
    Glassier::Point moved{}, farthest{};   // how far the selection is from where it was, and the pointer's longest ways
    std::optional<Moving> moving;
    std::optional<std::size_t> knob;
    std::optional<GradientOf> gradient;    // as it was
};

} // namespace IconComposer
