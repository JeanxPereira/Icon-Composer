#include "Drawing/Outline.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace IconComposer {

namespace {

constexpr int kCells = 640;             // the canvas and a margin around it for the lines
constexpr double kUnits = 2.0;          // of the canvas to a cell, where the picture is read at its own size
constexpr double kMargin = 60.0;        // cells, left around a shape as large as the canvas
constexpr float kFar = 1e10f;

// Where the cells begin: the middle of the canvas is theirs.
double Start(double cell) { return 512.0 - kCells * cell / 2.0; }

// The squared distances along one row or column (Felzenszwalb and Huttenlocher's transform).
void Transform(std::span<float> values, int stride, int count) {
    std::vector<float> from(static_cast<std::size_t>(count)), bounds(static_cast<std::size_t>(count) + 1);
    std::vector<int> places(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) from[i] = values[static_cast<std::size_t>(i) * stride];
    int last = 0;
    places[0] = 0, bounds[0] = -std::numeric_limits<float>::infinity(), bounds[1] = std::numeric_limits<float>::infinity();
    for (int q = 1; q < count; ++q) {
        float cross = 0.0f;
        while (true) {
            const int r = places[last];
            cross = ((from[q] + static_cast<float>(q * q)) - (from[r] + static_cast<float>(r * r))) / static_cast<float>(2 * (q - r));
            if (cross > bounds[last] || last == 0) break;
            --last;
        }
        if (cross > bounds[last]) ++last;
        places[last] = q, bounds[last] = cross, bounds[last + 1] = std::numeric_limits<float>::infinity();
        if (last == 0) bounds[0] = -std::numeric_limits<float>::infinity();
    }
    for (int q = 0, k = 0; q < count; ++q) {
        while (bounds[k + 1] < static_cast<float>(q)) ++k;
        const float away = static_cast<float>(q - places[k]);
        values[static_cast<std::size_t>(q) * stride] = away * away + from[places[k]];
    }
}

double Off(Outline::Point p, Outline::Point a, Outline::Point b) {
    const double x = b.x - a.x, y = b.y - a.y, length = std::hypot(x, y);
    return length < 1e-9 ? std::hypot(p.x - a.x, p.y - a.y) : std::fabs(x * (p.y - a.y) - y * (p.x - a.x)) / length;
}

// The points of a line that are needed to stay within `most` of it (Douglas and Peucker).
std::vector<Outline::Point> Simplified(const std::vector<Outline::Point>& line, double most) {
    std::vector<bool> kept(line.size(), false);
    kept.front() = kept.back() = true;
    // A closed line has two ends at one place: it is cut in half first.
    std::vector<std::pair<std::size_t, std::size_t>> parts{{0, line.size() / 2}, {line.size() / 2, line.size() - 1}};
    kept[line.size() / 2] = true;
    while (!parts.empty()) {
        const auto [from, to] = parts.back();
        parts.pop_back();
        double farthest = most;
        std::size_t at = 0;
        for (std::size_t i = from + 1; i < to; ++i)
            if (const double off = Off(line[i], line[from], line[to]); off > farthest) farthest = off, at = i;
        if (at == 0) continue;
        kept[at] = true;
        parts.emplace_back(from, at);
        parts.emplace_back(at, to);
    }
    std::vector<Outline::Point> made;
    for (std::size_t i = 0; i < line.size(); ++i)
        if (kept[i]) made.push_back(line[i]);
    return made;
}

} // namespace

IconDocument AssetAlone(const std::string& name, const Picture& bytes, double scale) {
    IconDocument alone = IconDocument::New();
    // No fill at all is the system's white.
    alone.icon.properties.Set("fill", Written(Fill{.kind = FillKind::Solid, .colors = {IconColor{}}, .orientation = {}}));
    Member group = alone.NewMember(), layer = alone.NewMember();
    layer.properties.Set("image-name", Written(alone.AddPicture(name, bytes)));
    if (scale != 1.0) layer.properties.Set("position", Written(Position{.scale = scale}));
    group.children.push_back(std::move(layer));
    alone.icon.children.push_back(std::move(group));
    return alone;
}

Outline OutlineOf(const IconPicture& picture, double scale) {
    Outline made;
    made.cell = kUnits / scale;
    if (picture.side < kCells) return made;
    // Half a unit of the canvas is a pixel of the picture: the cells are its pixels, those of its middle.
    const int first = (picture.side - kCells) / 2;
    const auto alphaAt = [&](int x, int y) { return picture.rgba[(static_cast<std::size_t>(y + first) * picture.side + static_cast<std::size_t>(x + first)) * 4 + 3]; };
    int most = 0;
    for (int y = 0; y < kCells; ++y)
        for (int x = 0; x < kCells; ++x) most = std::max<int>(most, alphaAt(x, y));
    if (most < 8) return made;
    made.distance.resize(static_cast<std::size_t>(kCells) * kCells);
    std::vector<float> columns(kCells), rows(kCells);
    for (int y = 0; y < kCells; ++y) {
        for (int x = 0; x < kCells; ++x) {
            const float covered = static_cast<float>(alphaAt(x, y)) / static_cast<float>(most), out = std::max(0.0f, 0.5f - covered);
            made.distance[static_cast<std::size_t>(y) * kCells + x] = covered <= 0.02f ? kFar : out * out;
            columns[x] = std::max(columns[x], covered), rows[y] = std::max(rows[y], covered);
        }
    }
    for (int x = 0; x < kCells; ++x) Transform(std::span(made.distance).subspan(x), kCells, kCells);
    for (int y = 0; y < kCells; ++y) Transform(std::span(made.distance).subspan(static_cast<std::size_t>(y) * kCells), 1, kCells);
    for (float& each : made.distance) each = std::sqrt(each) * static_cast<float>(made.cell);

    // The first cell and the last that show, each as far as it is covered.
    const auto ends = [](const std::vector<float>& covered) {
        const auto shows = [](float each) { return each > 0.02f; };
        const auto from = std::ranges::find_if(covered, shows), to = std::find_if(covered.rbegin(), covered.rend(), shows).base();
        return std::pair{static_cast<double>(from - covered.begin()) + 1.0 - *from, static_cast<double>(to - covered.begin()) - 1.0 + *(to - 1)};
    };
    const auto [left, right] = ends(columns);
    const auto [top, bottom] = ends(rows);
    const double start = Start(made.cell);
    made.frame = {start + left * made.cell, start + top * made.cell, (right - left) * made.cell, (bottom - top) * made.cell};
    return made;
}

bool Outline::Contains(Point at) const {
    const int x = static_cast<int>(std::floor((at.x - Start(cell)) / cell)), y = static_cast<int>(std::floor((at.y - Start(cell)) / cell));
    return !distance.empty() && x >= 0 && y >= 0 && x < kCells && y < kCells && distance[static_cast<std::size_t>(y) * kCells + x] < 0.5f * static_cast<float>(cell);
}

std::vector<std::vector<Outline::Point>> Outline::Around(double away) const {
    std::vector<std::vector<Point>> lines;
    if (distance.empty()) return lines;
    const float level = static_cast<float>(std::clamp(away, 0.25 * cell, kMargin * cell));
    const auto at = [&](int x, int y) { return distance[static_cast<std::size_t>(y) * kCells + x]; };
    // Marching squares: an edge of a square is known by the cell it begins at and its way, and each has the one the line goes on to.
    enum Side { Top, Right, Bottom, Left };
    const auto edge = [](int x, int y, Side side) {
        switch (side) {
            case Top: return 2 * (y * kCells + x);
            case Bottom: return 2 * ((y + 1) * kCells + x);
            case Left: return 2 * (y * kCells + x) + 1;
            case Right: return 2 * (y * kCells + x + 1) + 1;
        }
        return 0;
    };
    std::vector<int> next(static_cast<std::size_t>(2 * kCells * kCells), -1);
    std::vector<int> begun;
    const auto join = [&](int x, int y, Side from, Side to) {
        const int start = edge(x, y, from);
        next[start] = edge(x, y, to);
        begun.push_back(start);
    };
    for (int y = 0; y + 1 < kCells; ++y) {
        for (int x = 0; x + 1 < kCells; ++x) {
            const int inside = (at(x, y) < level ? 1 : 0) | (at(x + 1, y) < level ? 2 : 0) | (at(x + 1, y + 1) < level ? 4 : 0) | (at(x, y + 1) < level ? 8 : 0);
            switch (inside) {
                case 1: join(x, y, Left, Top); break;
                case 2: join(x, y, Top, Right); break;
                case 3: join(x, y, Left, Right); break;
                case 4: join(x, y, Right, Bottom); break;
                case 5: join(x, y, Left, Top), join(x, y, Right, Bottom); break;
                case 6: join(x, y, Top, Bottom); break;
                case 7: join(x, y, Left, Bottom); break;
                case 8: join(x, y, Bottom, Left); break;
                case 9: join(x, y, Bottom, Top); break;
                case 10: join(x, y, Top, Right), join(x, y, Bottom, Left); break;
                case 11: join(x, y, Bottom, Right); break;
                case 12: join(x, y, Right, Left); break;
                case 13: join(x, y, Right, Top); break;
                case 14: join(x, y, Top, Left); break;
                default: break;
            }
        }
    }
    const double start = Start(cell);
    const auto place = [&](int id) {
        const int from = id / 2, x = from % kCells, y = from / kCells;
        const bool down = id % 2 == 1;
        const float a = at(x, y), b = down ? at(x, y + 1) : at(x + 1, y);
        const double part = a == b ? 0.5 : static_cast<double>((level - a) / (b - a));
        return Point{start + (x + 0.5 + (down ? 0.0 : part)) * cell, start + (y + 0.5 + (down ? part : 0.0)) * cell};
    };
    for (const int first : begun) {
        std::vector<Point> line;
        int id = first;
        while (id >= 0 && next[id] >= 0) {
            line.push_back(place(id));
            id = std::exchange(next[id], -1);
        }
        if (line.size() < 8) continue;
        line.push_back(line.front());
        lines.push_back(Simplified(line, 0.1 * cell));
    }
    return lines;
}

double OutlineScale(const Picture& bytes, double shown) {
    std::optional<ArtSize> size = SvgSizeOf(bytes);
    // A PNG's header begins with its width and height.
    if (!size && bytes && bytes->size() >= 24 && std::string_view(reinterpret_cast<const char*>(bytes->data()) + 12, 4) == "IHDR") {
        const auto number = [&](std::size_t at) {
            double read = 0.0;
            for (std::size_t i = at; i < at + 4; ++i) read = read * 256.0 + static_cast<double>(std::to_integer<unsigned>(static_cast<std::byte>((*bytes)[i])));
            return read;
        };
        size = ArtSize{number(16), number(20)};
    }
    const double side = size ? std::max(size->width, size->height) : 0.0;
    if (side <= 0.0) return 1.0;
    return std::exp2(std::min(std::floor(std::log2(1024.0 / side)), std::max(0.0, std::ceil(std::log2(std::max(shown, 1.0))))));
}

std::optional<ArtSize> SvgSizeOf(const Picture& bytes) {
    if (!bytes) return std::nullopt;
    std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    const std::size_t root = text.find("<svg");
    if (root == std::string_view::npos) return std::nullopt;
    text = text.substr(root, text.find('>', root) - root);
    // The numbers of an attribute of the root.
    const auto numbers = [&](std::string_view name) {
        std::vector<double> read;
        for (std::size_t at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1)) {
            const std::size_t open = text.find_first_not_of(" \t\r\n", at + name.size());
            if (!std::isspace(static_cast<unsigned char>(text[at - 1])) || open == std::string_view::npos || text[open] != '=') continue;
            const std::size_t quote = text.find_first_of("\"'", open);
            if (quote == std::string_view::npos) break;
            const std::string held(text.substr(quote + 1, text.find(text[quote], quote + 1) - quote - 1));
            for (const char* next = held.c_str(); *next != 0;) {
                char* end = nullptr;
                const double value = std::strtod(next, &end);
                if (end == next) ++next;
                else read.push_back(value), next = end;
            }
            break;
        }
        return read;
    };
    if (const std::vector<double> box = numbers("viewBox"); box.size() == 4 && box[2] > 0.0 && box[3] > 0.0) return ArtSize{box[2], box[3]};
    const std::vector<double> width = numbers("width"), height = numbers("height");
    return !width.empty() && !height.empty() && width.front() > 0.0 && height.front() > 0.0 ? std::optional(ArtSize{width.front(), height.front()}) : std::nullopt;
}

} // namespace IconComposer
