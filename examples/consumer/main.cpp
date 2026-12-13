#include <roadmap/application.hpp>

#include <filesystem>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
using namespace roadmap;

struct ExampleFiles {
    std::filesystem::path directory;
    ~ExampleFiles() {
        std::error_code ignored;
        std::filesystem::remove(directory / "release.json", ignored);
        std::filesystem::remove(directory, ignored);
    }
};

// This example treats any unexpected failure as fatal. A UI can use error.field
// and the associated IDs to keep the user at the input that needs attention.
template<class T>
T require(Result<T> result) {
    if (!result) throw std::runtime_error(result.error.reason + " " + result.error.diagnostic);
    if constexpr (!std::is_void_v<T>) return std::move(result.value);
}

void demonstrate(const std::string &file) {
    auto app = makeApplication();
    auto session = require(app->createProject());
    unsigned notifications = 0;
    auto watch = session->changes().subscribe([&](const Change &change) {
        ++notifications;
        std::cout << "Changed tasks: " << change.tasks.size() << '\n';
    });
    const auto plan = require(session->plans().createPlan("Release"));
    auto &tasks = session->tasks();
    const auto review = require(tasks.createTask({plan, "Review"}));
    const auto delivery = require(tasks.createTask({plan, "Delivery"}));
    require(session->dependencies().addDependency({review, delivery}));

    auto cycle = session->dependencies().checkDependency({delivery, review});
    if (cycle || cycle.error.code != ErrorCode::RuleViolation || cycle.error.conflictPath.empty())
        throw std::runtime_error("Expected a dependency cycle");
    std::cout << "Rejected cycle length: " << cycle.error.conflictPath.size() << '\n';

    auto completion = tasks.setStatus(delivery, Status::Done);
    if (completion || completion.error.code != ErrorCode::ConfirmationRequired || !completion.error.impact)
        throw std::runtime_error("Expected a risk preview");
    const auto &impact = *completion.error.impact;
    if (impact.kind != Impact::Kind::RiskCompletion || impact.blockers.size() != 1 ||
        impact.blockers.front().prerequisite != review)
        throw std::runtime_error("Unexpected blockers");
    // Simulated approval of precisely this risk. If it changes, request fresh approval.
    require(tasks.setStatus(delivery, Status::Done, impact.token));
    const auto receipt = require(session->query().task(delivery));
    if (!receipt.analysis.risk) throw std::runtime_error("Expected a risk flag");
    require(tasks.setStatus(review, Status::Done));
    const auto today = session->query().project().today;
    require(session->followUps().recordFollowUp({delivery, "Receipt confirmed", {}, true, Effort{today, 0.5}}));
    require(session->saveAs(file));

    if (notifications != 7) throw std::runtime_error("Unexpected number of changes");
    watch.reset();
    session.reset();
    auto reopened = require(app->openProject(file));
    const auto items = require(reopened->query().list(Scope::plan(plan)));
    const auto current = require(reopened->query().task(delivery));
    const auto links = require(reopened->query().relations(delivery));
    const auto stats = require(reopened->analysis().metrics(Scope::plan(plan)));
    if (items.size() != 2 || current.id != delivery || current.analysis.status != Status::Done ||
        current.analysis.risk || !receipt.analysis.risk || links.predecessors != std::vector<TaskId>{review} ||
        stats.completeDone != 2 || stats.effort != 0.5 || reopened->dirty() || reopened->undoService().undoStep())
        throw std::runtime_error("Unexpected saved project");
    std::cout << "Reopened " << items.size() << " tasks, " << stats.completeDone << " done\n";
}
}  // namespace

int main() {
    namespace fs = std::filesystem;
    try {
        const auto directory = fs::temp_directory_path() / ("roadmap-example-" + std::to_string(std::random_device{}()));
        if (!fs::create_directory(directory)) throw std::runtime_error("Cannot create example directory");
        const ExampleFiles files{directory};
        demonstrate((directory / "release.json").u8string());
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
