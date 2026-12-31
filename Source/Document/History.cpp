#include "Document/History.h"

namespace IconComposer {

void History::Edit(std::string_view name, const std::function<void(IconDocument&)>& edit, std::uint64_t gesture) {
    if (gesture == 0 || gesture != gesture_ || undone_.empty()) undone_.push_back({std::string(name), now_, state_});
    gesture_ = gesture;
    redone_.clear();
    edit(now_);
    state_ = ++states_;
    ++version_;
}

void History::Move(std::vector<Step>& from, std::vector<Step>& to) {
    if (from.empty()) return;
    Step step = std::move(from.back());
    from.pop_back();
    to.push_back({step.name, std::exchange(now_, std::move(step.document)), std::exchange(state_, step.state)});
    gesture_ = 0;
    ++version_;
}

void History::Undo() { Move(undone_, redone_); }
void History::Redo() { Move(redone_, undone_); }

} // namespace IconComposer
