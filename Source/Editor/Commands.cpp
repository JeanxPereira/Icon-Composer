#include "Editor/Commands.h"

#include "Editor/Export.h"
#include "Editor/Geometry.h"
#include "Editor/Program.h"
#include "Editor/Settings.h"

#include <Glassier/Components/WindowActions.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::App::CommandGroup;
using Glassier::App::CommandPlacement;
using Glassier::Runtime::Command;
using Glassier::Runtime::Key;
using Glassier::Runtime::KeyboardShortcut;
using Glassier::Runtime::KeyModifiers;
using Glassier::Runtime::Option;
using Glassier::Runtime::Shift;

namespace {

using Items = std::vector<MenuItem>;
using Shared = std::shared_ptr<Editor>;

MenuItem Item(std::string title, std::string symbol, std::optional<KeyboardShortcut> keys, bool enabled, std::function<void()> action) {
    return {.title = std::move(title), .enabled = enabled, .shortcut = keys, .symbol = std::move(symbol), .action = std::move(action)};
}

struct Parts {
    Items create, save, exports, undo, pasteboard, sizes, strip, zoom, sidebar, arrange, quit, help;
};

bool HasMembers(const Editor& editor) { return editor.Kind() != SelectionKind::None && editor.Kind() != SelectionKind::Icon; }

Items ArrangeItems(const Desk& desk) {
    const Shared editor = desk.editor;
    const bool members = HasMembers(*editor);
    const auto count = members ? editor->Selected().size() : 0;
    const auto order = [&](const char* title, std::string symbol, KeyboardShortcut keys, int direction, bool end) { return Item(title, std::move(symbol), keys, members, [editor, direction, end] { editor->Arrange(direction, end); }); };
    const auto align = [&](const char* title, std::string symbol, bool across, double part) {
        return Item(title, std::move(symbol), {}, count >= 2, [desk, title, across, part] { desk.editor->Align(FramesOf(desk), across, part, title); });
    };
    const auto distribute = [&](const char* title, std::string symbol, bool across, bool middles) {
        return Item(title, std::move(symbol), {}, count >= 3, [desk, title, across, middles] { desk.editor->Distribute(FramesOf(desk), across, middles, title); });
    };
    return {order("Bring Forward", "square.2.layers.3d.top.filled"_symbol, {Key::F, Command | Shift}, -1, false),
            order("Bring to Front", "square.3.layers.3d.top.filled"_symbol, {Key::F, Command | Option | Shift}, -1, true),
            order("Send Backward", "square.2.layers.3d.bottom.filled"_symbol, {Key::B, Command | Shift}, 1, false),
            order("Send to Back", "square.3.layers.3d.bottom.filled"_symbol, {Key::B, Command | Option | Shift}, 1, true),
            MenuItem::Separator(),
            align("Align Left", "align.horizontal.left"_symbol, true, 0.0),
            align("Align Center", "align.horizontal.center"_symbol, true, 0.5),
            align("Align Right", "align.horizontal.right"_symbol, true, 1.0),
            MenuItem::Separator(),
            align("Align Top", "align.vertical.top"_symbol, false, 0.0),
            align("Align Middle", "align.vertical.center"_symbol, false, 0.5),
            align("Align Bottom", "align.vertical.bottom"_symbol, false, 1.0),
            MenuItem::Separator(),
            distribute("Distribute Horizontal Space", "distribute.horizontal"_symbol, true, false),
            distribute("Distribute Horizontal Centers", "distribute.horizontal.center"_symbol, true, true),
            distribute("Distribute Vertical Space", "distribute.vertical"_symbol, false, false),
            distribute("Distribute Vertical Centers", "distribute.vertical.center"_symbol, false, true),
            MenuItem::Separator(),
            {.title = "Snap to Guides", .checked = Settings::Get().snapsToGuides, .shortcut = KeyboardShortcut{Key::G, Command | Option}, .action = [editor] {
                 Settings::Get().snapsToGuides = !Settings::Get().snapsToGuides;
                 Settings::Get().Keep(), editor->Tell();
             }}};
}

Parts PartsOf(const Desk& desk) {
    const Shared editor = desk.editor;
    const Actions actions = desk.actions ? *desk.actions : Actions{};
    const bool program = desk.actions != nullptr, members = HasMembers(*editor), one = editor->Selected().size() == 1;
    Parts parts;
    parts.create = {Item("New", "document.badge.plus"_symbol, KeyboardShortcut{Key::N}, program, actions.create), Item("Open\u2026", "arrow.up.right"_symbol, KeyboardShortcut{Key::O}, program, [desk] { OpenDocument(desk); })};
    parts.save = {Item("Close", "xmark"_symbol, KeyboardShortcut{Key::W}, program, actions.close),
                  Item(editor->file.empty() ? "Save\u2026" : "Save", "square.and.arrow.down"_symbol, KeyboardShortcut{Key::S}, program, [desk] { SaveDocument(desk); }),
                  Item("Save As\u2026", "square.and.arrow.down.on.square"_symbol, KeyboardShortcut{Key::S, Command | Shift}, program, [desk] { SaveDocumentAs(desk); })};
    parts.exports = {Item("Export\u2026", "square.and.arrow.up"_symbol, KeyboardShortcut{Key::E, Command | Shift}, !editor->Platforms().empty(), [editor] { editor->asking = Question::Export, editor->Tell(); })};

    const auto named = [](const char* what, std::string_view name) { return name.empty() ? std::string(what) : std::string(what) + " " + std::string(name); };
    parts.undo = {Item(named("Undo", editor->history.UndoName()), "arrow.uturn.backward"_symbol, KeyboardShortcut{Key::Z}, editor->history.CanUndo(), [editor] { editor->Undo(); }),
                  Item(named("Redo", editor->history.RedoName()), "arrow.uturn.forward"_symbol, KeyboardShortcut{Key::Z, Command | Shift}, editor->history.CanRedo(), [editor] { editor->Redo(); })};
    parts.pasteboard = {Item("Cut", "scissors"_symbol, KeyboardShortcut{Key::X}, members, [editor] { editor->Cut(); }),
                        Item("Copy", "document.on.document"_symbol, KeyboardShortcut{Key::C}, members, [editor] { editor->Copy(); editor->Tell(); }),
                        Item("Paste", "document.on.clipboard"_symbol, KeyboardShortcut{Key::V}, Editor::CanPaste(), [editor] { editor->Paste(); }),
                        Item("Delete", "trash"_symbol, {}, members, [editor] { editor->RemoveSelected(); }),
                        MenuItem::Separator(),
                        Item("Duplicate", "plus.square.on.square"_symbol, KeyboardShortcut{Key::D}, members, [editor] { editor->DuplicateSelected(); }),
                        MenuItem::Separator(),
                        Item("Copy Style", "document.on.document"_symbol, KeyboardShortcut{Key::C, Command | Option}, one, [editor] { editor->CopyStyle(); editor->Tell(); }),
                        Item("Paste Style", "document.on.clipboard"_symbol, KeyboardShortcut{Key::V, Command | Option}, Editor::CanPasteStyle() && editor->Kind() != SelectionKind::None, [editor] { editor->PasteStyle(); }),
                        MenuItem::Separator(),
                        Item("Select All", "", KeyboardShortcut{Key::A}, true, [editor] { editor->SelectAll(); }),
                        Item("Select Parent", "folder"_symbol, KeyboardShortcut{Key::Up}, members, [editor] { editor->SelectParent(); }),
                        MenuItem::Separator(),
                        Item("Copy Icon as Image", "photo"_symbol, KeyboardShortcut{Key::C, Command | Shift}, program && !editor->Platforms().empty(), [desk] { CopyIconAsImage(desk); })};

    parts.sizes = {{.title = "Size", .submenu = SizeMenu(editor)}, {.title = "Scale", .submenu = ScaleMenu(editor, true)}};
    parts.strip = {Item(Settings::Get().showsPreviewStrip ? "Hide Preview Strip" : "Show Preview Strip", "", {}, !editor->Platforms().empty(), [editor] { TogglePreviewStrip(*editor); })};
    const auto effects = [&](const char* title, RenderMode mode) { return MenuItem{.title = title, .checked = editor->viewer.mode == mode, .action = [editor, mode] { editor->Look([mode](Viewer& viewer) { viewer.mode = mode; }); }}; };
    parts.zoom = {Item("Zoom In", "plus.magnifyingglass"_symbol, KeyboardShortcut{Key::Plus}, editor->viewer.zoom < 8.0, [editor] { editor->ZoomBy(1); }),
                  Item("Zoom Out", "minus.magnifyingglass"_symbol, KeyboardShortcut{Key::Minus}, editor->viewer.zoom > 0.25, [editor] { editor->ZoomBy(-1); }),
                  MenuItem::Separator(),
                  {.title = "Effects", .submenu = {effects("Design Generation 27", RenderMode::Generation27), effects("Design Generation 26", RenderMode::Generation26), effects("Effects Disabled", RenderMode::Disabled)}}};
    const auto pane = [&](const char* title, std::string symbol, Key key, InspectorPane of) {
        MenuItem item = Item(title, std::move(symbol), KeyboardShortcut{key, Command | Option}, true, [editor, of] { editor->pane = of, editor->showsInspector = true, editor->Tell(); });
        item.checked = editor->showsInspector && editor->pane == of;
        return item;
    };
    parts.sidebar = {Item(editor->showsSidebar ? "Hide Sidebar" : "Show Sidebar", "sidebar.left"_symbol, KeyboardShortcut{Key::Digit0}, true, [editor] { editor->showsSidebar = !editor->showsSidebar, editor->Tell(); }),
                     {.title = "Inspectors", .symbol = "sidebar.right"_symbol,
                      .submenu = {pane("Style", "paintbrush"_symbol, Key::Digit1, InspectorPane::Content), pane("Document", "document"_symbol, Key::Digit2, InspectorPane::Document), MenuItem::Separator(),
                                  Item(editor->showsInspector ? "Hide Inspector" : "Show Inspector", "", KeyboardShortcut{Key::Digit0, Command | Option}, true, [editor] { editor->showsInspector = !editor->showsInspector, editor->Tell(); })}}};
    parts.arrange = ArrangeItems(desk);
    parts.quit = {Item("Quit Icon Composer", "", KeyboardShortcut{Key::Q}, program, actions.quit)};
    parts.help = {Item("Icon Composer Help", "questionmark.circle"_symbol, {}, true, [] { Glassier::Components::OpenURLAction{}("https://developer.apple.com/documentation/xcode/creating-your-app-icon-using-icon-composer/"); })};
    return parts;
}

Items Joined(std::vector<Items> groups) {
    Items all;
    for (Items& group : groups) {
        if (!all.empty()) all.push_back(MenuItem::Separator());
        all.insert(all.end(), std::make_move_iterator(group.begin()), std::make_move_iterator(group.end()));
    }
    return all;
}

} // namespace

Glassier::App::Commands CommandsOf(const Desk& desk) {
    Parts parts = PartsOf(desk);
    const auto in = [](CommandPlacement placement, Items items) { return CommandGroup{placement, std::move(items), CommandGroup::Way::Replacing}; };
    return {.menus = {{"Arrange", std::move(parts.arrange)}},
            .groups = {in(CommandPlacement::AppTermination, std::move(parts.quit)), in(CommandPlacement::NewItem, std::move(parts.create)), in(CommandPlacement::SaveItem, std::move(parts.save)),
                       in(CommandPlacement::ImportExport, std::move(parts.exports)), in(CommandPlacement::UndoRedo, std::move(parts.undo)), in(CommandPlacement::Pasteboard, std::move(parts.pasteboard)),
                       in(CommandPlacement::Toolbar, Joined({std::move(parts.sizes), std::move(parts.strip), std::move(parts.zoom)})), in(CommandPlacement::Sidebar, std::move(parts.sidebar)),
                       in(CommandPlacement::Help, std::move(parts.help))}};
}

std::vector<MenuItem> EveryMenu(const Desk& desk) {
    Parts parts = PartsOf(desk);
    return {{.title = "File", .submenu = Joined({std::move(parts.create), std::move(parts.save), std::move(parts.exports)})},
            {.title = "Edit", .submenu = Joined({std::move(parts.undo), std::move(parts.pasteboard)})},
            {.title = "View", .submenu = Joined({std::move(parts.sizes), std::move(parts.strip), std::move(parts.zoom), std::move(parts.sidebar)})},
            {.title = "Arrange", .submenu = std::move(parts.arrange)},
            MenuItem::Separator(),
            std::move(parts.help.front()),
            std::move(parts.quit.front())};
}

std::vector<MenuItem> MemberMenu(const Desk& desk, bool canvas) {
    const Shared editor = desk.editor;
    const bool members = HasMembers(*editor), one = editor->Selected().size() == 1;
    Items items{Item("Cut", "scissors"_symbol, {}, members, [editor] { editor->Cut(); }),
                Item("Copy", "document.on.document"_symbol, {}, members, [editor] { editor->Copy(); editor->Tell(); }),
                Item("Paste", "document.on.clipboard"_symbol, {}, Editor::CanPaste(), [editor] { editor->Paste(); }),
                Item("Duplicate", "plus.square.on.square"_symbol, {}, members, [editor] { editor->DuplicateSelected(); }),
                MenuItem::Separator(),
                Item("Delete", "trash"_symbol, {}, members, [editor] { editor->RemoveSelected(); }),
                MenuItem::Separator(),
                Item("Copy Style", "document.on.document"_symbol, {}, one, [editor] { editor->CopyStyle(); editor->Tell(); }),
                Item("Paste Style", "document.on.clipboard"_symbol, {}, Editor::CanPasteStyle() && editor->Kind() != SelectionKind::None, [editor] { editor->PasteStyle(); })};
    if (canvas) items.push_back(Item("Copy Image", "photo"_symbol, {}, one && editor->Kind() == SelectionKind::Layers && desk.actions, [desk] { CopyLayerImage(desk); }));
    return items;
}

std::vector<MenuItem> SizeMenu(const Shared& editor) {
    const Viewer& viewer = editor->viewer;
    Items items{{.title = "Full size", .checked = viewer.previewSize == 0.0, .action = [editor] { editor->Look([](Viewer& changed) { changed.previewSize = 0.0; }); }}, MenuItem::Separator()};
    for (const double points : EffectiveSizes(viewer.platform, editor->SharedSquares()))
        items.push_back({.title = Number(points) + "pt", .checked = points == viewer.previewSize, .action = [editor, points] { editor->Look([points](Viewer& changed) { changed.previewSize = points; }); }});
    items.push_back(MenuItem::Separator());
    items.push_back({.title = "Customize\u2026", .action = [editor] { editor->asking = Question::Sizes, editor->Tell(); }});
    return items;
}

std::vector<MenuItem> ScaleMenu(const Shared& editor, bool keys) {
    constexpr Key kKeys[] = {Key::Digit1, Key::Digit2, Key::Digit3};
    Items items;
    for (int scale = 1; scale <= 3; ++scale)
        items.push_back({.title = "@" + std::to_string(scale) + "x", .checked = scale == editor->viewer.previewScale, .shortcut = keys ? std::optional(KeyboardShortcut{kKeys[scale - 1]}) : std::nullopt,
                         .action = [editor, scale] { editor->Look([scale](Viewer& changed) { changed.previewScale = scale; }); }});
    return items;
}

void TogglePreviewStrip(Editor& editor) {
    Settings::Get().showsPreviewStrip = !Settings::Get().showsPreviewStrip;
    Settings::Get().Keep(), editor.Tell();
}

bool TakeKey(const Desk& desk, Key key, Glassier::Runtime::KeyPhase phase, KeyModifiers held) {
    Editor& editor = *desk.editor;
    const bool arrow = key == Key::Left || key == Key::Right || key == Key::Up || key == Key::Down;
    if (phase == Glassier::Runtime::KeyPhase::Up) {
        // The guides stay as long as another press of the key may take, at the system's usual pace of 0.25 and 0.03 of a second.
        constexpr std::chrono::milliseconds kStay{375};
        if (arrow && !editor.guides.empty()) editor.ShowGuides(editor.guides, kStay);
        return false;
    }
    if (held.control || held.option || held.system) return false;
    if (key == Key::Escape && editor.outlined) return editor.outlined = false, editor.Tell(), true;
    if (!HasMembers(editor)) return false;
    const double step = held.shift ? 10.0 : 1.0;
    const auto move = [&](Glassier::Point by) {
        editor.MoveBy(by);
        const std::optional<Moving> moving = MovingOf(desk);
        editor.ShowGuides(moving ? GuidesOf(moving->frame, moving->targets) : std::vector<Guide>(), std::chrono::minutes(1));
        return true;
    };
    switch (key) {
        case Key::Left: return move({-step, 0.0});
        case Key::Right: return move({step, 0.0});
        case Key::Up: return move({0.0, -step});
        case Key::Down: return move({0.0, step});
        case Key::Backspace:
        case Key::Delete: return editor.RemoveSelected(), true;
        default: return false;
    }
}

bool TakeWheel(const Desk& desk, const Glassier::Runtime::ScrollEvent& event) {
    // A notch of a wheel takes the icon 48 points, or an eighth of its size; two fingers as they go.
    constexpr double kNotch = 48.0, kGrown = 0.125, kGrownByPoint = 0.001;
    Editor& editor = *desk.editor;
    if (!editor.pointer) return false;
    const bool fingers = event.points != 0.0 || event.pointsX != 0.0;
    if (event.modifiers.control) {
        editor.ZoomTo(editor.viewer.zoom * (1.0 + (fingers ? event.points * kGrownByPoint : event.lines * kGrown)), *editor.pointer);
        return true;
    }
    Glassier::Point by = fingers ? Glassier::Point{event.pointsX, event.points} : Glassier::Point{event.linesX * kNotch, event.lines * kNotch};
    if (event.modifiers.shift && by.x == 0.0) std::swap(by.x, by.y);
    editor.ScrollBy(by);
    return true;
}

} // namespace IconComposer
