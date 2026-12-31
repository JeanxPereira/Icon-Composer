#include "Editor/Views.h"

#include <Glassier/Components/Button.h>
#include <Glassier/Components/HierarchicalColors.h>
#include <Glassier/Components/ScrollContainer.h>
#include <Glassier/Platform/FileChooser.h>
#include <Glassier/Platform/ImageIo.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;
using Glassier::Runtime::EdgeInsets;

namespace {

// An item of the toolbar that is a view of the program's, `width` wide on a platter of its own.
WindowToolbarItem Item(std::string id, double width, Element content) {
    WindowToolbarItem item{{.kind = Glassier::Window::ToolbarItemSpec::Kind::Icon, .glassBehavior = 1, .iconWidth = width}, std::move(content).Frame({.width = width})};
    return std::move(item).Id(std::move(id));
}

// A line between two parts of an item.
Element Line() { return Shape(ShapeKind::Rectangle, Glassier::Components::HierarchicalColor(HierarchicalLevel::Quaternary, Env<Glassier::Components::AppearanceKey>())).Frame({.width = 1.0, .height = 18.0}); }

Element GenerationPicker(const std::shared_ptr<Editor>& editor) {
    // Each by its symbol.
    const auto mode = [&](RenderMode of, std::string symbol, const char* name) {
        const bool on = editor->viewer.mode == of;
        const Glassier::Appearance appearance = Env<Glassier::Components::AppearanceKey>();
        return PlainButton(SymbolImage(std::move(symbol), 15.0).Frame({.width = 32.0, .height = 28.0}).Background(Shape(ShapeKind::Capsule, on ? Glassier::Components::HierarchicalColor(HierarchicalLevel::Quaternary, appearance) : Glassier::Color{})).ContentShape(),
                           [editor, of] { editor->Look([of](Viewer& changed) { changed.mode = of; }); })
            .AccessibilityLabel(name)
            .AccessibilityValue(on ? "Selected" : "");
    };
    return HStack(Center, 0.0, mode(RenderMode::Disabled, "slash.circle"_symbol, "Liquid Glass Effects Disabled"), Line(), mode(RenderMode::Generation26, "26.circle"_symbol, "Design Generation 26"),
                  mode(RenderMode::Generation27, "27.circle"_symbol, "Design Generation 27"))
        .Padding(4.0)
        .Help("Choose design generation or disable Liquid Glass effects");
}

// Half a pair of samples of what is behind the icon: a colour, or a picture.
Path HalfOf(Glassier::Size size, bool leading) {
    const double round = size.height / 2.0, corner = 4.0, left = leading ? round : corner, right = leading ? corner : round, w = size.width, h = size.height;
    return Path().MoveTo({left, 0.0}).LineTo({w - right, 0.0}).Arc({w - right, right}, right, -90.0, 0.0).LineTo({w, h - right}).Arc({w - right, h - right}, right, 0.0, 90.0).LineTo({left, h})
        .Arc({left, h - left}, left, 90.0, 180.0).LineTo({0.0, left}).Arc({left, left}, left, 180.0, 270.0).Close();
}

} // namespace

void ShowBackground(Editor& editor, const Backgrounds& backgrounds, const std::filesystem::path& file) {
    const std::shared_ptr<const Glassier::Image> image = backgrounds.Read(file);
    if (image) editor.Look([&](Viewer& changed) { changed.picture = image, changed.pictureFile = file, changed.showsPicture = true; });
}

namespace {

struct BackgroundChooser {
    std::shared_ptr<Editor> editor;
    std::shared_ptr<Backgrounds> backgrounds;
    State<bool> colors = false, pictures = false, importing = false;
    Element body() {
        constexpr double kHeight = 22.0, kWidth = 4.0 * kHeight / 3.0;
        const Viewer& viewer = editor->viewer;
        const Glassier::Color accent = Glassier::Components::AccentColor(Env<Glassier::Components::AppearanceKey>());
        const auto half = [&](bool leading, bool selected, Element sample, std::function<void()> action, const char* name) {
            const auto outline = [leading](Glassier::Size size) { return HalfOf(size, leading); };
            return PlainButton(std::move(sample).Frame({.width = kWidth - 5.0, .height = kHeight - 5.0}).ClipShape(outline).Frame({.width = kWidth, .height = kHeight})
                                   .Background(Canvas([outline, selected, accent](GraphicsContext& context, Glassier::Size size) { if (selected) context.Fill(outline(size), accent); }))
                                   .ContentShape(), std::move(action))
                .AccessibilityLabel(name)
                .AccessibilityHint(selected ? "Opens options" : "Selects this option");
        };
        Element colour = half(true, !viewer.showsPicture, Shape(ShapeKind::Rectangle, viewer.background), [editor = editor, colors = colors] {
                             if (editor->viewer.showsPicture) editor->Look([](Viewer& changed) { changed.showsPicture = false; });
                             else colors = true;
                         }, "Solid Color Background").Popover(colors, Colors(), Edge::Bottom);
        Element picture = half(false, viewer.showsPicture, viewer.picture ? UI::Picture(viewer.picture) : SymbolImage("photo"_symbol, 11.0), [editor = editor, pictures = pictures] {
                              if (editor->viewer.picture && !editor->viewer.showsPicture) editor->Look([](Viewer& changed) { changed.showsPicture = true; });
                              else pictures = true;
                          }, "Image Background").Popover(pictures, Images(), Edge::Bottom);
        return HStack(Center, 2.0, std::move(colour), std::move(picture)).Padding(EdgeInsets{0.0, 10.0, 0.0, 10.0}).Frame({.height = 36.0}).Help("Choose background")
            .FileImporter(importing, {"Images", {"png", "jpg", "jpeg", "heic", "heif"}}, [editor = editor, backgrounds = backgrounds](const std::vector<std::filesystem::path>& files) {
                if (files.empty()) return;
                if (const std::filesystem::path kept = backgrounds->Add(files.front()); !kept.empty()) ShowBackground(*editor, *backgrounds, kept);
            });
    }

    // Icon Composer's pictures and the person's, three across.
    Element Images() const {
        constexpr double kThumbnail = 72.0, kCorner = 8.0;
        const Glassier::Appearance appearance = Env<Glassier::Components::AppearanceKey>();
        const Glassier::Color accent = Glassier::Components::AccentColor(appearance), empty = Glassier::Components::SystemFillColor(HierarchicalLevel::Tertiary, appearance);
        std::vector<Element> cells;
        for (const Backgrounds::Entry& entry : backgrounds->All()) {
            const bool chosen = editor->viewer.showsPicture && editor->viewer.pictureFile == entry.file;
            Element sample = entry.thumbnail ? UI::Picture(entry.thumbnail, kCorner) : Shape(ShapeKind::RoundedRectangle, empty, kCorner);
            Element cell = PlainButton(std::move(sample).Frame({.width = kThumbnail, .height = kThumbnail}).ContentShape(), [editor = editor, backgrounds = backgrounds, file = entry.file] { ShowBackground(*editor, *backgrounds, file); })
                               .Background(Canvas([chosen, accent](GraphicsContext& context, Glassier::Size size) {
                                               if (chosen) context.Stroke(Path::RoundedRectangle({1.5, 1.5, size.width - 3.0, size.height - 3.0}, kCorner + 2.5), accent, {.width = 3.0});
                                           }).Padding(-4.0));
            if (entry.own)
                cell = std::move(cell).ContextMenu(std::vector<MenuItem>{{.title = "Delete", .symbol = "trash"_symbol, .action = [editor = editor, backgrounds = backgrounds, file = entry.file] {
                    backgrounds->Remove(file);
                    editor->Look([&](Viewer& changed) { if (changed.pictureFile == file) changed.picture = nullptr, changed.pictureFile.clear(), changed.showsPicture = false; });
                }}});
            cells.push_back(std::move(cell).Id(entry.file.string()));
        }
        const double rows = std::ceil(static_cast<double>(cells.size()) / 3.0);
        return VStack(Center, 0.0,
                      Element(Glassier::Components::ScrollContainer{.options = {}, .content = LazyVGrid({.columns = std::vector<Glassier::Runtime::GridItem>(3, {.kind = Glassier::Runtime::GridItem::Kind::Fixed, .a = kThumbnail, .b = kThumbnail, .spacing = 20.0})}, std::vector<Glassier::Runtime::GridSection>{{.cells = std::move(cells)}})
                                     .Padding(8.0)})
                          .Frame({.width = 3.0 * kThumbnail + 2.0 * 20.0 + 16.0, .height = std::min(285.0, rows * (kThumbnail + 8.0) + 8.0)}),
                      PushButton("Add Background\u2026", [importing = importing] { importing = true; }).Padding(EdgeInsets{10.0, 20.0, 10.0, 20.0}))
            .Padding(EdgeInsets{8.0, 8.0, 0.0, 8.0});
    }

    Element Colors() const {
        // white, then systemRed, Orange, Yellow, Green, Blue and Indigo.
        static constexpr Glassier::Color kColors[] = {{1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.22f, 0.235f, 1.0f}, {1.0f, 0.553f, 0.157f, 1.0f}, {1.0f, 0.8f, 0.0f, 1.0f},
                                                      {0.204f, 0.78f, 0.349f, 1.0f}, {0.0f, 0.533f, 1.0f, 1.0f}, {0.38f, 0.333f, 0.961f, 1.0f}};
        std::vector<Element> wells;
        for (const Glassier::Color& color : kColors)
            wells.push_back(PlainButton(Shape(ShapeKind::Circle, color).Frame({.width = 22.0, .height = 22.0}).ContentShape(), [editor = editor, color] { editor->Look([&](Viewer& changed) { changed.background = color; }); }));
        wells.push_back(ColorPicker(Binding<Glassier::Color>([color = editor->viewer.background] { return color; }, [editor = editor](Glassier::Color color) { editor->Look([&](Viewer& changed) { changed.background = color; }); }), {.opacity = false}));
        return HStack(Glassier::Runtime::HStackOptions{Center, 8.0}, std::move(wells)).Padding(12.0);
    }
};

struct GridItem {
    std::shared_ptr<Editor> editor;
    State<bool> open = false;
    Element body() {
        const bool on = editor->viewer.grid;
        const Glassier::Color accent = Glassier::Components::AccentColor(Env<Glassier::Components::AppearanceKey>());
        const auto style = [editor = editor](bool dark) { return [editor, dark] { editor->Look([dark](Viewer& changed) { changed.darkGrid = dark; }); }; };
        const std::vector<MenuItem> styles{{.title = "Light", .checked = !editor->viewer.darkGrid, .action = style(false)}, {.title = "Dark", .checked = editor->viewer.darkGrid, .action = style(true)}};
        Element symbol = on ? SymbolImage("icon.grid", 15.0, Glassier::Color{1.0f, 1.0f, 1.0f, 1.0f}) : SymbolImage("icon.grid", 15.0);
        return HStack(Center, 0.0, PlainButton(std::move(symbol).Frame({.width = 28.0, .height = 28.0}).Background(Shape(ShapeKind::Circle, on ? accent : Glassier::Color{})).ContentShape(),
                                               [editor = editor] { editor->Look([](Viewer& changed) { changed.grid = !changed.grid; }); })
                                       .AccessibilityLabel("Toggle Grid").AccessibilityValue(on ? "Grid visible" : "Grid hidden"), Line(),
                      SymbolImage("chevron.down"_symbol, 9.0, HierarchicalLevel::Secondary).Frame({.width = 23.0, .height = 28.0}).ContentShape()
                          .Overlay(Glassier::Components::MenuArea([styles] { return styles; }, open)).AccessibilityLabel("Grid Style"))
            .Padding(4.0)
            .Help("Show or hide grid");
    }
};

// A menu under its present choice, in the toolbar.
struct TitledMenu {
    std::string title;
    std::vector<MenuItem> items;
    double least;
    State<bool> open = false;
    Element body() {
        return HStack(Center, 5.0, Text(title).FixedSize(true, false), SymbolImage("chevron.up.chevron.down"_symbol, 9.0)).Padding(EdgeInsets{0.0, 12.0, 0.0, 12.0})
            .Frame({.minWidth = least, .minHeight = 36.0}).ContentShape().Overlay(Glassier::Components::MenuArea([items = items] { return items; }, open));
    }
};

struct PointSize {
    double points;
    int least, most;   // its scales
};

// What each platform draws its icons at.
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

std::string Number(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%g", value);
    return text;
}

WindowToolbarItem SizeItem(const std::shared_ptr<Editor>& editor) {
    const Viewer& viewer = editor->viewer;
    std::vector<MenuItem> items{MenuItem::Header("Size"), {.title = "Full size", .checked = viewer.previewSize == 0.0, .action = [editor] { editor->Look([](Viewer& changed) { changed.previewSize = 0.0, changed.previewScale = 1; }); }}};
    int least = 1, most = 1;
    for (const PointSize& size : SizesOf(viewer.platform, editor->SharedSquares())) {
        if (size.points == viewer.previewSize) least = size.least, most = size.most;
        items.push_back({.title = Number(size.points) + " pt", .checked = size.points == viewer.previewSize, .action = [editor, size] {
                             editor->Look([size](Viewer& changed) { changed.previewSize = size.points, changed.previewScale = std::clamp(changed.previewScale, size.least, size.most); });
                         }});
    }
    items.push_back(MenuItem::Separator());
    items.push_back(MenuItem::Header("Scale"));
    for (int scale = 1; scale <= 3; ++scale)
        items.push_back({.title = "@" + std::to_string(scale) + "x", .enabled = scale >= least && scale <= most, .checked = scale == viewer.previewScale, .action = [editor, scale] { editor->Look([scale](Viewer& changed) { changed.previewScale = scale; }); }});
    const std::string title = viewer.previewSize == 0.0 ? "Full size" : Number(viewer.previewSize) + "pt @" + std::to_string(viewer.previewScale) + "x";
    return Item("size", 104.0, Element(TitledMenu{title, std::move(items), 100.0}).Help("Select preview size"));
}

WindowToolbarItem ZoomItem(const std::shared_ptr<Editor>& editor) {
    std::vector<MenuItem> items;
    for (const double zoom : {0.25, 0.5, 1.0, 2.0, 4.0, 8.0})
        items.push_back({.title = Number(zoom * 100.0) + "%", .checked = zoom == editor->viewer.zoom, .action = [editor, zoom] { editor->Look([zoom](Viewer& changed) { changed.zoom = zoom; }); }});
    return Item("zoom", 80.0, Element(TitledMenu{Number(std::round(editor->viewer.zoom * 1000.0) / 10.0) + "%", std::move(items), 76.0}).Help("Change zoom level"));
}

} // namespace

std::vector<WindowToolbarItem> CanvasToolbar(const Desk& desk) {
    const std::shared_ptr<Editor>& editor = desk.editor;
    return {Item("design-generation", 106.0, GenerationPicker(editor)), Item("background", 80.0, Element(BackgroundChooser{editor, desk.backgrounds})), Item("grid", 60.0, Element(GridItem{editor})), SizeItem(editor), ZoomItem(editor)};
}

WindowToolbarItem InspectorToolbar(const Desk& desk) {
    const std::shared_ptr<Editor>& editor = desk.editor;
    const auto pane = [&](InspectorPane of, std::string symbol, const char* name, const char* help) {
        const bool on = editor->showsInspector && editor->pane == of;
        const Glassier::Appearance appearance = Env<Glassier::Components::AppearanceKey>();
        return PlainButton(SymbolImage(std::move(symbol), 15.0).Frame({.width = 38.0, .height = 28.0}).Background(Shape(ShapeKind::Capsule, on ? Glassier::Components::HierarchicalColor(HierarchicalLevel::Quaternary, appearance) : Glassier::Color{})).ContentShape(),
                           [editor, of] {
                               editor->showsInspector = !editor->showsInspector || editor->pane != of;
                               editor->pane = of;
                               editor->Look([](Viewer&) {});
                           })
            .AccessibilityLabel(name)
            .Help(help);
    };
    return Item("document", 84.0, HStack(Center, 0.0, pane(InspectorPane::Content, "paintbrush"_symbol, "Style Inspector", "Show or hide style options"),
                                   pane(InspectorPane::Document, "document"_symbol, "Document Settings Inspector", "Show or hide document options")).Padding(4.0));
}

} // namespace IconComposer
