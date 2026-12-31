#include "Editor/Views.h"

#include <utility>

namespace IconComposer {

using namespace Glassier::UI;

Element EditorWindow::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    editor->changed = [revision = revision] { revision += 1; };
    desk.pictures->WhenReady([revision = revision] { revision += 1; });
    desk.backgrounds->WhenReady([revision = revision] { revision += 1; });
    const auto shown = [editor](bool Editor::* what) {
        return Binding<bool>([now = (*editor).*what] { return now; }, [editor, what](bool next) {
            (*editor).*what = next;
            editor->Look([](Viewer&) {});
        });
    };
    return NavigationSplitView{.sidebar = LayerSidebar{desk}, .detail = Element(IconCanvas{desk}).WindowToolbar(CanvasToolbar(desk)), .inspector = Element(Inspector{desk}).WindowToolbar({InspectorToolbar(desk)}),
                               .title = (editor->file.empty() ? editor->Name() : editor->Name() + ".icon") + (editor->history.Edited() ? " \u2014 Edited" : ""),
                               .sidebarWidth = {.minimum = 250.0, .ideal = 330.0, .maximum = 480.0}, .inspectorWidth = {.minimum = 330.0, .ideal = 330.0, .maximum = 500.0},
                               .sidebarShown = shown(&Editor::showsSidebar), .inspectorShown = shown(&Editor::showsInspector)};
}

} // namespace IconComposer
