#include "application/session.hpp"
#include "infrastructure/repositories.hpp"
#include "infrastructure/logging.hpp"

namespace roadmap {

std::unique_ptr<IRoadmapApplication> makeApplication() {
    return detail::application(detail::jsonRepository());
}

std::unique_ptr<IRoadmapApplication> makeMemoryApplication() {
    return detail::application(detail::memoryRepository());
}

void protectFile(const std::string &path) {
    LoggingSession::protectFile(QString::fromStdString(path));
}

}  // namespace roadmap
