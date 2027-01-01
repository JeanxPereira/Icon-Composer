#pragma once

// The icon at every size its platform shows it at, beside the canvas.

#include "Editor/Views.h"

namespace IconComposer {

inline constexpr double kStripWidth = 256.0, kLeastStrip = 220.0, kLeastCanvas = 340.0;

struct PreviewStrip {
    Desk desk;
    UI::State<bool> focused = false;
    UI::Element body();
};

} // namespace IconComposer
