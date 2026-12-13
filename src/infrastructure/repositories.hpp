#pragma once

#include "repository.hpp"

namespace roadmap::detail {

std::shared_ptr<IProjectRepository> jsonRepository();
std::shared_ptr<IProjectRepository> memoryRepository();

}  // namespace roadmap::detail
