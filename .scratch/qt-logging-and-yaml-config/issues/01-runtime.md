# 启动配置与 Qt 日志输出

Type: task
Status: resolved

实现[规格](../spec.md)中的启动 YAML、Qt 消息处理器、日志级别、stderr 和文件输出、轮转与降级，以及应用启动、退出和命令行检查与截图诊断。使用 `roadmap.*` Qt 类别识别工作台消息。验证应用进程入口和 Qt 5.15、Qt 6 的构建，并交付 YAML 示例和配置说明。

## Comments

在 `codex/qt-logging-and-yaml-config` 合并实现 `3ad1381` 和审查修复 `1ae972d`。Qt 5.15.3 与 Qt 6.2.4 均通过构建及 14 项进程测试，覆盖 YAML 校验、并发轮转、路径冲突降级、截图和原有命令行输出。另用交付的 YAML 示例完成启动检查。[使用说明](../../../docs/runtime-logging.md)
