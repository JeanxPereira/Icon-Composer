#pragma once

// The start of a window over a document.

#include "Editor/Views.h"

#include <GlassierApp/Window.h>

#include <filesystem>
#include <optional>
#include <string>

namespace IconComposer {

// The editor of a document and the thread that draws it. `assets` is Glassier's, where Icon Composer's own symbols are found at the path they have on macOS.
Desk MakeDesk(IconDocument document, std::filesystem::path file, const std::filesystem::path& assets);

Glassier::App::WindowOptions EditorWindowOptions();
// The editor as a window's content, with its keys, its wheel and its commands; none with *error when its text cannot be measured.
std::optional<Glassier::App::WindowContent> PrepareEditor(const Desk& desk, const std::filesystem::path& assets, Glassier::App::WindowOptions& options, std::string* error);

} // namespace IconComposer
