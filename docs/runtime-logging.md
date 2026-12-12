# 运行日志与 YAML 配置

工作台使用 Qt 日志组件记录启停、项目操作、画布文件读写和 PNG 导出。每条记录包含本地时间及其时区、级别、类别和操作结果。业务校验拒绝记为 `WARN`，读写、导出和配置故障记为 `ERROR`。工作台日志省略任务名称、跟进人、备注和跟进正文。

## 启动与配置位置

首次启动可以直接使用默认设置。工作台默认把 `INFO` 及以上的工作台日志同时写入标准错误流和本机的 `roadmap-workbench.log`。标准输出仍供 `--check` 和 `--grab` 使用。

配置文件从 Qt 的用户配置目录读取，默认日志写入 Qt 的用户应用数据目录。Windows 下两者都在 `%LOCALAPPDATA%\roadmap-workbench`，文件名分别为 `config.yaml` 和 `roadmap-workbench.log`。Linux 使用以下路径。

| 文件 | 默认路径 |
| --- | --- |
| YAML 配置 | `${XDG_CONFIG_HOME:-$HOME/.config}/roadmap-workbench/config.yaml` |
| 活动日志 | `${XDG_DATA_HOME:-$HOME/.local/share}/roadmap-workbench/roadmap-workbench.log` |

可以复制 [YAML 示例](../config.example.yaml)，随后通过 `roadmap-workbench --config <文件路径>` 显式指定，也可以放到默认的配置位置。相对日志文件路径以配置文件所在目录为基准。

| 字段 | 用法 |
| --- | --- |
| `logging.level` | 最低级别可选 `debug`、`info`、`warn`、`error`。缺省为 `info`。 |
| `logging.file` | 可设置为非空文件路径，用 `null` 只写入标准错误流。省略时使用平台默认日志位置。 |
| `logging.max_size_mib` | 单个日志文件的大小上限，填 1 至 1024 的整数，单位为 MiB。缺省为 5。 |
| `logging.backups` | 活动文件之外的保留份数，填 1 至 20 的整数。缺省为 3。 |

轮转时，上一份活动日志变为 `.1`，其余备份依次后移，超过保留份数的旧备份被移除。已有日志文件必须为空文件或以工作台日志记录开头。打开、写入或轮转发生故障，或当前操作所用文件与日志相关路径冲突时，工作台会向标准错误流报告错误，当前进程继续使用标准错误流。

找不到自动发现的配置时使用默认值。无法读取已发现或显式指定的配置，或 YAML 校验失败时，工作台会把诊断写入标准错误流并以非零状态退出。修改配置后重新启动即可生效。

## 构建与验证

构建需要 CMake、C++17、Qt 5.14 或更高版本，以及 yaml-cpp。[Windows 调试脚本](releasing.md#windows-本地调试)会自动构建 yaml-cpp。在 Debian 或 Ubuntu 可安装 `libyaml-cpp-dev`。构建后，可在 Linux 上运行 `python3 tests/runtime_logging.py build/roadmap-workbench`，通过 Qt offscreen 平台验证配置加载、文件轮转、日志降级和现有的 `--check` 与 `--grab` 入口。
