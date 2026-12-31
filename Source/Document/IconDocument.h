#pragma once

// An icon document (.icon): a folder with icon.json and the pictures its layers name under Assets. Held whole in memory: copying one costs
// its JSON, the pictures are shared.

#include "Document/Values.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace IconComposer {

enum class Appearance { Base, Light, Dark, Tinted };
enum class Idiom { Base, Square, IOS, MacOS, WatchOS };

// Where a value holds: the platform first, the appearance second, which is also the order one value wins over another in.
struct Slot {
    Idiom idiom = Idiom::Base;
    Appearance appearance = Appearance::Base;
    auto operator<=>(const Slot&) const = default;
    bool IsBase() const { return *this == Slot{}; }
};

// Whether a value kept for `slot` is seen from `context`: iOS and macOS are squares, everything is the base.
bool Covers(Slot slot, Slot context);

using MemberId = std::uint64_t;

// The icon, a group or a layer: its own properties, and what is in it. The first is the topmost.
struct Member {
    MemberId id{};
    Json::Value properties = Json::Value::Object();
    std::vector<Member> children;

    std::string Name() const { return Read<std::string>(properties.Find("name")).value_or(std::string{}); }
};

// The value of `property` seen from `context`, none when neither a variation nor a value for all is there.
const Json::Value* Resolve(const Member& member, std::string_view property, Slot context);
template <class T> std::optional<T> Resolve(const Member& member, std::string_view property, Slot context) { return Read<T>(Resolve(member, property, context)); }
// The value kept for `slot` itself.
const Json::Value* OwnValue(const Member& member, std::string_view property, Slot slot);
// Every slot `property` has a value for, the base first.
std::vector<Slot> SlotsOf(const Member& member, std::string_view property);
// Sets it or, with none, takes it out. A property with no variation is written plainly, one with any as a list.
void SetValue(Member& member, std::string_view property, Slot slot, std::optional<Json::Value> value);

using Picture = std::shared_ptr<const std::vector<std::byte>>;

class IconDocument {
public:
    // A new icon: an automatic gradient of the system's blue, shared by iOS and macOS, with watchOS.
    static IconDocument New();
    static std::optional<IconDocument> Open(const std::filesystem::path& folder, std::string* error);
    static std::optional<IconDocument> FromJson(std::string_view text, std::string* error);

    std::string ToJson() const;
    // The folder made or brought up to date. A picture no layer names is not written.
    bool Save(const std::filesystem::path& folder, std::string* error) const;

    Member icon;                            // its children are the groups, theirs the layers
    std::map<std::string, Picture> assets;  // by file name

    Member* Find(MemberId id);
    const Member* Find(MemberId id) const;
    // The member that holds it, none for the icon.
    Member* ParentOf(MemberId id);
    const Member* ParentOf(MemberId id) const;

    Member NewMember();                         // with an id of its own
    Member CopyOf(const Member& member);        // and all in it, with new ids
    // Keeps the picture, under another name when a different one has it. The name it is kept under.
    std::string AddPicture(std::string_view name, Picture picture);

    // The names the layers use, at any slot.
    std::vector<std::string> UsedPictures() const;

private:
    MemberId next_ = 1;
};

} // namespace IconComposer
