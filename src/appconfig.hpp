#pragma once

#include "logging.hpp"

#include <optional>

struct AppConfig {
    LogSettings logging;
    QString path;
    const char *source = "defaults";
};

struct ConfigError {
    QString path;
    QString detail;
};

// Remove the configuration option before Qt parses its own command line.
std::optional<AppConfig> loadConfig(int &argc, char *argv[], ConfigError &error);
