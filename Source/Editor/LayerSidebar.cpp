#include "Editor/Commands.h"
#include "Editor/Views.h"

#include <Glassier/Platform/FileChooser.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;

namespace {

constexpr double kLayerHeight = 42.0, kGroupHeight = 32.0, kThumbnail = 32.0, kThumbnailCorner = 4.0, kEyeWidth = 28.0;
const UI::FileKind kPictures{"Images", {"svg", "png", "jpg", "jpeg", "heic", "heif", "webp"}};

std::string Key(MemberId id) { return std::to_string(id); }
MemberId IdOf(const std::string& key) { return std::stoull(key); }

bool IsHidden(const Editor& editor, const Member& member) { return Resolve<bool>(member, "hidden", editor.Shown()).value_or(false); }

// What shows through a layer: squares of white and grey.
Element Checkerboard() {
    return Canvas([](GraphicsContext& context, Glassier::Size size) {
        constexpr double kSquare = kThumbnail / 6.0;
        context.Fill(Path::Rectangle({0.0, 0.0, size.width, size.height}), Glassier::Color{0.93f, 0.93f, 0.93f, 1.0f});
        Path dark;
        for (int row = 0; row < 6; ++row)
            for (int column = row % 2; column < 6; column += 2) dark.Add(Path::Rectangle({column * kSquare, row * kSquare, kSquare, kSquare}));
        context.Fill(dark, Glassier::Color{0.75f, 0.75f, 0.75f, 1.0f});
    });
}

// The members of a drag, from this window's own list.
struct Dragged {
    std::set<MemberId> ids;
    bool operator==(const Dragged&) const = default;
};

std::vector<MenuItem> MenuOf(const Desk& desk, MemberId id) {
    if (!desk.editor->selection.contains(id)) desk.editor->Select({id});
    return MemberMenu(desk, false);
}

// A name that is written in its place after two clicks.
struct NameField {
    std::shared_ptr<Editor> editor;
    MemberId id;
    std::string name;
    HierarchicalLevel level;
    State<std::string> written = name;
    State<bool> focused = false;
    Element body() {
        if (editor->renaming != id) {
            // The press is the row's too, which it selects.
            return Text(name, std::nullopt, level).LineLimit(1).ContentShape().SimultaneousGesture(TapGesture(2).OnEnded([editor = editor, id = id, written = written, focused = focused, name = name](const DragValue&) {
                if (id == editor->Document().icon.id) return;
                written = name, focused = true;
                editor->renaming = id;
                editor->Look([](Viewer&) {});
            }));
        }
        const auto commit = [editor = editor, id = id, written = written] {
            if (editor->renaming == id) editor->Rename(id, *written);
        };
        return PlainTextField("Name", Binding<std::string>(written), {.submit = commit}).Focused(focused).OnChange(*focused, [commit](bool was, bool now) {
            if (was && !now) commit();
        });
    }
};

struct MemberRow {
    Desk desk;
    MemberId id;
    State<bool> over = false;
    Element body() {
        const std::shared_ptr<Editor> editor = desk.editor;
        const IconDocument& document = editor->Document();
        const Member* const member = document.Find(id);
        if (member == nullptr) return Spacer();
        const bool icon = id == document.icon.id, layer = editor->IsLayer(id);
        const bool own = !icon && IsHidden(*editor, *member), hidden = own || (layer && IsHidden(*editor, *document.ParentOf(id)));
        const HierarchicalLevel level = hidden ? HierarchicalLevel::Secondary : HierarchicalLevel::Primary;

        Element art = SymbolImage(icon ? "app"_symbol : layer ? "square.3.layers.3d"_symbol : "folder"_symbol, std::nullopt, level);
        if (layer) {
            const std::string name = Resolve<std::string>(*member, "image-name", editor->Shown()).value_or(std::string());
            if (const auto held = document.assets.find(name); held != document.assets.end())
                if (const auto picture = desk.pictures->OfAsset(name, held->second, 64)) art = UI::Picture(picture);
            const auto cut = [](Glassier::Size size) { return Path::RoundedRectangle({0.0, 0.0, size.width, size.height}, kThumbnailCorner); };
            art = std::move(art).Frame({.width = kThumbnail, .height = kThumbnail}).Background(Checkerboard()).ClipShape(cut)
                      .Overlay(Canvas([cut](GraphicsContext& context, Glassier::Size size) { context.Stroke(cut(size), Glassier::Color{0.5f, 0.5f, 0.5f, 0.6f}, {.width = 1.0}); })).Opacity(hidden ? 0.75 : 1.0);
        }
        Element eye = Spacer();
        if (own || (*over && !icon))
            eye = PlainButton(SymbolImage(own ? "eye.slash"_symbol : "eye"_symbol, std::nullopt, own ? HierarchicalLevel::Secondary : HierarchicalLevel::Primary), [editor, id = id, own] {
                      editor->Edit(own ? "Show Layer" : "Hide Layer", [&](IconDocument& changed) {
                          Member& target = *changed.Find(id);
                          for (const Slot slot : SlotsOf(target, "hidden"))
                              if (!slot.IsBase() && Covers(slot, editor->Shown())) SetValue(target, "hidden", slot, Written(!own));
                          SetValue(target, "hidden", {}, Written(!own));
                      });
                  }).Help(own ? "Show Layer" : "Hide Layer").AccessibilityHint("Toggles layer visibility");

        Element row = HStack(Center, 8.0, std::move(art), Element(NameField{editor, id, editor->NameOf(*member), level}), Spacer(), std::move(eye).Frame({.width = kEyeWidth}))
                          .Frame({.height = layer ? kLayerHeight : kGroupHeight})
                          .ContentShape()
                          .OnHover([over = over, editor, id = id](bool now) {
                              over = now;
                              if (now) editor->hovered = id;
                              else if (editor->hovered == id) editor->hovered.reset();
                              editor->Tell();
                          })
                          .ContextMenu(std::function([desk = desk, id = id] { return MenuOf(desk, id); }));
        if (icon) return std::move(row).DropDestination<Dragged>([editor](const std::vector<Dragged>& all, Glassier::Point) { return !all.empty() && Drop(editor, all.front(), editor->Document().icon.id, 0); });
        const double middle = layer ? kLayerHeight / 2.0 : kGroupHeight / 2.0;
        return std::move(row)
            .Draggable(std::function([editor, id = id] { return Glassier::Runtime::Carrying(Dragged{editor->selection.contains(id) ? editor->selection : std::set<MemberId>{id}}); }))
            .DropDestination<Dragged>([editor, id = id, layer, middle](const std::vector<Dragged>& all, Glassier::Point at) {
                if (all.empty()) return false;
                const Dragged& dragged = all.front();
                const IconDocument& now = editor->Document();
                const bool layers = std::ranges::all_of(dragged.ids, [&](MemberId each) { return editor->IsLayer(each); });
                if (!layer && layers) return Drop(editor, dragged, id, now.Find(id)->children.size());   // on a group: the last in it
                if (layer != layers) return false;                                                      // a group is not in a group
                const Member& parent = *now.ParentOf(id);
                const auto place = static_cast<std::size_t>(std::ranges::find(parent.children, id, &Member::id) - parent.children.begin());
                return Drop(editor, dragged, parent.id, place + (at.y > middle ? 1 : 0));
            });
    }

    static bool Drop(const std::shared_ptr<Editor>& editor, const Dragged& dragged, MemberId parent, std::size_t place) {
        const bool groups = std::ranges::none_of(dragged.ids, [&](MemberId each) { return editor->IsLayer(each); });
        if (groups != (parent == editor->Document().icon.id)) return false;
        editor->Move(dragged.ids, parent, place);
        return true;
    }
};

} // namespace

Element LayerSidebar::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const auto row = [desk = desk](MemberId id) { return [desk, id] {
            // The table's rows begin nearer their triangles than a List's, and the icon's own, which has none, 8 before the rest.
            const double back = id == desk.editor->Document().icon.id ? 15.0 : 7.0;
            return Element(MemberRow{desk, id}).Padding(Glassier::Runtime::EdgeInsets{0.0, -back, 0.0, 0.0}).ListRowInsets({}).ListRowSeparator(false);
        }; };
    const Member& icon = editor->Document().icon;
    std::set<std::string> open{Key(icon.id)};
    std::vector<OutlineItem> groups;
    for (const Member& group : icon.children) {
        if (!editor->closed.contains(group.id)) open.insert(Key(group.id));
        std::vector<OutlineItem> layers;
        for (const Member& layer : group.children) layers.push_back({Key(layer.id), row(layer.id)});
        groups.push_back({Key(group.id), row(group.id), [layers] { return layers; }});
    }
    std::vector<OutlineItem> rows{{.id = Key(icon.id), .row = row(icon.id), .children = [groups] { return groups; }, .triangle = false}};

    std::set<std::string> chosen;
    for (const MemberId id : editor->selection) chosen.insert(Key(id));
    const Binding<std::set<std::string>> selection([chosen] { return chosen; }, [editor](const std::set<std::string>& keys) {
        std::set<MemberId> ids;
        for (const std::string& key : keys) ids.insert(IdOf(key));
        std::size_t rows = 1;
        for (const Member& group : editor->Document().icon.children) rows += 1 + (editor->closed.contains(group.id) ? 0 : group.children.size());
        // The list's own Select All.
        if (rows > 2 && ids.size() == rows) return editor->SelectAll();
        editor->Select(std::move(ids));
    });
    const Binding<std::set<std::string>> expanded([open] { return open; }, [editor](const std::set<std::string>& keys) {
        editor->closed.clear();
        for (const Member& group : editor->Document().icon.children)
            if (!keys.contains(Key(group.id))) editor->closed.insert(group.id);
        editor->Look([](Viewer&) {});
    });
    Element list = List(std::move(rows), {.selection = selection, .remove = [editor](const std::set<std::string>&) { editor->RemoveSelected(); }, .expanded = expanded, .background = false, .minRowHeight = kGroupHeight})
                       .DropDestination<std::filesystem::path>([editor](const std::vector<std::filesystem::path>& files, Glassier::Point) { return editor->AddLayers(files), true; });

    const bool removable = editor->Kind() != SelectionKind::None && editor->Kind() != SelectionKind::Icon;
    const auto large = [](Element symbol) { return std::move(symbol).Frame({.width = 20.0, .height = 20.0}).Padding(Glassier::Runtime::EdgeInsets{10.0, 6.0, 10.0, 6.0}).ContentShape(); };
    const std::vector<MenuItem> kinds{{.title = "New Group", .symbol = "folder"_symbol, .action = [editor] { editor->AddGroup(); }},
                                      {.title = "New Image\u2026", .symbol = "photo"_symbol, .action = [importing = importing] { importing = true; }}};
    Element bar = HStack(Center, 0.0,
                         SymbolImage("plus"_symbol).Frame({.height = 20.0}).Padding(Glassier::Runtime::EdgeInsets{10.0, 8.0, 10.0, 6.0}).ContentShape().Overlay(Glassier::Components::MenuArea([kinds] { return kinds; }, adding)).Help("Add Layer").AccessibilityHint("Opens menu to add new group or image layer"),
                         PlainButton(large(SymbolImage("minus"_symbol)), [editor] { editor->RemoveSelected(); }).Disabled(!removable).Help("Delete Layer").AccessibilityHint("Removes selected layers from the icon"), Spacer());
    return VStack(Leading, 0.0, std::move(list), std::move(bar)).FileImporter(importing, kPictures, [editor](const std::vector<std::filesystem::path>& files) { editor->AddLayers(files); }, true);
}

} // namespace IconComposer
