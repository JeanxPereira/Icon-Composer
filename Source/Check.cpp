// IconComposerCheck --icon <document.icon> <png> [--platform iOS|macOS|watchOS] [--rendition default|dark|tinted-light|tinted-dark|clear-light|clear-dark]
//   [--side pixels] [--mode off|26|27]: an icon drawn with no window.
#include "Drawing/IconPicture.h"

#include <Glassier/Platform/ImageIo.h>
#include <GlassierApp/App.h>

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
    Glassier::Image image = Glassier::Image::Make(picture.side, picture.side);
    for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
        const float alpha = static_cast<float>(picture.rgba[i + 3]) / 255.0f;
        for (std::size_t channel = 0; channel < 3; ++channel) image.rgba[i + channel] = static_cast<float>(picture.rgba[i + channel]) / 255.0f * alpha;
        image.rgba[i + 3] = alpha;
    }
    return Glassier::SavePng(image, png.wstring()) ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    const Glassier::App::Arguments arguments(argc, argv);
    if (argc > 3 && std::string_view(argv[1]) == "--icon") return DrawIcon(arguments, argv[2], argv[3]);
    std::fprintf(stderr, "IconComposerCheck --icon <document.icon> <png>\n");
    return 2;
}
