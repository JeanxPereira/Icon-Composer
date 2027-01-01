#pragma once

// The pictures an icon is given out as, and the sizes each platform shows it at.

#include "Editor/Editor.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace IconComposer {

struct PointSize {
    double points;
    int least, most;   // its scales
};
// What a platform draws its icons at, the largest first; with `shared` those of iOS and macOS together.
std::vector<PointSize> SizesOf(Idiom platform, bool shared);
// The name the person's choice of them is kept under, and the sizes with it.
std::string KeyOf(Idiom platform, bool shared);
std::vector<double> EffectiveSizes(Idiom platform, bool shared);
// "83.5", "20".
std::string Number(double value);
std::string NameOf(Rendition rendition);

// One of each, or all where there is none.
struct ExportChoice {
    std::optional<Idiom> platform;
    std::optional<Rendition> rendition;
    double points = 0.0;   // 0 for the hero size
    int scale = 1;
    bool everySize = false;
};
struct ExportPicture {
    std::string file;   // its name
    Asked asked;
};
std::vector<ExportPicture> PicturesOf(const Editor& editor, const ExportChoice& choice);
// Draws one and writes it as a PNG, on the calling thread.
bool WritePicture(IconDrawer& drawer, const IconDocument& document, const ExportPicture& picture, const std::filesystem::path& file, std::string* error);

} // namespace IconComposer
