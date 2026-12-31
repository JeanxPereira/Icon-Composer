#pragma once

// What one window edits: the document and its history, how it is looked at, and what is selected. It knows no view; `changed` tells the window
// that something is to be described again. The window's thread alone uses it.

#include "Document/History.h"
#include "Drawing/IconPicture.h"

#include <Glassier/Types.h>

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace IconComposer {

enum class InspectorPane { Content, Document };

// How the icon is shown: nothing of it is in the document.
struct Viewer {
    Idiom platform = Idiom::IOS;
    Rendition rendition = Rendition::LightColor, lastMono = Rendition::LightClear;
    RenderMode mode = RenderMode::Generation27;
    double previewSize = 0.0;   // points, 0 for the platform's hero size
    int previewScale = 1;
    double zoom = 1.0;
    double tintPosition = 0.75, tintAlpha = 0.625;
    Glassier::Color background{0.4f, 0.4f, 0.4f, 1.0f};
    std::shared_ptr<const Glassier::Image> picture;   // behind the icon in the colour's place, while `showsPicture`
    std::filesystem::path pictureFile;
    bool showsPicture = false;
    bool grid = false, darkGrid = true;
};

// The part of a slot a section of the inspector is about first.
enum class SlotComponent { Idiom, Appearance };

enum class SelectionKind { None, Layers, Groups, Mixed, Icon };

class Editor {
public:
    explicit Editor(IconDocument document, std::filesystem::path file = {});

    const IconDocument& Document() const { return history.Document(); }
    std::string Name() const;   // the file's, without its extension
    std::string NameOf(const Member& member) const;

    // The slot the canvas shows.
    Slot Shown() const;
    // Whether iOS and macOS are one icon, and what can be looked at.
    bool SharedSquares() const;
    std::vector<Idiom> Platforms() const;

    // The members selected, in the document's order; the icon alone when it is.
    std::vector<const Member*> Selected() const;
    SelectionKind Kind() const;
    bool IsLayer(MemberId id) const;
    void Select(std::set<MemberId> ids);
    void Look(const std::function<void(Viewer&)>& change);

    // One step of the history. The edits of a gesture have its number (NewGesture).
    void Edit(std::string_view name, const std::function<void(IconDocument&)>& edit, std::uint64_t gesture = 0);
    std::uint64_t NewGesture() { return ++gestures_; }
    void Undo();
    void Redo();
    // Sets `property` of every member selected at `slot`; none takes it out.
    void Set(std::string_view name, std::string_view property, Slot slot, const std::optional<Json::Value>& value, std::uint64_t gesture = 0);
    // The slot a section's rows edit: the one shown, of the section's component alone, or the base.
    Slot Focus(SlotComponent component, bool focused) const;
    // Where a change made at `slot` is kept: the default appearance is the base's until the document has a variation for it.
    Slot Kept(const Member& member, std::string_view property, Slot slot) const;

    void AddGroup();
    void AddLayers(std::span<const std::filesystem::path> files);
    void ReplaceImage(const std::filesystem::path& picture, Slot slot);   // the layers' selected
    void RemoveSelected();
    void DuplicateSelected();
    // One place up or down among its siblings, or to the end of them.
    void Arrange(int direction, bool toTheEnd);
    void Rename(MemberId id, std::string name);
    // Members into a parent, before the child that is at `place` now.
    void Move(const std::set<MemberId>& ids, MemberId parent, std::size_t place);

    bool Save(std::string* error);
    bool SaveAs(std::filesystem::path file, std::string* error);
    // Another document in this one's place.
    void Replace(IconDocument document, std::filesystem::path file);

    History history;
    std::filesystem::path file;
    Viewer viewer;
    std::set<MemberId> selection, closed;   // the groups that are closed in the sidebar
    std::optional<MemberId> hovered, renaming;
    InspectorPane pane = InspectorPane::Content;
    bool showsSidebar = true, showsInspector = true;
    bool focusesAppearance = true, focusesGlass = false, focusesComposition = false;
    std::function<void()> changed;

private:
    void Tell() const;
    std::uint64_t gestures_ = 0;
};

// "iOS", "Default" and the like: a slot's name for a person.
std::string NameOf(Idiom idiom);
std::string NameOf(Appearance appearance);
std::string NameOf(Slot slot);

} // namespace IconComposer
