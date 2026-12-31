#include "Document/IconDocument.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>
#include <utility>

namespace IconComposer {

namespace {

namespace fs = std::filesystem;

constexpr std::string_view kVariations = "-specializations";

constexpr std::pair<Appearance, std::string_view> kAppearances[] = {
    {Appearance::Base, "base"}, {Appearance::Light, "light"}, {Appearance::Dark, "dark"}, {Appearance::Tinted, "tinted"}};
constexpr std::pair<Idiom, std::string_view> kIdioms[] = {
    {Idiom::Base, "base"}, {Idiom::Square, "square"}, {Idiom::IOS, "iOS"}, {Idiom::MacOS, "macOS"}, {Idiom::WatchOS, "watchOS"}};

template <class T, std::size_t N> bool ReadPart(const Json::Value& entry, std::string_view key, const std::pair<T, std::string_view> (&names)[N], T* part) {
    const Json::Value* value = entry.Find(key);
    if (value == nullptr) return true;
    for (const auto& [named, text] : names)
        if (value->GetKind() == Json::Value::Kind::String && value->Raw() == text) return *part = named, true;
    return false;
}

template <class T, std::size_t N> void WritePart(Json::Value& entry, std::string_view key, const std::pair<T, std::string_view> (&names)[N], T part) {
    if (part == T{}) return;
    for (const auto& [named, text] : names)
        if (named == part) entry.Set(key, Json::Value::String(text));
}

// Whom a variation is for. None for one kept for a language, or for something this program does not know: it is left as it is.
std::optional<Slot> SlotOf(const Json::Value& entry) {
    Slot slot;
    if (!entry.IsObject() || entry.Find("value") == nullptr || entry.Find("localization") != nullptr || entry.Find("language-direction") != nullptr) return std::nullopt;
    if (!ReadPart(entry, "idiom", kIdioms, &slot.idiom) || !ReadPart(entry, "appearance", kAppearances, &slot.appearance)) return std::nullopt;
    return slot;
}

Json::Value Variation(Slot slot, Json::Value value) {
    Json::Value entry = Json::Value::Object();
    WritePart(entry, "appearance", kAppearances, slot.appearance);
    WritePart(entry, "idiom", kIdioms, slot.idiom);
    entry.Set("value", std::move(value));
    return entry;
}

std::string VariationsKey(std::string_view property) { return std::string(property) + std::string(kVariations); }

const std::vector<Json::Value>* Variations(const Member& member, std::string_view property) {
    const Json::Value* list = member.properties.Find(VariationsKey(property));
    return list != nullptr && list->IsArray() ? &list->Elements() : nullptr;
}

template <class M> M* FindIn(M& member, MemberId id) {
    if (member.id == id) return &member;
    for (auto& child : member.children)
        if (M* found = FindIn<M>(child, id)) return found;
    return nullptr;
}

template <class M> M* ParentIn(M& member, MemberId id) {
    for (auto& child : member.children) {
        if (child.id == id) return &member;
        if (M* found = ParentIn<M>(child, id)) return found;
    }
    return nullptr;
}

bool Fail(std::string* error, std::string why) {
    if (error != nullptr) *error = std::move(why);
    return false;
}

std::string Shown(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

fs::path PathOf(std::string_view utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

std::optional<std::vector<std::byte>> ReadFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return std::nullopt;
    std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file ? std::optional(std::move(bytes)) : std::nullopt;
}

// Written beside it and moved over it: a write that fails leaves the old one.
bool WriteFile(const fs::path& path, const void* bytes, std::size_t size, std::string* error) {
    fs::path beside = path;
    beside += ".new";
    {
        std::ofstream file(beside, std::ios::binary | std::ios::trunc);
        file.write(static_cast<const char*>(bytes), static_cast<std::streamsize>(size));
        file.close();
        if (!file) {
            std::error_code ignored;
            fs::remove(beside, ignored);
            return Fail(error, "Could not write " + Shown(path));
        }
    }
    std::error_code failed;
    fs::rename(beside, path, failed);
    if (!failed) return true;
    std::error_code ignored;
    fs::remove(beside, ignored);
    return Fail(error, "Could not write " + Shown(path) + ": " + failed.message());
}

} // namespace

bool Covers(Slot slot, Slot context) {
    const bool idiom = slot.idiom == Idiom::Base || slot.idiom == context.idiom ||
                       (slot.idiom == Idiom::Square && (context.idiom == Idiom::IOS || context.idiom == Idiom::MacOS));
    return idiom && (slot.appearance == Appearance::Base || slot.appearance == context.appearance);
}

const Json::Value* Resolve(const Member& member, std::string_view property, Slot context) {
    const Json::Value* best = nullptr;
    Slot won;
    if (const std::vector<Json::Value>* list = Variations(member, property)) {
        for (const Json::Value& entry : *list) {
            const std::optional<Slot> slot = SlotOf(entry);
            if (!slot || !Covers(*slot, context) || (best != nullptr && *slot <= won)) continue;
            best = entry.Find("value"), won = *slot;
        }
    }
    return best != nullptr ? best : member.properties.Find(property);
}

const Json::Value* OwnValue(const Member& member, std::string_view property, Slot slot) {
    if (const std::vector<Json::Value>* list = Variations(member, property)) {
        for (const Json::Value& entry : *list)
            if (SlotOf(entry) == slot) return entry.Find("value");
    }
    return slot.IsBase() ? member.properties.Find(property) : nullptr;
}

std::vector<Slot> SlotsOf(const Member& member, std::string_view property) {
    std::set<Slot> slots;
    if (const std::vector<Json::Value>* list = Variations(member, property)) {
        for (const Json::Value& entry : *list)
            if (const std::optional<Slot> slot = SlotOf(entry)) slots.insert(*slot);
    }
    if (member.properties.Find(property) != nullptr) slots.insert(Slot{});
    return {slots.begin(), slots.end()};
}

void SetValue(Member& member, std::string_view property, Slot slot, std::optional<Json::Value> value) {
    const std::string key = VariationsKey(property);
    std::vector<Json::Value> list;
    if (std::optional<Json::Value> had = member.properties.Take(key); had && had->IsArray()) list = std::move(had->Elements());
    if (std::optional<Json::Value> plain = member.properties.Take(property))
        if (std::ranges::none_of(list, [](const Json::Value& entry) { return SlotOf(entry) == Slot{}; })) list.insert(list.begin(), Variation({}, std::move(*plain)));

    const auto here = std::ranges::find_if(list, [&](const Json::Value& entry) { return SlotOf(entry) == slot; });
    if (!value) {
        if (here != list.end()) list.erase(here);
    } else if (here != list.end()) {
        here->Set("value", std::move(*value));
    } else {
        list.insert(slot.IsBase() ? list.begin() : list.end(), Variation(slot, std::move(*value)));
    }

    if (list.empty()) return;
    if (list.size() == 1 && SlotOf(list.front()) == Slot{}) member.properties.Set(property, *list.front().Take("value"));
    else member.properties.Set(key, Json::Value::Array(std::move(list)));
}

Member IconDocument::NewMember() {
    Member member;
    member.id = next_++;
    return member;
}

Member IconDocument::CopyOf(const Member& member) {
    Member copy = NewMember();
    copy.properties = member.properties;
    for (const Member& child : member.children) copy.children.push_back(CopyOf(child));
    return copy;
}

IconDocument IconDocument::New() {
    return *FromJson(R"({"fill":{"automatic-gradient":"extended-srgb:0.00000,0.53333,1.00000,1.00000"},"groups":[],"supported-platforms":{"circles":["watchOS"],"squares":"shared"}})", nullptr);
}

std::optional<IconDocument> IconDocument::FromJson(std::string_view text, std::string* error) {
    std::optional<Json::Value> root = Json::Parse(text);
    if (!root || !root->IsObject()) return Fail(error, "icon.json is not readable"), std::nullopt;
    std::optional<Json::Value> groups = root->Take("groups");
    if (!groups || !groups->IsArray()) return Fail(error, "icon.json has no groups"), std::nullopt;
    IconDocument document;
    document.icon = document.NewMember();
    document.icon.properties = std::move(*root);
    for (Json::Value& written : groups->Elements()) {
        Member group = document.NewMember();
        std::optional<Json::Value> layers = written.Take("layers");
        if (!written.IsObject() || (layers && !layers->IsArray())) return Fail(error, "icon.json has a group that is not readable"), std::nullopt;
        group.properties = std::move(written);
        for (Json::Value& layer : layers ? layers->Elements() : std::vector<Json::Value>{}) {
            if (!layer.IsObject()) return Fail(error, "icon.json has a layer that is not readable"), std::nullopt;
            group.children.push_back(document.NewMember());
            group.children.back().properties = std::move(layer);
        }
        document.icon.children.push_back(std::move(group));
    }
    return document;
}

std::string IconDocument::ToJson() const {
    std::vector<Json::Value> groups;
    for (const Member& group : icon.children) {
        std::vector<Json::Value> layers;
        for (const Member& layer : group.children) layers.push_back(layer.properties);
        groups.push_back(group.properties);
        groups.back().Set("layers", Json::Value::Array(std::move(layers)));
    }
    Json::Value root = icon.properties;
    root.Set("groups", Json::Value::Array(std::move(groups)));
    return Json::Write(root);
}

std::optional<IconDocument> IconDocument::Open(const fs::path& folder, std::string* error) {
    const std::optional<std::vector<std::byte>> text = ReadFile(folder / "icon.json");
    if (!text) return Fail(error, "Could not read " + Shown(folder / "icon.json")), std::nullopt;
    std::optional<IconDocument> document = FromJson({reinterpret_cast<const char*>(text->data()), text->size()}, error);
    if (!document) return std::nullopt;
    std::error_code none;
    for (fs::directory_iterator at(folder / "Assets", none), end; !none && at != end; at.increment(none)) {
        if (!at->is_regular_file(none)) continue;
        std::optional<std::vector<std::byte>> bytes = ReadFile(at->path());
        if (!bytes) return Fail(error, "Could not read " + Shown(at->path())), std::nullopt;
        document->assets[Shown(at->path().filename())] = std::make_shared<const std::vector<std::byte>>(std::move(*bytes));
    }
    return document;
}

bool IconDocument::Save(const fs::path& folder, std::string* error) const {
    std::error_code failed;
    fs::create_directories(folder / "Assets", failed);
    if (failed) return Fail(error, "Could not make " + Shown(folder) + ": " + failed.message());
    for (const std::string& name : UsedPictures()) {
        const auto held = assets.find(name);
        if (held == assets.end()) continue;
        const fs::path path = folder / "Assets" / PathOf(name);
        if (const std::optional<std::vector<std::byte>> there = ReadFile(path); there && *there == *held->second) continue;
        if (!WriteFile(path, held->second->data(), held->second->size(), error)) return false;
    }
    const std::string text = ToJson();
    return WriteFile(folder / "icon.json", text.data(), text.size(), error);
}

Member* IconDocument::Find(MemberId id) { return FindIn(icon, id); }
const Member* IconDocument::Find(MemberId id) const { return FindIn(icon, id); }
Member* IconDocument::ParentOf(MemberId id) { return ParentIn(icon, id); }
const Member* IconDocument::ParentOf(MemberId id) const { return ParentIn(icon, id); }

std::string IconDocument::AddPicture(std::string_view name, Picture picture) {
    const std::size_t dot = std::min(name.rfind('.'), name.size());
    std::string kept(name);
    for (int number = 2; assets.contains(kept) && *assets[kept] != *picture; ++number)
        kept = std::string(name.substr(0, dot)) + " " + std::to_string(number) + std::string(name.substr(dot));
    assets.try_emplace(kept, std::move(picture));
    return kept;
}

std::vector<std::string> IconDocument::UsedPictures() const {
    std::set<std::string> names;
    const auto add = [&](const Json::Value* value) {
        if (std::optional<std::string> name = Read<std::string>(value)) names.insert(std::move(*name));
    };
    for (const Member& group : icon.children) {
        for (const Member& layer : group.children) {
            add(layer.properties.Find("image-name"));
            if (const std::vector<Json::Value>* list = Variations(layer, "image-name"))
                for (const Json::Value& entry : *list) add(entry.Find("value"));   // of every language too
        }
    }
    return {names.begin(), names.end()};
}

} // namespace IconComposer
