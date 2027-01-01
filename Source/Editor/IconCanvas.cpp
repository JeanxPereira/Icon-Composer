#include "Editor/CanvasMarks.h"
#include "Editor/Colors.h"
#include "Editor/Commands.h"
#include "Editor/Export.h"
#include "Editor/FillColors.h"
#include "Editor/Program.h"
#include "Editor/Settings.h"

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

Element NoPlatform() {
    return VStack(Center, 0.0, SymbolImage("exclamationmark.triangle.fill"_symbol, 48.0, HierarchicalLevel::Tertiary), Spacer().Frame({.height = 18.0}), Text("No Platform Selected").Font(Font::LargeTitle()),
                  Spacer().Frame({.height = 12.0}), Text("Please turn on at least one platform.").Font(Font::Title3()))
        .Frame({.maxWidth = 300.0})
        .ForegroundStyle(HierarchicalLevel::Secondary);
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

Orientation WayOf(const GradientOf& gradient) { return gradient.fill.orientation.value_or(kDownward); }

// A press on a knob of the gradient, or on a layer: that is moved, with the others selected when it is one of them. From elsewhere none is.
std::shared_ptr<CanvasDrag> DragFrom(const Desk& desk, Glassier::Point at, Glassier::Point place, Glassier::Point origin, double unit) {
    Editor& editor = *desk.editor;
    auto drag = std::make_shared<CanvasDrag>();
    if (std::optional<GradientOf> gradient = editor.outlined ? GradientSelected(editor) : std::nullopt) {
        const std::array<Glassier::Point, 2> knobs = KnobsOf(*gradient, origin, unit);
        for (std::size_t i = 0; i < knobs.size(); ++i)
            if (!drag->knob && std::hypot(at.x - knobs[i].x, at.y - knobs[i].y) <= kKnob / 2.0) drag->knob = i;
        if (drag->knob) return drag->gradient = std::move(gradient), drag->gesture = editor.NewGesture(), drag;
    }
    const std::optional<MemberId> hit = LayerAt(desk, place);
    if (!hit) return nullptr;
    if (!IsChosen(editor, *hit)) Choose(editor, hit, false);
    drag->moving = MovingOf(desk);
    if (!drag->moving) return nullptr;
    editor.outlined = true;
    return drag->gesture = editor.NewGesture(), drag;
}

// Which ways a drag goes: with Shift only the one it has gone farther.
std::pair<bool, bool> WaysOf(CanvasDrag& drag, Glassier::Point by, bool one) {
    drag.farthest = {std::max(drag.farthest.x, std::fabs(by.x)), std::max(drag.farthest.y, std::fabs(by.y))};
    return {!one || drag.farthest.x >= drag.farthest.y, !one || drag.farthest.x < drag.farthest.y};
}

Glassier::Point MovedBy(const Glassier::Point& from, const Glassier::Point& by) { return {from.x + by.x, from.y + by.y}; }

void MoveSelection(Editor& editor, CanvasDrag& drag, const DragValue& value, double unit) {
    const Glassier::Point by = value.Translation();
    const auto [across, down] = WaysOf(drag, by, value.modifiers.shift);
    // In whole units of the canvas, and from there to what is near.
    Glassier::Point to{across ? std::round(by.x / unit) : 0.0, down ? std::round(by.y / unit) : 0.0};
    Glassier::Rect frame = drag.moving->frame;
    frame.x += to.x, frame.y += to.y;
    const bool snaps = Settings::Get().snapsToGuides && !value.modifiers.control;
    if (snaps) {
        const Glassier::Point more = SnapOf(frame, drag.moving->targets, across, down);
        to = MovedBy(to, more), frame.x += more.x, frame.y += more.y;
    }
    editor.guides = snaps ? GuidesOf(frame, drag.moving->targets) : std::vector<Guide>();
    if (to == drag.moved) return editor.Tell();
    editor.MoveBy({to.x - drag.moved.x, to.y - drag.moved.y}, drag.gesture);
    drag.moved = to;
}

void MoveKnob(Editor& editor, CanvasDrag& drag, const DragValue& value, double unit) {
    const Glassier::Point by = value.Translation();
    const auto [across, down] = WaysOf(drag, by, value.modifiers.shift);
    const Glassier::Rect& square = drag.gradient->square;
    Orientation way = WayOf(*drag.gradient);
    UnitPoint& point = *drag.knob == 0 ? way.start : way.stop;
    Glassier::Rect at{square.x + point.x * square.width + (across ? by.x / unit : 0.0), square.y + point.y * square.height + (down ? by.y / unit : 0.0), 0.0, 0.0};
    const bool snaps = !value.modifiers.control;
    if (snaps) {
        const Glassier::Point more = SnapOf(at, {square}, across, down, kSnapDistance / unit);
        at.x += more.x, at.y += more.y;
    }
    editor.guides = snaps ? GuidesOf(at, {square}) : std::vector<Guide>();
    point = {(at.x - square.x) / square.width, (at.y - square.y) / square.height};
    Fill fill = drag.gradient->fill;
    fill.orientation = way;
    editor.Set("Change Gradient", "fill", editor.Focus(SlotComponent::Appearance, editor.focusesAppearance), Written(fill), drag.gesture);
}

void ChooseGradientColor(const Desk& desk, std::size_t index) {
    const std::optional<GradientOf> gradient = GradientSelected(*desk.editor);
    if (!gradient) return;
    const std::vector<IconColor>& colors = gradient->fill.colors;
    ChooseColor(desk, ToColor(index == 0 ? colors.front() : colors.back()), [editor = desk.editor, index](Glassier::Color color) {
        const std::optional<GradientOf> now = GradientSelected(*editor);
        if (!now) return;
        Fill fill = now->fill;
        (index == 0 ? fill.colors.front() : fill.colors.back()) = ToIconColor(color);
        editor->Set("Change Fill Color", "fill", editor->Focus(SlotComponent::Appearance, editor->focusesAppearance), Written(fill));
    });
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
        .Sheet(asks(Question::Export), ExportSheet{desk})
        .Sheet(asks(Question::Sizes), SizesSheet{desk});
}

} // namespace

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

    Element icon = GeometryReader([desk = desk, drag = drag, marquee = marquee](const GeometryProxy& proxy) -> Element {
        const std::shared_ptr<Editor>& editor = desk.editor;
        Viewer& viewer = editor->viewer;
        const Glassier::Size room = proxy.GetSize();
        const double scale = Env<Glassier::Components::DisplayScaleKey>();
        // The hero size fills the canvas but for its padding, and is never larger than it is; a chosen size is shown pixel for pixel.
        const double fit = std::max(64.0, std::min(room.width, room.height) - 2.0 * kPadding), hero = HeroPoints(viewer.platform);
        const double side = (viewer.previewSize > 0.0 ? viewer.previewSize * viewer.previewScale / scale : std::min(fit, hero)) * viewer.zoom;
        // The keys and the wheel go by the canvas as it is now, and the icon stays within reach in it.
        editor->room = room, editor->side = side;
        const double across = std::max(0.0, (side + 2.0 * kPadding - room.width) / 2.0), down = std::max(0.0, (side + 2.0 * kPadding - room.height) / 2.0);
        viewer.pan = {std::clamp(viewer.pan.x, -across, across), std::clamp(viewer.pan.y, -down, down)};
        const auto [seen, version] = editor->Seen();
        const auto picture = desk.pictures->Of("0 canvas", *seen, version,
                                               AskFor(*editor, viewer.platform, viewer.rendition, side, scale));
        // The outlines are made beside the picture, so that the first press already finds what is under it.
        for (const Member& group : editor->Document().icon.children)
            for (const Member& layer : group.children) (void)OutlineFor(desk, group, layer);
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
        Element drawn = ZStack({}, {std::move(shown).Frame({.width = side, .height = side}).Offset(viewer.pan.x, viewer.pan.y), Highlights(desk, origin, unit).Frame({.width = room.width, .height = room.height}),
                                   GuideLines(editor->Guides(), origin, unit).Frame({.width = room.width, .height = room.height})});
        if (const std::optional<GradientOf> gradient = editor->outlined && editor->pointer ? GradientSelected(*editor) : std::nullopt)
            drawn = std::move(drawn).Overlay(Knobs(*gradient, origin, unit, [desk](std::size_t index) { ChooseGradientColor(desk, index); }), Glassier::Runtime::Alignment::TopLeading());
        if (*marquee) {
            drawn = std::move(drawn).Overlay(Canvas([box = **marquee](GraphicsContext& context, Glassier::Size) {
                                                 // On whole points, its line around them.
                                                 const double left = std::floor(box.x), top = std::floor(box.y), right = std::ceil(box.x + box.width), bottom = std::ceil(box.y + box.height);
                                                 const Path edge = Path::Rectangle({left - 0.5, top - 0.5, right - left + 1.0, bottom - top + 1.0});
                                                 context.Fill(edge, Glassier::Color{0.9f, 0.9f, 0.9f, 0.2f});
                                                 context.Stroke(edge, Glassier::Color{0.9f, 0.9f, 0.9f, 0.5f}, {.width = 1.0});
                                             }).AllowsHitTesting(false));
        }
        drawn = std::move(drawn).Overlay(Scrollers(room, {side + 2.0 * kPadding, side + 2.0 * kPadding}, viewer.pan, editor->Scrolling()).Frame({.width = room.width, .height = room.height}));
        return std::move(drawn)
            .Frame({.width = room.width, .height = room.height})
            .ContentShape()
            .Gesture(tap(Glassier::Runtime::Shift))
            .Gesture(tap(Glassier::Runtime::Command))
            .Gesture(tap({}))
            .Gesture(DragGesture(3.0)
                         .OnChanged([desk, editor, on, origin, unit, drag, marquee](const DragValue& value) {
                             if (!*drag && !*marquee) drag = DragFrom(desk, value.start, on(value.start), origin, unit);
                             if (const std::shared_ptr<CanvasDrag> held = *drag) return held->knob ? MoveKnob(*editor, *held, value, unit) : MoveSelection(*editor, *held, value, unit);
                             const Glassier::Point by = value.Translation();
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
                         .OnEnded([editor, drag, marquee](const DragValue&) {
                             drag = std::shared_ptr<CanvasDrag>(), marquee = std::optional<Glassier::Rect>();
                             editor->guides.clear(), editor->EndGesture(), editor->Tell();
                         }))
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
