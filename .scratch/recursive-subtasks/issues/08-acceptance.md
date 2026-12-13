# 示例更新与 Windows 回归验收

Type: task
Status: ready-for-agent
Blocked by: 01, 02, 03, 04, 05, 06, 07

按[功能规格 AC-01～AC-18](../spec.md#testing-decisions)验收多级子任务、保存行为与版本 2 文件。可编辑示例使用同一计划内的跨分支依赖和独立的第二计划。

## 验收

- [ ] 默认启动仍为「未命名项目」空画布，确认重置后才显示示例。更新[命令行检查](../../../src/main.cpp)与[运行日志测试](../../../tests/runtime_logging.py)的示例统计预期。
- [ ] 扩充 [Qt 端到端测试](../../../tests/workbench_e2e.cpp)，涵盖多级创建、属性草稿、鼠标手势、跨层定位、分支移动、撤销和重做。保留空计划、多计划和默认空启动场景。
- [ ] 验证直接保存草稿、校验失败、写入失败重试、只浏览退出、显式保存视角以及版本 2 保存重开。将旧总图恢复用例替换为不支持版本的拒绝测试。
- [ ] 更新[项目操作日志测试](../../../tests/project_logging/project_logging.cpp)中独立里程碑确认、跨计划关系和版本号断言，继续验证日志不泄露业务正文。将 [Linux 桌面测试](../../../tests/desktop_workspace.py)的正常样本更新为版本 2。
- [ ] Windows 下运行 `.\scripts\build-windows.ps1 -Test`，使用本机 Qt 调试版人工核对真实鼠标手势、输入焦点、确认弹窗及另存为。分别记录自动化结果、桌面实测和未覆盖的平台。
