#pragma once

// Where a thing that is moved meets others: its edges and its middle against theirs, across and down apart.

#include <Glassier/Types.h>

#include <vector>

namespace IconComposer {

inline constexpr double kSnapDistance = 8.0;

// A line both are on: an upright one is at `place` across, from `from` down to `to`; a level one the other way about.
struct Guide {
    bool upright = true;
    double place{}, from{}, to{};
    bool operator==(const Guide&) const = default;
};

// How much farther `moving` goes to meet the nearest of `targets`, each way at most `near`, and only the ways that are asked for.
Glassier::Point SnapOf(const Glassier::Rect& moving, const std::vector<Glassier::Rect>& targets, bool across = true, bool down = true, double near = kSnapDistance);
// The lines of what `moving` meets, each as long as the two together.
std::vector<Guide> GuidesOf(const Glassier::Rect& moving, const std::vector<Glassier::Rect>& targets);

Glassier::Rect Together(const Glassier::Rect& a, const Glassier::Rect& b);

} // namespace IconComposer
