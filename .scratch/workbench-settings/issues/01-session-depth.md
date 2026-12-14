# 会话上限与任务层级校验

Type: task
Status: resolved

[功能要求](../spec.md#implementation-decisions) FR-01、FR-02 · [已确认决定](../decisions.md) Q1、Q8、Q9、Q10、Q11、Q12、Q20

[主要验收](../spec.md#testing-decisions) AC-01、AC-02、AC-03、AC-04、AC-05、AC-06、AC-07、AC-08、AC-09

为独立调用方提供可查询、设置、清除的会话级最大任务层级。交付统一的新建和移动校验及可用于界面预判的结果。桌面偏好读取与菜单入口由任务 05 接入。

从[公开接口](../../../include/roadmap/application.hpp)、[命令与错误结果](../../../include/roadmap/commands.hpp)、[拆分预览与提交](../../../src/application/commands.cpp)和[回放](../../../src/application/workspace.cpp)核对路径。遵循 [ADR-0011](../../../docs/adr/0011-task-depth-limit-for-edits.md)。

## 验收

- [x] 公开契约不暴露 Qt 类型。通过[独立调用方](../../../tests/api/consumer.cpp)和[会话测试](../../../tests/core/session.cpp)验证同文件两个会话互相隔离、未设置时不限及查询清除。
- [x] 用实际父子关系计算当前项目及分支的未归档最深层级。覆盖里程碑、深层任务、限 1、限 3、整体移动和逐步变浅。保留 2500 层样本。
- [x] 提前预判并在提交时复查。拒绝早于已完成叶子的拆分确认，结果提供上限和预计最深层级。覆盖预览后上限变化及失败无副作用。
- [x] 在[命令](../../../tests/core/commands.cpp)和[工作区测试](../../../tests/core/workspace.cpp)验证调限不清空历史，回放仍验证关系，文件保存、进度及依赖不截断。

## Comments

2026-12-14　增加会话级可选上限、项目最深层级、预览及提交校验。独立调用、2500 层读写和回放通过。见[验收记录](../acceptance.md#逐项结果)。
