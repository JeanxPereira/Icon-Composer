#pragma once

// The shape of a layer's picture: where it is hit, the frame it is aligned by, and the lines that go around it.

#include "Drawing/IconPicture.h"

#include <array>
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

    bool Empty() const { return frame.width <= 0.0 || frame.height <= 0.0; }
    bool Contains(Point at) const;
    // The closed lines `away` units outside the shape.
    std::vector<std::vector<Point>> Around(double away) const;
};

// The document OutlineOf reads the picture of: the asset alone, at half its size, so that the icon's own corners take nothing of it.
inline constexpr int OutlineSide = 1024;
IconDocument AssetAlone(const std::string& name, const Picture& bytes, double scale = 1.0);
Outline OutlineOf(const IconPicture& picture);

} // namespace IconComposer
