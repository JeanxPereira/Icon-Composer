#pragma once

// The document's colours as the interface has them, extended sRGB, and back.

#include "Document/Values.h"

#include <Glassier/Types.h>

namespace IconComposer {

Glassier::Color ToColor(const IconColor& color);
IconColor ToIconColor(const Glassier::Color& color);

} // namespace IconComposer
