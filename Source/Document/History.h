#pragma once

// A document being edited: every change is one step that can be undone, under the name the menus show.

#include "Document/IconDocument.h"

#include <functional>
#include <string>
#include <vector>

namespace IconComposer {

class History {
public:
    explicit History(IconDocument document) : now_(std::move(document)) {}

    const IconDocument& Document() const { return now_; }
    std::uint64_t Version() const { return version_; }   // another after every change

    // Runs `edit` on the document. Edits of one gesture share a `gesture` other than 0, and are one step.
    void Edit(std::string_view name, const std::function<void(IconDocument&)>& edit, std::uint64_t gesture = 0);

    bool CanUndo() const { return !undone_.empty(); }
    bool CanRedo() const { return !redone_.empty(); }
    std::string_view UndoName() const { return CanUndo() ? std::string_view(undone_.back().name) : std::string_view(); }
    std::string_view RedoName() const { return CanRedo() ? std::string_view(redone_.back().name) : std::string_view(); }
    void Undo();
    void Redo();

    bool Edited() const { return saved_ != state_; }
    void MarkSaved() { saved_ = state_, gesture_ = 0; }

private:
    struct Step {
        std::string name;
        IconDocument document;
        std::uint64_t state;
    };
    void Move(std::vector<Step>& from, std::vector<Step>& to);

    IconDocument now_;
    std::vector<Step> undone_, redone_;   // the documents to go back to, and forward to
    std::uint64_t version_ = 1, state_ = 1, states_ = 1, saved_ = 1, gesture_ = 0;
};

} // namespace IconComposer
