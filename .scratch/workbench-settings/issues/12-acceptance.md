# 集成回归、桌面验收与交付说明

Type: task
Status: resolved
Blocked by: 05, 07, 09, 11

[功能要求](../spec.md#implementation-decisions) FR-13 · [已确认决定](../decisions.md) Q19、Q29

[主要验收](../spec.md#testing-decisions) AC-45、AC-46、AC-47、AC-48

集成前十一项交付，按[完整验收表](../spec.md#testing-decisions)核对 AC-01～AC-48。整理用户文档和逐项证据，重点验证涉及多个模块的场景。直接前置任务已包含其余任务的传递依赖。

使用[Windows 构建脚本](../../../scripts/build-windows.ps1)、[核心回归](../../../tests/core/CMakeLists.txt)、[图形回归](../../../tests/CMakeLists.txt)及[项目日志回归](../../../tests/project_logging/CMakeLists.txt)。

## 验收

- [x] 分别运行独立核心和完整桌面构建，验证公开调用示例、会话隔离、命令、历史、文件、日志、画布手势、工作台和新增设置用例。检查 --check、--grab 对偏好的隔离以及 --config 原有行为。
- [x] 联测改键后创建超限任务、启动冲突后调整主题再退出、偏好损坏后重试、两个实例交错改键与关闭布局记忆。确认无部分提交或旧值回写。
- [x] 对 16 种尺寸、主题与字号组合记录结果，复核长中文、输入焦点、真实按键、浮窗、移除副屏、卡片连线及 PNG。分别列自动、离屏及原生桌面证据。
- [x] 更新[使用说明](../../../README.md)、[公开 API 说明](../../../docs/application-api.md)及[日志与配置说明](../../../docs/runtime-logging.md)。在功能目录建立 acceptance.md，逐项记录环境、执行方法、结果、证据及未测原因。不得以文档检查代替实测。

## Comments

2026-12-14　完成核心、完整桌面和 Windows 原生测试，逐项记录 AC-01～AC-48。实物拔屏与手工输入法检查未执行，范围见验收记录。见[验收记录](../acceptance.md#逐项结果)。
