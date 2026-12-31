#include "Editor/Commands.h"
#include "Editor/Export.h"
#include "Editor/Program.h"
#include "Editor/Views.h"

#include <Glassier/Components/Alert.h>
#include <Glassier/Components/Button.h>
#include <Glassier/Components/ControlParts.h>
#include <Glassier/Components/HierarchicalColors.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;

namespace {

constexpr double kPadding = 96.0;   // of the canvas around the icon
constexpr int kMostPixels = 2048;

// The grid icons are drawn on, in the units of an icon: lines 128 apart from the middle out, the diagonals and three circles.
Element IconGrid(Idiom platform, bool dark) {
    return Canvas([platform, dark](GraphicsContext& context, Glassier::Size size) {
        const double units = HeroPoints(platform), unit = size.width / units, middle = units / 2.0;
        Path lines;
        const auto line = [&](double x1, double y1, double x2, double y2) { lines.MoveTo({x1 * unit, y1 * unit}).LineTo({x2 * unit, y2 * unit}); };
        for (double at = std::fmod(middle, 128.0); at < units; at += 128.0) {
            if (at <= 0.0) continue;
            line(at, 0.0, at, units);
            line(0.0, at, units, at);
        }
        line(0.0, 0.0, units, units);
        line(units, 0.0, 0.0, units);
        for (const double radius : {410.0, 256.0, 102.0}) lines.Add(Path::Ellipse({(middle - radius) * unit, (middle - radius) * unit, 2.0 * radius * unit, 2.0 * radius * unit}));
        const float tone = dark ? 0.0f : 1.0f;
        context.opacity = 0.55;
        context.Stroke(lines, Glassier::Color{tone, tone, tone, 1.0f}, {.width = std::max(1.0, 4.0 * unit)});
    });
}

Element NoPlatform() {
    return VStack(Center, 0.0, SymbolImage("exclamationmark.triangle.fill"_symbol, 48.0, HierarchicalLevel::Tertiary), Spacer().Frame({.height = 18.0}), Text("No Platform Selected").Font(Font::LargeTitle()),
                  Spacer().Frame({.height = 12.0}), Text("Please turn on at least one platform.").Font(Font::Title3()))
        .Frame({.maxWidth = 300.0})
        .ForegroundStyle(HierarchicalLevel::Secondary);
}

// A layer's place on the canvas of 1024, its group's with it.
Position PlaceOf(const Editor& editor, const Member& group, const Member& layer) {
    const Position outer = Resolve<Position>(group, "position", editor.Shown()).value_or(Position{}), inner = Resolve<Position>(layer, "position", editor.Shown()).value_or(Position{});
    return {outer.scale * inner.scale, outer.scale * inner.x + outer.x, outer.scale * inner.y + outer.y};
}

std::shared_ptr<const Outline> OutlineFor(const Desk& desk, const Member& layer) {
    const std::string name = Resolve<std::string>(layer, "image-name", desk.editor->Shown()).value_or(std::string());
    const auto held = desk.editor->Document().assets.find(name);
    return held != desk.editor->Document().assets.end() ? desk.pictures->OutlineOfAsset(name, held->second) : nullptr;
}

bool Hidden(const Editor& editor, const Member& member) { return Resolve<bool>(member, "hidden", editor.Shown()).value_or(false); }

std::optional<Glassier::Rect> FrameOf(const Desk& desk, const Member& group, const Member& layer) {
    const std::shared_ptr<const Outline> outline = OutlineFor(desk, layer);
    if (!outline || outline->Empty()) return std::nullopt;
    const Position place = PlaceOf(*desk.editor, group, layer);
    const Outline::Frame& frame = outline->frame;
    return Glassier::Rect{512.0 + (frame.x - 512.0) * place.scale + place.x, 512.0 + (frame.y - 512.0) * place.scale + place.y, frame.width * place.scale, frame.height * place.scale};
}

Glassier::Rect Together(const Glassier::Rect& a, const Glassier::Rect& b) {
    const double x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x, std::max(a.y + a.height, b.y + b.height) - y};
}

// The topmost layer that shows at a point of the canvas of 1024.
std::optional<MemberId> LayerAt(const Desk& desk, Glassier::Point at) {
    const Editor& editor = *desk.editor;
    for (const Member& group : editor.Document().icon.children) {
        if (Hidden(editor, group)) continue;
        for (const Member& layer : group.children) {
            if (Hidden(editor, layer)) continue;
            const std::shared_ptr<const Outline> outline = OutlineFor(desk, layer);
            const Position place = PlaceOf(editor, group, layer);
            if (outline && place.scale > 0.0 && outline->Contains({512.0 + (at.x - place.x - 512.0) / place.scale, 512.0 + (at.y - place.y - 512.0) / place.scale})) return layer.id;
        }
    }
    return std::nullopt;
}

bool IsChosen(const Editor& editor, MemberId layer) {
    const Member* const group = editor.Document().ParentOf(layer);
    return editor.selection.contains(layer) || (group != nullptr && editor.selection.contains(group->id));
}

// With `extends`, a layer is added to the selection or taken out of it.
void Choose(Editor& editor, std::optional<MemberId> layer, bool extends) {
    editor.outlined = true;
    std::set<MemberId> next;
    if (extends) {
        next = editor.selection;
        next.erase(editor.Document().icon.id);
        if (layer && next.erase(*layer) == 0) next.insert(*layer);
    } else if (layer) {
        next = {*layer};
    }
    if (next == editor.selection) return editor.Tell();
    editor.Select(std::move(next));
}

// How a member's lines are drawn, in the units of the canvas.
struct Highlight {
    float white;    // of the accent, toward white
    double width;
};
constexpr Highlight kSelected{0.0f, 6.0}, kInGroup{0.4f, 5.0}, kHovered{0.667f, 3.0};
constexpr double kLineGap = 4.0;

struct Lines {
    std::shared_ptr<const Outline> outline;
    Position place;
    Highlight look;
};

// The lines around the members selected and the one under the pointer. `origin` is where the canvas of 1024 begins, `unit` how large one of it is.
Element Highlights(const Desk& desk, Glassier::Point origin, double unit) {
    const Editor& editor = *desk.editor;
    std::vector<Lines> lines;
    for (const Member& group : editor.Document().icon.children) {
        const bool whole = editor.selection.contains(group.id);
        for (const Member& layer : group.children) {
            const bool hovered = editor.hovered == layer.id || editor.hovered == group.id, chosen = editor.outlined && editor.pointer && (whole || editor.selection.contains(layer.id));
            if ((!hovered && !chosen) || Hidden(editor, group) || Hidden(editor, layer)) continue;
            if (const std::shared_ptr<const Outline> outline = OutlineFor(desk, layer); outline && !outline->Empty()) lines.push_back({outline, PlaceOf(editor, group, layer), chosen ? (whole ? kInGroup : kSelected) : kHovered});
        }
    }
    if (lines.empty()) return Spacer();
    const Glassier::Color accent = Glassier::Components::AccentColor(Glassier::Appearance::Dark);
    return Canvas([lines, accent, origin, unit](GraphicsContext& context, Glassier::Size) {
               for (const Lines& each : lines) {
                   if (each.place.scale <= 0.0) continue;
                   const auto at = [&](Outline::Point p) { return Glassier::Point{origin.x + (512.0 + (p.x - 512.0) * each.place.scale + each.place.x) * unit, origin.y + (512.0 + (p.y - 512.0) * each.place.scale + each.place.y) * unit}; };
                   Path path;
                   for (const std::vector<Outline::Point>& line : each.outline->Around((kLineGap + each.look.width / 2.0) / each.place.scale)) {
                       path.MoveTo(at(line.front()));
                       for (std::size_t i = 1; i + 1 < line.size(); ++i) path.LineTo(at(line[i]));
                       path.Close();
                   }
                   const auto mix = [&](float channel) { return std::lerp(channel, 1.0f, each.look.white); };
                   context.Stroke(path, Glassier::Color{mix(accent.r), mix(accent.g), mix(accent.b), 1.0f}, {.width = std::max(1.0, each.look.width * unit)});
               }
           })
        .AllowsHitTesting(false);
}

// What is asked of the person, over the canvas.
Element Asking(Element canvas, const Desk& desk) {
    const std::shared_ptr<Editor> editor = desk.editor;
    const auto asks = [editor](Question what) {
        return Binding<bool>([now = editor->asking == what] { return now; }, [editor, what](bool shown) {
            if (shown || editor->asking != what) return;
            editor->asking = Question::None;
            editor->Tell();
        });
    };
    const bool fresh = editor->file.empty();
    std::vector<Glassier::Components::AlertButton> buttons{{fresh ? "Save\u2026" : "Save", [desk] { SaveDocument(desk, desk.actions ? desk.actions->closeNow : std::function<void()>()); }},
                                                           {"Don\u2019t Save", desk.actions ? desk.actions->closeNow : std::function<void()>(), Glassier::Components::AlertButtonRole::Destructive},
                                                           {"Cancel", {}, Glassier::Components::AlertButtonRole::Cancel}};
    return std::move(canvas)
        .Alert(fresh ? "Do you want to keep this new document \u201c" + editor->Name() + "\u201d?" : "Do you want to save the changes made to the document \u201c" + editor->Name() + "\u201d?", asks(Question::Unsaved), std::move(buttons),
               "Your changes will be lost if you don\u2019t save them.")
        .Alert("Icon Composer could not finish.", asks(Question::Failed), {}, editor->failure)
        .Sheet(asks(Question::Export), ExportSheet{desk});
}

} // namespace

std::vector<Placed> FramesOf(const Desk& desk) {
    const Editor& editor = *desk.editor;
    std::vector<Placed> placed;
    for (const Member& group : editor.Document().icon.children) {
        std::optional<Glassier::Rect> all;
        for (const Member& layer : group.children) {
            const std::optional<Glassier::Rect> frame = FrameOf(desk, group, layer);
            if (!frame) continue;
            all = all ? Together(*all, *frame) : *frame;
            if (!editor.selection.contains(group.id) && editor.selection.contains(layer.id)) placed.push_back({layer.id, *frame});
        }
        if (all && editor.selection.contains(group.id)) placed.push_back({group.id, *all});
    }
    return placed;
}

double HeroPoints(Idiom platform) { return platform == Idiom::WatchOS ? 1088.0 : 1024.0; }

double PreviewPoints(const Viewer& viewer) { return viewer.previewSize > 0.0 ? viewer.previewSize : HeroPoints(viewer.platform); }

Asked AskFor(const Editor& editor, Idiom platform, Rendition rendition, double points, double scale) {
    const Viewer& viewer = editor.viewer;
    Asked asked;
    asked.platform = platform, asked.rendition = rendition, asked.mode = viewer.mode;
    asked.side = std::clamp(static_cast<int>(std::lround(points * scale)), 16, kMostPixels);
    asked.behind = {viewer.background.r, viewer.background.g, viewer.background.b};
    asked.tintPosition = viewer.tintPosition, asked.tintAlpha = viewer.tintAlpha;
    return asked;
}

Element IconCanvas::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const Viewer& viewer = editor->viewer;
    Element behind = Shape(ShapeKind::Rectangle, viewer.background);
    if (viewer.showsPicture && viewer.picture) behind = UI::Picture(viewer.picture).AspectRatio(static_cast<double>(viewer.picture->width) / viewer.picture->height, ContentMode::Fill).Clipped();
    behind = std::move(behind).IgnoresSafeArea();
    if (editor->Platforms().empty()) return NoPlatform().Frame({.maxWidth = std::numeric_limits<double>::infinity(), .maxHeight = std::numeric_limits<double>::infinity()}).Background(std::move(behind));

    Element icon = GeometryReader([desk = desk, gesture = gesture, moved = moved, marquee = marquee](const GeometryProxy& proxy) -> Element {
        const std::shared_ptr<Editor>& editor = desk.editor;
        Viewer& viewer = editor->viewer;
        const Glassier::Size room = proxy.GetSize();
        const double scale = Env<Glassier::Components::DisplayScaleKey>();
        // The hero size fills the canvas but for its padding, and is never larger than it is; a chosen size is shown as large as it is.
        const double fit = std::max(64.0, std::min(room.width, room.height) - 2.0 * kPadding), hero = HeroPoints(viewer.platform);
        const double side = (viewer.previewSize > 0.0 ? viewer.previewSize : std::min(fit, hero)) * viewer.zoom;
        // The keys and the wheel go by the canvas as it is now, and the icon stays within reach in it.
        editor->room = room, editor->side = side;
        const double across = std::max(0.0, (side + 2.0 * kPadding - room.width) / 2.0), down = std::max(0.0, (side + 2.0 * kPadding - room.height) / 2.0);
        viewer.pan = {std::clamp(viewer.pan.x, -across, across), std::clamp(viewer.pan.y, -down, down)};
        const auto picture = desk.pictures->Of("0 canvas", editor->Document(), editor->history.Version(),
                                               AskFor(*editor, viewer.platform, viewer.rendition, side, viewer.previewSize > 0.0 ? viewer.previewScale : scale));
        Element shown = picture ? UI::Picture(picture) : Element(Spacer());
        if (viewer.grid) shown = std::move(shown).Overlay(IconGrid(viewer.platform, viewer.darkGrid));

        // The canvas of 1024 is in the middle of the hero's.
        const double unit = side / hero;
        const Glassier::Point origin{(room.width - side) / 2.0 + viewer.pan.x + (hero - 1024.0) / 2.0 * unit, (room.height - side) / 2.0 + viewer.pan.y + (hero - 1024.0) / 2.0 * unit};
        const auto on = [origin, unit](Glassier::Point at) { return Glassier::Point{(at.x - origin.x) / unit, (at.y - origin.y) / unit}; };
        const auto tap = [desk, editor, on](Glassier::Runtime::KeyModifiers held) {
            Glassier::Runtime::Gesture one = TapGesture();
            one.modifiers = held;
            const bool extends = held.shift || held.control;
            return std::move(one).OnEnded([desk, editor, on, extends](const DragValue& value) { Choose(*editor, LayerAt(desk, on(value.start)), extends); });
        };
        Element drawn = ZStack({}, {std::move(shown).Frame({.width = side, .height = side}).Offset(viewer.pan.x, viewer.pan.y), Highlights(desk, origin, unit).Frame({.width = room.width, .height = room.height})});
        if (*marquee) {
            const Glassier::Color accent = Glassier::Components::AccentColor(Glassier::Appearance::Dark);
            drawn = std::move(drawn).Overlay(Canvas([box = **marquee, accent](GraphicsContext& context, Glassier::Size) {
                                                 context.Fill(Path::Rectangle(box), Glassier::Color{accent.r, accent.g, accent.b, 0.2f});
                                                 context.Stroke(Path::Rectangle(box), accent, {.width = 1.0});
                                             }).AllowsHitTesting(false));
        }
        return std::move(drawn)
            .Frame({.width = room.width, .height = room.height})
            .Clipped()
            .ContentShape()
            .Gesture(tap(Glassier::Runtime::Shift))
            .Gesture(tap(Glassier::Runtime::Command))
            .Gesture(tap({}))
            .Gesture(DragGesture(3.0)
                         .OnChanged([desk, editor, on, unit, gesture, moved, marquee](const DragValue& value) {
                             const Glassier::Point by = value.Translation();
                             if (*gesture == 0 && !*marquee) {
                                 // From a layer it is moved, with the others selected when it is one of them; from elsewhere those in the rectangle are selected.
                                 const std::optional<MemberId> hit = LayerAt(desk, on(value.start));
                                 if (hit && !IsChosen(*editor, *hit)) Choose(*editor, hit, false);
                                 if (hit) gesture = editor->NewGesture(), moved = Glassier::Point{}, editor->outlined = true;
                             }
                             if (*gesture != 0) {
                                 // In whole units of the canvas.
                                 const Glassier::Point to{std::round(by.x / unit), std::round(by.y / unit)};
                                 if (to == *moved) return;
                                 editor->MoveBy({to.x - moved->x, to.y - moved->y}, *gesture);
                                 moved = to;
                                 return;
                             }
                             const Glassier::Rect box{std::min(value.start.x, value.location.x), std::min(value.start.y, value.location.y), std::fabs(by.x), std::fabs(by.y)};
                             marquee = std::optional(box);
                             const Glassier::Point from = on({box.x, box.y}), to = on({box.x + box.width, box.y + box.height});
                             std::set<MemberId> inside;
                             for (const Member& group : editor->Document().icon.children) {
                                 for (const Member& layer : group.children) {
                                     const std::optional<Glassier::Rect> frame = Hidden(*editor, group) || Hidden(*editor, layer) ? std::nullopt : FrameOf(desk, group, layer);
                                     if (frame && frame->x < to.x && frame->y < to.y && frame->x + frame->width > from.x && frame->y + frame->height > from.y) inside.insert(layer.id);
                                 }
                             }
                             editor->outlined = true;
                             editor->Select(std::move(inside));
                         })
                         .OnEnded([gesture, marquee](const DragValue&) { gesture = std::uint64_t{0}, marquee = std::optional<Glassier::Rect>(); }))
            .OnContinuousHover([desk, editor, on, room](std::optional<Glassier::Point> at) {
                const std::optional<MemberId> over = at ? LayerAt(desk, on(*at)) : std::nullopt;
                const bool told = over != editor->hovered || at.has_value() != editor->pointer.has_value();
                editor->pointer = at ? std::optional(Glassier::Point{at->x - room.width / 2.0, at->y - room.height / 2.0}) : std::nullopt;
                editor->hovered = over;
                if (told) editor->Tell();
            })
            .ContextMenu(std::function([desk, editor, on](Glassier::Point at, Glassier::Size) {
                if (const std::optional<MemberId> hit = LayerAt(desk, on(at)); !hit || !IsChosen(*editor, *hit)) Choose(*editor, hit, false);
                return MemberMenu(desk, true);
            }))
            .DropDestination<std::filesystem::path>([desk, editor](const std::vector<std::filesystem::path>& files, Glassier::Point) {
                if (files.size() == 1 && files.front().extension() == ".icon") {
                    if (desk.actions) desk.actions->open(files.front());
                    return desk.actions != nullptr;
                }
                return editor->AddLayers(files), true;
            });
    });
    icon = Asking(std::move(icon), desk);
    return std::move(icon).Overlay(Element(RenditionBar{desk}).Padding(Glassier::Runtime::EdgeSet::Bottom), Glassier::Runtime::Alignment::Bottom()).Background(std::move(behind));
}

} // namespace IconComposer
