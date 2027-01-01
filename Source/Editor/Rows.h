#pragma once

// The rows of the inspector: a property of the members selected, its variations, and the controls it is set with.

#include "Editor/Views.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace IconComposer {

// What the members selected have for a property at a slot; `mixed` when they do not have the same.
template <class T> struct Shared {
    T value;
    bool mixed = false;
};

// Seen from the slot: a member without it has the value for all, or `missing`.
template <class T> Shared<T> SharedValue(const Editor& editor, std::string_view property, Slot slot, const T& missing) {
    std::optional<T> first;
    bool mixed = false;
    for (const Member* const member : editor.Selected()) {
        const T value = Resolve<T>(*member, property, slot).value_or(missing);
        mixed = mixed || (first && !(*first == value));
        if (!first) first = value;
    }
    return {first.value_or(missing), mixed};
}

// Whether the pointer is over the row a field is in: the field then offers the value it begins with.
struct OverRowKey {
    using Value = bool;
    static bool DefaultValue() { return false; }
};

// A number that is typed, or dragged from anywhere over it.
struct NumberField {
    std::shared_ptr<Editor> editor;
    double value = 0.0;
    bool mixed = false;
    std::string unit = {}, symbol = {}, letter = {};   // after it, and before it
    double linear = 0.5, exponent = 1.0, factor = 0.0;   // how the drag's points become the value's
    double least = -1e9, most = 1e9;
    std::optional<double> initial = {};
    std::function<UI::Element()> mark = {};   // drawn in the symbol's place
    std::function<void(double, std::uint64_t)> set = {};
    UI::State<std::string> written = std::string();
    UI::State<bool> focused = false;
    UI::State<double> before = 0.0;
    UI::State<double> dragged = 0.0;
    UI::State<std::uint64_t> gesture = std::uint64_t{0};
    UI::Element body();
};

// A menu of choices under the one that is chosen, as a borderless pop-up.
UI::Element ScopeMenu(std::string chosen, std::vector<UI::MenuItem> items, UI::State<bool> open);

struct PropertyRow {
    Desk desk;
    std::string title, symbol, property;
    SlotComponent component = SlotComponent::Appearance;
    bool focused = false;   // one row, for the slot shown; else one for all and one for each variation
    std::function<UI::Element(Slot)> value;
    std::function<std::optional<UI::Element>(Slot)> below = {};   // a second line
    UI::State<int> over = -1;
    UI::State<bool> adding = false;
    UI::Element body();
};

// A symbol of Icon Composer's own catalog or one the system keeps to itself, or the nearest of the public ones where that catalog is not there.
std::string OwnSymbol(std::string name);
void HasOwnSymbols(bool has);

} // namespace IconComposer
