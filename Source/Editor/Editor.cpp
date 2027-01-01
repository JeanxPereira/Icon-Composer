#include "Editor/Editor.h"

#include <Glassier/Platform/Clipboard.h>
#include <Glassier/Platform/ImageIo.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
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

bool IsPicture(const fs::path& file) {
    std::string extension = Utf8(file.extension());
    std::ranges::transform(extension, extension.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return std::ranges::contains(std::array{".svg", ".png", ".jpg", ".jpeg", ".heic", ".heif", ".webp"}, extension);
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
    preview_.reset();
    if (gesture == 0) steady_.reset();
    else if (!steady_) steady_.emplace(Document(), history.Version());
    history.Edit(name, edit, gesture);
    if (const std::vector<Idiom> platforms = Platforms(); !platforms.empty() && !std::ranges::contains(platforms, viewer.platform)) viewer.platform = platforms.front();
    Tell();
}

void Editor::EndGesture() {
    if (!steady_) return;
    steady_.reset();
    Tell();
}

std::pair<const IconDocument*, std::uint64_t> Editor::Steady() const {
    return steady_ ? std::pair(&steady_->first, steady_->second) : std::pair(&Document(), history.Version());
}

void Editor::Preview(const std::function<void(IconDocument&)>& edit) {
    if (!edit && !preview_) return;
    preview_.reset();
    if (edit) {
        // Numbers of its own, which no state of the history has.
        preview_.emplace(Document(), (std::uint64_t{1} << 63) + ++previews_);
        edit(preview_->first);
    }
    Tell();
}

std::pair<const IconDocument*, std::uint64_t> Editor::Seen() const { return preview_ ? std::pair(&preview_->first, preview_->second) : std::pair(&Document(), history.Version()); }

void Editor::Undo() {
    preview_.reset();
    history.Undo();
    std::erase_if(selection, [this](MemberId id) { return Document().Find(id) == nullptr; });
    Tell();
}

void Editor::Redo() {
    preview_.reset();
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

std::pair<std::optional<MemberId>, std::size_t> Editor::PlaceForLayers() const {
    const std::vector<const Member*> selected = Selected();
    const Member* group = selected.empty() || selected.front()->id == Document().icon.id ? nullptr : selected.front();
    std::size_t place = 0;
    if (group != nullptr && IsLayer(group->id)) {
        const Member* const parent = Document().ParentOf(group->id);
        place = static_cast<std::size_t>(std::ranges::find(parent->children, group->id, &Member::id) - parent->children.begin());
        group = parent;
    }
    return {group != nullptr ? std::optional(group->id) : Document().icon.children.empty() ? std::nullopt : std::optional(Document().icon.children.front().id), place};
}

void Editor::AddLayers(std::span<const fs::path> files) {
    std::vector<std::pair<fs::path, Picture>> pictures;
    for (const fs::path& path : files)
        if (Picture picture = ReadPicture(path)) pictures.emplace_back(path, std::move(picture));
    AddLayers(pictures);
}

void Editor::AddLayers(const std::vector<std::pair<fs::path, Picture>>& pictures) {
    if (pictures.empty()) return;
    const auto [into, place] = PlaceForLayers();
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

void Editor::SelectAll() {
    std::set<MemberId> all;
    for (const Member& group : Document().icon.children)
        for (const Member& layer : group.children) all.insert(layer.id);
    if (!all.empty()) Select(std::move(all));
}

void Editor::SelectParent() {
    std::set<MemberId> parents;
    for (const Member* const member : Selected())
        if (const Member* const parent = Document().ParentOf(member->id)) parents.insert(parent->id);
    if (!parents.empty()) Select(std::move(parents));
}

void Editor::PlaceBy(const std::vector<std::pair<MemberId, Glassier::Point>>& moves, std::string_view name, std::uint64_t gesture) {
    const Slot slot = Focus(SlotComponent::Idiom, focusesComposition);
    std::vector<std::pair<MemberId, Position>> places;
    for (const auto& [id, by] : moves) {
        const Member& member = *Document().Find(id);
        // A layer is moved in its group, which may be of another size.
        const double scale = IsLayer(id) ? Resolve<Position>(*Document().ParentOf(id), "position", Shown()).value_or(Position{}).scale : 1.0;
        Position place = Resolve<Position>(member, "position", Shown()).value_or(Position{});
        place.x += by.x / std::max(scale, 1e-3), place.y += by.y / std::max(scale, 1e-3);
        places.emplace_back(id, place);
    }
    if (places.empty()) return;
    Edit(name, [&](IconDocument& document) {
        for (const auto& [id, place] : places) SetValue(*document.Find(id), "position", slot, Written(place));
    }, gesture);
}

void Editor::MoveBy(Glassier::Point by, std::uint64_t gesture, std::string_view name) {
    if (Kind() == SelectionKind::None || Kind() == SelectionKind::Icon) return;
    std::vector<std::pair<MemberId, Glassier::Point>> moves;
    for (const Member* const member : Selected())
        if (!IsLayer(member->id) || !selection.contains(Document().ParentOf(member->id)->id)) moves.emplace_back(member->id, by);
    PlaceBy(moves, name, gesture);
}

namespace {

// Tells the window at a time, unless it is stopped before.
std::jthread TellAt(std::function<void()> tell, std::chrono::steady_clock::time_point end) {
    return std::jthread([tell = std::move(tell), end](const std::stop_token& stop) {
        std::mutex mutex;
        std::unique_lock lock(mutex);
        std::condition_variable_any().wait_until(lock, stop, end, [] { return false; });
        if (!stop.stop_requested() && tell) tell();
    });
}

} // namespace

std::vector<Guide> Editor::Guides() const { return guidesEnd_ && std::chrono::steady_clock::now() >= *guidesEnd_ ? std::vector<Guide>() : guides; }

void Editor::ShowGuides(std::vector<Guide> shown, std::chrono::milliseconds lasts) {
    guides = std::move(shown), guidesAway_ = {};
    guidesEnd_ = std::chrono::steady_clock::now() + lasts;
    if (!guides.empty())
        guidesAway_ = TellAt(changed, *guidesEnd_);
    Tell();
}

void Editor::Align(const std::vector<Placed>& placed, bool across, double part, std::string_view name) {
    if (placed.size() < 2) return;
    double least = 1e18, most = -1e18;
    for (const Placed& each : placed) {
        const double from = across ? each.frame.x : each.frame.y;
        least = std::min(least, from), most = std::max(most, from + (across ? each.frame.width : each.frame.height));
    }
    std::vector<std::pair<MemberId, Glassier::Point>> moves;
    for (const Placed& each : placed) {
        const double by = std::lerp(least, most, part) - ((across ? each.frame.x : each.frame.y) + part * (across ? each.frame.width : each.frame.height));
        moves.emplace_back(each.id, across ? Glassier::Point{by, 0.0} : Glassier::Point{0.0, by});
    }
    PlaceBy(moves, name, 0);
}

void Editor::Distribute(std::vector<Placed> placed, bool across, bool middles, std::string_view name) {
    if (placed.size() < 3) return;
    const auto length = [&](const Placed& each) { return across ? each.frame.width : each.frame.height; };
    // Where each is counted from: its beginning for the room between them, else its middle.
    const auto at = [&](const Placed& each) { return (across ? each.frame.x : each.frame.y) + (middles ? length(each) / 2.0 : 0.0); };
    std::ranges::stable_sort(placed, {}, at);
    double taken = 0.0;
    if (!middles)
        for (std::size_t i = 0; i + 1 < placed.size(); ++i) taken += length(placed[i]);
    const double step = (at(placed.back()) - at(placed.front()) - taken) / static_cast<double>(placed.size() - 1);
    std::vector<std::pair<MemberId, Glassier::Point>> moves;
    double next = at(placed.front());
    for (const Placed& each : placed) {
        const double by = next - at(each);
        moves.emplace_back(each.id, across ? Glassier::Point{by, 0.0} : Glassier::Point{0.0, by});
        next += step + (middles ? 0.0 : length(each));
    }
    PlaceBy(moves, name, 0);
}

namespace {

struct Pasteboard {
    bool groups = false;
    std::vector<Member> members;
    std::map<std::string, Picture> pictures;
    std::optional<Json::Value> style;
    std::uint64_t changes = 0;   // the system's clipboard as it was: what has come to it since is newer
};
Pasteboard& Board() {
    static Pasteboard board;
    return board;
}

// The pictures other programs put on the clipboard after what was copied here.
struct Brought {
    std::vector<fs::path> files;
    bool image = false;
};
const Brought& FromOthers() {
    static Brought brought;
    static std::optional<std::uint64_t> read;
    const std::uint64_t now = Glassier::Platform::ClipboardChanges();
    if (read == now) return brought;
    read = now, brought = {.files = Glassier::Platform::ClipboardFiles(), .image = Glassier::Platform::ClipboardHasImage()};
    std::erase_if(brought.files, [](const fs::path& file) { return !IsPicture(file); });
    return brought;
}
bool BoardIsNewest() { return !Board().members.empty() && Board().changes == Glassier::Platform::ClipboardChanges(); }

// How a member of a kind looks: neither where it is, whether it shows, nor its picture.
std::vector<std::string_view> StyleOf(bool icon, bool layer) {
    if (icon) return {"fill"};
    if (layer) return {"opacity", "blend-mode", "fill", "glass"};
    return {"opacity", "blend-mode", "blur-material", "refractivity", "shadow", "translucency", "specular", "lighting"};
}

// A property's value for all, and its variations'.
std::array<std::string, 2> KeysOf(std::string_view property) { return {std::string(property), std::string(property) + "-specializations"}; }

} // namespace

void Editor::Copy() const {
    const SelectionKind kind = Kind();
    if (kind == SelectionKind::None || kind == SelectionKind::Icon) return;
    Pasteboard& board = Board();
    board.changes = Glassier::Platform::ClipboardChanges(), board.groups = kind != SelectionKind::Layers, board.members.clear(), board.pictures.clear();
    // Their groups, with the pictures they use.
    IconDocument held;
    Member loose;
    for (const Member* const member : Selected()) {
        if (IsLayer(member->id) == board.groups) continue;
        board.members.push_back(*member);
        (board.groups ? held.icon.children : loose.children).push_back(*member);
    }
    if (!board.groups) held.icon.children.push_back(std::move(loose));
    for (const std::string& name : held.UsedPictures())
        if (const auto there = Document().assets.find(name); there != Document().assets.end()) board.pictures.insert(*there);
}

void Editor::Cut() {
    if (Kind() == SelectionKind::None || Kind() == SelectionKind::Icon) return;
    Copy();
    RemoveSelected();
}

bool Editor::CanPaste() {
    if (!Board().members.empty()) return true;
    const Brought& brought = FromOthers();
    return brought.image || !brought.files.empty();
}

void Editor::Paste() {
    const Pasteboard& board = Board();
    if (!BoardIsNewest()) {
        if (const std::vector<fs::path> files = FromOthers().files; !files.empty()) return AddLayers(files);
        if (FromOthers().image) {
            const std::vector<std::uint8_t> png = Glassier::PngBytes(Glassier::Platform::ClipboardImage());
            const auto* const first = reinterpret_cast<const std::byte*>(png.data());
            if (!png.empty()) return AddLayers({{"Image.png", std::make_shared<const std::vector<std::byte>>(first, first + png.size())}});
        }
    }
    if (board.members.empty()) return;
    const auto [into, place] = PlaceForLayers();
    // Groups go over the first one that is selected, or that holds what is.
    std::size_t over = 0;
    for (std::size_t i = Document().icon.children.size(); i-- > 0;)
        if (const Member& group = Document().icon.children[i]; selection.contains(group.id) || std::ranges::any_of(group.children, [&](const Member& layer) { return selection.contains(layer.id); })) over = i;
    std::set<MemberId> pasted;
    Edit("Paste", [&](IconDocument& document) {
        std::map<std::string, std::string> names;
        for (const auto& [name, picture] : board.pictures) names[name] = document.AddPicture(name, picture);
        const auto renamed = [&](Member& layer) {
            for (const Slot slot : SlotsOf(layer, "image-name")) {
                const auto now = names.find(Read<std::string>(OwnValue(layer, "image-name", slot)).value_or(std::string()));
                if (now != names.end() && now->second != now->first) SetValue(layer, "image-name", slot, Written(now->second));
            }
        };
        std::vector<Member> copies;
        for (const Member& member : board.members) {
            copies.push_back(document.CopyOf(member));
            pasted.insert(copies.back().id);
            if (board.groups) std::ranges::for_each(copies.back().children, renamed);
            else renamed(copies.back());
        }
        if (!board.groups && !into) document.icon.children.push_back(document.NewMember());
        std::vector<Member>& children = board.groups ? document.icon.children : into ? document.Find(*into)->children : document.icon.children.front().children;
        children.insert(children.begin() + static_cast<std::ptrdiff_t>(board.groups ? over : place), std::make_move_iterator(copies.begin()), std::make_move_iterator(copies.end()));
        if (board.groups) WriteFeatures(document);
    });
    Select(std::move(pasted));
}

void Editor::CopyStyle() const {
    const std::vector<const Member*> members = Selected();
    if (members.size() != 1) return;
    const Member& member = *members.front();
    Json::Value style = Json::Value::Object();
    for (const std::string_view property : StyleOf(member.id == Document().icon.id, IsLayer(member.id))) {
        style.Set(property, Json::Value());   // it is of this kind, whether it is set or not
        for (const std::string& key : KeysOf(property))
            if (const Json::Value* const value = member.properties.Find(key)) style.Set(key, *value);
    }
    Board().style = std::move(style);
}

void Editor::CopyProperty(std::string_view property, std::optional<Slot> slot) const {
    const std::vector<const Member*> members = Selected();
    if (members.empty()) return;
    Json::Value style = Json::Value::Object();
    style.Set(property, Json::Value());
    if (slot) {
        if (const Json::Value* const value = Resolve(*members.front(), property, *slot)) style.Set(property, *value);
    } else {
        for (const std::string& key : KeysOf(property))
            if (const Json::Value* const value = members.front()->properties.Find(key)) style.Set(key, *value);
    }
    Board().style = std::move(style);
}

bool Editor::CanPasteProperty(std::string_view property) { return Board().style && Board().style->Find(property) != nullptr; }

void Editor::PasteProperty(std::string_view title, std::string_view property, std::optional<Slot> slot) {
    if (!CanPasteProperty(property)) return;
    const Json::Value& style = *Board().style;
    std::vector<MemberId> ids;
    for (const Member* const member : Selected()) ids.push_back(member->id);
    Edit("Paste " + std::string(title), [&](IconDocument& document) {
        for (const MemberId id : ids) {
            Member& member = *document.Find(id);
            for (const std::string& key : KeysOf(property)) {
                const Json::Value* const value = style.Find(key);
                const bool held = value != nullptr && value->GetKind() != Json::Value::Kind::Null;
                if (slot) {
                    if (held && key == property) SetValue(member, property, *slot, *value);
                } else if (held) {
                    member.properties.Set(key, *value);
                } else {
                    member.properties.Erase(key);
                }
            }
        }
        if (property == "refractivity" || property == "specular") WriteFeatures(document);
    });
}

bool Editor::CanPasteStyle() { return Board().style.has_value(); }

void Editor::PasteStyle() {
    if (!Board().style || Kind() == SelectionKind::None) return;
    const Json::Value& style = *Board().style;
    std::vector<std::pair<MemberId, std::vector<std::string_view>>> targets;
    for (const Member* const member : Selected()) targets.emplace_back(member->id, StyleOf(member->id == Document().icon.id, IsLayer(member->id)));
    Edit("Paste Style", [&](IconDocument& document) {
        for (const auto& [id, properties] : targets) {
            Member& member = *document.Find(id);
            for (const std::string_view property : properties) {
                if (style.Find(property) == nullptr) continue;
                for (const std::string& key : KeysOf(property)) {
                    const Json::Value* const value = style.Find(key);
                    if (value != nullptr && value->GetKind() != Json::Value::Kind::Null) member.properties.Set(key, *value);
                    else member.properties.Erase(key);
                }
            }
        }
        if (style.Find("refractivity") != nullptr) WriteFeatures(document);
    });
}

void Editor::ZoomTo(double zoom, Glassier::Point about) {
    zoom = std::clamp(zoom, 0.25, 8.0);
    const double by = zoom / viewer.zoom;
    viewer.pan = {about.x - (about.x - viewer.pan.x) * by, about.y - (about.y - viewer.pan.y) * by};
    viewer.zoom = zoom, side *= by;
    PanBy({});
}

void Editor::ZoomBy(int direction) { ZoomTo(direction > 0 ? std::exp2(std::floor(std::log2(2.0 * viewer.zoom))) : std::exp2(std::ceil(std::log2(viewer.zoom / 2.0)))); }

void Editor::PanBy(Glassier::Point by) {
    // As far as the icon and the canvas's padding of 96 go beyond the room, as a scroll view's document.
    const double across = std::max(0.0, (side + 192.0 - room.width) / 2.0), down = std::max(0.0, (side + 192.0 - room.height) / 2.0);
    viewer.pan = {std::clamp(viewer.pan.x + by.x, -across, across), std::clamp(viewer.pan.y + by.y, -down, down)};
    Tell();
}

void Editor::ScrollBy(Glassier::Point by) {
    // An overlay scroller goes half a second after the last of it.
    constexpr std::chrono::milliseconds kHideDelay{500};
    scrollEnd_ = std::chrono::steady_clock::now() + kHideDelay;
    scrollAway_ = TellAt(changed, *scrollEnd_);
    PanBy(by);
}

bool Editor::Scrolling() const { return scrollEnd_ && std::chrono::steady_clock::now() < *scrollEnd_; }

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
