// IconComposerCheck --icon <document.icon> <png> [--platform iOS|macOS|watchOS] [--rendition default|dark|tinted-light|tinted-dark|clear-light|clear-dark]
//   [--side pixels] [--mode off|26|27]: an icon drawn with no window.
// IconComposerCheck --times <document.icon> <n> [as --icon]: how long each of n drawings takes as the first layer moves.
// IconComposerCheck --dump <png> [--open <document.icon>] [--select icon|group|layer] [--pane document] [--background <n>] [--zoom 2] [--unsaved] [--size 1620x960]: the window drawn with no window
//   (GlassierApp/Dump.h: --do, --settle, --scale, --framed), and [--save <document.icon>] what the script made of the document.
// IconComposerCheck --export <document.icon> <folder> [--every-look] [--every-size]: its pictures as Export writes them.
#include "Drawing/IconPicture.h"
#include "Editor/Export.h"
#include "Editor/Open.h"

#include <Glassier/Platform/ImageIo.h>
#include <GlassierApp/App.h>
#include <GlassierApp/Dump.h>
#include <GlassierApp/ViewWindow.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace IconComposer;

template <class T, std::size_t N> bool Choose(const std::optional<std::string>& word, const std::pair<std::string_view, T> (&names)[N], T* value) {
    if (!word) return true;
    for (const auto& [name, named] : names)
        if (name == *word) return *value = named, true;
    std::fprintf(stderr, "IconComposerCheck: %s is not one of its values\n", word->c_str());
    return false;
}

bool ReadAsked(const Glassier::App::Arguments& arguments, Asked* asked) {
    static constexpr std::pair<std::string_view, Idiom> kPlatforms[] = {{"iOS", Idiom::IOS}, {"macOS", Idiom::MacOS}, {"watchOS", Idiom::WatchOS}};
    static constexpr std::pair<std::string_view, Rendition> kRenditions[] = {{"default", Rendition::LightColor}, {"dark", Rendition::DarkColor},
                                               {"tinted-light", Rendition::LightTint}, {"tinted-dark", Rendition::DarkTint},
                                               {"clear-light", Rendition::LightClear}, {"clear-dark", Rendition::DarkClear}};
    static constexpr std::pair<std::string_view, RenderMode> kModes[] = {{"off", RenderMode::Disabled}, {"26", RenderMode::Generation26}, {"27", RenderMode::Generation27}};
    if (const std::optional<std::string> side = arguments.Value("--side")) asked->side = std::atoi(side->c_str());
    return asked->side > 0 && Choose(arguments.Value("--platform"), kPlatforms, &asked->platform) && Choose(arguments.Value("--rendition"), kRenditions, &asked->rendition) &&
           Choose(arguments.Value("--mode"), kModes, &asked->mode);
}

int DrawIcon(const Glassier::App::Arguments& arguments, const std::filesystem::path& file, const std::filesystem::path& png) {
    Asked asked;
    if (!ReadAsked(arguments, &asked)) return 1;
    std::string error;
    const std::optional<IconDocument> document = IconDocument::Open(file, &error);
    if (!document) return std::fprintf(stderr, "IconComposerCheck: %s\n", error.c_str()), 1;
    const IconPicture picture = IconDrawer().Draw(*document, asked);
    for (const std::string& note : picture.notes) std::fprintf(stderr, "%s\n", note.c_str());
    if (!picture.error.empty()) return std::fprintf(stderr, "IconComposerCheck: %s\n", picture.error.c_str()), 1;
    return Glassier::SavePng(*ToImage(picture), png.wstring()) ? 0 : 1;
}

// As in a drag: the first layer a unit farther each time.
int TimeIcon(const Glassier::App::Arguments& arguments, const std::filesystem::path& file, int count) {
    Asked asked;
    if (!ReadAsked(arguments, &asked)) return 1;
    std::string error;
    std::optional<IconDocument> document = IconDocument::Open(file, &error);
    if (!document || document->icon.children.empty() || document->icon.children.front().children.empty()) return std::fprintf(stderr, "IconComposerCheck: nothing to move. %s\n", error.c_str()), 1;
    Member& layer = document->icon.children.front().children.front();
    Position position = Resolve<Position>(layer, "position", {}).value_or(Position{});
    IconDrawer drawer;
    std::vector<double> drawn, made;
    for (int i = 0; i <= count; ++i) {
        position.x += 1.0;
        layer.properties.Set("position", Written(position));
        const auto from = std::chrono::steady_clock::now();
        const IconPicture picture = drawer.Draw(*document, asked);
        const auto to = std::chrono::steady_clock::now();
        if (!picture.error.empty()) return std::fprintf(stderr, "IconComposerCheck: %s\n", picture.error.c_str()), 1;
        const auto image = ToImage(picture);
        const auto end = std::chrono::steady_clock::now();
        const auto ms = [](auto time) { return std::chrono::duration<double, std::milli>(time).count(); };
        if (i == 0) std::printf("first %.1f ms\n", ms(to - from));
        else drawn.push_back(ms(to - from)), made.push_back(ms(end - to));
    }
    std::ranges::sort(drawn), std::ranges::sort(made);
    std::printf("%d pixels: %.2f ms a drawing (%.2f to %.2f), %.2f ms as an image\n", asked.side, drawn[drawn.size() / 2], drawn.front(), drawn.back(), made[made.size() / 2]);
    return 0;
}

int DumpWindow(const Glassier::App::Arguments& arguments) {
    std::string error;
    const std::filesystem::path assets = Glassier::App::FindAssets();
    const auto fail = [&] { return std::fprintf(stderr, "IconComposerCheck: %s\n", error.c_str()), 1; };
    std::optional<IconDocument> document;
    const std::filesystem::path file = arguments.Value("--open").value_or(std::string());
    if (!file.empty() && !(document = IconDocument::Open(file, &error))) return fail();
    const Desk desk = MakeDesk(document ? std::move(*document) : IconDocument::New(), file, assets);
    const std::string select = arguments.Value("--select").value_or("");
    const Member& icon = desk.editor->Document().icon;
    if (select == "icon") desk.editor->Select({icon.id});
    if (select == "group" && !icon.children.empty()) desk.editor->Select({icon.children.front().id});
    if (arguments.Value("--pane") == "document") desk.editor->pane = InspectorPane::Document;
    if (const std::optional<std::string> number = arguments.Value("--background")) {
        const std::vector<Backgrounds::Entry> all = desk.backgrounds->All();
        if (const std::size_t at = static_cast<std::size_t>(std::atoi(number->c_str())); at >= 1 && at <= all.size()) ShowBackground(*desk.editor, *desk.backgrounds, all[at - 1].file);
    }
    if (const std::optional<std::string> zoom = arguments.Value("--zoom")) desk.editor->viewer.zoom = std::atof(zoom->c_str());
    if (arguments.Has("--unsaved")) desk.editor->asking = Question::Unsaved;
    Glassier::App::WindowOptions window = EditorWindowOptions();
    if (const std::optional<std::string> size = arguments.Value("--size")) window.body = {std::atof(size->c_str()), std::atof(size->c_str() + size->find('x') + 1)};
    std::optional<Glassier::App::WindowContent> content = PrepareEditor(desk, assets, window, &error);
    if (!content) return fail();
    // The keys of the commands, which the window asks after its views.
    content->key = [key = content->key, commands = window.commands](Glassier::Runtime::Key pressed, Glassier::Runtime::KeyPhase phase, Glassier::Runtime::KeyModifiers held) {
        if (key(pressed, phase, held)) return true;
        if (phase != Glassier::Runtime::KeyPhase::Down) return false;
        const Glassier::App::Commands own = commands();
        const auto done = [&](const std::vector<Glassier::Components::MenuItem>& items) {
            const Glassier::Components::MenuItem* const item = Glassier::Components::ItemWithKeys(items, {pressed, held});
            if (item == nullptr) return false;
            return std::function<void()>(item->action)(), true;
        };
        return std::ranges::any_of(own.groups, done, &Glassier::App::CommandGroup::items) || std::ranges::any_of(own.menus, done, &Glassier::App::CommandMenu::items);
    };
    const int code = [&] { return Glassier::App::DumpContent(arguments, assets, std::move(*content), window.body, window.program, window.toolbar); }();
    // What the script made of the document, for a look at what is saved.
    if (const std::optional<std::string> to = arguments.Value("--save"); to && !desk.editor->SaveAs(*to, &error)) return fail();
    return code;
}

int Export(const Glassier::App::Arguments& arguments, const std::filesystem::path& file, const std::filesystem::path& folder) {
    std::string error;
    std::optional<IconDocument> document = IconDocument::Open(file, &error);
    if (!document) return std::fprintf(stderr, "IconComposerCheck: %s\n", error.c_str()), 1;
    const Editor editor(std::move(*document), file);
    ExportChoice choice;
    choice.everySize = arguments.Has("--every-size");
    if (!arguments.Has("--every-look")) choice.rendition = Rendition::LightColor;
    IconDrawer drawer;
    for (const ExportPicture& picture : PicturesOf(editor, choice))
        if (!WritePicture(drawer, editor.Document(), picture, folder / picture.file, &error)) return std::fprintf(stderr, "IconComposerCheck: %s\n", error.c_str()), 1;
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const Glassier::App::Arguments arguments(argc, argv);
    if (argc > 3 && std::string_view(argv[1]) == "--icon") return DrawIcon(arguments, argv[2], argv[3]);
    if (argc > 3 && std::string_view(argv[1]) == "--export") return Export(arguments, argv[2], argv[3]);
    if (argc > 3 && std::string_view(argv[1]) == "--times") return TimeIcon(arguments, argv[2], std::max(1, std::atoi(argv[3])));
    if (arguments.Has("--dump")) return DumpWindow(arguments);
    std::fprintf(stderr, "IconComposerCheck --icon <document.icon> <png> | --dump <png>\n");
    return 2;
}
