#include <roadmap/application.hpp>
#include <iostream>

using namespace roadmap;

// The same confirmation cannot authorize an additional source of waiting.
int main() {
    auto session = makeApplication()->createProject(InitialContent::Sample).value;
    auto &tasks = session->tasks();
    auto &edges = session->dependencies();
    const TaskId launch{"T-LAUNCH"};
    const auto request = tasks.setStatus(launch, Status::Done);
    if (request.error.code != ErrorCode::ConfirmationRequired || !request.error.impact ||
        request.error.impact->blockers.size() != 1 || session->dirty()) {
        std::cerr << "Expected a risk preview without mutation, got " << request.error.reason;
        return 1;
    }
    auto added = tasks.createTask({{"release"}, "临时复核"});
    if (!added || !edges.addDependency({added.value, launch})) return 2;
    unsigned changes = 0;
    auto watch = session->changes().subscribe([&](const auto &) { ++changes; });
    auto stale = tasks.setStatus(launch, Status::Done, request.error.impact->token);
    if (stale || !stale.error.impact || stale.error.impact->blockers.size() != 2 || changes) return 3;
    auto accepted = tasks.setStatus(launch, Status::Done, stale.error.impact->token);
    if (!accepted || changes != 1 || !session->query().task(launch).value.analysis.risk) return 4;
    return 0;
}
