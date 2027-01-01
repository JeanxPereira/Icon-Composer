#pragma once

// The shape of a layer's picture: where it is hit, the frame it is aligned by, and the lines that go around it.

#include "Drawing/IconPicture.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace IconComposer {

struct Outline {
    struct Point {
        double x{}, y{};
    };
    struct Frame {
        double x{}, y{}, width{}, height{};
    };

    Frame frame;                    // of what shows, in the units of an icon's canvas of 1024
    std::vector<float> distance;    // from the shape, 0 in it, at the middle of each cell
    double cell = 2.0;              // the side of a cell, in the same units

    bool Empty() const { return frame.width <= 0.0 || frame.height <= 0.0; }
    bool Contains(Point at) const;
    // The closed lines `away` units outside the shape.
    std::vector<std::vector<Point>> Around(double away) const;
};

IconDocument AssetAlone(const std::string& name, const Picture& bytes, double scale = 1.0);

// OutlineOf reads the picture of the asset alone, `scale` times its size and then half of that, so that the icon's own corners take nothing of it.
inline constexpr int OutlineSide = 1024;
Outline OutlineOf(const IconPicture& picture, double scale);
// The scale to read an asset's outline at, a power of two, for one that is drawn `shown` times its size: as large as it shows, within the canvas.
double OutlineScale(const Picture& bytes, double shown);

// The size of an SVG's own canvas in its units: its viewBox's, else its width and height. None for another picture.
struct ArtSize {
    double width{}, height{};
};
std::optional<ArtSize> SvgSizeOf(const Picture& bytes);

} // namespace IconComposer
