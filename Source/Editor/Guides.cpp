#include "Editor/Guides.h"

#include <algorithm>
#include <cmath>

namespace IconComposer {

namespace {

constexpr double kFractions[] = {0.0, 0.5, 1.0}, kMeets = 1.0 / 1024.0;

// A rectangle along one of the two ways.
struct Span {
    double from, length;
    double At(double fraction) const { return from + fraction * length; }
};
Span Across(const Glassier::Rect& rect) { return {rect.x, rect.width}; }
Span Down(const Glassier::Rect& rect) { return {rect.y, rect.height}; }

double Nearest(Span moving, const std::vector<Glassier::Rect>& targets, Span (*way)(const Glassier::Rect&), double near) {
    double least = near, by = 0.0;
    bool found = false;
    for (const Glassier::Rect& target : targets)
        for (const double mine : kFractions)
            for (const double theirs : kFractions) {
                const double gap = way(target).At(theirs) - moving.At(mine);
                if (std::fabs(gap) < least || (!found && std::fabs(gap) <= least)) least = std::fabs(gap), by = gap, found = true;
            }
    return by;
}

void AddGuides(bool upright, Span moving, Span along, const Glassier::Rect& target, std::vector<Guide>& guides) {
    const Span other = upright ? Across(target) : Down(target), length = upright ? Down(target) : Across(target);
    for (const double mine : kFractions)
        for (const double theirs : kFractions) {
            const double place = other.At(theirs);
            if (std::fabs(place - moving.At(mine)) >= kMeets) continue;
            const double from = std::min(along.from, length.from), to = std::max(along.At(1.0), length.At(1.0));
            const auto same = std::ranges::find_if(guides, [&](const Guide& each) { return each.upright == upright && std::fabs(each.place - place) < kMeets; });
            if (same == guides.end()) guides.push_back({upright, place, from, to});
            else same->from = std::min(same->from, from), same->to = std::max(same->to, to);
        }
}

} // namespace

Glassier::Point SnapOf(const Glassier::Rect& moving, const std::vector<Glassier::Rect>& targets, bool across, bool down, double near) {
    return {across ? Nearest(Across(moving), targets, Across, near) : 0.0, down ? Nearest(Down(moving), targets, Down, near) : 0.0};
}

std::vector<Guide> GuidesOf(const Glassier::Rect& moving, const std::vector<Glassier::Rect>& targets) {
    std::vector<Guide> guides;
    for (const Glassier::Rect& target : targets) {
        AddGuides(true, Across(moving), Down(moving), target, guides);
        AddGuides(false, Down(moving), Across(moving), target, guides);
    }
    return guides;
}

Glassier::Rect Together(const Glassier::Rect& a, const Glassier::Rect& b) {
    const double x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x, std::max(a.y + a.height, b.y + b.height) - y};
}

} // namespace IconComposer
