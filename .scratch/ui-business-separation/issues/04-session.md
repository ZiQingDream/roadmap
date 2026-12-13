# 会话、文档存储与独立核心

Type: task
Status: resolved
Blocked by: 01, 02, 03

[规格](../spec.md#implementation-decisions) · [验收](../spec.md#testing-decisions) FR-01～03、10 · AC-02、04～07、25～27

隔离完整项目存储、保存基线及应用工厂，交付 JSON 与内存实现、Qt Core 构建链和只读查询。

## 验收

- [x] 验证多会话隔离、故障保护和无图形依赖。保留窗口候选项目校验、日志保护和原子写。

## Comments

2026-12-13　提交 `f0fa569`、`ab2f257`、`6796c0b`。独立核心构建通过。两种存储均验证会话隔离、快照寿命、空画布与同名任务查询。见[验收记录](../acceptance.md)。
