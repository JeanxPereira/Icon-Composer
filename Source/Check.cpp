// IconComposerCheck --icon <document.icon> <png> [--platform iOS|macOS|watchOS] [--rendition default|dark|tinted-light|tinted-dark|clear-light|clear-dark]
//   [--side pixels] [--mode off|26|27]: an icon drawn with no window.
// IconComposerCheck --dump <png> [--open <document.icon>] [--select icon|group|layer] [--pane document] [--background <n>] [--size 1620x960]: the window drawn with no window
//   (GlassierApp/Dump.h: --do, --settle, --scale, --framed).
#include "Drawing/IconPicture.h"
#include "Editor/Open.h"

#include <Glassier/Platform/ImageIo.h>
#include <GlassierApp/App.h>
#include <GlassierApp/Dump.h>
#include <GlassierApp/ViewWindow.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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
    Glassier::App::WindowOptions window = EditorWindowOptions();
    if (const std::optional<std::string> size = arguments.Value("--size")) window.body = {std::atof(size->c_str()), std::atof(size->c_str() + size->find('x') + 1)};
    std::optional<Glassier::App::WindowContent> content = Glassier::App::PrepareView(assets, EditorWindow{desk}, {}, window, &error);
    if (!content) return fail();
    return Glassier::App::DumpContent(arguments, assets, std::move(*content), window.body, window.program, window.toolbar);
}

} // namespace

int main(int argc, char** argv) {
    const Glassier::App::Arguments arguments(argc, argv);
    if (argc > 3 && std::string_view(argv[1]) == "--icon") return DrawIcon(arguments, argv[2], argv[3]);
    if (arguments.Has("--dump")) return DumpWindow(arguments);
    std::fprintf(stderr, "IconComposerCheck --icon <document.icon> <png> | --dump <png>\n");
    return 2;
}
