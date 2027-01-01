#pragma once

// The document's colours as the interface has them, extended sRGB, and back.

#include "Document/Values.h"

#include <Glassier/Types.h>

namespace IconComposer {

Glassier::Color ToColor(const IconColor& color);
IconColor ToIconColor(const Glassier::Color& color);

// An automatic gradient as the pair it is drawn with: the colour made from its own, then its own.
Fill PairOf(const IconColor& own);

} // namespace IconComposer
