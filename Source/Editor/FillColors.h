#pragma once

// A colour of a fill in the inspector: its sample, the colours at hand under it, and its opacity.

#include "Editor/Views.h"

#include <functional>
#include <optional>
#include <string>

namespace IconComposer {

struct FillColorWell {
    std::shared_ptr<Editor> editor;
    IconColor color;
    std::function<void(const IconColor&, std::uint64_t)> set;   // with the gesture's number, 0 without one
    std::string word = {};                                      // over the sample
    struct Automatic {
        std::function<void()> use;
        bool enabled = true;
    };
    std::optional<Automatic> automatic = {};   // "Use Automatic Color" among the colours at hand
    bool opacity = true;
    UI::State<bool> open = false;
    UI::Element body();
};

// The system's panel for a colour of the document: each that is chosen is told on the windows' thread.
void ChooseColor(const Desk& desk, const Glassier::Color& color, std::function<void(Glassier::Color)> chosen);

} // namespace IconComposer
