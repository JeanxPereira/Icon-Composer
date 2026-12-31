#pragma once

// The window of a document, and the views it is made of.

#include "Editor/Backgrounds.h"
#include "Editor/Editor.h"
#include "Editor/Pictures.h"

#include <Glassier/UI.h>

#include <memory>

namespace IconComposer {

namespace UI = Glassier::UI;

struct Actions;   // Program.h

// What every view of the window is given.
struct Desk {
    std::shared_ptr<Editor> editor;
    std::shared_ptr<Pictures> pictures;
    std::shared_ptr<Backgrounds> backgrounds;
    std::shared_ptr<Actions> actions = {};   // none for a window with no program behind it
    std::shared_ptr<bool> choosing = std::make_shared<bool>(false);   // a dialog of the system's is open
};

struct EditorWindow {
    Desk desk;
    UI::State<int> revision = 0;   // one more whenever the editor has changed or a picture is there
    UI::Element body();
};

// The members of the icon, from the topmost.
struct LayerSidebar {
    Desk desk;
    UI::State<bool> importing = false, adding = false;
    UI::Element body();
};

// The icon at the size and in the look chosen, over the background.
struct IconCanvas {
    Desk desk;
    UI::State<std::uint64_t> gesture = std::uint64_t{0};             // the move's, 0 without one
    UI::State<Glassier::Point> moved = Glassier::Point{};            // how far it has gone
    UI::State<std::optional<Glassier::Rect>> marquee = std::optional<Glassier::Rect>();
    UI::Element body();
};

// The platforms and the appearances the document has, each by its icon, at the foot of the canvas.
struct RenditionBar {
    Desk desk;
    UI::State<int> over = -1;
    UI::State<bool> tinting = false;
    UI::Element body();
};

struct Inspector {
    Desk desk;
    UI::Element body();
};

// What pictures of the icon are written, and at what size.
struct ExportSheet {
    Desk desk;
    UI::State<int> platform = 0, rendition = 0, size = 0;
    UI::Element body();
};

// The frames on the canvas of the members selected, those whose shapes are there.
std::vector<Placed> FramesOf(const Desk& desk);
// Puts a picture behind the icon.
void ShowBackground(Editor& editor, const Backgrounds& backgrounds, const std::filesystem::path& file);
// The toolbar's items over the canvas.
std::vector<UI::WindowToolbarItem> CanvasToolbar(const Desk& desk);
// The two buttons of the inspector's panes.
UI::WindowToolbarItem InspectorToolbar(const Desk& desk);

// A picture of the document as the window has it, `points` wide on a display of `scale`.
Asked AskFor(const Editor& editor, Idiom platform, Rendition rendition, double points, double scale);
// The size the icon is looked at, in points before the zoom.
double PreviewPoints(const Viewer& viewer);
double HeroPoints(Idiom platform);

} // namespace IconComposer
