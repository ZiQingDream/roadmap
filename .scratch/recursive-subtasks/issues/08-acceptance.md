# 示例更新与 Windows 回归验收

Type: task
Status: resolved
Blocked by: 01, 02, 03, 04, 05, 06, 07

按[功能规格 AC-01～AC-18](../spec.md#testing-decisions)验收多级子任务、保存行为与版本 2 文件。可编辑示例使用同一计划内的跨分支依赖和独立的第二计划。

## 验收

- [x] 默认启动仍为「未命名项目」空画布，确认重置后才显示示例。更新[命令行检查](../../../src/main.cpp)与[运行日志测试](../../../tests/runtime_logging.py)的示例统计预期。
- [x] 扩充 [Qt 端到端测试](../../../tests/workbench_e2e.cpp)，涵盖多级创建、属性草稿、鼠标手势、跨层定位、分支移动、撤销和重做。保留空计划、多计划和默认空启动场景。
- [x] 验证直接保存草稿、校验失败、写入失败重试、只浏览退出、显式保存视角以及版本 2 保存重开。将旧总图恢复用例替换为不支持版本的拒绝测试。
- [x] 更新[项目操作日志测试](../../../tests/project_logging/project_logging.cpp)中独立里程碑确认、跨计划关系和版本号断言，继续验证日志不泄露业务正文。将 [Linux 桌面测试](../../../tests/desktop_workspace.py)的正常样本更新为版本 2。
- [x] Windows 下运行 `.\scripts\build-windows.ps1 -Test`，分别记录自动化结果、桌面实测和未覆盖的平台。
- [ ] 使用本机 Qt 调试版人工逐项复核真实鼠标手势、输入焦点、确认弹窗及原生另存为。详见[桌面补充复核步骤](../acceptance.md#windows-桌面补充复核步骤)。

## Comments

2026-12-13　已更新示例及测试数据。Windows Debug 的四组 CTest 均通过。桌面检查了示例和右栏，其余交互由 QtTest 验证，系统原生对话框未实测。见[验收记录](../acceptance.md)。
