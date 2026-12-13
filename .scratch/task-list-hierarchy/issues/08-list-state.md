# 折叠状态保存与校验

Type: task
Status: resolved
Blocked by: 03

[功能要求](../spec.md#implementation-decisions) FR-08 · [验收场景](../spec.md#testing-decisions) AC-23～AC-25 · [确认记录](../decisions.md) Q4、Q18、Q19

按 [ADR-0008](../../../docs/adr/0008-persist-task-list-folding.md) 对接[画布文件读写](../../../src/ui/canvasfile.cpp)和[保存流程](../../../src/ui/mainwindow.cpp)。保存每个计划下折叠的父任务，包括被更高层收起而暂时不可见的任务。沿用版本 2，实验阶段不提供旧数据兼容与迁移。

## 验收

- [x] 只折叠后关闭无提示，原文件字节不变。主动保存及另存为即使只有视图变化也写入最新正常折叠状态。
- [x] 里程碑筛选期间保存不写临时折叠。重开后核对同名计划任务、嵌套折叠、空计划、无折叠项及父任务变为叶子的情况。
- [x] 非法计划、无效任务和跨计划引用均拒绝打开。保留当前路径、原文件、草稿和已打开工作区。保持既有视图保存、原子写入和错误保护。
- [x] 扩充[文件往返与错引测试](../../../tests/workbench_e2e.cpp)，按需同步[桌面测试中的当前格式样本](../../../tests/desktop_workspace.py)。不以旧实验文件作为验收样本。

## Comments

2026-12-13　版本 2 的视图数据按计划保存正常折叠状态。验证仅浏览不写盘，以及非法引用无法替换当前工作区。见[验收记录](../acceptance.md)。
