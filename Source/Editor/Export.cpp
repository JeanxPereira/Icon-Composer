#include "Editor/Export.h"

#include "Editor/Program.h"
#include "Editor/Settings.h"
#include "Editor/Views.h"

#include <Glassier/Components/GroupedForm.h>
#include <Glassier/Components/PopUpButton.h>
#include <Glassier/Components/ProgressIndicator.h>
#include <Glassier/Components/SheetToolbar.h>
#include <Glassier/Platform/ImageIo.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iterator>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;

namespace {

constexpr std::array kRenditions{Rendition::LightColor, Rendition::DarkColor, Rendition::LightClear, Rendition::DarkClear, Rendition::LightTint, Rendition::DarkTint};

std::string FileNameOf(Rendition rendition) {
    switch (rendition) {
        case Rendition::LightColor: return "Default";
        case Rendition::DarkColor: return "Dark";
        case Rendition::LightTint: return "TintedLight";
        case Rendition::DarkTint: return "TintedDark";
        case Rendition::LightClear: return "ClearLight";
        case Rendition::DarkClear: return "ClearDark";
    }
    return {};
}

} // namespace

std::string Number(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%g", value);
    return text;
}

std::string NameOf(Rendition rendition) {
    switch (rendition) {
        case Rendition::LightColor: return "Default";
        case Rendition::DarkColor: return "Dark";
        case Rendition::LightTint: return "Tinted Light";
        case Rendition::DarkTint: return "Tinted Dark";
        case Rendition::LightClear: return "Clear Light";
        case Rendition::DarkClear: return "Clear Dark";
    }
    return {};
}

std::vector<PointSize> SizesOf(Idiom platform, bool shared) {
    static constexpr PointSize kIOS[] = {{83.5, 2, 2}, {76, 2, 2}, {68, 2, 2}, {64, 2, 3}, {60, 2, 3}, {40, 2, 3}, {38, 2, 3}, {29, 2, 3}, {20, 2, 3}};
    static constexpr PointSize kMac[] = {{512, 1, 1}, {256, 1, 2}, {128, 1, 2}, {32, 1, 2}, {16, 1, 2}};
    static constexpr double kWatch[] = {129, 117, 108, 98, 86, 54, 51, 50, 46, 44, 43.5, 40, 33, 32, 30, 29, 27.5, 24, 22};
    std::vector<PointSize> sizes;
    if (platform == Idiom::WatchOS)
        for (const double points : kWatch) sizes.push_back({points, 2, 2});
    if (platform == Idiom::IOS || (shared && platform == Idiom::MacOS)) sizes.insert(sizes.end(), std::begin(kIOS), std::end(kIOS));
    if (platform == Idiom::MacOS || (shared && platform == Idiom::IOS)) sizes.insert(sizes.end(), std::begin(kMac), std::end(kMac));
    std::ranges::sort(sizes, std::greater(), &PointSize::points);
    return sizes;
}

std::string KeyOf(Idiom platform, bool shared) { return shared && platform != Idiom::WatchOS ? "square" : NameOf(platform); }

std::vector<double> EffectiveSizes(Idiom platform, bool shared) {
    std::vector<double> sizes;
    for (const PointSize& size : SizesOf(platform, shared)) sizes.push_back(size.points);
    const auto& choices = Settings::Get().sizes;
    if (const auto choice = choices.find(KeyOf(platform, shared)); choice != choices.end()) {
        std::erase_if(sizes, [&](double size) { return std::ranges::contains(choice->second.deleted, size); });
        for (const double size : choice->second.custom)
            if (!std::ranges::contains(sizes, size)) sizes.push_back(size);
        std::ranges::sort(sizes, std::greater());
    }
    return sizes;
}

// The person's own sizes among them, at the scales the platform has.
static std::vector<PointSize> ExportedSizes(const Editor& editor, Idiom platform) {
    std::vector<PointSize> sizes;
    const std::vector<PointSize> own = SizesOf(platform, false), others = SizesOf(platform, editor.SharedSquares());
    for (const double points : EffectiveSizes(platform, editor.SharedSquares())) {
        if (const auto known = std::ranges::find(own, points, &PointSize::points); known != own.end()) sizes.push_back(*known);
        else if (!std::ranges::contains(others, points, &PointSize::points)) sizes.push_back(platform == Idiom::IOS ? PointSize{points, 2, 3} : platform == Idiom::MacOS ? PointSize{points, 1, 2} : PointSize{points, 2, 2});
    }
    return sizes;
}

std::vector<ExportPicture> PicturesOf(const Editor& editor, const ExportChoice& choice) {
    std::vector<ExportPicture> pictures;
    for (const Idiom platform : choice.platform ? std::vector{*choice.platform} : editor.Platforms()) {
        const PointSize hero{HeroPoints(platform), 1, 1};
        std::vector<PointSize> sizes{choice.points > 0.0 ? PointSize{choice.points, choice.scale, choice.scale} : hero};
        if (choice.everySize) {
            sizes = ExportedSizes(editor, platform);
            sizes.insert(sizes.begin(), hero);
        }
        for (const Rendition rendition : kRenditions) {
            if (choice.rendition && rendition != *choice.rendition) continue;
            for (const PointSize& size : sizes)
                for (int scale = size.least; scale <= size.most; ++scale)
                    pictures.push_back({editor.Name() + "-" + NameOf(platform) + "-" + FileNameOf(rendition) + "-" + Number(size.points) + "@" + std::to_string(scale) + "x.png", AskFor(editor, platform, rendition, size.points, scale)});
        }
    }
    return pictures;
}

bool WritePicture(IconDrawer& drawer, const IconDocument& document, const ExportPicture& picture, const std::filesystem::path& file, std::string* error) {
    const IconPicture drawn = drawer.Draw(document, picture.asked);
    if (!drawn.error.empty()) return *error = drawn.error, false;
    if (Glassier::SavePng(*ToImage(drawn), file.wstring())) return true;
    *error = "Could not write " + picture.file;
    return false;
}

Element ExportSheet::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const std::vector<Idiom> platforms = editor->Platforms();
    std::vector<std::string> names, looks, sizes{"Full size"};
    for (const Idiom platform : platforms) names.push_back(NameOf(platform));
    if (platforms.size() > 1) names.insert(names.end(), {"", "All"});
    for (const Rendition rendition : kRenditions) looks.push_back(NameOf(rendition));
    looks.insert(looks.end(), {"", "All"});

    const int chosen = std::clamp(*platform, 0, static_cast<int>(names.size()) - 1);
    ExportChoice choice;
    if (chosen < std::ssize(platforms)) choice.platform = platforms[static_cast<std::size_t>(chosen)];
    if (*rendition < std::ssize(kRenditions)) choice.rendition = kRenditions[static_cast<std::size_t>(*rendition)];
    // A size is of one platform: of all of them there are the full one and every one.
    std::vector<std::pair<double, int>> scaled{{0.0, 1}};
    if (choice.platform)
        for (const PointSize& each : ExportedSizes(*editor, *choice.platform))
            for (int scale = each.least; scale <= each.most; ++scale) scaled.emplace_back(each.points, scale), sizes.push_back(Number(each.points) + " pt @" + std::to_string(scale) + "x");
    sizes.insert(sizes.end(), {"", "All"});
    const int place = std::min(*size, static_cast<int>(sizes.size()) - 1);
    if (place < std::ssize(scaled)) choice.points = scaled[static_cast<std::size_t>(place)].first, choice.scale = scaled[static_cast<std::size_t>(place)].second;
    else choice.everySize = true;

    const std::vector<ExportPicture> pictures = PicturesOf(*editor, choice);
    const bool writing = editor->exporting > 0;
    Element form = GroupedFormView({FormSection(std::nullopt, {FormRow("Platform", PopUpButton(names, chosen, [platform = platform, size = size](int now) { platform = now, size = 0; })),
                                                               FormRow("Appearance", PopUpButton(looks, *rendition, [rendition = rendition](int now) { rendition = now; })),
                                                               FormRow("Size", PopUpButton(sizes, place, [size = size](int now) { size = now; }))})});
    Element foot = writing ? Element(Glassier::Components::ProgressBar(static_cast<double>(editor->exported) / editor->exporting)) : Text(pictures.size() == 1 ? pictures.front().file : std::to_string(pictures.size()) + " images", 11.0, Glassier::Components::HierarchicalLevel::Secondary);
    return VStack(Leading, 0.0, std::move(form), std::move(foot).Padding(Glassier::Runtime::EdgeInsets{0.0, 28.0, 16.0, 28.0}))
        .Frame({.width = 420.0})
        .Disabled(writing)
        .SheetToolbar({.confirmation = PushButton("Export\u2026", [desk = desk, pictures] { ExportPictures(desk, pictures); }).Disabled(writing || pictures.empty()),
                       .cancellation = PushButton("Cancel", [editor] { editor->asking = Question::None, editor->Tell(); }).Disabled(writing)});
}

} // namespace IconComposer
