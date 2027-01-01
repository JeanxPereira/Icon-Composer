#pragma once

// The picture of an icon as the system draws it.

#include "Document/IconDocument.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace IconComposer {

enum class Rendition { LightColor, DarkColor, LightTint, DarkTint, LightClear, DarkClear };
enum class RenderMode { Disabled, Generation26, Generation27 };   // without the glass, or the glass of a year

// The appearance of the document a rendition reads.
Appearance AppearanceOf(Rendition rendition);

struct Asked {
    Idiom platform = Idiom::IOS;
    Rendition rendition = Rendition::LightColor;
    RenderMode mode = RenderMode::Generation27;
    int side = 512;                                       // pixels
    std::array<float, 3> behind{0.12f, 0.12f, 0.12f};     // encoded sRGB, what a clear or tinted icon lets through
    double tintPosition = 0.75, tintAlpha = 0.625;
    bool whole{};                                         // what lies outside the icon's own shape too
    bool operator==(const Asked&) const = default;
};

struct IconPicture {
    int side{};
    std::vector<std::uint8_t> rgba;       // straight alpha, encoded sRGB
    std::vector<std::string> notes;       // what could not be drawn
    std::string error;                    // empty when it was
};

// Draws on a device of its own. One thread at a time.
class IconDrawer {
public:
    IconDrawer();
    ~IconDrawer();
    IconDrawer(const IconDrawer&) = delete;
    IconDrawer& operator=(const IconDrawer&) = delete;

    IconPicture Draw(const IconDocument& document, const Asked& asked);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace IconComposer
