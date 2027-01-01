#pragma once

// What the program keeps of the person's choices for every window, in the person's preferences. The windows' thread alone uses it.

#include "Document/Values.h"

#include <map>
#include <string>
#include <vector>

namespace IconComposer {

// The sizes of a platform that the person added, and the platform's own that they took out.
struct SizeChoice {
    std::vector<double> custom, deleted;
    bool operator==(const SizeChoice&) const = default;
};

struct Settings {
    bool snapsToGuides = true, showsPreviewStrip = false, showsEveryScale = false;
    double stripWidth = 256.0;
    std::map<std::string, SizeChoice> sizes;   // by KeyOf (Export.h)
    std::vector<IconColor> recentColors;       // the newest first

    static Settings& Get();   // read when first asked for
    void Keep() const;
};

// A colour chosen: the first of the recent ones, which are ten at most.
void KeepRecentColor(const IconColor& color);

} // namespace IconComposer
