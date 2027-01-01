#pragma once

// What one window edits: the document and its history, how it is looked at, and what is selected. It knows no view; `changed` tells the window
// that something is to be described again. The window's thread alone uses it.

#include "Document/History.h"
#include "Drawing/IconPicture.h"
#include "Editor/Guides.h"

#include <Glassier/Types.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <utility>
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
    Glassier::Point pan{};      // of the icon from the canvas's middle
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

// What the window asks the person over its canvas.
enum class Question { None, Unsaved, Failed, Export, Sizes };

// A member's frame on the canvas of 1024.
struct Placed {
    MemberId id;
    Glassier::Rect frame;
};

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
    void EndGesture();
    // The document for what need not follow a gesture: as it was before it, until it ends. And its number.
    std::pair<const IconDocument*, std::uint64_t> Steady() const;
    void Undo();
    void Redo();
    // Shows what `edit` would make of the document, on the canvas alone, until the next edit or an empty one.
    void Preview(const std::function<void(IconDocument&)>& edit);
    // The document the canvas shows, and its number.
    std::pair<const IconDocument*, std::uint64_t> Seen() const;
    // Sets `property` of every member selected at `slot`; none takes it out.
    void Set(std::string_view name, std::string_view property, Slot slot, const std::optional<Json::Value>& value, std::uint64_t gesture = 0);
    // The slot a section's rows edit: the one shown, of the section's component alone, or the base.
    Slot Focus(SlotComponent component, bool focused) const;
    // Where a change made at `slot` is kept: the default appearance is the base's until the document has a variation for it.
    Slot Kept(const Member& member, std::string_view property, Slot slot) const;

    void AddGroup();
    void AddLayers(std::span<const std::filesystem::path> files);
    void AddLayers(const std::vector<std::pair<std::filesystem::path, Picture>>& pictures);   // each under its file's name
    void ReplaceImage(const std::filesystem::path& picture, Slot slot);   // the layers' selected
    void RemoveSelected();
    void DuplicateSelected();
    // Every layer; the group of the layers selected, or the icon of the groups.
    void SelectAll();
    void SelectParent();
    // The members selected, by so much of the canvas.
    void MoveBy(Glassier::Point by, std::uint64_t gesture = 0, std::string_view name = "Move");
    // Each frame to where it meets all of them together: 0 at their beginning, 0.5 in the middle, 1 at their end.
    void Align(const std::vector<Placed>& placed, bool across, double part, std::string_view name);
    // Those between the first and the last evenly apart: the room between them, or their middles.
    void Distribute(std::vector<Placed> placed, bool across, bool middles, std::string_view name);

    // The program's own pasteboard, which its windows share.
    void Copy() const;
    void Cut();
    void Paste();
    static bool CanPaste();
    // How the member selected looks, without its place or its picture, for others of any kind.
    void CopyStyle() const;
    void PasteStyle();
    static bool CanPasteStyle();
    // One property of it: for all and every variation, or what it is at one slot.
    void CopyProperty(std::string_view property, std::optional<Slot> slot = {}) const;
    void PasteProperty(std::string_view title, std::string_view property, std::optional<Slot> slot = {});
    static bool CanPasteProperty(std::string_view property);

    // To the next power of two above or below, or to `zoom`, with the point `about` of the canvas (from its middle) where it is.
    void ZoomBy(int direction);
    void ZoomTo(double zoom, Glassier::Point about = {});
    void PanBy(Glassier::Point by);
    // The same as a hand does it: the canvas shows how far along it is, for a moment.
    void ScrollBy(Glassier::Point by);
    bool Scrolling() const;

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
    void Tell() const;

    // The canvas as it was last laid out: its room, the icon's side in it, and where the pointer is, from the middle.
    Glassier::Size room{};
    double side = 0.0;
    std::optional<Glassier::Point> pointer;
    bool outlined = false;   // the selection has its lines on the canvas, until Escape
    std::vector<Guide> guides;   // what the thing that is moved is in line with
    // Those that show now; after ShowGuides, for that long and no longer.
    std::vector<Guide> Guides() const;
    void ShowGuides(std::vector<Guide> shown, std::chrono::milliseconds lasts);
    Question asking = Question::None;
    std::string failure;
    int exported = 0, exporting = 0;   // pictures written, of how many; 0 when none are

private:
    void PlaceBy(const std::vector<std::pair<MemberId, Glassier::Point>>& moves, std::string_view name, std::uint64_t gesture);
    // The group a layer is put in, and before which of its layers; none without groups.
    std::pair<std::optional<MemberId>, std::size_t> PlaceForLayers() const;
    std::uint64_t gestures_ = 0;
    std::optional<std::pair<IconDocument, std::uint64_t>> steady_, preview_;
    std::uint64_t previews_ = 0;
    std::optional<std::chrono::steady_clock::time_point> guidesEnd_;
    std::jthread guidesAway_;   // tells the window when they go
    std::optional<std::chrono::steady_clock::time_point> scrollEnd_;
    std::jthread scrollAway_;
};

// "iOS", "Default" and the like: a slot's name for a person.
std::string NameOf(Idiom idiom);
std::string NameOf(Appearance appearance);
std::string NameOf(Slot slot);

} // namespace IconComposer
