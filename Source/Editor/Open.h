#pragma once

// The start of a window over a document.

#include "Editor/Views.h"

#include <GlassierApp/Window.h>

#include <filesystem>

namespace IconComposer {

// The editor of a document and the thread that draws it. `assets` is Glassier's, where Icon Composer's own symbols are found at the path they have on macOS.
Desk MakeDesk(IconDocument document, std::filesystem::path file, const std::filesystem::path& assets);

Glassier::App::WindowOptions EditorWindowOptions();

} // namespace IconComposer
