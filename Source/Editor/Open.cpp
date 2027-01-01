#include "Editor/Open.h"

#include "Editor/Commands.h"
#include "Editor/Rows.h"

#include <Glassier/Symbol/SymbolCatalog.h>
#include <GlassierApp/ViewWindow.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

namespace IconComposer {

namespace {

constexpr const char* kResources = "Applications/Icon Composer.app/Contents/Frameworks/IconComposerKit.framework/Versions/A/Resources";

// Where the person's own pictures are kept.
std::filesystem::path OwnBackgrounds() {
#ifdef _WIN32
    const char* const home = std::getenv("LOCALAPPDATA");
    return std::filesystem::path(home ? home : ".") / "Icon Composer" / "Backgrounds";
#else
    const char* const home = std::getenv("HOME");
    return std::filesystem::path(home ? home : ".") / ".local/share/icon-composer/backgrounds";
#endif
}

} // namespace

Desk MakeDesk(IconDocument document, std::filesystem::path file, const std::filesystem::path& assets) {
    static const bool symbols = [&] {
        // They are not macOS's: only a computer with Apple's Icon Composer beside the assets has them.
        std::string error;
        const bool added = Glassier::Symbol::AddProgramSymbols(assets / kResources / "Assets.car", &error);
        HasOwnSymbols(added);
        return added;
    }();
    static_cast<void>(symbols);
    return {std::make_shared<Editor>(std::move(document), std::move(file)), std::make_shared<Pictures>(), std::make_shared<Backgrounds>(assets / kResources / "Backgrounds", OwnBackgrounds())};
}

Glassier::App::WindowOptions EditorWindowOptions() {
    Glassier::App::WindowOptions options;
    options.body = {1620.0, 960.0};
    options.program = "Icon Composer";
    options.pictureContent = false;
    return options;
}

std::optional<Glassier::App::WindowContent> PrepareEditor(const Desk& desk, const std::filesystem::path& assets, Glassier::App::WindowOptions& options, std::string* error) {
    Glassier::App::ViewOptions view;
    view.key = [desk](Glassier::Runtime::Key key, Glassier::Runtime::KeyPhase phase, Glassier::Runtime::KeyModifiers held) { return TakeKey(desk, key, phase, held); };
    options.commands = [desk] { return CommandsOf(desk); };
    std::optional<Glassier::App::WindowContent> content = Glassier::App::PrepareView(assets, EditorWindow{desk}, std::move(view), options, error);
    if (content) content->scroll = [desk, scroll = std::move(content->scroll)](const Glassier::Runtime::ScrollEvent& event) {
        if (!TakeWheel(desk, event) && scroll) scroll(event);
    };
    return content;
}

} // namespace IconComposer
