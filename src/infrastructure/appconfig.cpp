#include "appconfig.hpp"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <filesystem>
#include <yaml-cpp/yaml.h>

namespace {

QString workbenchPath(QStandardPaths::StandardLocation location, const QString &name) {
    return QDir(QStandardPaths::writableLocation(location)).filePath(QStringLiteral("roadmap-workbench/") + name);
}

bool legacyOptionTakesValue(const QString &argument) {
    return argument == QLatin1String("--grab") || argument == QLatin1String("--scope") ||
           argument == QLatin1String("--page");
}

QString readConfigOption(int &argc, char *argv[], QString &error) {
    QString path;
    int writeIndex = 1;
    for (int index = 1; index < argc; ++index) {
        const auto argument = QString::fromLocal8Bit(argv[index]);
        if (argument != QLatin1String("--config")) {
            argv[writeIndex++] = argv[index];
            if (legacyOptionTakesValue(argument) && index + 1 < argc) argv[writeIndex++] = argv[++index];
            continue;
        }
        if (!path.isEmpty()) {
            error = QStringLiteral("option=--config reason=duplicate_option");
            return {};
        }
        const auto value = index + 1 < argc ? QString::fromLocal8Bit(argv[index + 1]) : QString();
        if (value.isEmpty() || legacyOptionTakesValue(value) || value == QLatin1String("--config") ||
            value == QLatin1String("--check")) {
            error = QStringLiteral("option=--config reason=missing_path");
            return {};
        }
        path = value;
        ++index;
    }
    argc = writeIndex;
    argv[argc] = nullptr;
    return path;
}

bool isAbsent(const QString &path) {
    // QFile's open error does not distinguish an absent file from every access error.
    std::error_code error;
    const auto status = std::filesystem::symlink_status(std::filesystem::u8path(path.toUtf8().constData()), error);
    return status.type() == std::filesystem::file_type::not_found &&
           (!error || error == std::errc::no_such_file_or_directory);
}

QString fieldError(const QString &field, YAML::Mark mark, const QString &reason) {
    QString error = QStringLiteral("field=%1 reason=%2").arg(field, reason);
    if (!mark.is_null()) error += QStringLiteral(" line=%1 column=%2").arg(mark.line + 1).arg(mark.column + 1);
    return error;
}

bool isString(const YAML::Node &node) {
    if (!node.IsScalar()) return false;
    if (node.Tag() == "!" || node.Tag() == "tag:yaml.org,2002:str") return true;
    if (node.Tag() != "?") return false;

    // yaml-cpp exposes implicit scalars without a resolved type. Distinguish
    // YAML core-schema booleans and numbers from plain paths and level names.
    static const QRegularExpression nonString(QStringLiteral(
        "\\A(?:true|True|TRUE|false|False|FALSE|0o[0-7]+|0x[0-9a-fA-F]+|"
        "[+-]?(?:(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?|\\.(?:inf|Inf|INF))|"
        "\\.(?:nan|NaN|NAN))\\z"));
    return !nonString.match(QString::fromStdString(node.Scalar())).hasMatch();
}

bool isNull(const YAML::Node &node) {
    if (node.IsNull()) return true;
    if (!node.IsScalar() || node.Tag() != "tag:yaml.org,2002:null") return false;
    const auto &value = node.Scalar();
    return value == "null" || value == "Null" || value == "NULL" || value == "~" || value.empty();
}

QString validateMap(const YAML::Node &node, const QString &field, const QStringList &allowed) {
    if (!node.IsMap() || (node.Tag() != "?" && node.Tag() != "tag:yaml.org,2002:map")) {
        return fieldError(field, node.Mark(), QStringLiteral("expected_mapping"));
    }
    QSet<QString> seen;
    for (const auto &entry : node) {
        if (!isString(entry.first)) return fieldError(field, entry.first.Mark(), QStringLiteral("expected_string_key"));
        const QString key = QString::fromStdString(entry.first.Scalar());
        if (!allowed.contains(key)) return fieldError(field, entry.first.Mark(), QStringLiteral("unknown_key"));
        if (seen.contains(key)) {
            return fieldError(field + QLatin1Char('.') + key, entry.first.Mark(), QStringLiteral("duplicate_key"));
        }
        seen.insert(key);
    }
    return {};
}

std::optional<int> readInt(const YAML::Node &node) {
    if (!node.IsScalar() || (node.Tag() != "?" && node.Tag() != "tag:yaml.org,2002:int")) return std::nullopt;
    static const QRegularExpression integer(QStringLiteral("\\A(?:[+-]?[0-9]+|0o[0-7]+|0x[0-9a-fA-F]+)\\z"));
    const auto value = QString::fromStdString(node.Scalar());
    if (!integer.match(value).hasMatch()) return std::nullopt;

    bool valid = false;
    int number;
    if (value.startsWith(QLatin1String("0o"))) number = value.mid(2).toInt(&valid, 8);
    else if (value.startsWith(QLatin1String("0x"))) number = value.mid(2).toInt(&valid, 16);
    else number = value.toInt(&valid, 10);
    return valid ? std::optional<int>(number) : std::nullopt;
}

QString readLogging(const YAML::Node &node, const QString &configPath, LogSettings &settings) {
    const auto error = validateMap(node, QStringLiteral("logging"),
                                   {QStringLiteral("level"), QStringLiteral("file"),
                                    QStringLiteral("max_size_mib"), QStringLiteral("backups")});
    if (!error.isEmpty()) return error;

    if (const auto level = node["level"]) {
        const auto name = isString(level) ? level.Scalar() : std::string{};
        if (name == "debug") settings.level = LogLevel::Debug;
        else if (name == "info") settings.level = LogLevel::Info;
        else if (name == "warn") settings.level = LogLevel::Warning;
        else if (name == "error") settings.level = LogLevel::Error;
        else return fieldError(QStringLiteral("logging.level"), level.Mark(), QStringLiteral("expected_debug_info_warn_or_error"));
    }
    if (const auto file = node["file"]) {
        if (isNull(file)) {
            settings.filePath.clear();
        } else {
            const auto value = isString(file) ? QString::fromStdString(file.Scalar()) : QString{};
            if (value.isEmpty() || value.contains(QChar::Null)) {
                return fieldError(QStringLiteral("logging.file"), file.Mark(), QStringLiteral("expected_path_or_null"));
            }
            settings.filePath = QDir::cleanPath(QFileInfo(configPath).dir().absoluteFilePath(value));
        }
    }
    if (const auto size = node["max_size_mib"]) {
        const auto value = readInt(size);
        if (!value || *value < 1 || *value > 1024) {
            return fieldError(QStringLiteral("logging.max_size_mib"), size.Mark(), QStringLiteral("expected_integer_1_to_1024"));
        }
        settings.maxBytes = *value * LogSettings::bytesPerMiB;
    }
    if (const auto backups = node["backups"]) {
        const auto value = readInt(backups);
        if (!value || *value < 1 || *value > LogSettings::maxBackups) {
            return fieldError(QStringLiteral("logging.backups"), backups.Mark(), QStringLiteral("expected_integer_1_to_20"));
        }
        settings.backups = *value;
    }
    return {};
}

QString readYaml(const QByteArray &contents, const QString &configPath, LogSettings &settings) {
    try {
        const auto documents = YAML::LoadAll(contents.toStdString());
        if (documents.empty()) return {};
        if (documents.size() > 1) {
            return fieldError(QStringLiteral("root"), documents[1].Mark(), QStringLiteral("multiple_documents"));
        }
        const auto &root = documents.front();
        const auto error = validateMap(root, QStringLiteral("root"), {QStringLiteral("logging")});
        if (!error.isEmpty()) return error;
        const auto logging = root["logging"];
        if (logging) return readLogging(logging, configPath, settings);
        return {};
    } catch (const YAML::Exception &syntaxError) {
        return fieldError(QStringLiteral("root"), syntaxError.mark, QStringLiteral("invalid_yaml"));
    }
}

} // namespace

std::optional<AppConfig> loadConfig(int &argc, char *argv[], ConfigError &error) {
    const auto option = readConfigOption(argc, argv, error.detail);
    if (!error.detail.isEmpty()) return std::nullopt;

    AppConfig result;
    result.logging.filePath = workbenchPath(QStandardPaths::GenericDataLocation, QStringLiteral("roadmap-workbench.log"));
    const bool explicitPath = !option.isEmpty();
    const auto path = explicitPath ? QFileInfo(option).absoluteFilePath()
                                   : workbenchPath(QStandardPaths::GenericConfigLocation, QStringLiteral("config.yaml"));
    const QFileInfo entry(path);
    if (entry.exists() && !entry.isFile()) {
        error = {path, QStringLiteral("stage=open reason=not_regular_file")};
        return std::nullopt;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (!explicitPath && isAbsent(path)) return result;
        error = {path, QStringLiteral("stage=open reason=%1").arg(file.errorString())};
        return std::nullopt;
    }
    const auto contents = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        error = {path, QStringLiteral("stage=read reason=%1").arg(file.errorString())};
        return std::nullopt;
    }
    const auto detail = readYaml(contents, path, result.logging);
    if (!detail.isEmpty()) {
        error = {path, detail};
        return std::nullopt;
    }
    result.path = path;
    result.source = explicitPath ? "explicit" : "discovered";
    return result;
}
