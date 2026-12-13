#include "commands.hpp"

#include <utility>

namespace roadmap::detail {

void CommandHistory::append(Command command) {
    entries_.resize(cursor_);
    entries_.push_back(std::move(command));
    ++cursor_;
}

const CommandHistory::Command *CommandHistory::next(bool undoing) const {
    if (undoing) return cursor_ == 0 ? nullptr : &entries_[cursor_ - 1];
    return cursor_ == entries_.size() ? nullptr : &entries_[cursor_];
}

CommandHistory::Command *CommandHistory::next(bool undoing) {
    return const_cast<Command *>(std::as_const(*this).next(undoing));
}

void CommandHistory::completed(bool undoing) {
    if (undoing) --cursor_;
    else ++cursor_;
}

}  // namespace roadmap::detail
