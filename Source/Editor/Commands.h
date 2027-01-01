#pragma once

// What the person can do to a document, as the program's menus and the ones over a member have it.

#include "Editor/Views.h"

#include <GlassierApp/Commands.h>

#include <vector>

namespace IconComposer {

Glassier::App::Commands CommandsOf(const Desk& desk);
// The same as one menu, for a desktop without a menu bar to show them.
std::vector<UI::MenuItem> EveryMenu(const Desk& desk);
// The menu over the members selected; the canvas's has their pictures too.
std::vector<UI::MenuItem> MemberMenu(const Desk& desk, bool canvas);
// The sizes the icon is looked at, and their scales.
std::vector<UI::MenuItem> SizeMenu(const std::shared_ptr<Editor>& editor);

// The keys that are no command's, but while a text is typed in: the arrows, Delete and Escape.
bool TakeKey(const Desk& desk, Glassier::Runtime::Key key, Glassier::Runtime::KeyPhase phase, Glassier::Runtime::KeyModifiers held);
// The wheel over the canvas: the icon goes with it, and with Command its size.
bool TakeWheel(const Desk& desk, const Glassier::Runtime::ScrollEvent& event);
// Those of the scales, in the menus with their keys.
std::vector<UI::MenuItem> ScaleMenu(const std::shared_ptr<Editor>& editor, bool keys);
void TogglePreviewStrip(Editor& editor);

} // namespace IconComposer
