#pragma once

// What is drawn over the icon on its canvas. `origin` is where the canvas of 1024 begins in the view, `unit` how large one of it is.

#include "Editor/Geometry.h"

#include <functional>
#include <vector>

namespace IconComposer {

// The grid icons are drawn on.
UI::Element IconGrid(Idiom platform, bool dark);
// The lines around the members selected and the one under the pointer.
UI::Element Highlights(const Desk& desk, Glassier::Point origin, double unit);
// What the thing that is moved is in line with.
UI::Element GuideLines(const std::vector<Guide>& guides, Glassier::Point origin, double unit);

// Where the canvas is in all there is of it: `by` how far its middle is from that of `content`.
UI::Element Scrollers(Glassier::Size room, Glassier::Size content, Glassier::Point by, bool shown);

// The two ends of a gradient, each a knob of its colour.
inline constexpr double kKnob = 16.0;
std::array<Glassier::Point, 2> KnobsOf(const GradientOf& gradient, Glassier::Point origin, double unit);
UI::Element Knobs(const GradientOf& gradient, Glassier::Point origin, double unit, std::function<void(std::size_t)> openColor);

} // namespace IconComposer
