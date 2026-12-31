#include "Editor/Editor.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <utility>

namespace IconComposer {

namespace {

namespace fs = std::filesystem;

std::string Utf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

Picture ReadPicture(const fs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) return nullptr;
    const std::vector<char> bytes{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    const auto* const first = reinterpret_cast<const std::byte*>(bytes.data());
    return std::make_shared<const std::vector<std::byte>>(first, first + bytes.size());
}

bool HasSpecular(const Json::Value* value) {
    const std::optional<SpecularHighlight> read = Read<SpecularHighlight>(value);
    return read == SpecularHighlight::Inside || read == SpecularHighlight::Outside;
}

// "features" names what a reader of the year before does not know of the document.
void WriteFeatures(IconDocument& document) {
    bool refracts = false, places = false;
    for (const Member& group : document.icon.children) {
        for (const Slot slot : SlotsOf(group, "refractivity")) refracts = refracts || OwnValue(group, "refractivity", slot) != nullptr;
        for (const Slot slot : SlotsOf(group, "specular")) places = places || HasSpecular(OwnValue(group, "specular", slot));
    }
    std::string text = "[";
    if (refracts) text += "\"refractivity\"";
    if (places) text += refracts ? ",\"specular-location\"" : "\"specular-location\"";
    if (!refracts && !places) document.icon.properties.Erase("features");
    else document.icon.properties.Set("features", *Json::Parse(text + "]"));
}

} // namespace

std::string NameOf(Idiom idiom) {
    switch (idiom) {
        case Idiom::Base: return "All";
        case Idiom::Square: return "iOS / macOS";
        case Idiom::IOS: return "iOS";
        case Idiom::MacOS: return "macOS";
        case Idiom::WatchOS: return "watchOS";
    }
    return {};
}

std::string NameOf(Appearance appearance) {
    switch (appearance) {
        case Appearance::Base: return "All";
        case Appearance::Light: return "Default";
        case Appearance::Dark: return "Dark";
        case Appearance::Tinted: return "Mono";
    }
    return {};
}

std::string NameOf(Slot slot) {
    if (slot.idiom == Idiom::Base) return NameOf(slot.appearance);
    if (slot.appearance == Appearance::Base) return NameOf(slot.idiom);
    return NameOf(slot.idiom) + ", " + NameOf(slot.appearance);
}

Editor::Editor(IconDocument document, fs::path path) : history(std::move(document)), file(std::move(path)) {
    const std::vector<Idiom> platforms = Platforms();
    if (!platforms.empty()) viewer.platform = platforms.front();
    // The first layer, as a document opens.
    for (const Member& group : Document().icon.children)
        if (selection.empty() && !group.children.empty()) selection = {group.children.front().id};
    if (selection.empty()) selection = {Document().icon.id};
}

std::string Editor::Name() const { return file.empty() ? "Untitled" : Utf8(file.stem()); }

std::string Editor::NameOf(const Member& member) const {
    if (member.id == Document().icon.id) return Name();
    if (std::string name = member.Name(); !name.empty()) return name;
    return IsLayer(member.id) ? "Layer" : "Group";
}

Slot Editor::Shown() const {
    const bool square = viewer.platform != Idiom::WatchOS && SharedSquares();
    return {square ? Idiom::Square : viewer.platform, AppearanceOf(viewer.rendition)};
}

bool Editor::SharedSquares() const {
    const Json::Value* const platforms = Document().icon.properties.Find("supported-platforms");
    const Json::Value* const squares = platforms != nullptr ? platforms->Find("squares") : nullptr;
    return squares != nullptr && Read<std::string>(*squares) == "shared";
}

std::vector<Idiom> Editor::Platforms() const {
    const Json::Value* const platforms = Document().icon.properties.Find("supported-platforms");
    if (platforms == nullptr) return {Idiom::IOS, Idiom::MacOS};
    std::vector<Idiom> found;
    if (SharedSquares()) found = {Idiom::IOS, Idiom::MacOS};
    else if (const Json::Value* const squares = platforms->Find("squares"); squares != nullptr && squares->IsArray())
        for (const Json::Value& name : squares->Elements()) found.push_back(Read<std::string>(name) == "macOS" ? Idiom::MacOS : Idiom::IOS);
    if (const Json::Value* const circles = platforms->Find("circles"); circles != nullptr && circles->IsArray() && !circles->Elements().empty()) found.push_back(Idiom::WatchOS);
    return found;
}

std::vector<const Member*> Editor::Selected() const {
    const Member& icon = Document().icon;
    if (selection.contains(icon.id)) return {&icon};
    std::vector<const Member*> found;
    for (const Member& group : icon.children) {
        if (selection.contains(group.id)) found.push_back(&group);
        for (const Member& layer : group.children)
            if (selection.contains(layer.id)) found.push_back(&layer);
    }
    return found;
}

bool Editor::IsLayer(MemberId id) const {
    const Member* const parent = Document().ParentOf(id);
    return parent != nullptr && parent->id != Document().icon.id;
}

SelectionKind Editor::Kind() const {
    const std::vector<const Member*> members = Selected();
    if (members.empty()) return SelectionKind::None;
    if (members.front()->id == Document().icon.id) return SelectionKind::Icon;
    const auto layers = std::ranges::count_if(members, [this](const Member* member) { return IsLayer(member->id); });
    return layers == 0 ? SelectionKind::Groups : layers == std::ssize(members) ? SelectionKind::Layers : SelectionKind::Mixed;
}

void Editor::Tell() const {
    if (changed) changed();
}

void Editor::Select(std::set<MemberId> ids) {
    if (ids == selection) return;
    // The icon is not selected with what is in it.
    const MemberId icon = Document().icon.id;
    if (ids.size() > 1 && ids.contains(icon)) {
        if (selection.contains(icon)) ids.erase(icon);
        else ids = {icon};
    }
    selection = std::move(ids);
    Tell();
}

void Editor::Look(const std::function<void(Viewer&)>& change) {
    change(viewer);
    Tell();
}

void Editor::Edit(std::string_view name, const std::function<void(IconDocument&)>& edit, std::uint64_t gesture) {
    history.Edit(name, edit, gesture);
    if (const std::vector<Idiom> platforms = Platforms(); !platforms.empty() && !std::ranges::contains(platforms, viewer.platform)) viewer.platform = platforms.front();
    Tell();
}

void Editor::Undo() {
    history.Undo();
    std::erase_if(selection, [this](MemberId id) { return Document().Find(id) == nullptr; });
    Tell();
}

void Editor::Redo() {
    history.Redo();
    std::erase_if(selection, [this](MemberId id) { return Document().Find(id) == nullptr; });
    Tell();
}

Slot Editor::Focus(SlotComponent component, bool focused) const {
    if (!focused) return {};
    const Slot shown = Shown();
    return component == SlotComponent::Appearance ? Slot{Idiom::Base, shown.appearance} : Slot{shown.idiom, Appearance::Base};
}

Slot Editor::Kept(const Member& member, std::string_view property, Slot slot) const {
    if (slot.appearance == Appearance::Light && OwnValue(member, property, slot) == nullptr) slot.appearance = Appearance::Base;
    return slot;
}

void Editor::Set(std::string_view name, std::string_view property, Slot slot, const std::optional<Json::Value>& value, std::uint64_t gesture) {
    std::vector<std::pair<MemberId, Slot>> targets;
    for (const Member* const member : Selected()) targets.emplace_back(member->id, Kept(*member, property, slot));
    Edit(name, [&](IconDocument& document) {
        for (const auto& [id, kept] : targets) SetValue(*document.Find(id), property, kept, value);
        if (property == "refractivity" || property == "specular") WriteFeatures(document);
    }, gesture);
}

void Editor::AddGroup() {
    MemberId added{};
    Edit("Add Group", [&](IconDocument& document) {
        Member group = document.NewMember();
        added = group.id;
        document.icon.children.insert(document.icon.children.begin(), std::move(group));
    });
    Select({added});
}

void Editor::AddLayers(std::span<const fs::path> files) {
    const std::vector<const Member*> selected = Selected();
    const Member* group = selected.empty() || selected.front()->id == Document().icon.id ? nullptr : selected.front();
    std::size_t place = 0;
    if (group != nullptr && IsLayer(group->id)) {
        const Member* const parent = Document().ParentOf(group->id);
        place = static_cast<std::size_t>(std::ranges::find(parent->children, group->id, &Member::id) - parent->children.begin());
        group = parent;
    }
    const std::optional<MemberId> into = group != nullptr ? std::optional(group->id) : Document().icon.children.empty() ? std::nullopt : std::optional(Document().icon.children.front().id);
    std::vector<std::pair<fs::path, Picture>> pictures;
    for (const fs::path& path : files)
        if (Picture picture = ReadPicture(path)) pictures.emplace_back(path, std::move(picture));
    if (pictures.empty()) return;
    std::set<MemberId> added;
    Edit(pictures.size() > 1 ? "Add Layers" : "Add Layer", [&](IconDocument& document) {
        if (!into) document.icon.children.push_back(document.NewMember());
        const MemberId parent = into ? *into : document.icon.children.front().id;
        std::vector<Member> layers;
        for (const auto& [path, picture] : pictures) {
            Member layer = document.NewMember();
            layer.properties.Set("image-name", Written(document.AddPicture(Utf8(path.filename()), picture)));
            layer.properties.Set("name", Written(Utf8(path.stem())));
            added.insert(layer.id);
            layers.push_back(std::move(layer));
        }
        std::vector<Member>& children = document.Find(parent)->children;
        children.insert(children.begin() + static_cast<std::ptrdiff_t>(place), std::make_move_iterator(layers.begin()), std::make_move_iterator(layers.end()));
    });
    Select(std::move(added));
}

void Editor::ReplaceImage(const fs::path& path, Slot slot) {
    const Picture picture = ReadPicture(path);
    if (!picture) return;
    std::vector<MemberId> ids;
    for (const Member* const member : Selected()) ids.push_back(member->id);
    Edit("Replace Image", [&](IconDocument& document) {
        const std::string name = document.AddPicture(Utf8(path.filename()), picture);
        for (const MemberId id : ids) SetValue(*document.Find(id), "image-name", slot, Written(name));
    });
}

void Editor::RemoveSelected() {
    if (Kind() == SelectionKind::None || Kind() == SelectionKind::Icon) return;
    const std::set<MemberId> gone = std::exchange(selection, {});
    Edit(gone.size() > 1 ? "Delete Layers" : "Delete Layer", [&](IconDocument& document) {
        const auto removed = [&](const Member& member) { return gone.contains(member.id); };
        std::erase_if(document.icon.children, removed);
        for (Member& group : document.icon.children) std::erase_if(group.children, removed);
    });
}

void Editor::DuplicateSelected() {
    if (Kind() == SelectionKind::None || Kind() == SelectionKind::Icon) return;
    std::set<MemberId> copies;
    Edit("Duplicate", [&](IconDocument& document) {
        const auto duplicate = [&](std::vector<Member>& members) {
            for (std::size_t i = 0; i < members.size(); ++i) {
                if (!selection.contains(members[i].id)) continue;
                Member copy = document.CopyOf(members[i]);
                copies.insert(copy.id);
                members.insert(members.begin() + static_cast<std::ptrdiff_t>(i++), std::move(copy));
            }
        };
        for (Member& group : document.icon.children)
            if (!selection.contains(group.id)) duplicate(group.children);
        duplicate(document.icon.children);
    });
    Select(std::move(copies));
}

void Editor::Arrange(int direction, bool toTheEnd) {
    if (Kind() == SelectionKind::None || Kind() == SelectionKind::Icon) return;
    const auto arrange = [&](std::vector<Member>& members) {
        const auto chosen = [&](const Member& member) { return selection.contains(member.id); };
        if (toTheEnd) {
            std::ranges::stable_partition(members, [&](const Member& member) { return chosen(member) == (direction < 0); });
        } else if (direction < 0) {
            for (std::size_t i = 1; i < members.size(); ++i)
                if (chosen(members[i]) && !chosen(members[i - 1])) std::swap(members[i], members[i - 1]);
        } else {
            for (std::size_t i = members.size(); i-- > 1;)
                if (chosen(members[i - 1]) && !chosen(members[i])) std::swap(members[i], members[i - 1]);
        }
    };
    Edit(direction < 0 ? (toTheEnd ? "Bring to Front" : "Bring Forward") : (toTheEnd ? "Send to Back" : "Send Backward"), [&](IconDocument& document) {
        arrange(document.icon.children);
        for (Member& group : document.icon.children) arrange(group.children);
    });
}

void Editor::Rename(MemberId id, std::string name) {
    renaming.reset();
    const Member* const member = Document().Find(id);
    if (member == nullptr || name.empty() || name == NameOf(*member)) return Tell();
    Edit("Rename", [&](IconDocument& document) { document.Find(id)->properties.Set("name", Written(name)); });
}

void Editor::Move(const std::set<MemberId>& ids, MemberId parent, std::size_t place) {
    Edit("Move", [&](IconDocument& document) {
        Member* const into = document.Find(parent);
        if (into == nullptr) return;
        // The place among those that stay.
        place -= static_cast<std::size_t>(std::ranges::count_if(into->children.begin(), into->children.begin() + static_cast<std::ptrdiff_t>(std::min(place, into->children.size())),
                                                                [&](const Member& member) { return ids.contains(member.id); }));
        std::vector<Member> moved;
        const auto take = [&](std::vector<Member>& members) {
            for (std::size_t i = 0; i < members.size();) {
                if (!ids.contains(members[i].id)) {
                    ++i;
                    continue;
                }
                moved.push_back(std::move(members[i]));
                members.erase(members.begin() + static_cast<std::ptrdiff_t>(i));
            }
        };
        if (parent == document.icon.id) take(document.icon.children);
        else
            for (Member& group : document.icon.children) take(group.children);
        std::vector<Member>& children = document.Find(parent)->children;
        place = std::min(place, children.size());
        children.insert(children.begin() + static_cast<std::ptrdiff_t>(place), std::make_move_iterator(moved.begin()), std::make_move_iterator(moved.end()));
    });
}

bool Editor::Save(std::string* error) { return !file.empty() && SaveAs(file, error); }

bool Editor::SaveAs(fs::path path, std::string* error) {
    if (!Document().Save(path, error)) return false;
    file = std::move(path);
    history.MarkSaved();
    Tell();
    return true;
}

void Editor::Replace(IconDocument document, fs::path path) {
    Editor next(std::move(document), std::move(path));
    next.changed = std::move(changed);
    next.viewer.mode = viewer.mode;
    *this = std::move(next);
    Tell();
}

} // namespace IconComposer
