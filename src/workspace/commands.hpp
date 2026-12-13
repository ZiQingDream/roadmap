#pragma once

#include <roadmap/workspace.hpp>

#include <QString>
#include <functional>
#include <vector>

namespace roadmap::detail {

class CommandHistory {
public:
    using Apply = std::function<const char *(bool, QString *)>;

    struct Command {
        QString label;
        const char *operation;
        QString context;
        Apply apply;
        UndoStep step{};
        std::optional<Change> change;
        std::optional<ListMove> list;
    };

    void clear() { entries_.clear(); cursor_ = 0; }
    void append(Command command);
    Command *next(bool undoing);
    const Command *next(bool undoing) const;
    // A failed apply never reaches this point, leaving the cursor unchanged.
    void completed(bool undoing);

private:
    std::vector<Command> entries_;
    std::size_t cursor_ = 0;
};

}  // namespace roadmap::detail
